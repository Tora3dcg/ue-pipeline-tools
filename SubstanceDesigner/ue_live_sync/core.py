# -*- coding: utf-8 -*-
"""
UE Live Sync の中身（Substance 3D Designer → Unreal Engine）。2026-12-05 Claude 作成、同日 21 時に作り替え。
読み込み役は同じフォルダーの __init__.py。この core.py は command.json の {"cmd": "reload"} で
Designer を閉じずに読み込み直せる。

しくみ（受け取り側は UE のプラグイン「SD Live Sync」）
- 同期するグラフには、グラフのメタデータ（.sbs の中に保存される）に次を書く。
    uels_enabled = "1"、uels_ue_path = UE の置き場所、uels_name = テクスチャー名、uels_id = 見分け用の番号
- 書き出すと、受け渡しフォルダー（既定 05_FinalAnimation/__EXCHANGE/SD_to_UE）の <.sbs の名前>/ に
    T_<テクスチャー名>_<出力名>.png（16F・32F の出力は .exr）と、注文票 <グラフ名>.sdlive.json を置く。
  注文票には、出力ごとに ファイル名・UE でのアセット名・見分け用の番号（uels_id/出力名）・中身の印 を書く。
- UE 側は、注文票を読んで、見分け用の番号でテクスチャーを探して入れ替える（UE の中で移しても切れない）。
  無ければ UE の置き場所に作る（UE の置き場所とテクスチャー名を使うのは、この最初の 1 回だけ）。
- 書き出すタイミング（mode）
  - on_save（既定）：Designer でパッケージを保存した直後（Ctrl+S・File > Save・Save All・MCP の保存）。
  - live：画面での操作のたびに、今開いているグラフが同期するグラフなら書き出す。
  - manual（2026-12-05 22:46 追加、ユーザーの希望）：欄の「エクスポート」を押したときだけ書き出す。
    保存（Ctrl+S）や変更では書き出さない。

設定：state.json（オン／オフ・mode・連携する UE プロジェクト・受け渡しフォルダーを指定するか・指定したフォルダー）。config.json（待ち時間。無ければ既定値）。
  2026-12-05 23:35（ユーザーと決めた 9〜13）：
  - 受け渡しフォルダー：「指定する」がオフなら <連携する UE プロジェクト>/Saved/SDLiveSync（自動で作る）。オンなら選んだフォルダー。
    オンのときは <プロジェクト>/Saved/SDLiveSync/_inbox.json に選んだフォルダーを書き、UE の SD Live Sync はそれを読んで見張る（決める場所は Designer の 1 か所）。
  - グラフの出力ごとに書き出す／書き出さないを選べる（グラフのメタデータ uels_skip＝書き出さない出力の名前、カンマ区切り。一覧に無い出力＝書き出す）。
  - グラフを加えたときの UE の置き場所は空。「開く」で選ぶまで、そのグラフは書き出さない。
  - 「エクスポート」は保存したとき／ボタンのときだけ押せる（変えるたびにすぐでは灰色）。「UE に同期する」がオフなら下の設定とボタンは全部灰色。
外からの操作：同じフォルダーに command.json を置くと 0.25 秒以内に実行して消す。結果は status.json。
  {"cmd": "enable"} ／ "disable" ／ "mode_on_save" ／ "mode_live" ／ "mode_manual" ／ "add_current" ／ "remove_current"
  ／ {"cmd": "set_project", "path": "<.uproject>"} ／ {"cmd": "set_ue_folder", "graph": "<グラフ名>", "folder": "<ディスク上のフォルダー>"}
  ／ {"cmd": "set_inbox", "custom": true|false, "path": "<フォルダー>"} ／ {"cmd": "set_output", "graph": "<グラフ名>", "output": "<出力名>", "on": true|false}
  ／ {"cmd": "set_current", "ue_path": "...", "name": "..."}（今開いているグラフの設定を変える）
  ／ "export_now" ／ "status" ／ "reload"
  動作確認用：{"cmd": "save_current"}（開いているグラフの .sbs を保存＝Ctrl+S と同じ）
  ／ {"cmd": "set_color", "node_def": "sbs::compositing::uniform", "param": "outputcolor", "value": [r, g, b, a]}
  ／ {"cmd": "close_package", "path": "<.sbs のフルパス>"}（その .sbs を閉じる。保存されていない変更があれば閉じない）
UE から開く（2026-12-05 21:55 追加）：UE のコンテンツブラウザーで、テクスチャーの横の「SBS_<名前>」
  （SD Live Sync が作る .sbs のリンク）をダブルクリックすると、UE が受け渡しフォルダーに _open_in_designer.json
  （sbs・graph・time・launched）を置く。ここで 0.25 秒ごとに見て、その .sbs のグラフを開き、Designer の窓を前に出す。
  UE が Designer を起動した場合（launched）は、Designer が自分で .sbs を開くのを最大 15 秒待ってからグラフを開く。
"""
import ctypes
import filecmp
import json
import os
import re
import shutil
import tempfile
import time
import traceback
import uuid
import zlib

import sd
from sd.api.sdproperty import SDPropertyCategory
from sd.api.sdtexture import SBSPixelFormat
from sd.api.sdvaluestring import SDValueString
from sd.api.apiexception import APIException
from PySide6 import QtCore, QtWidgets

PLUGIN_DIR = os.path.dirname(os.path.abspath(__file__))
CONFIG_PATH = os.path.join(PLUGIN_DIR, 'config.json')
STATE_PATH = os.path.join(PLUGIN_DIR, 'state.json')
COMMAND_PATH = os.path.join(PLUGIN_DIR, 'command.json')
STATUS_PATH = os.path.join(PLUGIN_DIR, 'status.json')
DEFAULT_CONFIG = {
    # live のとき：操作のあと、書き出すまでの待ち（ミリ秒）
    'debounce_ms': 150,
    # live のとき：ドラッグ中に書き出す間隔（ミリ秒）
    'drag_interval_ms': 400,
    # live のとき：念のための見回りの間隔（ミリ秒）。0 で見回りなし
    'poll_interval_ms': 1500,
}
DEFAULT_STATE = {
    'enabled': False,
    'mode': 'on_save',
    # 連携する UE プロジェクト（.uproject のフルパス。Designer 全体で 1 つ）
    'ue_project': '',
    # 受け渡しフォルダーを自分で指定するか（False なら <UE プロジェクト>\Saved\SDLiveSync を自動で使う）
    'inbox_custom': False,
    # 指定した受け渡しフォルダー（inbox_custom が True のときだけ使う）
    'inbox_folder': '',
}
MODES = {'on_save': '保存したとき（Ctrl+S）', 'live': '変えるたびにすぐ',
         'manual': 'エクスポートボタンを押したときだけ（下の「エクスポート」）'}
# 切り替えたとき・オンにしたときに記録に出す説明
MODE_HINTS = {
    'on_save': '保存（Ctrl+S）したときに書き出します。今の画をすぐ送るときは「エクスポート」。',
    'live': '画面で変えるたびに、今開いているグラフを書き出します（「エクスポート」は使いません）。',
    'manual': '「エクスポート」を押したときだけ書き出します。保存（Ctrl+S）や変更では書き出しません。',
}
FLOAT_FORMATS = {
    SBSPixelFormat.LUM16F, SBSPixelFormat.LUMALPHA16F, SBSPixelFormat.RGB16F, SBSPixelFormat.RGBA16F,
    SBSPixelFormat.LUM32F, SBSPixelFormat.LUMALPHA32F, SBSPixelFormat.RGB32F, SBSPixelFormat.RGBA32F,
}
STAGING_DIR = os.path.join(tempfile.gettempdir(), 'ue_live_sync_staging')
TAG = '[UE Live Sync] '
META_ENABLED = 'uels_enabled'
META_UE_PATH = 'uels_ue_path'
META_NAME = 'uels_name'
META_ID = 'uels_id'
# 書き出さない出力の名前（カンマ区切り）。2026-12-05 23:35
META_SKIP = 'uels_skip'
ORDER_SUFFIX = '.sdlive.json'
# UE の SD Live Sync から「このグラフを開いて」の依頼（受け渡しフォルダーの直下）
OPEN_REQUEST_NAME = '_open_in_designer.json'
# 受け渡しフォルダーを指定したとき、<UE プロジェクト>\Saved\SDLiveSync に置いて UE に場所を知らせるファイル
INBOX_POINTER_NAME = '_inbox.json'
OPEN_REQUEST_MAX_AGE = 120   # 秒。これより古い依頼は捨てる
OPEN_WAIT_LAUNCHED = 15      # 秒。UE が Designer を起動したとき、Designer が自分で .sbs を開くのを待つ時間
# Designer の API のエラー（APIException）は Exception ではなく BaseException の子なので、両方を受ける
ERRORS = (Exception, APIException)


def load_json(path, default):
    try:
        if os.path.exists(path):
            with open(path, 'r', encoding='utf-8') as f:
                return json.load(f)
    except ERRORS:
        print(TAG + '%s が読めません。既定値を使います。\n%s' % (os.path.basename(path), traceback.format_exc()))
    return default


def norm_path(p):
    return os.path.normcase(os.path.normpath(p)) if p else ''


def safe_name(s):
    s = re.sub(r'[^0-9A-Za-z_\-]+', '_', str(s)).strip('_')
    return s or 'Unnamed'


def clean_ue_path(p):
    p = (p or '').strip().replace('\\', '/')
    while '//' in p:
        p = p.replace('//', '/')
    if len(p) > 1:
        p = p.rstrip('/')
    return p


def ue_project_dir(uproject):
    return os.path.dirname(os.path.abspath(uproject)) if uproject else ''


def ue_content_dir(uproject):
    d = ue_project_dir(uproject)
    return os.path.join(d, 'Content') if d else ''


def default_inbox_dir(uproject):
    """受け渡しフォルダーを指定しないときの場所：<UE プロジェクト>\\Saved\\SDLiveSync（UE の SD Live Sync も同じ場所を見る）。"""
    d = ue_project_dir(uproject)
    return os.path.join(d, 'Saved', 'SDLiveSync') if d else ''


def disk_to_ue_path(folder, uproject):
    """ディスク上のフォルダーを UE の場所（/Game/…）に直す。Content の外なら None。"""
    content = ue_content_dir(uproject)
    if not content or not folder:
        return None
    try:
        rel = os.path.relpath(os.path.normpath(folder), os.path.normpath(content))
    except ValueError:
        return None  # 別のドライブ
    if rel == '.':
        return '/Game'
    if rel == '..' or rel.startswith('..' + os.sep) or os.path.isabs(rel):
        return None
    return '/Game/' + rel.replace('\\', '/')


def ue_path_to_disk(ue_path, uproject):
    """UE の場所（/Game/…）をディスク上のフォルダーに直す。/Game の外なら ''。"""
    content = ue_content_dir(uproject)
    v = clean_ue_path(ue_path)
    if not content or not (v == '/Game' or v.startswith('/Game/')):
        return ''
    return os.path.normpath(os.path.join(content, v[len('/Game'):].lstrip('/')))


def decode_path(b):
    if isinstance(b, str):
        return b
    if not b:
        return ''
    for enc in ('utf-8', 'mbcs'):
        try:
            return b.decode(enc)
        except ERRORS:
            pass
    return b.decode('utf-8', 'replace')


def meta_get(g, key):
    try:
        v = g.getMetadataDict().getPropertyValueFromId(key)
        return v.get() if v is not None else ''
    except ERRORS:
        return ''


def meta_set(g, key, value):
    g.getMetadataDict().setPropertyValueFromId(key, SDValueString.sNew(str(value)))


def package_stem(g):
    try:
        return safe_name(os.path.splitext(os.path.basename(g.getPackage().getFilePath()))[0])
    except ERRORS:
        return 'Unsaved'


class _InteractionFilter(QtCore.QObject):
    """live のとき、Designer の画面での操作（マウス・キー・ホイール）を見て、書き出しを予約する。"""

    def __init__(self, sync):
        super().__init__()
        self._sync = sync

    def eventFilter(self, obj, ev):
        t = ev.type()
        if t in (QtCore.QEvent.Type.MouseButtonRelease, QtCore.QEvent.Type.KeyRelease, QtCore.QEvent.Type.Wheel):
            self._sync.poke(drag=False)
        elif t == QtCore.QEvent.Type.MouseMove and QtWidgets.QApplication.mouseButtons() != QtCore.Qt.MouseButton.NoButton:
            self._sync.poke(drag=True)
        return False


class LiveSync(QtCore.QObject):
    def __init__(self, app, ui_mgr, host_layout, reload_cb=None):
        super().__init__()
        self.app = app
        self.ui = ui_mgr
        self.reload_cb = reload_cb
        cfg = dict(DEFAULT_CONFIG)
        cfg.update(load_json(CONFIG_PATH, {}))
        self.cfg = cfg
        self._is_shut = False
        self._shutdown_strays()
        st = dict(DEFAULT_STATE)
        st.update({k: v for k, v in load_json(STATE_PATH, {}).items() if k in DEFAULT_STATE})
        self.enabled = False
        self.mode = st['mode'] if st['mode'] in MODES else 'on_save'
        self.ue_project = st['ue_project'] or ''
        self.inbox_custom = bool(st['inbox_custom'])
        self.inbox_folder = st['inbox_folder'] or ''
        self.exchange_root = self._effective_inbox()   # 実際に使う受け渡しフォルダー
        self.items = []          # 同期するグラフ：[(パッケージのパス, グラフの URL, identifier)]
        self._pkg_sig = None
        self._last = {}
        self._busy = False
        self._saved_queue = []
        self._last_export = ''
        self._log_lines = []
        self._filter = _InteractionFilter(self)
        self._filter_installed = False
        self._save_cb_id = None
        self._save_cb = None
        self._open_req = None     # UE からの「開いて」の依頼（処理待ち）

        self._debounce = QtCore.QTimer(self)
        self._debounce.setSingleShot(True)
        self._debounce.timeout.connect(lambda: self.check_live('操作'))
        self._drag = QtCore.QTimer(self)
        self._drag.setSingleShot(True)
        self._drag.timeout.connect(lambda: self.check_live('ドラッグ中'))
        self._poll = QtCore.QTimer(self)
        self._poll.timeout.connect(lambda: self.check_live('見回り'))

        self._build_ui(host_layout)
        self._apply_inbox()
        self._register_save_callback()

        # 保存の知らせ・外からの操作（command.json）を 0.25 秒ごとに見る
        self._tick = QtCore.QTimer(self)
        self._tick.timeout.connect(self._on_tick)
        self._tick.start(250)
        # 開いているパッケージが変わったら一覧を作り直す（2 秒ごとに見る）
        self._pkg_timer = QtCore.QTimer(self)
        self._pkg_timer.timeout.connect(self._check_packages)
        self._pkg_timer.start(2000)

        self.refresh_items()
        if st.get('enabled'):
            self.chk.setChecked(True)  # set_enabled が呼ばれる
        self._refresh_ui()
        self.write_status()

    def _shutdown_strays(self):
        """前に起動に失敗して残った LiveSync（タイマーや欄が動いたままのもの）を止める。"""
        import gc
        for o in gc.get_objects():
            try:
                if o is not self and type(o).__name__ == 'LiveSync' and hasattr(o, 'shutdown') and not getattr(o, '_is_shut', False):
                    o.shutdown()
                    o._is_shut = True
                    print(TAG + '残っていた前の中身を止めました。')
            except BaseException:
                pass

    # ---------- 画面（ドックの中身） ----------
    def _build_ui(self, host_layout):
        self.root = QtWidgets.QWidget()
        lay = QtWidgets.QVBoxLayout(self.root)
        lay.setContentsMargins(6, 6, 6, 6)

        self.chk = QtWidgets.QCheckBox('UE に同期する')
        f = self.chk.font()
        f.setBold(True)
        self.chk.setFont(f)
        self.chk.toggled.connect(self.set_enabled)
        lay.addWidget(self.chk)

        # 2026-12-05 23:35：「UE に同期する」の下は全部ここに入れ、オフのときは灰色にする（記録の欄は外）
        outer = lay
        self.body = QtWidgets.QWidget()
        outer.addWidget(self.body)
        lay = QtWidgets.QVBoxLayout(self.body)
        lay.setContentsMargins(0, 0, 0, 0)

        # 2026-12-05 23:10：連携する UE プロジェクト（「UE に同期する」のすぐ下。Designer 全体で 1 つ）
        row_p = QtWidgets.QHBoxLayout()
        row_p.addWidget(QtWidgets.QLabel('連携する UE プロジェクト：'))
        self.ed_project = QtWidgets.QLineEdit(self.ue_project)
        self.ed_project.setReadOnly(True)
        self.ed_project.setPlaceholderText('「開く」で .uproject を選んでください')
        row_p.addWidget(self.ed_project, 1)
        b_proj = QtWidgets.QPushButton('開く')
        b_proj.clicked.connect(self.browse_project)
        row_p.addWidget(b_proj)
        lay.addLayout(row_p)

        lay.addWidget(QtWidgets.QLabel('書き出すタイミング：'))
        self.mode_buttons = {}
        grp = QtWidgets.QButtonGroup(self.root)
        for key, label in MODES.items():
            rb = QtWidgets.QRadioButton(label)
            rb.setChecked(key == self.mode)
            rb.toggled.connect(lambda on, k=key: on and self.set_mode(k))
            grp.addButton(rb)
            lay.addWidget(rb)
            self.mode_buttons[key] = rb
        self._mode_group = grp

        lay.addWidget(QtWidgets.QLabel('同期するグラフ（開いている .sbs の中）：'))
        self.list_targets = QtWidgets.QListWidget()
        self.list_targets.setMaximumHeight(90)
        self.list_targets.currentRowChanged.connect(lambda _r: self._fill_graph_fields())
        lay.addWidget(self.list_targets)
        row = QtWidgets.QHBoxLayout()
        b_add = QtWidgets.QPushButton('今開いているグラフを加える')
        b_add.clicked.connect(self.add_current_graph)
        row.addWidget(b_add)
        b_rm = QtWidgets.QPushButton('選んだものを外す')
        b_rm.clicked.connect(self.remove_selected)
        row.addWidget(b_rm)
        lay.addLayout(row)

        box = QtWidgets.QGroupBox('選んだグラフの設定（.sbs の中に保存）')
        form = QtWidgets.QFormLayout(box)
        row_u = QtWidgets.QHBoxLayout()
        self.ed_ue_path = QtWidgets.QLineEdit()
        self.ed_ue_path.setPlaceholderText('「開く」で選んでください（選ぶまで書き出しません）')
        self.ed_ue_path.editingFinished.connect(self._on_ue_path_edited)
        row_u.addWidget(self.ed_ue_path, 1)
        self.b_ue_path = QtWidgets.QPushButton('開く')
        self.b_ue_path.clicked.connect(self.browse_ue_path)
        row_u.addWidget(self.b_ue_path)
        form.addRow('UE に書き出すテクスチャーの置き場所：', row_u)
        self.ed_name = QtWidgets.QLineEdit()
        self.ed_name.editingFinished.connect(self._on_name_edited)
        form.addRow('テクスチャー名：', self.ed_name)
        # 2026-12-05 23:35：出力ごとに書き出す／書き出さない（初めは全部書き出す）
        self.out_box = QtWidgets.QWidget()
        self.out_lay = QtWidgets.QVBoxLayout(self.out_box)
        self.out_lay.setContentsMargins(0, 0, 0, 0)
        self.out_lay.setSpacing(1)
        form.addRow('書き出す出力：', self.out_box)
        note = QtWidgets.QLabel('UE に書き出すテクスチャーの置き場所と名前は、UE にまだ無いときに使います。UE に入ったあとは、UE の中で移しても名前を変えても、そのテクスチャーが入れ替わります。')
        note.setWordWrap(True)
        form.addRow(note)
        lay.addWidget(box)

        box2 = QtWidgets.QGroupBox('全体の設定')
        form2 = QtWidgets.QFormLayout(box2)
        self.chk_custom = QtWidgets.QCheckBox('受け渡しフォルダーを指定する')
        self.chk_custom.setChecked(self.inbox_custom)
        self.chk_custom.toggled.connect(self.set_inbox_custom)
        form2.addRow(self.chk_custom)
        row_x = QtWidgets.QHBoxLayout()
        self.ed_root = QtWidgets.QLineEdit(self.exchange_root)
        self.ed_root.editingFinished.connect(self._on_root_edited)
        row_x.addWidget(self.ed_root, 1)
        self.b_pick_root = QtWidgets.QPushButton('選ぶ')
        self.b_pick_root.clicked.connect(self.browse_inbox)
        row_x.addWidget(self.b_pick_root)
        b_open = QtWidgets.QPushButton('開く')
        b_open.clicked.connect(self.open_root)
        row_x.addWidget(b_open)
        form2.addRow('受け渡しフォルダー：', row_x)
        hint = QtWidgets.QLabel('指定しないときは、連携する UE プロジェクトの Saved\\SDLiveSync を自動で作って使います。')
        hint.setWordWrap(True)
        form2.addRow(hint)
        lay.addWidget(box2)

        self.b_export = QtWidgets.QPushButton('エクスポート')
        self.b_export.clicked.connect(lambda: self.export_all('エクスポート', force=True))
        lay.addWidget(self.b_export)
        lay = outer

        self.lbl_status = QtWidgets.QLabel('状態：オフ')
        self.lbl_status.setWordWrap(True)
        lay.addWidget(self.lbl_status)
        self.log_view = QtWidgets.QPlainTextEdit()
        self.log_view.setReadOnly(True)
        self.log_view.setMaximumBlockCount(300)
        lay.addWidget(self.log_view, 1)
        host_layout.addWidget(self.root)

    def _refresh_ui(self):
        try:
            cur = self.list_targets.currentRow()
            self.list_targets.blockSignals(True)
            self.list_targets.clear()
            for pkg, url, ident in self.items:
                g = self._graph_from_item((pkg, url, ident))
                where = meta_get(g, META_UE_PATH) if g is not None else ''
                self.list_targets.addItem('%s（%s）→ %s' % (ident, os.path.basename(pkg), where or '？'))
            if self.items:
                self.list_targets.setCurrentRow(min(max(cur, 0), len(self.items) - 1))
            self.list_targets.blockSignals(False)
            self._fill_graph_fields()
            for key, rb in self.mode_buttons.items():
                rb.blockSignals(True)
                rb.setChecked(key == self.mode)
                rb.blockSignals(False)
            self.body.setEnabled(self.enabled)
            self.b_export.setEnabled(self.mode != 'live')
            self.b_export.setToolTip('「変えるたびにすぐ」では使いません。' if self.mode == 'live' else '')
            if self.enabled:
                self.status('オン・%s・同期するグラフ %d 個' % (MODES[self.mode], len(self.items)))
            else:
                self.status('オフ（下の設定は触れません）')
        except ERRORS:
            print(TAG + traceback.format_exc())

    def _fill_graph_fields(self):
        g = self._selected_graph()
        on = g is not None
        for w in (self.ed_ue_path, self.ed_name, self.b_ue_path):
            w.setEnabled(on)
        if not on:
            self.ed_ue_path.setText('')
            self.ed_name.setText('')
            self._rebuild_outputs(None)
            return
        self.ed_ue_path.setText(meta_get(g, META_UE_PATH))
        self.ed_name.setText(meta_get(g, META_NAME))
        self._rebuild_outputs(g)

    # ---------- 出力ごとの書き出す／書き出さない（2026-12-05 23:35） ----------
    @staticmethod
    def _skip_set(g):
        return set(x.strip() for x in (meta_get(g, META_SKIP) or '').split(',') if x.strip())

    def _rebuild_outputs(self, g):
        lay = self.out_lay
        while lay.count():
            it = lay.takeAt(0)
            w = it.widget()
            if w is not None:
                w.setParent(None)
                w.deleteLater()
        if g is None:
            return
        name = safe_name(meta_get(g, META_NAME) or g.getIdentifier())
        skip = self._skip_set(g)
        outs = [o for o, _ in self._output_ids(g)]
        if not outs:
            lay.addWidget(QtWidgets.QLabel('出力ノードがありません。'))
            return
        for o in outs:
            cb = QtWidgets.QCheckBox('%s　→ T_%s_%s' % (o, name, o))
            cb.setChecked(o not in skip)
            cb.toggled.connect(lambda on, out=o: self._on_output_toggled(out, on))
            lay.addWidget(cb)

    def _on_output_toggled(self, out, on):
        g = self._selected_graph()
        if g is not None:
            self.set_output(g, out, on)

    def set_output(self, g, out, on):
        skip = self._skip_set(g)
        if on:
            skip.discard(out)
        else:
            skip.add(out)
        if ','.join(sorted(skip)) == ','.join(sorted(self._skip_set(g))):
            return
        meta_set(g, META_SKIP, ','.join(sorted(skip)))
        self.log('%s の出力 %s：%s（設定は .sbs の中。Ctrl+S で保存してください）'
                 % (g.getIdentifier(), out, '書き出す' if on else '書き出さない（UE にあるテクスチャーは消えずに残ります）'))
        self.write_status()
        self._export_if_live(g)

    def _export_if_live(self, g):
        if self.enabled and self.mode == 'live':
            self.export_graph(g, '設定を変えた')

    def log(self, msg):
        line = time.strftime('%H:%M:%S ') + msg
        print(TAG + line)
        self._log_lines = (self._log_lines + [line])[-30:]
        try:
            self.log_view.appendPlainText(line)
        except ERRORS:
            pass

    def status(self, msg):
        try:
            self.lbl_status.setText('状態：' + msg)
        except ERRORS:
            pass

    # ---------- 状態の保存・外への報告 ----------
    def save_state(self):
        try:
            with open(STATE_PATH, 'w', encoding='utf-8') as f:
                json.dump({'enabled': self.enabled, 'mode': self.mode, 'ue_project': self.ue_project,
                           'inbox_custom': self.inbox_custom, 'inbox_folder': self.inbox_folder},
                          f, ensure_ascii=False, indent=1)
        except ERRORS:
            print(TAG + 'state.json を書けません。\n' + traceback.format_exc())

    def write_status(self):
        try:
            items = []
            for it in self.items:
                g = self._graph_from_item(it)
                items.append({'package': it[0], 'graph': it[2],
                              'skip': meta_get(g, META_SKIP) if g is not None else '',
                              'ue_path': meta_get(g, META_UE_PATH) if g is not None else '',
                              'name': meta_get(g, META_NAME) if g is not None else '',
                              'id': meta_get(g, META_ID) if g is not None else ''})
            st = {
                'time': time.strftime('%Y-%m-%d %H:%M:%S'),
                'enabled': self.enabled,
                'mode': self.mode,
                'ue_project': self.ue_project,
                'inbox_custom': self.inbox_custom,
                'inbox_folder': self.inbox_folder,
                'exchange_root': self.exchange_root,
                'graphs': items,
                'last_export': self._last_export,
                'log': self._log_lines[-15:],
            }
            with open(STATUS_PATH, 'w', encoding='utf-8') as f:
                json.dump(st, f, ensure_ascii=False, indent=1)
        except ERRORS:
            print(TAG + 'status.json を書けません。\n' + traceback.format_exc())

    # ---------- 保存の知らせ ----------
    def _register_save_callback(self):
        def _after_saved(path, succeeded):
            # Designer から直接呼ばれる。重い処理はせず、知らせを積むだけにする。
            try:
                if succeeded:
                    self._saved_queue.append(decode_path(path))
            except ERRORS:
                pass
        try:
            self._save_cb = _after_saved
            self._save_cb_id = self.app.registerAfterFileSavedCallback(_after_saved)
        except ERRORS:
            self._save_cb_id = None
            self.log('保存の知らせを受け取れません：\n' + traceback.format_exc())

    def _on_tick(self):
        if self._saved_queue:
            paths, self._saved_queue = self._saved_queue, []
            self.refresh_items()
            for p in paths:
                self._on_saved(p)
        try:
            self._check_command()
        except ERRORS:
            self.log('外からの操作でエラー：' + traceback.format_exc())
            self.write_status()
        try:
            self._check_open_request()
        except ERRORS:
            self._open_req = None
            self.log('UE からの「開いて」でエラー：' + traceback.format_exc())

    # ---------- UE から開く ----------
    def _check_open_request(self):
        if not self.exchange_root:
            return
        path = os.path.join(self.exchange_root, OPEN_REQUEST_NAME)
        if os.path.exists(path):
            try:
                with open(path, 'r', encoding='utf-8') as f:
                    data = json.load(f)
            except ERRORS:
                data = None
            try:
                os.remove(path)
            except OSError:
                pass
            if isinstance(data, dict) and data.get('sbs'):
                age = time.time() - float(data.get('time', 0) or 0)
                if age > OPEN_REQUEST_MAX_AGE:
                    self.log('UE からの古い「開いて」（%d 秒前）を捨てました。' % age)
                else:
                    self._open_req = {'sbs': str(data.get('sbs')), 'graph': str(data.get('graph', '')),
                                      'launched': bool(data.get('launched')), 'since': time.time()}
                    self.log('UE から：%s（%s）を開きます。' % (os.path.basename(self._open_req['sbs']), self._open_req['graph']))
            else:
                self.log('UE からの「開いて」が読めませんでした。')
        if self._open_req is not None:
            self._serve_open_request()

    def _serve_open_request(self):
        req = self._open_req
        sbs = os.path.normpath(req['sbs'])
        pkg = None
        for p in self._user_packages():
            try:
                if norm_path(p.getFilePath()) == norm_path(sbs):
                    pkg = p
                    break
            except ERRORS:
                continue
        if pkg is None:
            if req['launched'] and time.time() - req['since'] < OPEN_WAIT_LAUNCHED:
                return  # 起動したばかりの Designer が自分で .sbs を開くのを待つ
            if not os.path.exists(sbs):
                self._open_req = None
                self.log('開けません：%s がありません。' % sbs)
                return
            pkg = self.app.getPackageMgr().loadUserPackage(sbs)
        self._open_req = None
        graph = None
        for r in pkg.getChildrenResources(True):
            try:
                if hasattr(r, 'compute') and r.getIdentifier() == req['graph']:
                    graph = r
                    break
            except ERRORS:
                continue
        if graph is not None:
            self.app.getUIMgr().openResourceInEditor(graph)
        else:
            self.log('%s の中にグラフ %s が見つかりません（パッケージだけ開きました）。' % (os.path.basename(sbs), req['graph']))
        self._raise_main_window()
        self.refresh_items()
        self._refresh_ui()
        self.log('UE から開きました：%s / %s' % (os.path.basename(sbs), req['graph']))
        self.write_status()

    def _raise_main_window(self):
        try:
            mw = self.ui.getMainWindow()
        except ERRORS:
            mw = None
        if mw is None:
            return
        if mw.isMinimized():
            mw.showNormal()
        mw.raise_()
        mw.activateWindow()
        try:
            ctypes.windll.user32.SetForegroundWindow(int(mw.winId()))
        except ERRORS:
            pass

    def _on_saved(self, path):
        if not self.enabled or self.mode != 'on_save':
            return
        key = norm_path(path)
        for it in self.items:
            if norm_path(it[0]) != key:
                continue
            g = self._graph_from_item(it)
            if g is None:
                self.log('保存：%s のグラフ %s が見つかりません。' % (os.path.basename(path), it[2]))
                continue
            self.export_graph(g, '保存')

    # ---------- 外からの操作 ----------
    def _check_command(self):
        if not os.path.exists(COMMAND_PATH):
            return
        try:
            with open(COMMAND_PATH, 'r', encoding='utf-8') as f:
                data = json.load(f)
        except ERRORS:
            data = {}
        try:
            os.remove(COMMAND_PATH)
        except OSError:
            pass
        cmd = data.get('cmd', '') if isinstance(data, dict) else ''
        self.log('外からの操作：%s' % (cmd or '（読めない）'))
        if cmd == 'enable':
            self.chk.setChecked(True)
        elif cmd == 'disable':
            self.chk.setChecked(False)
        elif cmd == 'mode_on_save':
            self.set_mode('on_save')
        elif cmd == 'mode_live':
            self.set_mode('live')
        elif cmd == 'mode_manual':
            self.set_mode('manual')
        elif cmd == 'add_current':
            self.add_current_graph()
        elif cmd == 'remove_current':
            self.remove_current_graph()
        elif cmd == 'set_current':
            g = self._current_graph()
            if g is None or meta_get(g, META_ENABLED) != '1':
                self.log('set_current：同期するグラフを 2D の画面に開いてください。')
            else:
                if 'ue_path' in data:
                    self.set_ue_path(g, data.get('ue_path', ''))
                if 'name' in data:
                    self.set_name(g, data.get('name', ''))
        elif cmd == 'export_now':
            self.export_all('エクスポート', force=True)
        elif cmd == 'set_inbox':
            if data.get('path'):
                self.inbox_folder = os.path.normpath(str(data.get('path')))
            self.set_inbox_custom(bool(data.get('custom')))
        elif cmd == 'set_output':
            g = self._graph_by_name(data.get('graph', ''))
            if g is None:
                self.log('set_output：グラフが見つかりません：%s' % data.get('graph', ''))
            else:
                self.set_output(g, str(data.get('output', '')), bool(data.get('on')))
                self._fill_graph_fields()
        elif cmd == 'set_project':
            self.set_project(data.get('path', ''))
        elif cmd == 'set_ue_folder':
            g = self._graph_by_name(data.get('graph', '')) or self._selected_graph()
            if g is None:
                self.log('set_ue_folder：グラフが見つかりません：%s' % data.get('graph', ''))
            else:
                self.set_ue_folder(g, data.get('folder', ''))
        elif cmd == 'save_current':
            # 動作確認用：2D の画面に開いているグラフの .sbs を保存する（Ctrl+S と同じ。保存の知らせで書き出しも動く）
            g = self._current_graph()
            if g is None:
                self.log('save_current：グラフを 2D の画面に開いてください。')
            else:
                pkg = g.getPackage()
                self.app.getPackageMgr().savePackage(pkg)
                self.log('保存しました：%s' % os.path.basename(pkg.getFilePath()))
        elif cmd == 'set_color':
            # 動作確認用：開いているグラフの中で、定義が node_def のノードの色（param）を value（RGBA 0〜1）にする
            from sd.api.sdbasetypes import ColorRGBA
            from sd.api.sdvaluecolorrgba import SDValueColorRGBA
            g = self._current_graph()
            node_def = str(data.get('node_def', 'sbs::compositing::uniform'))
            param = str(data.get('param', 'outputcolor'))
            v = [float(x) for x in (data.get('value') or [])] + [1.0] * 4
            hit = 0
            for n in (g.getNodes() if g is not None else []):
                d = n.getDefinition()
                if d is not None and d.getId() == node_def:
                    n.setInputPropertyValueFromId(param, SDValueColorRGBA.sNew(ColorRGBA(v[0], v[1], v[2], v[3])))
                    hit += 1
            self.log('set_color：%s の %s を (%.3f, %.3f, %.3f, %.3f) に（%d 個）' % (node_def, param, v[0], v[1], v[2], v[3], hit))
        elif cmd == 'close_package':
            # 動作確認用：path の .sbs を Designer で閉じる（保存されていないときは閉じない）。UE から開くの試しに使う
            path = str(data.get('path', ''))
            pkg = None
            for p in self._user_packages():
                try:
                    if norm_path(p.getFilePath()) == norm_path(path):
                        pkg = p
                        break
                except ERRORS:
                    continue
            if pkg is None:
                self.log('close_package：%s は開いていません。' % path)
            elif pkg.isModified():
                self.log('close_package：%s は保存されていない変更があるので閉じません。' % os.path.basename(path))
            else:
                self.app.getPackageMgr().unloadUserPackage(pkg)
                self.log('閉じました：%s' % os.path.basename(path))
                self.refresh_items()
                self._refresh_ui()
        elif cmd == 'save_outputs_to':
            # 2026-12-06 00:10 追加（確認用）：path の .sbs の graph の出力の画像を folder に <出力名>.png でそのまま書き出す。.sbs は変えない
            g = self._graph_in_package(str(data.get('path', '')), str(data.get('graph', '')))
            folder = str(data.get('folder', ''))
            if g is not None and folder:
                os.makedirs(folder, exist_ok=True)
                # 2026-12-06 00:19 追加："nodes"（uid の一覧）があれば、出力ではなくそのノードの最初の出力の画を node_<uid>.png に書く
                for uid in data.get('nodes') or []:
                    try:
                        n = g.getNodeFromId(str(uid))
                        props = n.getProperties(SDPropertyCategory.Output) if n is not None else None
                        val = n.getPropertyValue(props.getItem(0)) if props is not None and props.getSize() > 0 else None
                        tex = val.get() if val is not None else None
                        if tex is None:
                            self.log('save_outputs_to：ノード %s の画がありません。' % uid)
                            continue
                        dst = os.path.join(folder, 'node_%s.png' % uid)
                        tex.save(dst)
                        size = tex.getSize()
                        self.log('save_outputs_to：ノード %s → %s（%dx%d、%s）' % (uid, dst, int(size.x), int(size.y), tex.getPixelFormat()))
                    except ERRORS:
                        self.log('save_outputs_to：ノード %s で失敗しました：%s' % (uid, traceback.format_exc().strip().splitlines()[-1]))
                if data.get('nodes'):
                    self.write_status()
                    return
                for ident, tex in self._outputs(g):
                    if tex is None:
                        self.log('save_outputs_to：%s は画がありません。' % ident)
                        continue
                    dst = os.path.join(folder, ident + '.png')
                    tex.save(dst)
                    size = tex.getSize()
                    self.log('save_outputs_to：%s → %s（%dx%d、%s）' % (ident, dst, int(size.x), int(size.y), tex.getPixelFormat()))
        elif cmd == 'add_outputs':
            # 2026-12-05 23:58 追加：path の .sbs の graph に、items の各ノード（node＝uid）から出力ノードを足してつなぐ
            # items: [{"node": "1570952568", "identifier": "lightning", "label": "Lightning", "x": 3920, "y": 382}]
            self._add_outputs(data)
        elif cmd == 'reload':
            if self.reload_cb is not None:
                self.log('core.py を読み込み直します。')
                self.write_status()
                QtCore.QTimer.singleShot(0, self.reload_cb)
                return
        self.write_status()

    def _graph_in_package(self, path, gname):
        """開いている .sbs（path）の中のグラフ gname を返す。無ければ記録に出して None。"""
        for p in self._user_packages():
            try:
                if norm_path(p.getFilePath()) != norm_path(path):
                    continue
                for r in p.getChildrenResources(True):
                    if r.getIdentifier() == gname and hasattr(r, 'getNodeFromId'):
                        return r
            except ERRORS:
                continue
        self.log('%s の中のグラフ %s が見つかりません（開いていない？）。' % (os.path.basename(path), gname))
        return None

    def _add_outputs(self, data):
        """外からの操作 add_outputs：出力ノードを足して、元のノードの最初の出力とつなぐ。保存はしない（save が true のときだけ保存）。"""
        from sd.api.sdbasetypes import float2
        path = str(data.get('path', ''))
        gname = str(data.get('graph', ''))
        pkg = None
        for p in self._user_packages():
            try:
                if norm_path(p.getFilePath()) == norm_path(path):
                    pkg = p
                    break
            except ERRORS:
                continue
        if pkg is None:
            self.log('add_outputs：%s は開いていません。' % path)
            return
        g = None
        for r in pkg.getChildrenResources(True):
            try:
                if r.getIdentifier() == gname and hasattr(r, 'getNodeFromId'):
                    g = r
                    break
            except ERRORS:
                continue
        if g is None:
            self.log('add_outputs：%s の中にグラフ %s がありません。' % (os.path.basename(path), gname))
            return
        for it in data.get('items') or []:
            try:
                src = g.getNodeFromId(str(it.get('node', '')))
                if src is None:
                    self.log('add_outputs：ノード %s が見つかりません。' % it.get('node'))
                    continue
                outs = src.getProperties(SDPropertyCategory.Output)
                if outs is None or outs.getSize() == 0:
                    self.log('add_outputs：ノード %s に出力がありません。' % it.get('node'))
                    continue
                out_id = outs.getItem(0).getId()
                ident = str(it.get('identifier', 'output'))
                on = g.newNode('sbs::compositing::output')
                pos = src.getPosition()
                on.setPosition(float2(float(it.get('x', pos.x + 192.0)), float(it.get('y', pos.y))))
                on.setAnnotationPropertyValueFromId('identifier', SDValueString.sNew(ident))
                on.setAnnotationPropertyValueFromId('label', SDValueString.sNew(str(it.get('label', ident))))
                src.newPropertyConnectionFromId(out_id, on, 'inputNodeOutput')
                d = src.getDefinition()
                self.log('出力ノードを足しました：%s ← %s（%s の %s）' % (ident, it.get('node'), d.getLabel() if d is not None else '?', out_id))
            except ERRORS:
                self.log('add_outputs：ノード %s で失敗しました：%s' % (it.get('node'), traceback.format_exc().strip().splitlines()[-1]))
        if data.get('save'):
            self.app.getPackageMgr().savePackage(pkg)
            self.log('保存しました：%s' % os.path.basename(pkg.getFilePath()))
        self.refresh_items()
        self._refresh_ui()

    # ---------- オン／オフ・タイミング ----------
    def set_enabled(self, on):
        self.enabled = bool(on)
        if self.chk.isChecked() != self.enabled:
            self.chk.blockSignals(True)
            self.chk.setChecked(self.enabled)
            self.chk.blockSignals(False)
        self._apply_live_hooks()
        if self.enabled:
            self.log('オン（%s）。同期するグラフ %d 個。' % (MODES[self.mode], len(self.items)))
            if not self.items:
                self.log('同期するグラフがありません。グラフを開いて「今開いているグラフを加える」を押してください。')
            if self.mode == 'live':
                self.export_all('オンにした')
            else:
                self.log(MODE_HINTS[self.mode])
        else:
            self.log('オフにしました。')
        self.save_state()
        self._refresh_ui()
        self.write_status()

    def set_mode(self, mode):
        if mode not in MODES:
            return
        self.mode = mode
        self._apply_live_hooks()
        self.log('書き出すタイミング：%s。%s' % (MODES[mode], MODE_HINTS[mode]))
        self.save_state()
        self._refresh_ui()
        self.write_status()

    def _apply_live_hooks(self):
        app = QtWidgets.QApplication.instance()
        live = self.enabled and self.mode == 'live'
        if live:
            if not self._filter_installed:
                app.installEventFilter(self._filter)
                self._filter_installed = True
            if self.cfg.get('poll_interval_ms', 0) > 0 and not self._poll.isActive():
                self._poll.start(int(self.cfg['poll_interval_ms']))
        else:
            if self._filter_installed:
                app.removeEventFilter(self._filter)
                self._filter_installed = False
            self._poll.stop()
            self._debounce.stop()
            self._drag.stop()

    # ---------- 同期するグラフ ----------
    def _user_packages(self):
        try:
            return list(self.app.getPackageMgr().getUserPackages())
        except ERRORS:
            return []

    def _check_packages(self):
        try:
            sig = tuple(sorted(norm_path(p.getFilePath()) for p in self._user_packages()))
        except ERRORS:
            return
        if sig != self._pkg_sig:
            self.refresh_items()
            self._refresh_ui()

    def refresh_items(self):
        items = []
        pkgs = self._user_packages()
        for p in pkgs:
            try:
                path = p.getFilePath()
                for r in p.getChildrenResources(True):
                    if hasattr(r, 'compute') and meta_get(r, META_ENABLED) == '1':
                        items.append((path, r.getUrl(), r.getIdentifier()))
            except ERRORS:
                continue
        try:
            self._pkg_sig = tuple(sorted(norm_path(p.getFilePath()) for p in pkgs))
        except ERRORS:
            self._pkg_sig = None
        self.items = items

    def _graph_from_item(self, it):
        pkg, url, ident = it
        for p in self._user_packages():
            try:
                if norm_path(p.getFilePath()) != norm_path(pkg):
                    continue
                for r in p.getChildrenResources(True):
                    if hasattr(r, 'compute') and (r.getUrl() == url or r.getIdentifier() == ident):
                        return r
            except ERRORS:
                continue
        return None

    def _selected_graph(self):
        row = self.list_targets.currentRow()
        if row < 0 or row >= len(self.items):
            return None
        return self._graph_from_item(self.items[row])

    def _current_graph(self):
        try:
            g = self.ui.getCurrentGraph()
        except ERRORS:
            g = None
        return g if g is not None and hasattr(g, 'compute') else None

    def add_current_graph(self):
        g = self._current_graph()
        if g is None:
            self.log('グラフ（Substance graph）を 2D の画面に開いてから押してください。')
            return False
        try:
            pkg = g.getPackage().getFilePath()
        except ERRORS:
            pkg = ''
        if not pkg:
            self.log('先にパッケージを保存してください（保存先が無いと対象にできません）。')
            return False
        try:
            if meta_get(g, META_ENABLED) == '1':
                self.log('%s はもう同期するグラフです。' % g.getIdentifier())
                return True
            if not meta_get(g, META_ID):
                meta_set(g, META_ID, uuid.uuid4().hex)
            if not meta_get(g, META_NAME):
                meta_set(g, META_NAME, safe_name(g.getIdentifier()))
            meta_set(g, META_ENABLED, '1')
        except ERRORS:
            self.log('グラフに設定を書けません：\n' + traceback.format_exc())
            return False
        where = meta_get(g, META_UE_PATH)
        self.log('同期するグラフに加えました：%s（%s）→ %s。設定は .sbs の中に入るので、Ctrl+S で保存してください。'
                 % (g.getIdentifier(), os.path.basename(pkg),
                    where or '置き場所はまだ空です。「UE に書き出すテクスチャーの置き場所」の「開く」で選んでください（選ぶまで書き出しません）'))
        self.refresh_items()
        self._refresh_ui()
        if self.enabled and self.mode == 'live':
            self.export_graph(g, '対象に加えた')
        self.write_status()
        return True

    def _disable_graph(self, g):
        try:
            meta_set(g, META_ENABLED, '0')
        except ERRORS:
            self.log('グラフに設定を書けません：\n' + traceback.format_exc())
            return
        self.log('同期するグラフから外しました：%s（UE にあるテクスチャーはそのまま残ります）' % g.getIdentifier())
        self.refresh_items()
        self._refresh_ui()
        self.write_status()

    def remove_current_graph(self):
        g = self._current_graph()
        if g is None or meta_get(g, META_ENABLED) != '1':
            self.log('外すグラフを 2D の画面に開いてください。')
            return
        self._disable_graph(g)

    def remove_selected(self):
        g = self._selected_graph()
        if g is None:
            self.log('一覧から外すものを選んでください。')
            return
        self._disable_graph(g)

    def set_ue_path(self, g, value):
        v = clean_ue_path(value)
        if not v.startswith('/'):
            self.log('UE に書き出すテクスチャーの置き場所は /Game/ から始めてください：%s' % value)
            self._fill_graph_fields()
            return
        if v == meta_get(g, META_UE_PATH):
            return
        meta_set(g, META_UE_PATH, v)
        self.log('%s の UE に書き出すテクスチャーの置き場所：%s（UE にまだ無いテクスチャーをここに作ります）' % (g.getIdentifier(), v))
        self._refresh_ui()
        self.write_status()
        self._export_if_live(g)

    def set_name(self, g, value):
        v = safe_name(value)
        if v == meta_get(g, META_NAME):
            return
        meta_set(g, META_NAME, v)
        self.log('%s のテクスチャー名：%s' % (g.getIdentifier(), v))
        self._refresh_ui()
        self.write_status()
        self._export_if_live(g)

    def _on_ue_path_edited(self):
        g = self._selected_graph()
        if g is not None:
            self.set_ue_path(g, self.ed_ue_path.text())

    def _on_name_edited(self):
        g = self._selected_graph()
        if g is not None:
            self.set_name(g, self.ed_name.text())

    def _on_root_edited(self):
        if not self.inbox_custom:
            return
        v = self.ed_root.text().strip()
        if v and os.path.normpath(v) != os.path.normpath(self.inbox_folder or ' '):
            self.inbox_folder = os.path.normpath(v)
            self._apply_inbox()
            self.log('受け渡しフォルダー（指定）：%s' % self.exchange_root)
            self.save_state()
            self.write_status()

    # ---------- 受け渡しフォルダー（2026-12-05 23:35） ----------
    def _effective_inbox(self):
        if self.inbox_custom and self.inbox_folder:
            return os.path.normpath(self.inbox_folder)
        if self.ue_project:
            return default_inbox_dir(self.ue_project)
        return ''

    def _write_pointer(self, uproject, custom_folder):
        """<UE プロジェクト>\\Saved\\SDLiveSync\\_inbox.json を書く（custom_folder が空なら消す）。UE はこれで場所を知る。"""
        d = default_inbox_dir(uproject)
        if not d:
            return
        ptr = os.path.join(d, INBOX_POINTER_NAME)
        try:
            if custom_folder:
                os.makedirs(d, exist_ok=True)
                text = json.dumps({'inbox': os.path.normpath(custom_folder),
                                   'by': 'UE Live Sync (Substance 3D Designer)'}, ensure_ascii=False, indent=1)
                old = ''
                if os.path.exists(ptr):
                    with open(ptr, 'r', encoding='utf-8') as f:
                        old = f.read()
                if old != text:
                    with open(ptr + '.tmp', 'w', encoding='utf-8') as f:
                        f.write(text)
                    os.replace(ptr + '.tmp', ptr)
            elif os.path.exists(ptr):
                os.remove(ptr)
        except OSError as e:
            self.log('受け渡しフォルダーの知らせ（%s）を書けません：%s' % (ptr, e))

    def _apply_inbox(self):
        """実際に使う受け渡しフォルダーを決め、UE への知らせを書き、欄に出す。"""
        self.exchange_root = self._effective_inbox()
        if self.ue_project:
            self._write_pointer(self.ue_project, self.exchange_root if self.inbox_custom and self.inbox_folder else '')
        if self.exchange_root:
            try:
                os.makedirs(self.exchange_root, exist_ok=True)
            except OSError as e:
                self.log('受け渡しフォルダーを作れません：%s（%s）' % (self.exchange_root, e))
        try:
            self.ed_root.setText(self.exchange_root)
            self.ed_root.setReadOnly(not self.inbox_custom)
            self.ed_root.setPlaceholderText('' if self.inbox_custom else '連携する UE プロジェクトを選ぶと自動で決まります')
            self.b_pick_root.setEnabled(self.inbox_custom)
            if self.chk_custom.isChecked() != self.inbox_custom:
                self.chk_custom.blockSignals(True)
                self.chk_custom.setChecked(self.inbox_custom)
                self.chk_custom.blockSignals(False)
        except ERRORS:
            pass

    def set_inbox_custom(self, on):
        self.inbox_custom = bool(on)
        if self.inbox_custom and not self.inbox_folder:
            self.inbox_folder = self.exchange_root
        self._apply_inbox()
        self.log('受け渡しフォルダー：%s（%s）' % (self.exchange_root or '未定', '指定' if self.inbox_custom else '自動'))
        self.save_state()
        self.write_status()

    def browse_inbox(self):
        start = self.inbox_folder or self.exchange_root or os.path.expanduser('~')
        folder = QtWidgets.QFileDialog.getExistingDirectory(self.root, '受け渡しフォルダーを選ぶ', start)
        if folder:
            self.inbox_folder = os.path.normpath(folder)
            self._apply_inbox()
            self.log('受け渡しフォルダー（指定）：%s' % self.exchange_root)
            self.save_state()
            self.write_status()

    # ---------- 連携する UE プロジェクト・置き場所を選ぶ（2026-12-05 23:10） ----------
    def browse_project(self):
        start = ue_project_dir(self.ue_project) if self.ue_project else os.path.expanduser('~')
        path, _flt = QtWidgets.QFileDialog.getOpenFileName(
            self.root, '連携する UE プロジェクトを選ぶ', start, 'UE プロジェクト (*.uproject)')
        if path:
            self.set_project(path)

    def set_project(self, path):
        path = os.path.normpath(path) if path else ''
        if not path.lower().endswith('.uproject') or not os.path.isfile(path):
            self.log('UE プロジェクト（.uproject）を選んでください：%s' % path)
            return
        if self.ue_project and norm_path(self.ue_project) != norm_path(path):
            self._write_pointer(self.ue_project, '')   # 前のプロジェクトへの知らせは消す
        self.ue_project = path
        self.ed_project.setText(path)
        self._apply_inbox()
        self.log('連携する UE プロジェクト：%s　受け渡しフォルダー：%s' % (path, self.exchange_root))
        self.save_state()
        self.write_status()

    def _graph_by_name(self, name):
        if not name:
            return None
        for it in self.items:
            if it[2] == name:
                return self._graph_from_item(it)
        return None

    def browse_ue_path(self):
        g = self._selected_graph()
        if g is None:
            self.log('先に「同期するグラフ」の一覧からグラフを選んでください。')
            return
        if not self.ue_project:
            self.log('先に「連携する UE プロジェクト」を「開く」で選んでください。')
            return
        start = ue_path_to_disk(meta_get(g, META_UE_PATH), self.ue_project)
        if not start or not os.path.isdir(start):
            start = ue_content_dir(self.ue_project)
        folder = QtWidgets.QFileDialog.getExistingDirectory(
            self.root, 'UE に書き出すテクスチャーの置き場所を選ぶ（UE プロジェクトの Content の中）', start)
        if folder:
            self.set_ue_folder(g, folder)

    def set_ue_folder(self, g, folder):
        if not self.ue_project:
            self.log('先に「連携する UE プロジェクト」を「開く」で選んでください。')
            return
        v = disk_to_ue_path(folder, self.ue_project)
        if v is None:
            self.log('UE プロジェクトの Content フォルダーの中を選んでください：%s（Content：%s）'
                     % (os.path.normpath(folder), ue_content_dir(self.ue_project)))
            return
        self.log('選んだフォルダー：%s → %s' % (os.path.normpath(folder), v))
        self.set_ue_path(g, v)
        self._fill_graph_fields()

    def open_root(self):
        root = self.exchange_root
        if not root:
            self.log('受け渡しフォルダーが決まっていません。連携する UE プロジェクトを選ぶか、受け渡しフォルダーを指定してください。')
            return
        os.makedirs(root, exist_ok=True)
        os.startfile(root)

    # ---------- 書き出しのきっかけ ----------
    def poke(self, drag):
        if not (self.enabled and self.mode == 'live'):
            return
        if drag:
            if not self._drag.isActive():
                self._drag.start(int(self.cfg['drag_interval_ms']))
        else:
            self._debounce.start(int(self.cfg['debounce_ms']))

    def check_live(self, reason):
        if not (self.enabled and self.mode == 'live'):
            return
        g = self._current_graph()
        if g is None or meta_get(g, META_ENABLED) != '1':
            return
        self.export_graph(g, reason)

    def export_all(self, reason, force=False):
        if not self.enabled:
            self.log('「UE に同期する」がオフなので書き出しません。')
            return
        if self.mode == 'live' and reason == 'エクスポート':
            self.log('「変えるたびにすぐ」では「エクスポート」は使いません。')
            return
        self.refresh_items()
        if not self.items:
            self.log('同期するグラフがありません。')
            return
        for it in self.items:
            g = self._graph_from_item(it)
            if g is None:
                continue
            self.export_graph(g, reason, force=force)

    # ---------- 出力を集めて書き出す ----------
    def _output_ids(self, g):
        res = []
        try:
            nodes = g.getOutputNodes()
        except ERRORS:
            return res
        for node in nodes:
            ident = None
            try:
                v = node.getAnnotationPropertyValueFromId('identifier')
                ident = v.get() if v is not None else None
            except ERRORS:
                ident = None
            if not ident:
                ident = node.getIdentifier()
            res.append((safe_name(ident), node))
        return res

    def _outputs(self, g):
        res = []
        for ident, node in self._output_ids(g):
            tex = None
            try:
                props = node.getProperties(SDPropertyCategory.Output)
                if props is not None and len(props) > 0:
                    val = node.getPropertyValue(props[0])
                    tex = val.get() if val is not None else None
            except ERRORS:
                tex = None
            if tex is None:
                # 出力ノードの入力につながっているノードの画を使う
                try:
                    p_in = node.getPropertyFromId('inputNodeOutput', SDPropertyCategory.Input)
                    conns = node.getPropertyConnections(p_in)
                    if conns is not None and len(conns) > 0:
                        c = conns[0]
                        src_node = c.getOutputPropertyNode()
                        val = src_node.getPropertyValue(c.getOutputProperty())
                        tex = val.get() if val is not None else None
                except ERRORS:
                    tex = None
            res.append((ident, tex))
        return res

    @staticmethod
    def _signature(tex):
        size = tex.getSize()
        w, h = int(size.x), int(size.y)
        pitch = int(tex.getRowPitch())
        fmt = tex.getPixelFormat()
        data = ctypes.string_at(tex.getPixelBufferAddress(), pitch * h)
        return (w, h, int(fmt.value), zlib.crc32(data))

    @staticmethod
    def _save(tex, path):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        os.makedirs(STAGING_DIR, exist_ok=True)
        tmp = os.path.join(STAGING_DIR, uuid.uuid4().hex + os.path.splitext(path)[1])
        try:
            tex.save(tmp)
            if os.path.exists(path) and filecmp.cmp(tmp, path, shallow=False):
                return False
            shutil.copyfile(tmp, path)
            return True
        finally:
            try:
                os.remove(tmp)
            except OSError:
                pass

    @staticmethod
    def _write_order(path, order):
        """注文票を書く。中身が前と同じなら書かない。書くときは別名で書いてから置き換える（UE が書きかけを読まないように）。"""
        text = json.dumps(order, ensure_ascii=False, indent=1)
        try:
            if os.path.exists(path):
                with open(path, 'r', encoding='utf-8') as f:
                    if f.read() == text:
                        return False
        except ERRORS:
            pass
        tmp = path + '.tmp'
        with open(tmp, 'w', encoding='utf-8') as f:
            f.write(text)
        os.replace(tmp, path)
        return True

    def export_graph(self, g, reason, force=False):
        if self._busy:
            return
        self._busy = True
        t0 = time.perf_counter()
        try:
            ident = g.getIdentifier()
            gid = meta_get(g, META_ID)
            ue_path = meta_get(g, META_UE_PATH)
            name = safe_name(meta_get(g, META_NAME) or ident)
            if not gid:
                self.log('%s：見分け用の番号がありません。一度外して加え直してください。' % ident)
                return
            if not ue_path:
                self.log('%s（%s）：UE に書き出すテクスチャーの置き場所が空なので書き出しません。「開く」で選んでください。' % (ident, reason))
                return
            if not self.exchange_root:
                self.log('%s（%s）：受け渡しフォルダーが決まっていません。連携する UE プロジェクトを選ぶか、受け渡しフォルダーを指定してください。' % (ident, reason))
                return
            try:
                pkg_path = g.getPackage().getFilePath()
            except ERRORS:
                pkg_path = ''
            folder = os.path.join(self.exchange_root, package_stem(g))
            try:
                g.compute()
            except ERRORS as e:
                self.log('%s を計算できません（%s）：%s' % (ident, reason, e))
                return
            t1 = time.perf_counter()
            written, missing, entries, same, off = [], [], [], [], []
            skip = self._skip_set(g)
            for out_id, tex in self._outputs(g):
                if out_id in skip:
                    off.append(out_id)
                    continue
                if tex is None:
                    missing.append(out_id)
                    continue
                sig = self._signature(tex)
                ext = '.exr' if tex.getPixelFormat() in FLOAT_FORMATS else '.png'
                asset = 'T_%s_%s' % (name, out_id)
                path = os.path.join(folder, asset + ext)
                key = (gid, out_id, path)
                if force or self._last.get(key) != sig or not os.path.exists(path):
                    if self._save(tex, path):
                        written.append('%s（%dx%d）' % (os.path.basename(path), sig[0], sig[1]))
                    else:
                        same.append(out_id)
                    self._last[key] = sig
                else:
                    same.append(out_id)
                entries.append({'output': out_id, 'file': asset + ext, 'asset': asset,
                                'key': '%s/%s' % (gid, out_id), 'crc': '%dx%d-%d-%08x' % sig})
            order = {'version': 1, 'sender': 'UE Live Sync (Substance 3D Designer)',
                     'sbs': (pkg_path or '').replace('\\', '/'), 'graph': ident, 'id': gid,
                     'name': name, 'ue_path': ue_path, 'textures': entries}
            order_written = self._write_order(os.path.join(folder, safe_name(ident) + ORDER_SUFFIX), order)
            t2 = time.perf_counter()
            if written or order_written:
                self._last_export = time.strftime('%H:%M:%S ') + ('、'.join(written) or '注文票だけ')
                self.log('書き出し（%s）：%s　計算 %.2f 秒・書き出し %.2f 秒%s'
                         % (reason, '、'.join(written) or '画は前と同じ（注文票だけ更新）', t1 - t0, t2 - t1,
                            ('　変わっていないので送らなかった出力 %d 個' % len(same)) if same and written else ''))
                self.status('オン・%s・最後の書き出し %s' % (MODES[self.mode], time.strftime('%H:%M:%S')))
                self.write_status()
            elif reason in ('保存', 'エクスポート', '対象に加えた', 'オンにした', '設定を変えた'):
                self.log('%s（%s）：画が前と同じなので送りませんでした（%d 個）。' % (ident, reason, len(same)))
            if off and reason in ('保存', 'エクスポート', '対象に加えた', 'オンにした', '設定を変えた'):
                self.log('%s：書き出さない出力（チェックなし）：%s' % (ident, '、'.join(off)))
            if missing:
                self.log('画が取れない出力：%s' % '、'.join(missing))
        except ERRORS:
            self.log('エラー（%s）：\n%s' % (reason, traceback.format_exc()))
        finally:
            self._busy = False

    # ---------- 終わり ----------
    def shutdown(self):
        self._is_shut = True
        for t in ('_tick', '_pkg_timer'):
            try:
                getattr(self, t).stop()
            except ERRORS:
                pass
        try:
            self._apply_live_hooks_off()
        except ERRORS:
            pass
        if self._save_cb_id is not None:
            try:
                self.app.unregisterCallback(self._save_cb_id)
            except ERRORS:
                pass
            self._save_cb_id = None
        try:
            self.root.setParent(None)
            self.root.deleteLater()
        except ERRORS:
            pass

    def _apply_live_hooks_off(self):
        app = QtWidgets.QApplication.instance()
        if self._filter_installed:
            app.removeEventFilter(self._filter)
            self._filter_installed = False
        self._poll.stop()
        self._debounce.stop()
        self._drag.stop()

# -*- coding: utf-8 -*-
"""
UE Live Sync（Designer → Unreal Engine の同期）の読み込み役。2026-12-05 Claude 作成。
中身は同じフォルダーの core.py（説明もそちら）。
ここは Designer の画面に「UE Live Sync」の窓（ドック）を 1 つだけ作り、core.py の LiveSync をその中に置く。
command.json の {"cmd": "reload"} で core.py を読み込み直す（Designer を閉じずに中身を入れ替えられる）。
"""
import importlib
import traceback

import sd
from PySide6 import QtWidgets

TAG = '[UE Live Sync] '
_STATE = {'app': None, 'ui': None, 'dock': None, 'layout': None, 'sync': None, 'core': None}


def _core():
    if _STATE['core'] is None:
        _STATE['core'] = importlib.import_module(__name__ + '.core')
    return _STATE['core']


def _start():
    core = _core()
    _STATE['sync'] = core.LiveSync(_STATE['app'], _STATE['ui'], _STATE['layout'], reload_cb=_reload)


def _reload():
    old = _STATE['sync']
    _STATE['sync'] = None
    if old is not None:
        try:
            old.shutdown()
        except Exception:
            print(TAG + '前の中身を止められませんでした。\n' + traceback.format_exc())
    try:
        _STATE['core'] = importlib.reload(_core())
        _start()
        _STATE['sync'].log('core.py を読み込み直しました。')
    except Exception:
        print(TAG + 'core.py を読み込み直せませんでした。\n' + traceback.format_exc())


def initializeSDPlugin():
    try:
        app = sd.getContext().getSDApplication()
        ui = app.getQtForPythonUIMgr()
        if ui is None:
            print(TAG + '画面が無いので起動しません。')
            return
        dock = ui.newDockWidget('claude_ue_live_sync', 'UE Live Sync')
        lay = QtWidgets.QVBoxLayout(dock)
        lay.setContentsMargins(0, 0, 0, 0)
        _STATE.update({'app': app, 'ui': ui, 'dock': dock, 'layout': lay})
        _start()
        _STATE['sync'].log('読み込みました。')
    except Exception:
        print(TAG + '起動できませんでした。\n' + traceback.format_exc())


def uninitializeSDPlugin():
    sync = _STATE.get('sync')
    if sync is not None:
        try:
            sync.shutdown()
        except Exception:
            pass
    _STATE['sync'] = None

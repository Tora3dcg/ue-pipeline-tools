Maya Live Link（UE 5.8 用に直してビルドした版）
================================================

画像つきの説明書は Manual\index.html です（ブラウザーで開いてください）。
このファイルは、その要点だけです。

これは何か
----------
Autodesk の「Unreal Live Link for Autodesk Maya」2.6.0 の、Unreal Engine 側のプラグイン（MayaLiveLink）を、
UE 5.8 で動くように直してビルドしたものです。Autodesk の公式版ではありません（公式の配布は UE 5.5.4 用まで）。

- 元のソース：https://github.com/Autodesk/LiveLink （タグ v2.6.0、MIT ライセンス。LICENSE.md を同梱）
- この版で直した部分（CHANGES_UE5.8.patch）も MIT ライセンスです（Copyright (c) 2026 Tora3dcg。条文は LICENSE.md と同じ）。
- ビルド環境：Unreal Engine 5.8.2（ランチャー版）、Windows 11、Visual Studio 2022（MSVC 14.44.35228）
- dll の BuildId：55116800（UE 5.8.2 の Engine\Build\Build.version の CompatibleChangelist と同じ）
- 中身：Windows（Win64）・エディター用のみ。デバッグ用の .pdb は入れていません。

必要なもの
----------
1. Unreal Engine 5.8
2. Maya 2023 / 2024 / 2025 / 2026 のどれか（確かめたのは Maya 2026.3）
3. Maya 側のプラグイン「Unreal Live Link 2.6 for Autodesk Maya」（無料）
   - Autodesk のストアから各自で入手してください（Autodesk のサインインと利用規約への同意が要ります）。
     https://marketplace.autodesk.com/apps/9e6664b5-6cb1-44d4-8c44-2c465a7677f6
   - この zip には入っていません（Autodesk の配布物のため）。
   - ページには「UE 5.5.4」と出ていますが、Maya 側はこれをそのまま使います。
   - インストールの最後に、UE 本体へ入れるための窓（MayaLiveLinkUPluginInstaller）が開きます。
     UE 5.8 には使わないので、何も選ばずに閉じてください。

UE 側の入れ方
-------------
1. 使う UE プロジェクトのフォルダー（.uproject がある所）に「Plugins」フォルダーがなければ作ります。
2. この zip の「MayaLiveLink」フォルダーを、フォルダーごと「Plugins」の中に置きます。
   例：MyProject\Plugins\MayaLiveLink\MayaLiveLink.uplugin
3. UE 5.8 でプロジェクトを開き、Edit → Plugins で「Maya Live Link」にチェックが入っているか確かめます。
   入っていなければチェックを入れて、UE を開き直します。

つなぎ方
--------
Maya 側：
1. Windows → Settings/Preferences → Plug-in Manager で、MayaUnrealLiveLinkPlugin_5_5.mll と
   MayaUnrealLiveLinkPluginUI.py の 2 つの「Loaded」にチェックを入れます。
2. File → Unreal Live Link で、Live Link の窓を開きます。
3. 送りたい物（物・カメラなど）を選んで、窓の「Add Selection」で登録します。

UE 側：
1. Window → Virtual Production → Live Link を開きます。
2. 「+ Add」→「Maya Live Link」を押すと、「Create Maya Live Link connection」の窓に Maya が 1 行出ます。
   その行を 1 回押すと、その場でつながります（OK ボタンはありません）。× で窓を閉じます。
3. Live Link の窓の Sources に「Maya Live Link MessageBus」と、Maya で登録した物が並びます。
   Maya 側の窓の右上は「Connected」になります。
   右端のマークは、Maya が止まっている間は黄色、Maya で再生すると緑になります。

UE の物を動かす：
1. 動かしたい物（箱・Cine Camera Actor など）を選び、Details の「+ Add」で「Live Link Controller」を足します。
2. 足した LiveLinkComponentController を選び、「Subject Representation」で受け取る物を選びます。
   動かし方（Transform／Camera Controller）は自動で入ります。

おすすめの設定（Maya を止めたままコマを動かしても UE を付いてこさせる）：
  Live Link の窓で「Maya Live Link MessageBus」の行を押し、下の設定で
  - Evaluation Mode を Latest にする（最初は Engine Time）
  - Enable Frame Resequencing のチェックを外す（最初は入っている）
  最初のままだと、Maya の再生には付いてきますが、止めて 1 コマ動かしたときは UE が付いてきません。

この版で直したところ（UE 5.8 対応）
-----------------------------------
差分は CHANGES_UE5.8.patch にあります。

1. Source/MayaLiveLink/Private/SMayaLiveLinkSourceFactory.cpp
   UE 5.8 では「Create ... connection」の窓がモーダル（閉じるまでほかが止まる窓）になり、
   UE の時計（FApp::GetCurrentTime）が止まるため、Maya の一覧が一度も更新されませんでした。
   実時間の時計（FPlatformTime::Seconds）を使うように直しました（5 か所）。
2. Source/MayaLiveLinkInterface/Public/Roles/MayaLiveLinkTimelineTypes.h
   FMayaLiveLinkKeyFrame の 7 項目に初期値を書きました（前もゼロで埋まっていたので動きは同じ）。
   UE 5.8 の起動時に出ていた「... is not initialized properly」のエラー 14 件が出なくなります。

確かめたこと・まだのこと（2026-12-12 時点）
-------------------------------------------
確かめた環境：Windows 11 の 1 台の PC、UE 5.8.2（ランチャー版）、Maya 2026.3。

確かめたこと：
- UE 5.8.2 でビルドが通る（警告 0・エラー 0）。読み込める（このプラグインからの警告・エラーなし）。
- Maya と UE がつながり、Maya の物（Transform）とカメラ（Camera）が UE の Live Link に出る。
- Maya で再生すると、Live Link Controller を付けた UE の箱とカメラが付いてくる。
- 上のおすすめの設定のあと、Maya を止めてコマを動かすと、UE の値が Maya と同じになる。
    箱 20 コマ目：Maya Translate X 137.967・Rotate Y 148.696 → UE X 137.967・Yaw -148.696
    カメラ 20 コマ目：Maya 位置 (0, 150, 528.372)・Rotate X -10・焦点距離 35mm
                    → UE 位置 (0, 528.372, 150)・Pitch -10・焦点距離 35mm
  （UE の X = Maya の X、UE の Y = Maya の Z、UE の Z = Maya の Y、UE の Yaw = Maya の Rotate Y の符号を逆にした値）

まだ確かめていないこと：
- ジョイント（骨）の動きを UE のスケルタルメッシュに流すこと。
- Maya の窓の Link／Bake（アニメーションシーケンスやレベルシーケンスへの書き出し）、タイムラインの同期。
- UE を開き直したときに、つなぎとおすすめの設定が残るか。
- 別々の PC どうしでの接続。Maya 2023〜2025。

うまくいかないとき
------------------
UE の Window → Output Log の中身と、Live Link の窓の下に出ているメッセージ、Maya の Script Editor の中身を送ってください。

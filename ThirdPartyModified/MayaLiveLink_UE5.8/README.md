# Maya Live Link（UE 5.8 用に直した版）

Autodesk の「Unreal Live Link for Autodesk Maya」2.6.0 の、Unreal Engine 側のプラグイン（MayaLiveLink）を、UE 5.8 で動くように直したものです。Autodesk の公式版ではありません（公式の配布は UE 5.5.4 用まで）。

- 元のソース：[Autodesk/LiveLink](https://github.com/Autodesk/LiveLink)（タグ v2.6.0、MIT ライセンス）
- 画像つきの説明書：[Web で見る](https://claude.ai/artifact/JcXiVMt8bZeYC2Pnm7fcUY)（このフォルダーの [Manual/index.html](Manual/index.html) と同じ。ダウンロードしてブラウザーで開いても見られます）
- ビルド済みの ZIP（UE 5.8.2・Windows 64bit）：[Releases](https://github.com/Tora3dcg/ue-pipeline-tools/releases) の `MayaLiveLink_UE5.8_v2.6.0-ue58fix1_Win64.zip`

## 必要なもの

1. Unreal Engine 5.8
2. Maya 2023／2024／2025／2026 のどれか（確かめたのは Maya 2026.3）
3. Maya 側のプラグイン「[Unreal Live Link 2.6 for Autodesk Maya](https://marketplace.autodesk.com/apps/9e6664b5-6cb1-44d4-8c44-2c465a7677f6)」（無料）
   - Autodesk のストアから各自で入れてください（Autodesk のサインインと利用規約への同意が要ります）。このリポジトリと ZIP には入っていません。
   - ページには「UE 5.5.4」と出ていますが、Maya 側はこれをそのまま使います。
   - インストールの最後に開く、UE 本体へ入れるための窓（MayaLiveLinkUPluginInstaller）は、UE 5.8 には使わないので、何も選ばずに閉じてください。

## UE 側の入れ方

- ビルド済みの ZIP を使うとき：ZIP の中の `MayaLiveLink` フォルダーを、フォルダーごとプロジェクトの `Plugins` に置きます（例：`MyProject/Plugins/MayaLiveLink/MayaLiveLink.uplugin`）。
- ソースから使うとき：このフォルダーの [MayaLiveLink](MayaLiveLink) を、同じようにプロジェクトの `Plugins` に置いて、プロジェクトをビルドします（C++ をビルドできる環境が要ります）。

どちらの場合も、UE 5.8 でプロジェクトを開き、Edit > Plugins で「Maya Live Link」にチェックが入っているか確かめます。入っていなければチェックを入れて、UE を開き直します。

つなぎ方と、UE の物を動かす手順は、[画像つきの説明書](https://claude.ai/artifact/JcXiVMt8bZeYC2Pnm7fcUY)を見てください。

## この版で直したところ

差分は [CHANGES_UE5.8.patch](CHANGES_UE5.8.patch) です。

1. `Source/MayaLiveLink/Private/SMayaLiveLinkSourceFactory.cpp`：UE 5.8 では「Create Maya Live Link connection」の窓がモーダル（閉じるまでほかが止まる窓）になり、UE の時計（`FApp::GetCurrentTime`）が止まるため、Maya の一覧が一度も更新されませんでした。実時間の時計（`FPlatformTime::Seconds`）を使うように直しました（5 か所）。
2. `Source/MayaLiveLinkInterface/Public/Roles/MayaLiveLinkTimelineTypes.h`：`FMayaLiveLinkKeyFrame` の 7 項目に初期値を書きました（前もゼロで埋まっていたので動きは同じ）。UE 5.8 の起動時に出ていた「... is not initialized properly」のエラー 14 件が出なくなります。

## 確かめたこと（2026-12-12、Windows 11・UE 5.8.2・Maya 2026.3）

- UE 5.8.2 でビルドが通り（警告 0・エラー 0）、読み込めること。
- Maya と UE がつながり、Maya の物（Transform）とカメラ（Camera）が UE の Live Link に出ること。
- Maya で再生すると、Live Link Controller を付けた UE の箱とカメラが付いてくること。
- 説明書の「おすすめの設定」のあと、Maya を止めてコマを動かすと、UE の値が Maya と同じになること。

まだ確かめていないこと：ジョイント（骨）の動きをスケルタルメッシュに流すこと、Maya の窓の Link／Bake とタイムラインの同期、UE を開き直したときに設定が残るか、別々の PC どうしの接続、Maya 2023〜2025。

## ライセンス

- 元のコード：Autodesk の MIT ライセンス（[LICENSE.md](LICENSE.md)）。
- 直した部分（[CHANGES_UE5.8.patch](CHANGES_UE5.8.patch)）：MIT ライセンス、Copyright (c) 2026 Tora3dcg（条文は LICENSE.md と同じ）。

ZIP に同梱している [README_ja.txt](README_ja.txt) は、この説明の文字だけの版です。

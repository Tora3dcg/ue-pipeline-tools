# ue-pipeline-tools

アニメーション制作（Unreal Engine 5.8）で作ったエディター用の道具をまとめたリポジトリです。
UE のプラグイン、Substance 3D Designer のプラグイン、他の人が公開しているプラグインを UE 5.8 で使うために直した版が入っています。

Editor tools made while producing an animation short in Unreal Engine 5.8: UE editor plugins, a Substance 3D Designer plugin, and a UE 5.8 fix of an open-source plugin (Autodesk Maya Live Link, MIT).

- 確かめた環境：Windows 11、Unreal Engine 5.8.2（ランチャー版）、Visual Studio 2022、Substance 3D Designer 15.1、Maya 2026.3
- ビルド済みの DLL はリポジトリに入れていません。すぐ使える ZIP は [Releases](../../releases) に置きます。

## 中身

### UnrealPlugins（自作の UE プラグイン）

| プラグイン | 何をするか | 使い回し |
| --- | --- | --- |
| [CutSequenceAutoOpen](UnrealPlugins/CutSequenceAutoOpen) | ビューポートをカメラに切り替えると、そのカメラのレベルシーケンスを Sequencer で開く。カメラとシーケンスの対応表は Tools > Cut Sequence Auto Open。説明書：[Web](https://claude.ai/artifact/LRZvmBQMxoeZd5hfXRrjxF)／[Docs/index.html](UnrealPlugins/CutSequenceAutoOpen/Docs/index.html) | どのプロジェクトでも使える |
| [SDLiveSync](UnrealPlugins/SDLiveSync) | Designer の ue_live_sync が書き出したテクスチャーを受け取り、UE のテクスチャーを作る・更新する。テクスチャーに付けた ID で探すので、UE の中で移動・改名してもつながったまま | どのプロジェクトでも使える（Designer 側は [SubstanceDesigner/ue_live_sync](SubstanceDesigner/ue_live_sync)） |
| [CameraViewHistory](UnrealPlugins/CameraViewHistory) | パースビューやパイロット中のカメラの位置・回転の履歴を `[` で戻し、`]` でやり直す | どのプロジェクトでも使える |
| [ViewportFrameGuide](UnrealPlugins/ViewportFrameGuide) | カメラの縦横比で切った画の範囲に、細い緑の枠を全ビューポートに出す（レンダーには写らない） | どのプロジェクトでも使える |
| [ClaudeEditorTools](UnrealPlugins/ClaudeEditorTools) | AI（Claude Code）が UE 5.8 の MCP（Model Context Protocol）から、マウスやキーを使わずにエディターを操作するための道具集。Maya 風の自動注視点（AutoPivot）も入っている | MCP を使う人向け |

### SubstanceDesigner

| 道具 | 何をするか |
| --- | --- |
| [ue_live_sync](SubstanceDesigner/ue_live_sync) | Designer で保存（Ctrl+S）すると、変わった出力だけを書き出して UE（SDLiveSync）へ送る。Designer の `python/sduserplugins` に置く |

### ThirdPartyModified（他の人のプラグインを UE 5.8 用に直した版）

| プラグイン | 元 | ライセンス | 直したこと |
| --- | --- | --- | --- |
| [MayaLiveLink_UE5.8](ThirdPartyModified/MayaLiveLink_UE5.8) | [Autodesk/LiveLink](https://github.com/Autodesk/LiveLink) v2.6.0（UE 5.5.4 用） | MIT（[LICENSE.md](ThirdPartyModified/MayaLiveLink_UE5.8/LICENSE.md)） | UE 5.8 でビルドし直し、2 か所を直した（差分：[CHANGES_UE5.8.patch](ThirdPartyModified/MayaLiveLink_UE5.8/CHANGES_UE5.8.patch)）。説明書：[Manual/index.html](ThirdPartyModified/MayaLiveLink_UE5.8/Manual/index.html) |

## 入れ方（UE プラグイン）

1. 使いたいプラグインのフォルダーを、UE プロジェクトの `Plugins` フォルダーに置く（例：`MyProject/Plugins/CutSequenceAutoOpen`）。
2. UE を閉じた状態でビルドする（Visual Studio 2022 が要る）：
   `"C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" UnrealEditor Win64 Development -Project="<.uproject のパス>" -WaitMutex`
3. `.uproject` を開き、Edit > Plugins で有効になっているかを確かめる。

ビルドせずに使いたいときは [Releases](../../releases) の ZIP（ビルド済み、UE 5.8.2 Win64）を使ってください。

## ライセンス

すべて MIT ライセンスです。

- 自作の道具（UnrealPlugins の 5 つ、SubstanceDesigner/ue_live_sync）：MIT、Copyright (c) 2026 Tora3dcg。一番上と各フォルダーに [LICENSE](LICENSE) があります。
- ThirdPartyModified/MayaLiveLink_UE5.8：元のコードは Autodesk の MIT（フォルダーの LICENSE.md）。直した部分も MIT（Copyright (c) 2026 Tora3dcg）です。

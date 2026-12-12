# SD Live Sync

UE 5.8 のエディター専用プラグイン。Substance 3D Designer の ue_live_sync（[../../SubstanceDesigner/ue_live_sync](../../SubstanceDesigner/ue_live_sync)）が書き出したテクスチャーを受け取り、UE のテクスチャーを作る・更新します。

- 受け渡しフォルダーを見張り、注文票（`<グラフ名>.sdlive.json`）の ID を、テクスチャーに付けた ID（パッケージのメタデータ `SDLiveSync.Key`）で探して入れ替えます。UE の中でテクスチャーを移動・改名してもつながったままです。
- 受け渡しフォルダーは、既定で `<UE プロジェクト>/Saved/SDLiveSync`。Designer 側でフォルダーを指定した場合は、そこを見張ります。
- テクスチャーの横に `Shortcut_<名前>` のアセットを作ります。ダブルクリックすると、Designer でそのグラフを開きます。

## ライセンス

MIT ライセンスです（[LICENSE](LICENSE)）。

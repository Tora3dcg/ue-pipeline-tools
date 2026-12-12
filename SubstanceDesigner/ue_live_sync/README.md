# ue_live_sync（Substance 3D Designer → Unreal Engine）

Substance 3D Designer のプラグイン（Python）。Designer でグラフを保存すると、変わった出力だけを書き出して、UE の SD Live Sync（[../../UnrealPlugins/SDLiveSync](../../UnrealPlugins/SDLiveSync)）へ送ります。

- 置き場所：`Documents/Adobe/Adobe Substance 3D Designer/python/sduserplugins/ue_live_sync`（`__init__.py` と `core.py`）
- 書き出すタイミング：保存したとき（既定）／操作のたび／ボタンを押したときだけ
- 設定（`state.json`）と状態（`status.json`）は、初めて動いたときにこのフォルダーに作られます。PC ごとのパスが入るので、このリポジトリには入れていません。
- しくみと外からの操作（`command.json`）の一覧は `core.py` の先頭に書いてあります。

## ライセンス

MIT ライセンスです（[LICENSE](LICENSE)）。

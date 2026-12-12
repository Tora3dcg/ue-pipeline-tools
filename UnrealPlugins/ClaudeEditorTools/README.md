# ClaudeEditorTools

UE 5.8 のエディター専用プラグイン。AI（Claude Code）が UE 5.8 付属の MCP（ModelContextProtocol プラグイン）から、マウスやキーボードを使わずにエディターを操作するための道具（Toolset）を足します。

| Toolset | 道具 |
| --- | --- |
| ClaudeEditorToolset | GetUndoHistory, Undo, Redo, GetDirtyPackages, ReloadCurrentLevelDiscardingChanges, ExecuteConsoleCommand, OpenUVEditor, ExportObjectAsText, AddSkeletalMeshSocket |
| ClaudeSlateToolset | ListWindows, FindWidgets, GetWidgetChildren, ActivateWidget, SetWidgetText, SendMouseClick, SendKey, DismissMenus（エディターの UI 部品を中から操作する。OS のマウス・キーは使わない） |
| ClaudeViewportToolset | GetLevelViewports, SetViewportCamera, SetViewportRealtime, SetTransformGizmoVisible, SetViewportView, CaptureViewportToFile, CaptureNiagaraFrames |
| ClaudeSequencerToolset | AddObjectBinding, CaptureSequenceFrames, RefreshScene, AddControlConstraint |
| ClaudeNiagaraToolset | GetEmitterParents, RemoveParentEmitters, SeekComponentToAge, GetEventHandlers, DumpParticleAttributes, GetMaterialExpressionInputsDetailed, GetSystemOverviewLayout, SetSystemOverviewNodePosition, AddSystemOverviewComment, RemoveSystemOverviewComments |

ほかに ClaudeAutoPivot（Maya 風の自動注視点）が入っています。パースビューでカメラを動かし始めたとき、マウスの下の物の奥行きに注視点を移します。UE の「距離に応じたカメラ速度」と合わせて、F を押さなくても被写体までの距離に合った速さで動かせます。

依存するプラグイン（ClaudeEditorTools.uplugin に書いてあるもの）：ToolsetRegistry、Niagara、LevelSequenceEditor、UVEditor、ControlRig。MCP から呼ぶには、MCP のサーバーを持つ ModelContextProtocol プラグインも有効にしてください。

## ライセンス

MIT ライセンスです（[LICENSE](LICENSE)）。

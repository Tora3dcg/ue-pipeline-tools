#include "Modules/ModuleManager.h"
#include "ToolsetRegistry/UToolsetRegistry.h"
#include "Framework/Application/SlateApplication.h"
#include "ClaudeNiagaraToolset.h"
#include "ClaudeEditorToolset.h"
#include "ClaudeSlateToolset.h"
#include "ClaudeViewportToolset.h"
#include "ClaudeSequencerToolset.h"
#include "ClaudeAutoPivot.h"

class FClaudeEditorToolsModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		UToolsetRegistry::RegisterToolsetClass(UClaudeNiagaraToolset::StaticClass());
		UToolsetRegistry::RegisterToolsetClass(UClaudeEditorToolset::StaticClass());
		UToolsetRegistry::RegisterToolsetClass(UClaudeSlateToolset::StaticClass());
		UToolsetRegistry::RegisterToolsetClass(UClaudeViewportToolset::StaticClass());
		UToolsetRegistry::RegisterToolsetClass(UClaudeSequencerToolset::StaticClass());

		if (FSlateApplication::IsInitialized())
		{
			AutoPivot = MakeShared<FClaudeAutoPivotInputProcessor>();
			FSlateApplication::Get().RegisterInputPreProcessor(AutoPivot);
		}
	}
	virtual void ShutdownModule() override
	{
		if (AutoPivot.IsValid() && FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().UnregisterInputPreProcessor(AutoPivot);
		}
		AutoPivot.Reset();

		UToolsetRegistry::UnregisterToolsetClass(UClaudeSequencerToolset::StaticClass());
		UToolsetRegistry::UnregisterToolsetClass(UClaudeViewportToolset::StaticClass());
		UToolsetRegistry::UnregisterToolsetClass(UClaudeSlateToolset::StaticClass());
		UToolsetRegistry::UnregisterToolsetClass(UClaudeEditorToolset::StaticClass());
		UToolsetRegistry::UnregisterToolsetClass(UClaudeNiagaraToolset::StaticClass());
	}
private:
	TSharedPtr<FClaudeAutoPivotInputProcessor> AutoPivot;
};

IMPLEMENT_MODULE(FClaudeEditorToolsModule, ClaudeEditorTools);

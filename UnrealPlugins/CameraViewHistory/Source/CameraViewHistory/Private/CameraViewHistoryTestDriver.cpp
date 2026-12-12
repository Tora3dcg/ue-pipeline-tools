#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Containers/Ticker.h"
#include "Editor.h"
#include "LevelEditorViewport.h"
#include "SEditorViewport.h"
#include "Slate/SceneViewport.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"
#include "Framework/Application/SlateApplication.h"
#include "Camera/CameraActor.h"

// Explicit opt-in integration harness. Never operates in the production project.
static FAutoConsoleCommand CVHTestGesture(TEXT("CVHTest.Gesture"), TEXT("CVHTest project only: Middle or Right navigation gesture"),
 FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
 {
  if (FString(FApp::GetProjectName()) != TEXT("CVHTest") || !GEditor) return;
  FLevelEditorViewportClient* C = nullptr;
  for (auto* V : GEditor->GetLevelViewportClients())
   if (V->GetActiveActorLock().IsValid() && V->GetActiveActorLock()->GetActorLabel()==TEXT("CVH_TEST_CAMERA")) {C=V;break;}
  if (!C || !C->GetEditorViewportWidget().IsValid()) return;
  auto Widget=C->GetEditorViewportWidget()->GetSceneViewport()->GetViewportWidget().Pin();
  if (!Widget) return;
  auto& App=FSlateApplication::Get();
  App.SetKeyboardFocus(Widget, EFocusCause::SetDirectly);
  const FVector2D P=Widget->GetCachedGeometry().LocalToAbsolute(Widget->GetCachedGeometry().GetLocalSize()*.5f);
  App.SetCursorPos(P);
  const FKey Button=Args.Num() && Args[0]==TEXT("Middle") ? EKeys::MiddleMouseButton : EKeys::RightMouseButton;
  auto Step=MakeShared<int32>(0);
  FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Step,P,Button,Widget,C](float)
  {
   auto& A=FSlateApplication::Get();
   const int32 N=(*Step)++;
   const TSet<FKey> Down{Button};
   if(N==0) A.ProcessMouseButtonDownEvent(A.FindWidgetWindow(Widget.ToSharedRef())->GetNativeWindow(),FPointerEvent(0,P,P,Down,Button,0,FModifierKeysState()));
   else if(N<=8) { C->InputAxis(FInputKeyEventArgs(C->Viewport,FInputDeviceId::CreateFromInternalId(0),EKeys::MouseX,6.f,.05f,1,FPlatformTime::Cycles64())); C->InputAxis(FInputKeyEventArgs(C->Viewport,FInputDeviceId::CreateFromInternalId(0),EKeys::MouseY,3.f,.05f,1,FPlatformTime::Cycles64())); }
   else {A.ProcessMouseButtonUpEvent(FPointerEvent(0,P,P,TSet<FKey>(),Button,0,FModifierKeysState()));return false;}
   return true;
  }),.05f);
 }));


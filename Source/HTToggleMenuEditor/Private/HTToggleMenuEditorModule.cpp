#include "HTToggleMenuEditorModule.h"

#include "SHTToggleMenuBuilderPanel.h"
#include "Framework/Application/SlateApplication.h"
#include "Modules/ModuleManager.h"
#include "ToolMenus.h"
#include "Widgets/SWindow.h"

#define LOCTEXT_NAMESPACE "HTToggleMenuEditor"

IMPLEMENT_MODULE(FHTToggleMenuEditorModule, HTToggleMenuEditor)

void FHTToggleMenuEditorModule::StartupModule()
{
	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FHTToggleMenuEditorModule::RegisterMenus));
}

void FHTToggleMenuEditorModule::ShutdownModule()
{
	if (UToolMenus::IsToolMenuUIEnabled())
	{
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
	}
}

void FHTToggleMenuEditorModule::RegisterMenus()
{
	FToolMenuOwnerScoped OwnerScoped(this);
	UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Tools"));
	FToolMenuSection& Section = Menu->FindOrAddSection(TEXT("HT"));
	Section.AddMenuEntry(
		TEXT("OpenHTToggleMenuBuilder"),
		LOCTEXT("OpenHTToggleMenuBuilder", "HT Toggle Menu Builder"),
		LOCTEXT("OpenHTToggleMenuBuilderTooltip", "Scan HT Blueprint Toggle Tool nodes and build a runtime menu config."),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateRaw(this, &FHTToggleMenuEditorModule::OpenBuilderWindow)));
}

void FHTToggleMenuEditorModule::OpenBuilderWindow()
{
	TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(LOCTEXT("WindowTitle", "HT Toggle Menu Builder"))
		.ClientSize(FVector2D(920.0f, 680.0f))
		.SupportsMaximize(true)
		.SupportsMinimize(true)
		[
			SNew(SHTToggleMenuBuilderPanel)
		];

	FSlateApplication::Get().AddWindow(Window);
}

#undef LOCTEXT_NAMESPACE

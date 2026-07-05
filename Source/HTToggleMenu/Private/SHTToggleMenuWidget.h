#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SUniformGridPanel;
class UHTToggleMenuConfig;
class UHTToggleMenuSubsystem;
struct FHTToggleMenuEntry;

class SHTToggleMenuWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHTToggleMenuWidget) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UHTToggleMenuSubsystem>, Subsystem)
		SLATE_ARGUMENT(UHTToggleMenuConfig*, Config)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void Refresh();

private:
	TSharedRef<SWidget> MakeEntryWidget(int32 EntryIndex, const FHTToggleMenuEntry& Entry);
	FText GetEntryStateText(int32 EntryIndex) const;
	FReply OnPreviousClicked(int32 EntryIndex);
	FReply OnNextClicked(int32 EntryIndex);
	FReply OnCloseClicked();

	static const FSlateBrush* PanelBrush();
	static const FSlateBrush* HeaderBrush();
	static const FSlateBrush* RowBrush();
	static const FSlateBrush* AccentBrush();

	TWeakObjectPtr<UHTToggleMenuSubsystem> Subsystem;
	TWeakObjectPtr<UHTToggleMenuConfig> Config;
	TSharedPtr<SUniformGridPanel> EntryGrid;
};

#pragma once

#include "CoreMinimal.h"
#include "HTToggleMenuTypes.h"
#include "Widgets/SCompoundWidget.h"

class SCheckBox;
class SEditableTextBox;
class STextBlock;
class SVerticalBox;
class UBlueprint;
struct FAssetData;

class SHTToggleMenuBuilderPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHTToggleMenuBuilderPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	TSharedRef<SWidget> MakeBlueprintPickerRow(const FText& Label, UClass* AllowedClass, bool bAnimBlueprint);
	TSharedRef<SWidget> MakeTextRow(const FText& Label, const TSharedRef<SEditableTextBox>& TextBox) const;
	void OnAnimBlueprintChanged(const FAssetData& AssetData);
	void OnSaveGameBlueprintChanged(const FAssetData& AssetData);
	FReply OnScanClicked();
	FReply OnWriteMenuNodesClicked();
	FReply OnRevertMenuEditsClicked();
	void RebuildEntryPreview();
	void SetStatus(const FString& Text) const;
	UBlueprint* LoadBlueprintAsset(const FString& ObjectPath, const FString& Label) const;

	FString AnimBlueprintPath;
	FString SaveGameBlueprintPath;
	FString MenuTitle = TEXT("HT Toggle Menu");
	FString MenuToggleKey = TEXT("F10");
	TArray<FHTToggleMenuEntry> PreviewEntries;

	TSharedPtr<SEditableTextBox> MenuTitleBox;
	TSharedPtr<SEditableTextBox> MenuToggleKeyBox;
	TSharedPtr<SVerticalBox> EntryPreviewBox;
	TSharedPtr<STextBlock> StatusText;
};

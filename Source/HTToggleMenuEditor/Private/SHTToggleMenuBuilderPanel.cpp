#include "SHTToggleMenuBuilderPanel.h"

#include "Animation/AnimBlueprint.h"
#include "Animation/AnimInstance.h"
#include "Engine/Blueprint.h"
#include "GameFramework/SaveGame.h"
#include "HTToggleMenuBlueprintWriter.h"
#include "HTToggleMenuScanner.h"
#include "InputCoreTypes.h"
#include "PropertyCustomizationHelpers.h"
#include "Styling/CoreStyle.h"
#include "UObject/Package.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SHTToggleMenuBuilderPanel"

namespace HTToggleMenuBuilderPanel
{
	static FString TextBoxString(const TSharedPtr<SEditableTextBox>& TextBox)
	{
		return TextBox.IsValid() ? TextBox->GetText().ToString().TrimStartAndEnd() : FString();
	}

	static FKey ResolveMenuHotkey(FString KeyName)
	{
		KeyName.TrimStartAndEndInline();
		KeyName.ReplaceInline(TEXT("\t"), TEXT(" "));
		KeyName.ReplaceInline(TEXT("\r"), TEXT(" "));
		KeyName.ReplaceInline(TEXT("\n"), TEXT(" "));
		KeyName.ReplaceInline(TEXT("\u3000"), TEXT(" "));

		if (KeyName.IsEmpty())
		{
			return EKeys::F10;
		}

		if (KeyName.Len() == 1)
		{
			const TCHAR Character = KeyName[0];
			if ((Character >= TEXT('a') && Character <= TEXT('z')) || (Character >= TEXT('A') && Character <= TEXT('Z')))
			{
				KeyName.ToUpperInline();
				return FKey(FName(*KeyName));
			}
		}

		if (KeyName == TEXT("0")) return EKeys::Zero;
		if (KeyName == TEXT("1")) return EKeys::One;
		if (KeyName == TEXT("2")) return EKeys::Two;
		if (KeyName == TEXT("3")) return EKeys::Three;
		if (KeyName == TEXT("4")) return EKeys::Four;
		if (KeyName == TEXT("5")) return EKeys::Five;
		if (KeyName == TEXT("6")) return EKeys::Six;
		if (KeyName == TEXT("7")) return EKeys::Seven;
		if (KeyName == TEXT("8")) return EKeys::Eight;
		if (KeyName == TEXT("9")) return EKeys::Nine;

		FString UpperKeyName = KeyName;
		UpperKeyName.ToUpperInline();
		if (UpperKeyName.Len() >= 2 && UpperKeyName.Len() <= 3 && UpperKeyName[0] == TEXT('F'))
		{
			const FString NumberPart = UpperKeyName.RightChop(1);
			if (NumberPart.IsNumeric())
			{
				const FKey FunctionKey{ FName(*UpperKeyName) };
				if (FunctionKey.IsValid())
				{
					return FunctionKey;
				}
			}
		}

		struct FKeyAlias
		{
			const TCHAR* Alias;
			FKey Key;
		};

		const FKeyAlias Aliases[] = {
			{ TEXT("="), EKeys::Equals },
			{ TEXT("\uFF1D"), EKeys::Equals },
			{ TEXT("+"), EKeys::Equals },
			{ TEXT("\uFF0B"), EKeys::Equals },
			{ TEXT("Equals"), EKeys::Equals },
			{ TEXT("Equal"), EKeys::Equals },
			{ TEXT("\u7B49\u53F7"), EKeys::Equals },
			{ TEXT(";"), EKeys::Semicolon },
			{ TEXT("\uFF1B"), EKeys::Semicolon },
			{ TEXT("Semicolon"), EKeys::Semicolon },
			{ TEXT("SemiColon"), EKeys::Semicolon },
			{ TEXT("\u5206\u53F7"), EKeys::Semicolon },
			{ TEXT(","), EKeys::Comma },
			{ TEXT("\uFF0C"), EKeys::Comma },
			{ TEXT("Comma"), EKeys::Comma },
			{ TEXT("\u9017\u53F7"), EKeys::Comma },
			{ TEXT("-"), EKeys::Hyphen },
			{ TEXT("\uFF0D"), EKeys::Hyphen },
			{ TEXT("Hyphen"), EKeys::Hyphen },
			{ TEXT("Minus"), EKeys::Hyphen },
			{ TEXT("\u51CF\u53F7"), EKeys::Hyphen },
			{ TEXT("_"), EKeys::Underscore },
			{ TEXT("\uFF3F"), EKeys::Underscore },
			{ TEXT("Underscore"), EKeys::Underscore },
			{ TEXT("\u4E0B\u5212\u7EBF"), EKeys::Underscore },
			{ TEXT("."), EKeys::Period },
			{ TEXT("\u3002"), EKeys::Period },
			{ TEXT("Period"), EKeys::Period },
			{ TEXT("Dot"), EKeys::Period },
			{ TEXT("\u53E5\u53F7"), EKeys::Period },
			{ TEXT("\u70B9"), EKeys::Period },
			{ TEXT("/"), EKeys::Slash },
			{ TEXT("\uFF0F"), EKeys::Slash },
			{ TEXT("?"), EKeys::Slash },
			{ TEXT("\uFF1F"), EKeys::Slash },
			{ TEXT("Slash"), EKeys::Slash },
			{ TEXT("\u659C\u6760"), EKeys::Slash },
			{ TEXT("\\"), EKeys::Backslash },
			{ TEXT("\uFF3C"), EKeys::Backslash },
			{ TEXT("|"), EKeys::Backslash },
			{ TEXT("\uFF5C"), EKeys::Backslash },
			{ TEXT("Backslash"), EKeys::Backslash },
			{ TEXT("\u53CD\u659C\u6760"), EKeys::Backslash },
			{ TEXT("["), EKeys::LeftBracket },
			{ TEXT("\uFF3B"), EKeys::LeftBracket },
			{ TEXT("LeftBracket"), EKeys::LeftBracket },
			{ TEXT("Left Bracket"), EKeys::LeftBracket },
			{ TEXT("\u5DE6\u4E2D\u62EC\u53F7"), EKeys::LeftBracket },
			{ TEXT("\u5DE6\u65B9\u62EC\u53F7"), EKeys::LeftBracket },
			{ TEXT("]"), EKeys::RightBracket },
			{ TEXT("\uFF3D"), EKeys::RightBracket },
			{ TEXT("RightBracket"), EKeys::RightBracket },
			{ TEXT("Right Bracket"), EKeys::RightBracket },
			{ TEXT("\u53F3\u4E2D\u62EC\u53F7"), EKeys::RightBracket },
			{ TEXT("\u53F3\u65B9\u62EC\u53F7"), EKeys::RightBracket },
			{ TEXT("'"), EKeys::Apostrophe },
			{ TEXT("\u2018"), EKeys::Apostrophe },
			{ TEXT("\u2019"), EKeys::Apostrophe },
			{ TEXT("Apostrophe"), EKeys::Apostrophe },
			{ TEXT("\u5355\u5F15\u53F7"), EKeys::Apostrophe },
			{ TEXT("\""), EKeys::Quote },
			{ TEXT("\u201C"), EKeys::Quote },
			{ TEXT("\u201D"), EKeys::Quote },
			{ TEXT("Quote"), EKeys::Quote },
			{ TEXT("DoubleQuote"), EKeys::Quote },
			{ TEXT("\u53CC\u5F15\u53F7"), EKeys::Quote },
			{ TEXT("`"), EKeys::Tilde },
			{ TEXT("\uFF40"), EKeys::Tilde },
			{ TEXT("~"), EKeys::Tilde },
			{ TEXT("\uFF5E"), EKeys::Tilde },
			{ TEXT("Tilde"), EKeys::Tilde },
			{ TEXT("BackQuote"), EKeys::Tilde },
			{ TEXT("\u53CD\u5F15\u53F7"), EKeys::Tilde },
			{ TEXT("\u6CE2\u6D6A\u53F7"), EKeys::Tilde },
			{ TEXT("("), EKeys::LeftParantheses },
			{ TEXT("\uFF08"), EKeys::LeftParantheses },
			{ TEXT("LeftParantheses"), EKeys::LeftParantheses },
			{ TEXT("LeftParenthesis"), EKeys::LeftParantheses },
			{ TEXT("\u5DE6\u62EC\u53F7"), EKeys::LeftParantheses },
			{ TEXT(")"), EKeys::RightParantheses },
			{ TEXT("\uFF09"), EKeys::RightParantheses },
			{ TEXT("RightParantheses"), EKeys::RightParantheses },
			{ TEXT("RightParenthesis"), EKeys::RightParantheses },
			{ TEXT("\u53F3\u62EC\u53F7"), EKeys::RightParantheses },
			{ TEXT("&"), EKeys::Ampersand },
			{ TEXT("Ampersand"), EKeys::Ampersand },
			{ TEXT("*"), EKeys::Asterix },
			{ TEXT("\uFF0A"), EKeys::Asterix },
			{ TEXT("Asterix"), EKeys::Asterix },
			{ TEXT("Asterisk"), EKeys::Asterix },
			{ TEXT("^"), EKeys::Caret },
			{ TEXT("\uFF3E"), EKeys::Caret },
			{ TEXT("Caret"), EKeys::Caret },
			{ TEXT("$"), EKeys::Dollar },
			{ TEXT("\uFF04"), EKeys::Dollar },
			{ TEXT("Dollar"), EKeys::Dollar },
			{ TEXT("!"), EKeys::Exclamation },
			{ TEXT("\uFF01"), EKeys::Exclamation },
			{ TEXT("Exclamation"), EKeys::Exclamation },
			{ TEXT(":"), EKeys::Colon },
			{ TEXT("\uFF1A"), EKeys::Colon },
			{ TEXT("Colon"), EKeys::Colon },
			{ TEXT("Space"), EKeys::SpaceBar },
			{ TEXT("SpaceBar"), EKeys::SpaceBar },
			{ TEXT("\u7A7A\u683C"), EKeys::SpaceBar },
			{ TEXT("Esc"), EKeys::Escape },
			{ TEXT("Escape"), EKeys::Escape },
			{ TEXT("Enter"), EKeys::Enter },
			{ TEXT("Return"), EKeys::Enter },
			{ TEXT("Tab"), EKeys::Tab },
			{ TEXT("Backspace"), EKeys::BackSpace },
			{ TEXT("BackSpace"), EKeys::BackSpace },
			{ TEXT("Delete"), EKeys::Delete },
			{ TEXT("Del"), EKeys::Delete },
			{ TEXT("Insert"), EKeys::Insert },
			{ TEXT("Ins"), EKeys::Insert },
			{ TEXT("Left"), EKeys::Left },
			{ TEXT("Right"), EKeys::Right },
			{ TEXT("Up"), EKeys::Up },
			{ TEXT("Down"), EKeys::Down },
			{ TEXT("Home"), EKeys::Home },
			{ TEXT("End"), EKeys::End },
			{ TEXT("PageUp"), EKeys::PageUp },
			{ TEXT("Page Up"), EKeys::PageUp },
			{ TEXT("PgUp"), EKeys::PageUp },
			{ TEXT("PageDown"), EKeys::PageDown },
			{ TEXT("Page Down"), EKeys::PageDown },
			{ TEXT("PgDn"), EKeys::PageDown },
			{ TEXT("Num+"), EKeys::Add },
			{ TEXT("NumAdd"), EKeys::Add },
			{ TEXT("Numpad+"), EKeys::Add },
			{ TEXT("Add"), EKeys::Add },
			{ TEXT("Num-"), EKeys::Subtract },
			{ TEXT("NumSubtract"), EKeys::Subtract },
			{ TEXT("Numpad-"), EKeys::Subtract },
			{ TEXT("Subtract"), EKeys::Subtract }
		};

		for (const FKeyAlias& Alias : Aliases)
		{
			if (KeyName.Equals(Alias.Alias, ESearchCase::IgnoreCase))
			{
				return Alias.Key;
			}
		}

		const FKey NamedKey{ FName(*KeyName) };
		if (NamedKey.IsValid())
		{
			return NamedKey;
		}

		for (const FKeyAlias& Alias : Aliases)
		{
			FString NormalizedInput = KeyName;
			FString NormalizedAlias = Alias.Alias;
			NormalizedInput.ReplaceInline(TEXT(" "), TEXT(""));
			NormalizedInput.ReplaceInline(TEXT("_"), TEXT(""));
			NormalizedAlias.ReplaceInline(TEXT(" "), TEXT(""));
			NormalizedAlias.ReplaceInline(TEXT("_"), TEXT(""));
			if (NormalizedInput.Equals(NormalizedAlias, ESearchCase::IgnoreCase))
			{
				return Alias.Key;
			}
		}

		return NamedKey;
	}

	static FText ModeText(const EHTToggleMenuEntryMode Mode)
	{
		switch (Mode)
		{
		case EHTToggleMenuEntryMode::TextureSwitch:
			return LOCTEXT("ModeTexture", "Texture");
		case EHTToggleMenuEntryMode::MaterialSwitch:
			return LOCTEXT("ModeMaterial", "Material");
		case EHTToggleMenuEntryMode::MaterialVisibility:
		default:
			return LOCTEXT("ModeVisibility", "Visibility");
		}
	}

	static UClass* GetBlueprintGeneratedClass(UBlueprint* Blueprint)
	{
		if (!Blueprint)
		{
			return nullptr;
		}

		return Blueprint->GeneratedClass ? Blueprint->GeneratedClass.Get() : Blueprint->SkeletonGeneratedClass.Get();
	}
}

void SHTToggleMenuBuilderPanel::Construct(const FArguments& InArgs)
{
	ChildSlot
	[
		SNew(SBorder)
		.Padding(14.0f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Text(LOCTEXT("Title", "HT Toggle Menu Builder"))
				.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 22))
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(FMargin(0.0f, 12.0f, 0.0f, 0.0f))
			[
				MakeBlueprintPickerRow(LOCTEXT("AnimBlueprint", "Anim Blueprint"), UAnimBlueprint::StaticClass(), true)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(FMargin(0.0f, 8.0f, 0.0f, 0.0f))
			[
				MakeBlueprintPickerRow(LOCTEXT("SaveBlueprint", "SaveGame Blueprint"), UBlueprint::StaticClass(), false)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(FMargin(0.0f, 8.0f, 0.0f, 0.0f))
			[
				MakeTextRow(
					LOCTEXT("MenuTitle", "Menu Title"),
					SAssignNew(MenuTitleBox, SEditableTextBox)
					.Text(FText::FromString(MenuTitle)))
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(FMargin(0.0f, 8.0f, 0.0f, 0.0f))
			[
				MakeTextRow(
					LOCTEXT("MenuToggleKey", "Toggle Hotkey"),
					SAssignNew(MenuToggleKeyBox, SEditableTextBox)
					.Text(FText::FromString(MenuToggleKey)))
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(FMargin(0.0f, 10.0f, 0.0f, 0.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SButton)
					.Text(LOCTEXT("Scan", "Scan HT Nodes"))
					.OnClicked(this, &SHTToggleMenuBuilderPanel::OnScanClicked)
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(FMargin(8.0f, 0.0f))
				[
					SNew(SButton)
					.Text(LOCTEXT("WriteMenuNodes", "Write Menu Nodes"))
					.OnClicked(this, &SHTToggleMenuBuilderPanel::OnWriteMenuNodesClicked)
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(FMargin(8.0f, 0.0f))
				[
					SNew(SButton)
					.Text(LOCTEXT("RevertMenuEdits", "Revert Menu Edits"))
					.OnClicked(this, &SHTToggleMenuBuilderPanel::OnRevertMenuEditsClicked)
				]
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(FMargin(0.0f, 10.0f, 0.0f, 4.0f))
			[
				SAssignNew(StatusText, STextBlock)
				.Text(LOCTEXT("Ready", "Ready."))
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			.Padding(FMargin(0.0f, 8.0f, 0.0f, 0.0f))
			[
				SNew(SBorder)
				.Padding(8.0f)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						SAssignNew(EntryPreviewBox, SVerticalBox)
					]
				]
			]
		]
	];

	RebuildEntryPreview();
}

TSharedRef<SWidget> SHTToggleMenuBuilderPanel::MakeBlueprintPickerRow(const FText& Label, UClass* AllowedClass, const bool bAnimBlueprint)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(150.0f)
			[
				SNew(STextBlock)
				.Text(Label)
			]
		]
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		[
			SNew(SObjectPropertyEntryBox)
			.AllowedClass(AllowedClass)
			.ObjectPath_Lambda([this, bAnimBlueprint]()
			{
				return bAnimBlueprint ? AnimBlueprintPath : SaveGameBlueprintPath;
			})
			.OnObjectChanged_Lambda([this, bAnimBlueprint](const FAssetData& AssetData)
			{
				if (bAnimBlueprint)
				{
					OnAnimBlueprintChanged(AssetData);
				}
				else
				{
					OnSaveGameBlueprintChanged(AssetData);
				}
			})
		];
}

TSharedRef<SWidget> SHTToggleMenuBuilderPanel::MakeTextRow(const FText& Label, const TSharedRef<SEditableTextBox>& TextBox) const
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(150.0f)
			[
				SNew(STextBlock)
				.Text(Label)
			]
		]
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		[
			TextBox
		];
}

void SHTToggleMenuBuilderPanel::OnAnimBlueprintChanged(const FAssetData& AssetData)
{
	AnimBlueprintPath = AssetData.IsValid() ? AssetData.GetSoftObjectPath().ToString() : FString();
}

void SHTToggleMenuBuilderPanel::OnSaveGameBlueprintChanged(const FAssetData& AssetData)
{
	SaveGameBlueprintPath = AssetData.IsValid() ? AssetData.GetSoftObjectPath().ToString() : FString();
}

FReply SHTToggleMenuBuilderPanel::OnScanClicked()
{
	UBlueprint* AnimBlueprint = LoadBlueprintAsset(AnimBlueprintPath, TEXT("Anim Blueprint"));
	UBlueprint* SaveBlueprint = LoadBlueprintAsset(SaveGameBlueprintPath, TEXT("SaveGame Blueprint"));
	if (!AnimBlueprint || !SaveBlueprint)
	{
		return FReply::Handled();
	}

	FHTToggleMenuScanResult ScanResult = FHTToggleMenuScanner::Scan(AnimBlueprint, SaveBlueprint);
	PreviewEntries = ScanResult.Entries;
	RebuildEntryPreview();

	TArray<FString> Lines = ScanResult.Messages;
	for (const FString& Warning : ScanResult.Warnings)
	{
		Lines.Add(TEXT("Warning: ") + Warning);
	}
	SetStatus(FString::Join(Lines, TEXT("\n")));
	return FReply::Handled();
}

FReply SHTToggleMenuBuilderPanel::OnWriteMenuNodesClicked()
{
	UBlueprint* AnimBlueprint = LoadBlueprintAsset(AnimBlueprintPath, TEXT("Anim Blueprint"));
	UBlueprint* SaveBlueprint = LoadBlueprintAsset(SaveGameBlueprintPath, TEXT("SaveGame Blueprint"));
	if (!AnimBlueprint || !SaveBlueprint)
	{
		return FReply::Handled();
	}

	if (PreviewEntries.Num() == 0)
	{
		FHTToggleMenuScanResult ScanResult = FHTToggleMenuScanner::Scan(AnimBlueprint, SaveBlueprint);
		PreviewEntries = ScanResult.Entries;
		RebuildEntryPreview();
	}

	FHTToggleMenuWriteOptions Options;
	MenuTitle = HTToggleMenuBuilderPanel::TextBoxString(MenuTitleBox);
	const FString RawMenuToggleKey = HTToggleMenuBuilderPanel::TextBoxString(MenuToggleKeyBox);
	const FKey ResolvedMenuToggleKey = HTToggleMenuBuilderPanel::ResolveMenuHotkey(RawMenuToggleKey);
	if (!ResolvedMenuToggleKey.IsValid())
	{
		SetStatus(FString::Printf(TEXT("Toggle Hotkey is not recognized: %s"), *RawMenuToggleKey));
		return FReply::Handled();
	}

	MenuToggleKey = ResolvedMenuToggleKey.GetFName().ToString();
	if (MenuToggleKeyBox.IsValid())
	{
		MenuToggleKeyBox->SetText(FText::FromString(MenuToggleKey));
	}
	Options.MenuTitle = MenuTitle.IsEmpty() ? TEXT("HT Toggle Menu") : MenuTitle;
	Options.MenuToggleKey = ResolvedMenuToggleKey.GetFName();
	FHTToggleMenuWriteResult WriteResult = FHTToggleMenuBlueprintWriter::WriteMenuNodes(
		AnimBlueprint,
		SaveBlueprint,
		PreviewEntries,
		Options);

	TArray<FString> Lines = WriteResult.Messages;
	if (!RawMenuToggleKey.Equals(MenuToggleKey, ESearchCase::CaseSensitive))
	{
		Lines.Insert(FString::Printf(TEXT("Toggle Hotkey normalized: %s -> %s"), RawMenuToggleKey.IsEmpty() ? TEXT("F10") : *RawMenuToggleKey, *MenuToggleKey), 0);
	}
	for (const FString& Warning : WriteResult.Warnings)
	{
		Lines.Add(TEXT("Warning: ") + Warning);
	}
	for (const FString& Error : WriteResult.Errors)
	{
		Lines.Add(TEXT("Error: ") + Error);
	}
	SetStatus(FString::Join(Lines, TEXT("\n")));
	return FReply::Handled();
}

FReply SHTToggleMenuBuilderPanel::OnRevertMenuEditsClicked()
{
	UBlueprint* AnimBlueprint = LoadBlueprintAsset(AnimBlueprintPath, TEXT("Anim Blueprint"));
	if (!AnimBlueprint)
	{
		return FReply::Handled();
	}

	FHTToggleMenuWriteResult RevertResult = FHTToggleMenuBlueprintWriter::RevertMenuEdits(AnimBlueprint, true);
	TArray<FString> Lines = RevertResult.Messages;
	for (const FString& Warning : RevertResult.Warnings)
	{
		Lines.Add(TEXT("Warning: ") + Warning);
	}
	for (const FString& Error : RevertResult.Errors)
	{
		Lines.Add(TEXT("Error: ") + Error);
	}
	SetStatus(FString::Join(Lines, TEXT("\n")));
	return FReply::Handled();
}

void SHTToggleMenuBuilderPanel::RebuildEntryPreview()
{
	if (!EntryPreviewBox.IsValid())
	{
		return;
	}

	EntryPreviewBox->ClearChildren();
	if (PreviewEntries.Num() == 0)
	{
		EntryPreviewBox->AddSlot()
		.AutoHeight()
		[
			SNew(STextBlock)
			.Text(LOCTEXT("NoEntries", "No entries scanned yet."))
		];
		return;
	}

	for (int32 EntryIndex = 0; EntryIndex < PreviewEntries.Num(); ++EntryIndex)
	{
		const FHTToggleMenuEntry& Entry = PreviewEntries[EntryIndex];
		const FString Summary = FString::Printf(
			TEXT("%02d  %s  [%s]  states: %d  slot: %s"),
			EntryIndex + 1,
			*Entry.ToggleVariableName.ToString(),
			*HTToggleMenuBuilderPanel::ModeText(Entry.Mode).ToString(),
			Entry.GetStateCount(),
			*Entry.GetEffectiveSlotName());

		EntryPreviewBox->AddSlot()
		.AutoHeight()
		.Padding(FMargin(0.0f, 0.0f, 0.0f, 6.0f))
		[
			SNew(SBorder)
			.Padding(8.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Summary))
			]
		];
	}
}

void SHTToggleMenuBuilderPanel::SetStatus(const FString& Text) const
{
	if (StatusText.IsValid())
	{
		StatusText->SetText(FText::FromString(Text));
	}
}

UBlueprint* SHTToggleMenuBuilderPanel::LoadBlueprintAsset(const FString& ObjectPath, const FString& Label) const
{
	if (ObjectPath.IsEmpty())
	{
		SetStatus(Label + TEXT(" is not selected."));
		return nullptr;
	}

	UObject* Object = StaticLoadObject(UObject::StaticClass(), nullptr, *ObjectPath);
	UBlueprint* Blueprint = Cast<UBlueprint>(Object);
	if (!Blueprint)
	{
		SetStatus(Label + TEXT(" could not be loaded: ") + ObjectPath);
		return nullptr;
	}

	return Blueprint;
}

#undef LOCTEXT_NAMESPACE

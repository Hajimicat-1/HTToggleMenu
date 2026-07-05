#include "SHTToggleMenuWidget.h"

#include "HTToggleMenuConfig.h"
#include "HTToggleMenuSubsystem.h"
#include "HTToggleMenuTypes.h"
#include "Brushes/SlateColorBrush.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateColor.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace HTToggleMenuWidget
{
	static constexpr float PanelWidth = 860.0f;

	static FText EntryNumberText(const int32 DisplayIndex)
	{
		return FText::FromString(FString::Printf(TEXT("%02d"), DisplayIndex + 1));
	}

	static FSlateColor TextColor()
	{
		return FSlateColor(FLinearColor(0.92f, 0.94f, 0.92f, 1.0f));
	}

	static FSlateColor MutedTextColor()
	{
		return FSlateColor(FLinearColor(0.62f, 0.67f, 0.68f, 1.0f));
	}
}

void SHTToggleMenuWidget::Construct(const FArguments& InArgs)
{
	Subsystem = InArgs._Subsystem;
	Config = InArgs._Config;

	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(HTToggleMenuWidget::PanelWidth)
		.MaxDesiredHeight(720.0f)
		[
			SNew(SBorder)
			.BorderImage(PanelBrush())
			.Padding(14.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SBorder)
					.BorderImage(HeaderBrush())
					.Padding(FMargin(14.0f, 10.0f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.FillWidth(1.0f)
						.VAlign(VAlign_Center)
						.Padding(FMargin(0.0f, 0.0f, 12.0f, 0.0f))
						[
							SNew(STextBlock)
							.Text_Lambda([this]()
							{
								return Config.IsValid() && !Config->MenuTitle.IsEmpty()
									? Config->MenuTitle
									: FText::FromString(TEXT("Toggle Menu"));
							})
							.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 24))
							.ColorAndOpacity(HTToggleMenuWidget::TextColor())
						]
						+ SHorizontalBox::Slot()
						.AutoWidth()
						[
							SNew(SButton)
							.ButtonColorAndOpacity(FLinearColor(0.12f, 0.15f, 0.16f, 1.0f))
							.ContentPadding(FMargin(14.0f, 7.0f))
							.OnClicked(this, &SHTToggleMenuWidget::OnCloseClicked)
							[
								SNew(STextBlock)
								.Text(FText::FromString(TEXT("X")))
								.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 18))
								.ColorAndOpacity(HTToggleMenuWidget::TextColor())
							]
						]
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(0.0f, 10.0f, 0.0f, 12.0f))
				[
					SNew(SBox)
					.HeightOverride(3.0f)
					[
						SNew(SBorder)
						.BorderImage(AccentBrush())
					]
				]
				+ SVerticalBox::Slot()
				.FillHeight(1.0f)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						SAssignNew(EntryGrid, SUniformGridPanel)
						.SlotPadding(FMargin(6.0f))
					]
				]
			]
		]
	];

	Refresh();
}

void SHTToggleMenuWidget::Refresh()
{
	if (!EntryGrid.IsValid())
	{
		return;
	}

	EntryGrid->ClearChildren();

	if (!Config.IsValid())
	{
		return;
	}

	const int32 Columns = FMath::Max(1, Config->Columns);
	int32 VisibleIndex = 0;
	for (int32 EntryIndex = 0; EntryIndex < Config->Entries.Num(); ++EntryIndex)
	{
		const FHTToggleMenuEntry& Entry = Config->Entries[EntryIndex];
		if (!Entry.bVisibleInMenu)
		{
			continue;
		}

		const int32 Column = VisibleIndex % Columns;
		const int32 Row = VisibleIndex / Columns;
		EntryGrid->AddSlot(Column, Row)
		[
			MakeEntryWidget(EntryIndex, Entry)
		];
		++VisibleIndex;
	}
}

TSharedRef<SWidget> SHTToggleMenuWidget::MakeEntryWidget(const int32 EntryIndex, const FHTToggleMenuEntry& Entry)
{
	return SNew(SBorder)
		.BorderImage(RowBrush())
		.Padding(FMargin(10.0f, 8.0f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride(42.0f)
				[
					SNew(STextBlock)
					.Text(HTToggleMenuWidget::EntryNumberText(EntryIndex))
					.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 16))
					.ColorAndOpacity(FSlateColor(FLinearColor(0.38f, 0.82f, 0.78f, 1.0f)))
				]
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(Entry.GetEffectiveDisplayName())
					.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 17))
					.ColorAndOpacity(HTToggleMenuWidget::TextColor())
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(0.0f, 2.0f, 0.0f, 0.0f))
				[
					SNew(STextBlock)
					.Text_Lambda([this, EntryIndex]() { return GetEntryStateText(EntryIndex); })
					.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12))
					.ColorAndOpacity(HTToggleMenuWidget::MutedTextColor())
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(FMargin(8.0f, 0.0f, 3.0f, 0.0f))
			.VAlign(VAlign_Center)
			[
				SNew(SButton)
				.ButtonColorAndOpacity(FLinearColor(0.17f, 0.19f, 0.20f, 1.0f))
				.ContentPadding(FMargin(9.0f, 5.0f))
				.OnClicked(this, &SHTToggleMenuWidget::OnPreviousClicked, EntryIndex)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("<")))
					.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 15))
					.ColorAndOpacity(HTToggleMenuWidget::TextColor())
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SButton)
				.ButtonColorAndOpacity(FLinearColor(0.38f, 0.82f, 0.78f, 1.0f))
				.ContentPadding(FMargin(10.0f, 5.0f))
				.OnClicked(this, &SHTToggleMenuWidget::OnNextClicked, EntryIndex)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT(">")))
					.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 15))
					.ColorAndOpacity(FSlateColor(FLinearColor::Black))
				]
			]
		];
}

FText SHTToggleMenuWidget::GetEntryStateText(const int32 EntryIndex) const
{
	if (!Subsystem.IsValid())
	{
		return FText::GetEmpty();
	}

	return Subsystem->GetEntryStateText(EntryIndex);
}

FReply SHTToggleMenuWidget::OnPreviousClicked(const int32 EntryIndex)
{
	if (Subsystem.IsValid())
	{
		Subsystem->CycleEntry(EntryIndex, -1);
	}
	return FReply::Handled();
}

FReply SHTToggleMenuWidget::OnNextClicked(const int32 EntryIndex)
{
	if (Subsystem.IsValid())
	{
		Subsystem->CycleEntry(EntryIndex, 1);
	}
	return FReply::Handled();
}

FReply SHTToggleMenuWidget::OnCloseClicked()
{
	if (Subsystem.IsValid())
	{
		Subsystem->HideMenu();
	}
	return FReply::Handled();
}

const FSlateBrush* SHTToggleMenuWidget::PanelBrush()
{
	static FSlateColorBrush Brush(FLinearColor(0.035f, 0.045f, 0.048f, 0.94f));
	return &Brush;
}

const FSlateBrush* SHTToggleMenuWidget::HeaderBrush()
{
	static FSlateColorBrush Brush(FLinearColor(0.075f, 0.090f, 0.095f, 0.98f));
	return &Brush;
}

const FSlateBrush* SHTToggleMenuWidget::RowBrush()
{
	static FSlateColorBrush Brush(FLinearColor(0.105f, 0.120f, 0.125f, 0.96f));
	return &Brush;
}

const FSlateBrush* SHTToggleMenuWidget::AccentBrush()
{
	static FSlateColorBrush Brush(FLinearColor(0.38f, 0.82f, 0.78f, 1.0f));
	return &Brush;
}

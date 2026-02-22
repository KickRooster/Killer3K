#include "SKiller3KChatWidget.h"
#include "Killer3KHttpBridge.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "HAL/PlatformApplicationMisc.h"

#define LOCTEXT_NAMESPACE "SKiller3KChatWidget"

void SKiller3KChatWidget::Construct(const FArguments& InArgs)
{
	ChildSlot
	[
		SNew(SVerticalBox)

		// Top bar
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(4.0f, 2.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(0, 0, 4, 0)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("Title", "MCP Traffic Monitor"))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(0, 0, 4, 0)
			[
				SNew(SButton)
				.OnClicked(this, &SKiller3KChatWidget::OnClearButtonClicked)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("Clear", "Clear"))
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SButton)
				.OnClicked(this, &SKiller3KChatWidget::OnCopyAllButtonClicked)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("CopyAll", "Copy All"))
				]
			]
		]

		// Message area
		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		.Padding(4.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
			.Padding(4.0f)
			[
				SAssignNew(ChatScrollBox, SScrollBox)
			]
		]
	];

	AddSystemMessage(TEXT("Killer3K MCP Monitor ready. Waiting for commands from Claude Code..."));

	McpTrafficHandle = FKiller3KHttpBridge::OnMcpTraffic.AddRaw(
		this, &SKiller3KChatWidget::AddMcpMessage);
}

SKiller3KChatWidget::~SKiller3KChatWidget()
{
	FKiller3KHttpBridge::OnMcpTraffic.Remove(McpTrafficHandle);
}

FReply SKiller3KChatWidget::OnCopyAllButtonClicked()
{
	FPlatformApplicationMisc::ClipboardCopy(*ChatHistoryText);
	return FReply::Handled();
}

FReply SKiller3KChatWidget::OnClearButtonClicked()
{
	ChatScrollBox->ClearChildren();
	ChatHistoryText.Empty();
	AddSystemMessage(TEXT("Log cleared."));
	return FReply::Handled();
}

void SKiller3KChatWidget::AddSystemMessage(const FString& Text)
{
	if (!ChatHistoryText.IsEmpty())
	{
		ChatHistoryText += TEXT("\n\n");
	}
	ChatHistoryText += FString::Printf(TEXT("[System] %s"), *Text);

	ChatScrollBox->AddSlot()
	.Padding(4.0f, 2.0f)
	[
		SNew(STextBlock)
		.Text(FText::FromString(Text))
		.ColorAndOpacity(FSlateColor(FLinearColor(0.5f, 0.5f, 0.5f)))
		.Font(FCoreStyle::GetDefaultFontStyle("Italic", 9))
	];

	ScrollToBottom();
}

void SKiller3KChatWidget::AddMcpMessage(const FString& Direction, const FString& Content)
{
	bool bIncoming = Direction.Contains(TEXT(">>>"));

	// Incoming (Claude) = left, Outgoing (UE) = right
	EHorizontalAlignment MsgAlign = bIncoming ? HAlign_Left : HAlign_Right;

	FLinearColor BgColor = bIncoming
		? FLinearColor(0.3f, 0.2f, 0.1f, 1.0f)
		: FLinearColor(0.1f, 0.2f, 0.3f, 1.0f);

	FLinearColor LabelColor = bIncoming
		? FLinearColor(1.0f, 0.7f, 0.3f)
		: FLinearColor(0.3f, 0.7f, 1.0f);

	FString Label = bIncoming ? TEXT("MCP >>") : TEXT("MCP <<");

	if (!ChatHistoryText.IsEmpty())
	{
		ChatHistoryText += TEXT("\n\n");
	}
	ChatHistoryText += FString::Printf(TEXT("[%s]\n%s"), *Label, *Content);

	ChatScrollBox->AddSlot()
	.Padding(4.0f, 2.0f)
	.HAlign(MsgAlign)
	[
		SNew(SBox)
		.MaxDesiredWidth(500.0f)
		[
			SNew(SBorder)
			.BorderBackgroundColor(BgColor)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(8.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0, 0, 0, 4)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Label))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
					.ColorAndOpacity(FSlateColor(LabelColor))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SMultiLineEditableTextBox)
					.IsReadOnly(true)
					.Text(FText::FromString(Content))
					.AutoWrapText(true)
					.Font(FCoreStyle::GetDefaultFontStyle("Mono", 9))
					.ForegroundColor(FLinearColor::White)
					.BackgroundColor(FLinearColor::Transparent)
				]
			]
		]
	];

	ScrollToBottom();
}

void SKiller3KChatWidget::ScrollToBottom()
{
	ChatScrollBox->ScrollToEnd();
}

#undef LOCTEXT_NAMESPACE

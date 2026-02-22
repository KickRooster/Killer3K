#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SScrollBox.h"

/**
 * MCP traffic monitor widget.
 * Displays commands received from Claude Code and responses sent back.
 */
class SKiller3KChatWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SKiller3KChatWidget) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SKiller3KChatWidget();

private:
	void AddSystemMessage(const FString& Text);
	void AddMcpMessage(const FString& Direction, const FString& Content);
	void ScrollToBottom();

	FReply OnCopyAllButtonClicked();
	FReply OnClearButtonClicked();

	TSharedPtr<SScrollBox> ChatScrollBox;
	FString ChatHistoryText;
	FDelegateHandle McpTrafficHandle;
};

#include "Killer3KStyle.h"
#include "Styling/SlateStyleRegistry.h"
#include "Framework/Application/SlateApplication.h"
#include "Slate/SlateGameResources.h"
#include "Interfaces/IPluginManager.h"

TSharedPtr<FSlateStyleSet> FKiller3KStyle::StyleInstance = nullptr;

void FKiller3KStyle::Initialize()
{
	if (!StyleInstance.IsValid())
	{
		StyleInstance = Create();
		FSlateStyleRegistry::RegisterSlateStyle(*StyleInstance);
	}
}

void FKiller3KStyle::Shutdown()
{
	FSlateStyleRegistry::UnRegisterSlateStyle(*StyleInstance);
	ensure(StyleInstance.IsUnique());
	StyleInstance.Reset();
}

void FKiller3KStyle::ReloadTextures()
{
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().GetRenderer()->ReloadTextureResources();
	}
}

const ISlateStyle& FKiller3KStyle::Get()
{
	return *StyleInstance;
}

FName FKiller3KStyle::GetStyleSetName()
{
	static FName StyleSetName(TEXT("Killer3KStyle"));
	return StyleSetName;
}

TSharedRef<FSlateStyleSet> FKiller3KStyle::Create()
{
	TSharedRef<FSlateStyleSet> Style = MakeShareable(new FSlateStyleSet("Killer3KStyle"));
	Style->SetContentRoot(IPluginManager::Get().FindPlugin("Killer3K")->GetBaseDir() / TEXT("Resources"));

	return Style;
}

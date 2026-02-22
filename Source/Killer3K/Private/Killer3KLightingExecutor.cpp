#include "Killer3KLightingExecutor.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PointLight.h"
#include "Engine/SpotLight.h"
#include "Engine/SkyLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "ScopedTransaction.h"
#include "Dom/JsonObject.h"

TArray<FString> FKiller3KLightingExecutor::GetSupportedCommandTypes() const
{
	return { TEXT("CreateLight") };
}

FString FKiller3KLightingExecutor::GetCommandDescription() const
{
	return TEXT(
		"CreateLight: Spawn a light actor in the current level.\n"
		"  params:\n"
		"    LightType (required): \"Directional\", \"Point\", \"Spot\", or \"Sky\"\n"
		"    LocationX, LocationY, LocationZ (optional): World position, default 0,0,0\n"
		"    RotationPitch, RotationYaw, RotationRoll (optional): Rotation in degrees\n"
		"    Intensity (optional): Light intensity, default 1.0\n"
		"    ColorR, ColorG, ColorB (optional): Light color 0-255, default white\n"
		"    Label (optional): Actor label in the outliner"
	);
}

bool FKiller3KLightingExecutor::Execute(const FKiller3KCommand& Command, FString& OutResult)
{
	return CreateLight(Command.Parameters, OutResult);
}

TSharedPtr<FJsonObject> FKiller3KLightingExecutor::GetInputSchema() const
{
	auto Schema = MakeShared<FJsonObject>();
	Schema->SetStringField(TEXT("type"), TEXT("object"));
	auto Props = MakeShared<FJsonObject>();

	auto LightType = MakeShared<FJsonObject>();
	LightType->SetStringField(TEXT("type"), TEXT("string"));
	LightType->SetStringField(TEXT("description"), TEXT("Directional, Point, Spot, or Sky"));
	TArray<TSharedPtr<FJsonValue>> EnumVals;
	EnumVals.Add(MakeShared<FJsonValueString>(TEXT("Directional")));
	EnumVals.Add(MakeShared<FJsonValueString>(TEXT("Point")));
	EnumVals.Add(MakeShared<FJsonValueString>(TEXT("Spot")));
	EnumVals.Add(MakeShared<FJsonValueString>(TEXT("Sky")));
	LightType->SetArrayField(TEXT("enum"), EnumVals);
	Props->SetObjectField(TEXT("LightType"), LightType);

	for (const FString& P : {TEXT("LocationX"), TEXT("LocationY"), TEXT("LocationZ")})
	{
		auto F = MakeShared<FJsonObject>();
		F->SetStringField(TEXT("type"), TEXT("number"));
		Props->SetObjectField(P, F);
	}
	for (const FString& P : {TEXT("RotationPitch"), TEXT("RotationYaw"), TEXT("RotationRoll")})
	{
		auto F = MakeShared<FJsonObject>();
		F->SetStringField(TEXT("type"), TEXT("number"));
		Props->SetObjectField(P, F);
	}
	auto Intensity = MakeShared<FJsonObject>();
	Intensity->SetStringField(TEXT("type"), TEXT("number"));
	Intensity->SetStringField(TEXT("description"), TEXT("Light intensity, default 1.0"));
	Props->SetObjectField(TEXT("Intensity"), Intensity);

	for (const FString& P : {TEXT("ColorR"), TEXT("ColorG"), TEXT("ColorB")})
	{
		auto F = MakeShared<FJsonObject>();
		F->SetStringField(TEXT("type"), TEXT("integer"));
		F->SetStringField(TEXT("description"), TEXT("0-255"));
		Props->SetObjectField(P, F);
	}
	auto Label = MakeShared<FJsonObject>();
	Label->SetStringField(TEXT("type"), TEXT("string"));
	Props->SetObjectField(TEXT("Label"), Label);

	Schema->SetObjectField(TEXT("properties"), Props);
	TArray<TSharedPtr<FJsonValue>> Req;
	Req.Add(MakeShared<FJsonValueString>(TEXT("LightType")));
	Schema->SetArrayField(TEXT("required"), Req);
	return Schema;
}

bool FKiller3KLightingExecutor::CreateLight(const TMap<FString, FString>& Params, FString& OutResult)
{
	FString LightType = Params.FindRef(TEXT("LightType"));
	if (LightType.IsEmpty())
	{
		OutResult = TEXT("Missing LightType parameter");
		return false;
	}

	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!World)
	{
		OutResult = TEXT("No active world");
		return false;
	}

	// Parse transform
	float X = FCString::Atof(*Params.FindRef(TEXT("LocationX")));
	float Y = FCString::Atof(*Params.FindRef(TEXT("LocationY")));
	float Z = FCString::Atof(*Params.FindRef(TEXT("LocationZ")));
	float Pitch = FCString::Atof(*Params.FindRef(TEXT("RotationPitch")));
	float Yaw = FCString::Atof(*Params.FindRef(TEXT("RotationYaw")));
	float Roll = FCString::Atof(*Params.FindRef(TEXT("RotationRoll")));

	FVector Location(X, Y, Z);
	FRotator Rotation(Pitch, Yaw, Roll);

	// Parse intensity
	FString IntensityStr = Params.FindRef(TEXT("Intensity"));
	float Intensity = IntensityStr.IsEmpty() ? 1.0f : FCString::Atof(*IntensityStr);

	// Parse color
	FString ColorRStr = Params.FindRef(TEXT("ColorR"));
	FString ColorGStr = Params.FindRef(TEXT("ColorG"));
	FString ColorBStr = Params.FindRef(TEXT("ColorB"));
	FColor LightColor = FColor::White;
	if (!ColorRStr.IsEmpty() || !ColorGStr.IsEmpty() || !ColorBStr.IsEmpty())
	{
		LightColor = FColor(
			ColorRStr.IsEmpty() ? 255 : FCString::Atoi(*ColorRStr),
			ColorGStr.IsEmpty() ? 255 : FCString::Atoi(*ColorGStr),
			ColorBStr.IsEmpty() ? 255 : FCString::Atoi(*ColorBStr)
		);
	}

	FScopedTransaction Transaction(FText::FromString(TEXT("Killer3K: Create Light")));

	AActor* NewLight = nullptr;
	FString Label = Params.FindRef(TEXT("Label"));

	if (LightType.Equals(TEXT("Directional"), ESearchCase::IgnoreCase))
	{
		ADirectionalLight* DirLight = World->SpawnActor<ADirectionalLight>(Location, Rotation);
		if (DirLight)
		{
			DirLight->GetComponent()->SetIntensity(Intensity);
			DirLight->GetComponent()->SetLightColor(LightColor);
			NewLight = DirLight;
		}
	}
	else if (LightType.Equals(TEXT("Point"), ESearchCase::IgnoreCase))
	{
		APointLight* PtLight = World->SpawnActor<APointLight>(Location, Rotation);
		if (PtLight)
		{
			PtLight->PointLightComponent->SetIntensity(Intensity);
			PtLight->PointLightComponent->SetLightColor(LightColor);
			NewLight = PtLight;
		}
	}
	else if (LightType.Equals(TEXT("Spot"), ESearchCase::IgnoreCase))
	{
		ASpotLight* SpLight = World->SpawnActor<ASpotLight>(Location, Rotation);
		if (SpLight)
		{
			SpLight->SpotLightComponent->SetIntensity(Intensity);
			SpLight->SpotLightComponent->SetLightColor(LightColor);
			NewLight = SpLight;
		}
	}
	else if (LightType.Equals(TEXT("Sky"), ESearchCase::IgnoreCase))
	{
		ASkyLight* SkLight = World->SpawnActor<ASkyLight>(Location, Rotation);
		if (SkLight)
		{
			SkLight->GetLightComponent()->SetIntensity(Intensity);
			NewLight = SkLight;
		}
	}
	else
	{
		OutResult = FString::Printf(TEXT("Unknown light type: %s. Use Directional, Point, Spot, or Sky."), *LightType);
		return false;
	}

	if (NewLight)
	{
		if (!Label.IsEmpty())
		{
			NewLight->SetActorLabel(Label);
		}
		OutResult = FString::Printf(TEXT("Created %s light at (%g, %g, %g)"), *LightType, X, Y, Z);
		return true;
	}

	OutResult = TEXT("Failed to spawn light actor");
	return false;
}

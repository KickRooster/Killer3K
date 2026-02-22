#include "Killer3KEnvironmentExecutor.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "ScopedTransaction.h"
#include "Dom/JsonObject.h"
#include "UObject/UObjectGlobals.h"

TArray<FString> FKiller3KEnvironmentExecutor::GetSupportedCommandTypes() const
{
	return { TEXT("CreateEnvironment") };
}

FString FKiller3KEnvironmentExecutor::GetCommandDescription() const
{
	return TEXT(
		"CreateEnvironment: Set up a complete sky environment with atmosphere, clouds, fog, sun and sky light.\n"
		"  params:\n"
		"    SunPitch (optional): Sun elevation angle, default -45 (afternoon)\n"
		"    SunYaw (optional): Sun azimuth angle, default 0\n"
		"    SunIntensity (optional): Directional light intensity, default 10\n"
		"    FogDensity (optional): Exponential height fog density, default 0.02\n"
		"    FogHeightFalloff (optional): Fog height falloff, default 0.2\n"
		"    SkipAtmosphere (optional): 'true' to skip sky atmosphere\n"
		"    SkipClouds (optional): 'true' to skip volumetric clouds\n"
		"    SkipFog (optional): 'true' to skip fog"
	);
}

TSharedPtr<FJsonObject> FKiller3KEnvironmentExecutor::GetInputSchema() const
{
	auto Schema = MakeShared<FJsonObject>();
	Schema->SetStringField(TEXT("type"), TEXT("object"));
	auto Props = MakeShared<FJsonObject>();

	for (const auto& [Key, Desc] : TArray<TPair<FString,FString>>{
		{TEXT("SunPitch"), TEXT("Sun elevation, default -45")},
		{TEXT("SunYaw"), TEXT("Sun azimuth, default 0")},
		{TEXT("SunIntensity"), TEXT("Directional light intensity, default 10")},
		{TEXT("FogDensity"), TEXT("Fog density, default 0.02")},
		{TEXT("FogHeightFalloff"), TEXT("Fog height falloff, default 0.2")}})
	{
		auto F = MakeShared<FJsonObject>();
		F->SetStringField(TEXT("type"), TEXT("number"));
		F->SetStringField(TEXT("description"), Desc);
		Props->SetObjectField(Key, F);
	}

	for (const FString& P : {TEXT("SkipAtmosphere"), TEXT("SkipClouds"), TEXT("SkipFog")})
	{
		auto F = MakeShared<FJsonObject>();
		F->SetStringField(TEXT("type"), TEXT("string"));
		F->SetStringField(TEXT("description"), TEXT("'true' to skip"));
		Props->SetObjectField(P, F);
	}

	Schema->SetObjectField(TEXT("properties"), Props);
	return Schema;
}

bool FKiller3KEnvironmentExecutor::Execute(const FKiller3KCommand& Command, FString& OutResult)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World)
	{
		OutResult = TEXT("No active world");
		return false;
	}

	FScopedTransaction Transaction(FText::FromString(TEXT("Killer3K: Create Environment")));
	TArray<FString> Created;

	// Parse sun parameters
	FString PitchStr = Command.Parameters.FindRef(TEXT("SunPitch"));
	FString YawStr = Command.Parameters.FindRef(TEXT("SunYaw"));
	FString IntStr = Command.Parameters.FindRef(TEXT("SunIntensity"));
	float SunPitch = PitchStr.IsEmpty() ? -45.0f : FCString::Atof(*PitchStr);
	float SunYaw = YawStr.IsEmpty() ? 0.0f : FCString::Atof(*YawStr);
	float SunIntensity = IntStr.IsEmpty() ? 10.0f : FCString::Atof(*IntStr);

	// 1. Directional Light (Sun)
	ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(
		FVector::ZeroVector, FRotator(SunPitch, SunYaw, 0));
	if (Sun)
	{
		Sun->SetActorLabel(TEXT("Sun"));
		Sun->GetComponent()->SetIntensity(SunIntensity);
		Sun->GetComponent()->SetAtmosphereSunLight(true);
		Sun->GetComponent()->SetLightColor(FColor(255, 245, 230));
		Created.Add(TEXT("DirectionalLight(Sun)"));
	}

	// 2. Sky Atmosphere (find class by name to avoid header dependency)
	FString SkipAtmo = Command.Parameters.FindRef(TEXT("SkipAtmosphere"));
	if (!SkipAtmo.Equals(TEXT("true"), ESearchCase::IgnoreCase))
	{
		UClass* SkyAtmoClass = FindObject<UClass>(nullptr, TEXT("/Script/Engine.SkyAtmosphere"));
		if (SkyAtmoClass)
		{
			AActor* Atmo = World->SpawnActor(SkyAtmoClass, nullptr, nullptr);
			if (Atmo)
			{
				Atmo->SetActorLabel(TEXT("SkyAtmosphere"));
				Created.Add(TEXT("SkyAtmosphere"));
			}
		}
	}

	// 3. Volumetric Clouds (find class by name)
	FString SkipClouds = Command.Parameters.FindRef(TEXT("SkipClouds"));
	if (!SkipClouds.Equals(TEXT("true"), ESearchCase::IgnoreCase))
	{
		UClass* CloudClass = FindObject<UClass>(nullptr, TEXT("/Script/Engine.VolumetricCloud"));
		if (CloudClass)
		{
			AActor* Clouds = World->SpawnActor(CloudClass, nullptr, nullptr);
			if (Clouds)
			{
				Clouds->SetActorLabel(TEXT("VolumetricClouds"));
				Created.Add(TEXT("VolumetricCloud"));
			}
		}
	}

	// 4. Sky Light
	ASkyLight* Sky = World->SpawnActor<ASkyLight>(FVector(0, 0, 500), FRotator::ZeroRotator);
	if (Sky)
	{
		Sky->SetActorLabel(TEXT("SkyLight"));
		Sky->GetLightComponent()->SetIntensity(1.0f);
		Sky->GetLightComponent()->bRealTimeCapture = true;
		Created.Add(TEXT("SkyLight"));
	}

	// 5. Exponential Height Fog
	FString SkipFog = Command.Parameters.FindRef(TEXT("SkipFog"));
	if (!SkipFog.Equals(TEXT("true"), ESearchCase::IgnoreCase))
	{
		FString DensityStr = Command.Parameters.FindRef(TEXT("FogDensity"));
		FString FalloffStr = Command.Parameters.FindRef(TEXT("FogHeightFalloff"));
		float Density = DensityStr.IsEmpty() ? 0.02f : FCString::Atof(*DensityStr);
		float Falloff = FalloffStr.IsEmpty() ? 0.2f : FCString::Atof(*FalloffStr);

		AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(FVector(0, 0, 200), FRotator::ZeroRotator);
		if (Fog)
		{
			Fog->SetActorLabel(TEXT("HeightFog"));
			Fog->GetComponent()->SetFogDensity(Density);
			Fog->GetComponent()->SetFogHeightFalloff(Falloff);
			Fog->GetComponent()->SetVolumetricFog(true);
			Created.Add(TEXT("ExponentialHeightFog"));
		}
	}

	OutResult = FString::Printf(TEXT("Created environment: %s"), *FString::Join(Created, TEXT(", ")));
	return true;
}

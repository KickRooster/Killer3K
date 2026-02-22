#pragma once

#include "IKiller3KCommandExecutor.h"

class ALandscapeProxy;

class FKiller3KLandscapeExecutor : public IKiller3KCommandExecutor
{
public:
	virtual TArray<FString> GetSupportedCommandTypes() const override;
	virtual FString GetCommandDescription() const override;
	virtual TSharedPtr<FJsonObject> GetInputSchema() const override;
	virtual bool Execute(const FKiller3KCommand& Command, FString& OutResult) override;

private:
	bool CreateLandscape(const TMap<FString, FString>& Params, FString& OutResult);
	bool SculptLandscape(const TMap<FString, FString>& Params, FString& OutResult);
	bool PaintLandscape(const TMap<FString, FString>& Params, FString& OutResult);

	// Terrain generation algorithms
	void GenerateMountains(TArray<uint16>& HeightData, int32 SizeX, int32 SizeY, float Amplitude, float Roughness, float Seed);
	void GenerateIslands(TArray<uint16>& HeightData, int32 SizeX, int32 SizeY, float Amplitude, float Roughness, float Seed);
	void GenerateValley(TArray<uint16>& HeightData, int32 SizeX, int32 SizeY, float Amplitude, float Roughness, float Seed);
	void GenerateTerraced(TArray<uint16>& HeightData, int32 SizeX, int32 SizeY, float Amplitude, float Roughness, float Seed);

	ALandscapeProxy* FindLandscapeByLabel(UWorld* World, const FString& Label);
};

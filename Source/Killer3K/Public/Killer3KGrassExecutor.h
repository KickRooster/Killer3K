#pragma once

#include "IKiller3KCommandExecutor.h"

class ALandscapeProxy;
class ULandscapeGrassType;
class UMaterial;
class UMaterialParameterCollection;

class FKiller3KGrassExecutor : public IKiller3KCommandExecutor
{
public:
	virtual TArray<FString> GetSupportedCommandTypes() const override;
	virtual FString GetCommandDescription() const override;
	virtual TSharedPtr<FJsonObject> GetInputSchema() const override;
	virtual bool Execute(const FKiller3KCommand& Command, FString& OutResult) override;

private:
	bool CreateLandscapeGrass(const TMap<FString, FString>& Params, FString& OutResult);
	bool SetGrassStyle(const TMap<FString, FString>& Params, FString& OutResult);
	bool CleanMaterialGrassOutput(const TMap<FString, FString>& Params, FString& OutResult);
	bool RepairMaterialConnections(const TMap<FString, FString>& Params, FString& OutResult);
	bool CreateSimpleLandscapeMaterial(const TMap<FString, FString>& Params, FString& OutResult);

	ALandscapeProxy* FindLandscapeByLabel(UWorld* World, const FString& Label);
	UMaterialParameterCollection* FindOrCreateMPC(const FString& PackagePath, const FString& AssetName);
	ULandscapeGrassType* CreateGrassType(const FString& PackagePath, const FString& AssetName, UStaticMesh* Mesh, float Density, float MinScale, float MaxScale, int32 CullDistance);
	UMaterial* CreateGrassMaterial(const FString& PackagePath, const FString& AssetName, ULandscapeGrassType* GrassType, UMaterialParameterCollection* MPC);

	void ApplySeasonPreset(UWorld* World, UMaterialParameterCollection* MPC, const FString& Style);

	/** Add LandscapeGrassOutput to an existing material (modifies the root UMaterial) */
	bool AddGrassOutputToMaterial(UMaterial* Mat, ULandscapeGrassType* GrassType);
};

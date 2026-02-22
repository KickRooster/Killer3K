#include "Killer3KMaterialExecutor.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Factories/MaterialFactoryNew.h"
#include "Materials/Material.h"
#include "ScopedTransaction.h"
#include "Dom/JsonObject.h"

TArray<FString> FKiller3KMaterialExecutor::GetSupportedCommandTypes() const
{
	return { TEXT("CreateMaterial") };
}

FString FKiller3KMaterialExecutor::GetCommandDescription() const
{
	return TEXT(
		"CreateMaterial: Create a new material asset.\n"
		"  params: { \"MaterialName\": \"M_MyMaterial\", \"PackagePath\": \"/Game/Materials\" }\n"
		"  MaterialName (required): Name of the material\n"
		"  PackagePath (required): Content path to create the material in"
	);
}

bool FKiller3KMaterialExecutor::Execute(const FKiller3KCommand& Command, FString& OutResult)
{
	return CreateMaterial(Command.Parameters, OutResult);
}

TSharedPtr<FJsonObject> FKiller3KMaterialExecutor::GetInputSchema() const
{
	auto Schema = MakeShared<FJsonObject>();
	Schema->SetStringField(TEXT("type"), TEXT("object"));
	auto Props = MakeShared<FJsonObject>();
	auto Name = MakeShared<FJsonObject>();
	Name->SetStringField(TEXT("type"), TEXT("string"));
	Name->SetStringField(TEXT("description"), TEXT("Name of the material, e.g. M_MyMaterial"));
	Props->SetObjectField(TEXT("MaterialName"), Name);
	auto Path = MakeShared<FJsonObject>();
	Path->SetStringField(TEXT("type"), TEXT("string"));
	Path->SetStringField(TEXT("description"), TEXT("Content path, e.g. /Game/Materials"));
	Props->SetObjectField(TEXT("PackagePath"), Path);
	Schema->SetObjectField(TEXT("properties"), Props);
	TArray<TSharedPtr<FJsonValue>> Req;
	Req.Add(MakeShared<FJsonValueString>(TEXT("MaterialName")));
	Req.Add(MakeShared<FJsonValueString>(TEXT("PackagePath")));
	Schema->SetArrayField(TEXT("required"), Req);
	return Schema;
}

bool FKiller3KMaterialExecutor::CreateMaterial(const TMap<FString, FString>& Params, FString& OutResult)
{
	FString MaterialName = Params.FindRef(TEXT("MaterialName"));
	FString PackagePath = Params.FindRef(TEXT("PackagePath"));

	if (MaterialName.IsEmpty() || PackagePath.IsEmpty())
	{
		OutResult = TEXT("Missing MaterialName or PackagePath");
		return false;
	}

	FScopedTransaction Transaction(FText::FromString(TEXT("Killer3K: Create Material")));

	UMaterialFactoryNew* Factory = NewObject<UMaterialFactoryNew>();
	FString PackageName = PackagePath / MaterialName;
	UPackage* Package = CreatePackage(*PackageName);

	UMaterial* NewMaterial = Cast<UMaterial>(Factory->FactoryCreateNew(
		UMaterial::StaticClass(), Package, FName(*MaterialName),
		RF_Standalone | RF_Public, nullptr, GWarn));

	if (NewMaterial)
	{
		FAssetRegistryModule::AssetCreated(NewMaterial);
		Package->MarkPackageDirty();
		OutResult = FString::Printf(TEXT("Created material: %s"), *PackageName);
		return true;
	}

	OutResult = TEXT("Failed to create material");
	return false;
}

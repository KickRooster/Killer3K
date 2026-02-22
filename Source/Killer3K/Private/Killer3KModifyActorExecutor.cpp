#include "Killer3KModifyActorExecutor.h"
#include "Editor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ScopedTransaction.h"
#include "Dom/JsonObject.h"

TArray<FString> FKiller3KModifyActorExecutor::GetSupportedCommandTypes() const
{
	return { TEXT("ModifyActor"), TEXT("DeleteActor") };
}

FString FKiller3KModifyActorExecutor::GetCommandDescription() const
{
	return TEXT(
		"ModifyActor: Move, rotate, scale, or rename an actor by its label.\n"
		"  params:\n"
		"    ActorLabel (required): Label of the actor in the outliner\n"
		"    LocationX,LocationY,LocationZ (optional): New world position\n"
		"    RotationPitch,RotationYaw,RotationRoll (optional): New rotation\n"
		"    ScaleX,ScaleY,ScaleZ (optional): New scale\n"
		"    NewLabel (optional): Rename the actor\n\n"
		"DeleteActor: Remove an actor from the scene.\n"
		"  params:\n"
		"    ActorLabel (required): Label of the actor to delete"
	);
}

TSharedPtr<FJsonObject> FKiller3KModifyActorExecutor::GetInputSchema() const
{
	auto Schema = MakeShared<FJsonObject>();
	Schema->SetStringField(TEXT("type"), TEXT("object"));
	auto Props = MakeShared<FJsonObject>();

	auto Label = MakeShared<FJsonObject>();
	Label->SetStringField(TEXT("type"), TEXT("string"));
	Label->SetStringField(TEXT("description"), TEXT("Actor label in the outliner"));
	Props->SetObjectField(TEXT("ActorLabel"), Label);

	for (const FString& P : {TEXT("LocationX"),TEXT("LocationY"),TEXT("LocationZ"),
		TEXT("RotationPitch"),TEXT("RotationYaw"),TEXT("RotationRoll"),
		TEXT("ScaleX"),TEXT("ScaleY"),TEXT("ScaleZ")})
	{
		auto F = MakeShared<FJsonObject>();
		F->SetStringField(TEXT("type"), TEXT("number"));
		Props->SetObjectField(P, F);
	}

	auto NewLabel = MakeShared<FJsonObject>();
	NewLabel->SetStringField(TEXT("type"), TEXT("string"));
	NewLabel->SetStringField(TEXT("description"), TEXT("Rename the actor"));
	Props->SetObjectField(TEXT("NewLabel"), NewLabel);

	Schema->SetObjectField(TEXT("properties"), Props);
	TArray<TSharedPtr<FJsonValue>> Req;
	Req.Add(MakeShared<FJsonValueString>(TEXT("ActorLabel")));
	Schema->SetArrayField(TEXT("required"), Req);
	return Schema;
}

bool FKiller3KModifyActorExecutor::Execute(const FKiller3KCommand& Command, FString& OutResult)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World)
	{
		OutResult = TEXT("No active world");
		return false;
	}

	FString ActorLabel = Command.Parameters.FindRef(TEXT("ActorLabel"));
	if (ActorLabel.IsEmpty())
	{
		OutResult = TEXT("Missing ActorLabel parameter");
		return false;
	}

	AActor* Actor = FindActorByLabel(World, ActorLabel);
	if (!Actor)
	{
		OutResult = FString::Printf(TEXT("Actor not found: %s"), *ActorLabel);
		return false;
	}

	// DeleteActor
	if (Command.CommandType.Equals(TEXT("DeleteActor"), ESearchCase::IgnoreCase))
	{
		FScopedTransaction Transaction(FText::FromString(TEXT("Killer3K: Delete Actor")));
		bool bDestroyed = World->DestroyActor(Actor);
		OutResult = bDestroyed
			? FString::Printf(TEXT("Deleted actor: %s"), *ActorLabel)
			: FString::Printf(TEXT("Failed to delete actor: %s"), *ActorLabel);
		return bDestroyed;
	}

	// ModifyActor
	FScopedTransaction Transaction(FText::FromString(TEXT("Killer3K: Modify Actor")));
	TArray<FString> Changes;

	// Location
	FString LocX = Command.Parameters.FindRef(TEXT("LocationX"));
	FString LocY = Command.Parameters.FindRef(TEXT("LocationY"));
	FString LocZ = Command.Parameters.FindRef(TEXT("LocationZ"));
	if (!LocX.IsEmpty() || !LocY.IsEmpty() || !LocZ.IsEmpty())
	{
		FVector Loc = Actor->GetActorLocation();
		if (!LocX.IsEmpty()) Loc.X = FCString::Atof(*LocX);
		if (!LocY.IsEmpty()) Loc.Y = FCString::Atof(*LocY);
		if (!LocZ.IsEmpty()) Loc.Z = FCString::Atof(*LocZ);
		Actor->SetActorLocation(Loc);
		Changes.Add(FString::Printf(TEXT("Location=(%.0f,%.0f,%.0f)"), Loc.X, Loc.Y, Loc.Z));
	}

	// Rotation
	FString Pitch = Command.Parameters.FindRef(TEXT("RotationPitch"));
	FString Yaw = Command.Parameters.FindRef(TEXT("RotationYaw"));
	FString Roll = Command.Parameters.FindRef(TEXT("RotationRoll"));
	if (!Pitch.IsEmpty() || !Yaw.IsEmpty() || !Roll.IsEmpty())
	{
		FRotator Rot = Actor->GetActorRotation();
		if (!Pitch.IsEmpty()) Rot.Pitch = FCString::Atof(*Pitch);
		if (!Yaw.IsEmpty()) Rot.Yaw = FCString::Atof(*Yaw);
		if (!Roll.IsEmpty()) Rot.Roll = FCString::Atof(*Roll);
		Actor->SetActorRotation(Rot);
		Changes.Add(FString::Printf(TEXT("Rotation=(%.1f,%.1f,%.1f)"), Rot.Pitch, Rot.Yaw, Rot.Roll));
	}

	// Scale
	FString ScX = Command.Parameters.FindRef(TEXT("ScaleX"));
	FString ScY = Command.Parameters.FindRef(TEXT("ScaleY"));
	FString ScZ = Command.Parameters.FindRef(TEXT("ScaleZ"));
	if (!ScX.IsEmpty() || !ScY.IsEmpty() || !ScZ.IsEmpty())
	{
		FVector Scale = Actor->GetActorScale3D();
		if (!ScX.IsEmpty()) Scale.X = FCString::Atof(*ScX);
		if (!ScY.IsEmpty()) Scale.Y = FCString::Atof(*ScY);
		if (!ScZ.IsEmpty()) Scale.Z = FCString::Atof(*ScZ);
		Actor->SetActorScale3D(Scale);
		Changes.Add(FString::Printf(TEXT("Scale=(%.2f,%.2f,%.2f)"), Scale.X, Scale.Y, Scale.Z));
	}

	// Rename
	FString NewLabel = Command.Parameters.FindRef(TEXT("NewLabel"));
	if (!NewLabel.IsEmpty())
	{
		Actor->SetActorLabel(NewLabel);
		Changes.Add(FString::Printf(TEXT("Label=%s"), *NewLabel));
	}

	if (Changes.Num() == 0)
	{
		OutResult = FString::Printf(TEXT("No changes applied to %s"), *ActorLabel);
		return true;
	}

	OutResult = FString::Printf(TEXT("Modified %s: %s"), *ActorLabel, *FString::Join(Changes, TEXT(", ")));
	return true;
}

AActor* FKiller3KModifyActorExecutor::FindActorByLabel(UWorld* World, const FString& Label)
{
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if ((*It)->GetActorLabel().Equals(Label, ESearchCase::IgnoreCase))
		{
			return *It;
		}
	}
	return nullptr;
}

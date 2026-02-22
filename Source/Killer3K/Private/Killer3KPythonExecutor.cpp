#include "Killer3KPythonExecutor.h"
#include "IPythonScriptPlugin.h"
#include "Dom/JsonObject.h"

TArray<FString> FKiller3KPythonExecutor::GetSupportedCommandTypes() const
{
	return { TEXT("ExecutePython") };
}

FString FKiller3KPythonExecutor::GetCommandDescription() const
{
	return TEXT(
		"ExecutePython: Execute arbitrary Python code in the UE5 editor.\n"
		"  The 'unreal' module is available for all editor operations.\n"
		"  Use print() to return output. Last print output is captured as result.\n"
		"  params:\n"
		"    Code (required): Python code to execute"
	);
}

TSharedPtr<FJsonObject> FKiller3KPythonExecutor::GetInputSchema() const
{
	auto Schema = MakeShared<FJsonObject>();
	Schema->SetStringField(TEXT("type"), TEXT("object"));
	auto Props = MakeShared<FJsonObject>();
	auto Code = MakeShared<FJsonObject>();
	Code->SetStringField(TEXT("type"), TEXT("string"));
	Code->SetStringField(TEXT("description"),
		TEXT("Python code to execute. Use 'import unreal' for editor API. "
			 "Use print() to return results."));
	Props->SetObjectField(TEXT("Code"), Code);
	Schema->SetObjectField(TEXT("properties"), Props);
	TArray<TSharedPtr<FJsonValue>> Req;
	Req.Add(MakeShared<FJsonValueString>(TEXT("Code")));
	Schema->SetArrayField(TEXT("required"), Req);
	return Schema;
}

bool FKiller3KPythonExecutor::Execute(const FKiller3KCommand& Command, FString& OutResult)
{
	FString Code = Command.Parameters.FindRef(TEXT("Code"));
	if (Code.IsEmpty())
	{
		OutResult = TEXT("Missing Code parameter");
		return false;
	}

	IPythonScriptPlugin* PythonPlugin = IPythonScriptPlugin::Get();
	if (!PythonPlugin || !PythonPlugin->IsPythonAvailable())
	{
		OutResult = TEXT("Python scripting plugin is not available. Enable it in Edit > Plugins.");
		return false;
	}

	FPythonCommandEx PythonCommand;
	PythonCommand.Command = Code;
	PythonCommand.ExecutionMode = EPythonCommandExecutionMode::ExecuteFile;
	PythonCommand.FileExecutionScope = EPythonFileExecutionScope::Public;

	bool bSuccess = PythonPlugin->ExecPythonCommandEx(PythonCommand);

	if (PythonCommand.LogOutput.Num() > 0)
	{
		TArray<FString> Lines;
		for (const auto& Entry : PythonCommand.LogOutput)
		{
			Lines.Add(Entry.Output);
		}
		OutResult = FString::Join(Lines, TEXT("\n"));
	}
	else
	{
		OutResult = bSuccess ? TEXT("Executed successfully (no output)") : TEXT("Execution failed");
	}

	return bSuccess;
}

FString FKiller3KPythonExecutor::QuoteAndEscapePythonString(const FString& Input)
{
	// Triple-quote the code to handle any internal quotes and newlines
	FString Escaped = Input;
	Escaped.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
	Escaped.ReplaceInline(TEXT("\"\"\""), TEXT("\\\"\\\"\\\""));
	return FString::Printf(TEXT("\"\"\"%s\"\"\""), *Escaped);
}

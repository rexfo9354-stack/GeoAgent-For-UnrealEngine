#include "AIToolRegistry.h"

#include "AIAssetTools.h"
#include "AIBlueprintTools.h"
#include "AIBlueprintSchemaTools.h"
#include "AIGameplayTools.h"
#include "AIWidgetTools.h"

FAIToolRegistry& FAIToolRegistry::Get()
{
	static FAIToolRegistry Instance;
	return Instance;
}

void FAIToolRegistry::RegisterTool(const FString& ToolName, const FString& Description, FAIToolHandler Handler)
{
	if (ToolIndex.Contains(ToolName))
	{
		Tools[ToolIndex[ToolName]] = {ToolName, Description, MoveTemp(Handler)};
		return;
	}

	ToolIndex.Add(ToolName, Tools.Num());
	Tools.Add({ToolName, Description, MoveTemp(Handler)});
}

FAIToolResponse FAIToolRegistry::ExecuteTool(const FString& ToolName, const TSharedPtr<FJsonObject>& Parameters) const
{
	const int32* Index = ToolIndex.Find(ToolName);
	if (!Index)
	{
		FAIToolResponse Response;
		Response.bSuccess = false;
		Response.Message = FString::Printf(TEXT("Unknown tool: %s"), *ToolName);
		return Response;
	}

	return Tools[*Index].Handler(Parameters);
}

TSharedPtr<FJsonObject> FAIToolRegistry::ListTools() const
{
	TArray<TSharedPtr<FJsonValue>> ToolArray;
	for (const FToolEntry& Entry : Tools)
	{
		TSharedPtr<FJsonObject> ToolObj = MakeShared<FJsonObject>();
		ToolObj->SetStringField(TEXT("name"), Entry.Name);
		ToolObj->SetStringField(TEXT("description"), Entry.Description);
		ToolArray.Add(MakeShared<FJsonValueObject>(ToolObj));
	}

	TSharedPtr<FJsonObject> Result = MakeShared<FJsonObject>();
	Result->SetArrayField(TEXT("tools"), ToolArray);
	Result->SetNumberField(TEXT("count"), Tools.Num());
	return Result;
}

void FAIToolRegistry::RegisterAllTools()
{
	// Phase 1 - Asset Tools
	RegisterTool(TEXT("list_assets"), TEXT("Scan UE assets under a content path"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIAssetTools::ListAssets(Params);
	}));
	RegisterTool(TEXT("get_asset_info"), TEXT("Get detailed information about a single asset"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIAssetTools::GetAssetInfo(Params);
	}));
	RegisterTool(TEXT("search_assets"), TEXT("Fuzzy search assets by name or path"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIAssetTools::SearchAssets(Params);
	}));

	// Phase 1 - Blueprint Tools
	RegisterTool(TEXT("create_blueprint"), TEXT("Create a new Blueprint asset"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIBlueprintTools::CreateBlueprint(Params);
	}));
	RegisterTool(TEXT("read_blueprint"), TEXT("Parse Blueprint structure (components, variables, functions, graphs)"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIBlueprintTools::ReadBlueprint(Params);
	}));

	// Phase 2 - Blueprint Tools
	RegisterTool(TEXT("add_component"), TEXT("Add a component to a Blueprint"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIBlueprintTools::AddComponent(Params);
	}));
	RegisterTool(TEXT("add_variable"), TEXT("Add a member variable to a Blueprint"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIBlueprintTools::AddVariable(Params);
	}));
	RegisterTool(TEXT("add_function"), TEXT("Add a function graph to a Blueprint"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIBlueprintTools::AddFunction(Params);
	}));
	RegisterTool(TEXT("compile_blueprint"), TEXT("Compile a Blueprint"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIBlueprintTools::CompileBlueprint(Params);
	}));
	RegisterTool(TEXT("configure_game_mode"), TEXT("Set GameMode Blueprint class defaults (DefaultPawn, PlayerController, etc.)"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIBlueprintTools::ConfigureGameMode(Params);
	}));
	RegisterTool(TEXT("set_project_default_game_mode"), TEXT("Set project Maps & Modes GlobalDefaultGameMode in DefaultEngine.ini"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIBlueprintTools::SetProjectDefaultGameMode(Params);
	}));
	RegisterTool(TEXT("set_blueprint_defaults"), TEXT("Set Blueprint Class Defaults (CDO) properties such as Input Mapping Context and Input Actions"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIBlueprintTools::SetBlueprintDefaults(Params);
	}));

	// Blueprint Schema & Cursor Codegen
	RegisterTool(TEXT("scan_blueprint_assets"), TEXT("Scan blueprint/interface/widget/enum/struct/input/data assets"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIBlueprintSchemaTools::ScanBlueprintAssets(Params);
	}));
	RegisterTool(TEXT("read_blueprint_interface"), TEXT("Read Blueprint Interface functions and C++ interface skeleton"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIBlueprintSchemaTools::ReadBlueprintInterface(Params);
	}));
	RegisterTool(TEXT("create_blueprint_interface"), TEXT("Create a Blueprint Interface (BPI) asset"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIBlueprintSchemaTools::CreateBlueprintInterface(Params);
	}));
	RegisterTool(TEXT("add_interface_function"), TEXT("Add a function to a Blueprint Interface"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIBlueprintSchemaTools::AddInterfaceFunction(Params);
	}));
	RegisterTool(TEXT("export_for_cursor"), TEXT("Export blueprint schema as Cursor-readable Markdown/JSON for C++ codegen"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIBlueprintSchemaTools::ExportForCursor(Params);
	}));

	// Phase 3 - Widget Tools
	RegisterTool(TEXT("create_widget"), TEXT("Create a Widget Blueprint"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIWidgetTools::CreateWidget(Params);
	}));
	RegisterTool(TEXT("add_widget_node"), TEXT("Add a widget node to a Widget Blueprint tree"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIWidgetTools::AddWidgetNode(Params);
	}));

	// Phase 3 - Gameplay Tools
	RegisterTool(TEXT("create_input_action"), TEXT("Create an Enhanced Input Action asset"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIGameplayTools::CreateInputAction(Params);
	}));
	RegisterTool(TEXT("read_input_action"), TEXT("Read Input Action value type, triggers, and modifiers"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIGameplayTools::ReadInputAction(Params);
	}));
	RegisterTool(TEXT("create_input_mapping"), TEXT("Create an Input Mapping Context asset"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIGameplayTools::CreateInputMapping(Params);
	}));
	RegisterTool(TEXT("read_input_mapping"), TEXT("Read Input Mapping Context key-to-action bindings"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIGameplayTools::ReadInputMapping(Params);
	}));
	RegisterTool(TEXT("add_input_mapping"), TEXT("Bind an Input Action to a key inside an Input Mapping Context"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIGameplayTools::AddInputMapping(Params);
	}));
	RegisterTool(TEXT("remove_input_mapping"), TEXT("Remove Input Action key binding(s) from an Input Mapping Context"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIGameplayTools::RemoveInputMapping(Params);
	}));
	RegisterTool(TEXT("create_gameplay_tag"), TEXT("Register a gameplay tag"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIGameplayTools::CreateGameplayTag(Params);
	}));
	RegisterTool(TEXT("create_datatable"), TEXT("Create a DataTable asset"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIGameplayTools::CreateDataTable(Params);
	}));
	RegisterTool(TEXT("create_dataasset"), TEXT("Create a DataAsset"), FAIToolHandler([](const TSharedPtr<FJsonObject>& Params)
	{
		return FAIGameplayTools::CreateDataAsset(Params);
	}));
}

#include "AIBlueprintTools.h"

#include "AIUEBridgeHelpers.h"
#include "AssetToolsModule.h"
#include "Components/ActorComponent.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/ServerStatReplicator.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SCS_Node.h"
#include "Factories/BlueprintFactory.h"
#include "FileHelpers.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/SpectatorPawn.h"
#include "GameMapsSettings.h"
#include "IAssetTools.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/Paths.h"
#include "UObject/UnrealType.h"

static FString PinTypeToString(const FEdGraphPinType& PinType)
{
	if (PinType.PinCategory == UEdGraphSchema_K2::PC_Boolean) return TEXT("bool");
	if (PinType.PinCategory == UEdGraphSchema_K2::PC_Byte) return TEXT("byte");
	if (PinType.PinCategory == UEdGraphSchema_K2::PC_Int) return TEXT("int");
	if (PinType.PinCategory == UEdGraphSchema_K2::PC_Int64) return TEXT("int64");
	if (PinType.PinCategory == UEdGraphSchema_K2::PC_Real) return TEXT("float");
	if (PinType.PinCategory == UEdGraphSchema_K2::PC_String) return TEXT("string");
	if (PinType.PinCategory == UEdGraphSchema_K2::PC_Name) return TEXT("name");
	if (PinType.PinCategory == UEdGraphSchema_K2::PC_Text) return TEXT("text");
	if (PinType.PinCategory == UEdGraphSchema_K2::PC_Struct && PinType.PinSubCategoryObject.IsValid())
	{
		return PinType.PinSubCategoryObject->GetName();
	}
	return PinType.PinCategory.ToString();
}

static TSharedPtr<FJsonObject> SerializeGraphSummary(UEdGraph* Graph)
{
	TSharedPtr<FJsonObject> GraphObj = MakeShared<FJsonObject>();
	GraphObj->SetStringField(TEXT("name"), Graph->GetName());

	TArray<TSharedPtr<FJsonValue>> Nodes;
	for (UEdGraphNode* Node : Graph->Nodes)
	{
		if (!Node)
		{
			continue;
		}

		TSharedPtr<FJsonObject> NodeObj = MakeShared<FJsonObject>();
		NodeObj->SetStringField(TEXT("title"), Node->GetNodeTitle(ENodeTitleType::ListView).ToString());
		NodeObj->SetStringField(TEXT("class"), Node->GetClass()->GetName());
		Nodes.Add(MakeShared<FJsonValueObject>(NodeObj));
	}
	GraphObj->SetArrayField(TEXT("nodes"), Nodes);
	GraphObj->SetNumberField(TEXT("node_count"), Nodes.Num());
	return GraphObj;
}

FAIToolResponse FAIBlueprintTools::CreateBlueprint(const TSharedPtr<FJsonObject>& Params)
{
	const FString Name = AIUEBridgeHelpers::GetJsonStringField(Params, TEXT("name"));
	const FString PackagePath = AIUEBridgeHelpers::NormalizeAssetPath(
		AIUEBridgeHelpers::GetJsonStringField(Params, TEXT("path"), TEXT("/Game")));
	const FString ParentClassName = AIUEBridgeHelpers::GetJsonStringField(Params, TEXT("parent_class"), TEXT("Actor"));

	if (Name.IsEmpty())
	{
		return AIUEBridgeHelpers::MakeError(TEXT("Missing required field: name"));
	}

	UClass* ParentClass = AIUEBridgeHelpers::FindClassByName(ParentClassName);
	if (!ParentClass)
	{
		ParentClass = AActor::StaticClass();
	}

	UBlueprintFactory* Factory = NewObject<UBlueprintFactory>();
	Factory->ParentClass = ParentClass;

	FAssetToolsModule& AssetToolsModule = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools"));
	UObject* NewAsset = AssetToolsModule.Get().CreateAsset(Name, PackagePath, UBlueprint::StaticClass(), Factory);
	UBlueprint* Blueprint = Cast<UBlueprint>(NewAsset);

	if (!Blueprint)
	{
		return AIUEBridgeHelpers::MakeError(TEXT("Failed to create Blueprint asset"));
	}

	FKismetEditorUtilities::CompileBlueprint(Blueprint);

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("name"), Name);
	Data->SetStringField(TEXT("path"), Blueprint->GetPathName());
	Data->SetStringField(TEXT("parent_class"), ParentClass->GetPathName());
	Data->SetStringField(TEXT("object_path"), Blueprint->GetPathName());

	return AIUEBridgeHelpers::MakeSuccess(Data, TEXT("Blueprint created successfully"));
}

FAIToolResponse FAIBlueprintTools::ReadBlueprint(const TSharedPtr<FJsonObject>& Params)
{
	const FString AssetPath = AIUEBridgeHelpers::GetJsonStringField(Params, TEXT("asset_path"));
	if (AssetPath.IsEmpty())
	{
		return AIUEBridgeHelpers::MakeError(TEXT("Missing required field: asset_path"));
	}

	FString LoadError;
	UBlueprint* Blueprint = AIUEBridgeHelpers::LoadBlueprintAsset(AssetPath, LoadError);
	if (!Blueprint)
	{
		return AIUEBridgeHelpers::MakeError(LoadError);
	}

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("name"), Blueprint->GetName());
	Data->SetStringField(TEXT("path"), Blueprint->GetPathName());
	Data->SetStringField(TEXT("parent_class"), Blueprint->ParentClass ? Blueprint->ParentClass->GetPathName() : TEXT(""));

	// Components
	TArray<TSharedPtr<FJsonValue>> Components;
	if (Blueprint->SimpleConstructionScript)
	{
		const TArray<USCS_Node*>& AllNodes = Blueprint->SimpleConstructionScript->GetAllNodes();
		for (USCS_Node* Node : AllNodes)
		{
			if (!Node || !Node->ComponentTemplate)
			{
				continue;
			}

			TSharedPtr<FJsonObject> CompObj = MakeShared<FJsonObject>();
			CompObj->SetStringField(TEXT("name"), Node->GetVariableName().ToString());
			CompObj->SetStringField(TEXT("class"), Node->ComponentTemplate->GetClass()->GetName());
			if (Node->ParentComponentOrVariableName != NAME_None)
			{
				CompObj->SetStringField(TEXT("attach_to"), Node->ParentComponentOrVariableName.ToString());
			}
			Components.Add(MakeShared<FJsonValueObject>(CompObj));
		}
	}
	Data->SetArrayField(TEXT("components"), Components);

	// Variables
	TArray<TSharedPtr<FJsonValue>> Variables;
	for (const FBPVariableDescription& Variable : Blueprint->NewVariables)
	{
		TSharedPtr<FJsonObject> VarObj = MakeShared<FJsonObject>();
		VarObj->SetStringField(TEXT("name"), Variable.VarName.ToString());
		VarObj->SetStringField(TEXT("type"), PinTypeToString(Variable.VarType));
		VarObj->SetStringField(TEXT("category"), Variable.Category.ToString());
		Variables.Add(MakeShared<FJsonValueObject>(VarObj));
	}
	Data->SetArrayField(TEXT("variables"), Variables);

	// Functions
	TArray<TSharedPtr<FJsonValue>> Functions;
	for (UEdGraph* FunctionGraph : Blueprint->FunctionGraphs)
	{
		if (!FunctionGraph)
		{
			continue;
		}

		TSharedPtr<FJsonObject> FuncObj = MakeShared<FJsonObject>();
		FuncObj->SetStringField(TEXT("name"), FunctionGraph->GetName());
		FuncObj->SetNumberField(TEXT("node_count"), FunctionGraph->Nodes.Num());
		Functions.Add(MakeShared<FJsonValueObject>(FuncObj));
	}
	Data->SetArrayField(TEXT("functions"), Functions);

	// Event graphs
	TArray<TSharedPtr<FJsonValue>> EventGraphs;
	for (UEdGraph* EventGraph : Blueprint->UbergraphPages)
	{
		if (EventGraph)
		{
			EventGraphs.Add(MakeShared<FJsonValueObject>(SerializeGraphSummary(EventGraph)));
		}
	}
	Data->SetArrayField(TEXT("event_graphs"), EventGraphs);

	// Implemented interfaces
	TArray<TSharedPtr<FJsonValue>> ImplementedInterfaces;
	for (const FBPInterfaceDescription& InterfaceDesc : Blueprint->ImplementedInterfaces)
	{
		TSharedPtr<FJsonObject> IfObj = MakeShared<FJsonObject>();
		IfObj->SetStringField(TEXT("name"), InterfaceDesc.Interface ? InterfaceDesc.Interface->GetName() : TEXT(""));
		IfObj->SetStringField(TEXT("path"), InterfaceDesc.Interface ? InterfaceDesc.Interface->GetPathName() : TEXT(""));
		ImplementedInterfaces.Add(MakeShared<FJsonValueObject>(IfObj));
	}
	Data->SetArrayField(TEXT("implemented_interfaces"), ImplementedInterfaces);
	Data->SetStringField(TEXT("kind"), Blueprint->BlueprintType == BPTYPE_Interface ? TEXT("BlueprintInterface") : TEXT("Blueprint"));

	// Cursor C++ hints
	Data->SetStringField(
		TEXT("cpp_class_skeleton"),
		FString::Printf(
			TEXT("UCLASS(BlueprintType)\nclass A%s : public A%s\n{\n    GENERATED_BODY()\n};"),
			*Blueprint->GetName(),
			Blueprint->ParentClass ? *Blueprint->ParentClass->GetName() : TEXT("Actor")));

	return AIUEBridgeHelpers::MakeSuccess(Data);
}

FAIToolResponse FAIBlueprintTools::AddComponent(const TSharedPtr<FJsonObject>& Params)
{
	const FString AssetPath = AIUEBridgeHelpers::GetJsonStringField(Params, TEXT("asset_path"));
	const FString ComponentClassName = AIUEBridgeHelpers::GetJsonStringField(Params, TEXT("component_class"));
	const FString ComponentName = AIUEBridgeHelpers::GetJsonStringField(Params, TEXT("component_name"));

	if (AssetPath.IsEmpty() || ComponentClassName.IsEmpty() || ComponentName.IsEmpty())
	{
		return AIUEBridgeHelpers::MakeError(TEXT("Missing required fields: asset_path, component_class, component_name"));
	}

	FString LoadError;
	UBlueprint* Blueprint = AIUEBridgeHelpers::LoadBlueprintAsset(AssetPath, LoadError);
	if (!Blueprint)
	{
		return AIUEBridgeHelpers::MakeError(LoadError);
	}

	UClass* ComponentClass = AIUEBridgeHelpers::FindClassByName(ComponentClassName);
	if (!ComponentClass || !ComponentClass->IsChildOf(UActorComponent::StaticClass()))
	{
		return AIUEBridgeHelpers::MakeError(FString::Printf(TEXT("Invalid component class: %s"), *ComponentClassName));
	}

	if (!Blueprint->SimpleConstructionScript)
	{
		return AIUEBridgeHelpers::MakeError(TEXT("Blueprint has no SimpleConstructionScript"));
	}

	Blueprint->Modify();
	USCS_Node* NewNode = Blueprint->SimpleConstructionScript->CreateNode(ComponentClass, FName(*ComponentName));
	if (!NewNode)
	{
		return AIUEBridgeHelpers::MakeError(TEXT("Failed to create component node"));
	}

	Blueprint->SimpleConstructionScript->AddNode(NewNode);

	const FName NewVariableName = NewNode->GetVariableName();
	if (NewVariableName != NAME_None)
	{
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	}

	FKismetEditorUtilities::CompileBlueprint(Blueprint);

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("asset_path"), AssetPath);
	Data->SetStringField(TEXT("component_name"), ComponentName);
	Data->SetStringField(TEXT("component_class"), ComponentClass->GetName());

	return AIUEBridgeHelpers::MakeSuccess(Data, TEXT("Component added successfully"));
}

FAIToolResponse FAIBlueprintTools::AddVariable(const TSharedPtr<FJsonObject>& Params)
{
	const FString AssetPath = AIUEBridgeHelpers::GetJsonStringField(Params, TEXT("asset_path"));
	const FString VarName = AIUEBridgeHelpers::GetJsonStringField(Params, TEXT("var_name"));
	const FString VarType = AIUEBridgeHelpers::GetJsonStringField(Params, TEXT("var_type"), TEXT("bool"));

	if (AssetPath.IsEmpty() || VarName.IsEmpty())
	{
		return AIUEBridgeHelpers::MakeError(TEXT("Missing required fields: asset_path, var_name"));
	}

	FString LoadError;
	UBlueprint* Blueprint = AIUEBridgeHelpers::LoadBlueprintAsset(AssetPath, LoadError);
	if (!Blueprint)
	{
		return AIUEBridgeHelpers::MakeError(LoadError);
	}

	const FEdGraphPinType PinType = AIUEBridgeHelpers::PinTypeFromString(VarType);
	if (!FBlueprintEditorUtils::AddMemberVariable(Blueprint, FName(*VarName), PinType))
	{
		return AIUEBridgeHelpers::MakeError(TEXT("Failed to add variable to Blueprint"));
	}

	FKismetEditorUtilities::CompileBlueprint(Blueprint);

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("asset_path"), AssetPath);
	Data->SetStringField(TEXT("var_name"), VarName);
	Data->SetStringField(TEXT("var_type"), VarType);

	return AIUEBridgeHelpers::MakeSuccess(Data, TEXT("Variable added successfully"));
}

FAIToolResponse FAIBlueprintTools::AddFunction(const TSharedPtr<FJsonObject>& Params)
{
	const FString AssetPath = AIUEBridgeHelpers::GetJsonStringField(Params, TEXT("asset_path"));
	const FString FunctionName = AIUEBridgeHelpers::GetJsonStringField(Params, TEXT("function_name"));

	if (AssetPath.IsEmpty() || FunctionName.IsEmpty())
	{
		return AIUEBridgeHelpers::MakeError(TEXT("Missing required fields: asset_path, function_name"));
	}

	FString LoadError;
	UBlueprint* Blueprint = AIUEBridgeHelpers::LoadBlueprintAsset(AssetPath, LoadError);
	if (!Blueprint)
	{
		return AIUEBridgeHelpers::MakeError(LoadError);
	}

	UEdGraph* NewGraph = FBlueprintEditorUtils::CreateNewGraph(
		Blueprint,
		FName(*FunctionName),
		UEdGraph::StaticClass(),
		UEdGraphSchema_K2::StaticClass());

	if (!NewGraph)
	{
		return AIUEBridgeHelpers::MakeError(TEXT("Failed to create function graph"));
	}

	FBlueprintEditorUtils::AddFunctionGraph<UClass>(Blueprint, NewGraph, true, nullptr);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("asset_path"), AssetPath);
	Data->SetStringField(TEXT("function_name"), FunctionName);

	return AIUEBridgeHelpers::MakeSuccess(Data, TEXT("Function added successfully"));
}

FAIToolResponse FAIBlueprintTools::CompileBlueprint(const TSharedPtr<FJsonObject>& Params)
{
	const FString AssetPath = AIUEBridgeHelpers::GetJsonStringField(Params, TEXT("asset_path"));
	if (AssetPath.IsEmpty())
	{
		return AIUEBridgeHelpers::MakeError(TEXT("Missing required field: asset_path"));
	}

	FString LoadError;
	UBlueprint* Blueprint = AIUEBridgeHelpers::LoadBlueprintAsset(AssetPath, LoadError);
	if (!Blueprint)
	{
		return AIUEBridgeHelpers::MakeError(LoadError);
	}

	FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::None);

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("asset_path"), AssetPath);
	Data->SetStringField(TEXT("status"), Blueprint->Status == BS_UpToDate ? TEXT("UpToDate") : TEXT("NeedsFix"));

	return AIUEBridgeHelpers::MakeSuccess(Data, TEXT("Blueprint compiled"));
}

namespace
{
	UClass* ResolveClassOrBlueprintGeneratedClass(const FString& Value, FString& OutError)
	{
		if (Value.IsEmpty())
		{
			return nullptr;
		}

		FString LoadError;
		if (UBlueprint* BP = AIUEBridgeHelpers::LoadBlueprintAsset(Value, LoadError))
		{
			FKismetEditorUtilities::CompileBlueprint(BP);
			if (BP->GeneratedClass)
			{
				return BP->GeneratedClass;
			}
			OutError = FString::Printf(TEXT("Blueprint has no GeneratedClass: %s"), *Value);
			return nullptr;
		}

		if (UClass* Found = AIUEBridgeHelpers::FindClassByName(Value))
		{
			return Found;
		}

		// /Game/BP_Pawn -> /Game/BP_Pawn.BP_Pawn_C
		FString ObjectPath = Value;
		ObjectPath.ReplaceInline(TEXT("\\"), TEXT("/"));
		if (!ObjectPath.Contains(TEXT(".")))
		{
			const FString AssetName = FPaths::GetCleanFilename(ObjectPath);
			ObjectPath = FString::Printf(TEXT("%s.%s_C"), *ObjectPath, *AssetName);
		}
		else if (!ObjectPath.EndsWith(TEXT("_C")))
		{
			ObjectPath += TEXT("_C");
		}

		if (UClass* Loaded = LoadClass<UObject>(nullptr, *ObjectPath))
		{
			return Loaded;
		}

		OutError = FString::Printf(TEXT("Cannot resolve class: %s"), *Value);
		return nullptr;
	}

	bool ResolveOptionalClass(
		const TSharedPtr<FJsonObject>& Params,
		const TCHAR* FieldName,
		UClass* RequiredBase,
		UClass*& OutClass,
		TSharedPtr<FJsonObject>& Applied,
		FString& OutError)
	{
		OutClass = nullptr;
		const FString Value = AIUEBridgeHelpers::GetJsonStringField(Params, FieldName);
		if (Value.IsEmpty())
		{
			return true;
		}

		UClass* Resolved = ResolveClassOrBlueprintGeneratedClass(Value, OutError);
		if (!Resolved)
		{
			OutError = FString::Printf(TEXT("%s: %s"), FieldName, *OutError);
			return false;
		}
		if (RequiredBase && !Resolved->IsChildOf(RequiredBase))
		{
			OutError = FString::Printf(
				TEXT("%s must be a subclass of %s (got %s)"),
				FieldName,
				*RequiredBase->GetName(),
				*Resolved->GetName());
			return false;
		}

		OutClass = Resolved;
		Applied->SetStringField(FieldName, Resolved->GetPathName());
		return true;
	}
}

FAIToolResponse FAIBlueprintTools::ConfigureGameMode(const TSharedPtr<FJsonObject>& Params)
{
	const FString AssetPath = AIUEBridgeHelpers::GetJsonStringField(Params, TEXT("asset_path"));
	if (AssetPath.IsEmpty())
	{
		return AIUEBridgeHelpers::MakeError(TEXT("Missing required field: asset_path"));
	}

	FString LoadError;
	UBlueprint* Blueprint = AIUEBridgeHelpers::LoadBlueprintAsset(AssetPath, LoadError);
	if (!Blueprint)
	{
		return AIUEBridgeHelpers::MakeError(LoadError);
	}

	if (!Blueprint->ParentClass || !Blueprint->ParentClass->IsChildOf(AGameModeBase::StaticClass()))
	{
		return AIUEBridgeHelpers::MakeError(TEXT("asset_path must be a GameMode / GameModeBase Blueprint"));
	}

	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	if (!Blueprint->GeneratedClass)
	{
		return AIUEBridgeHelpers::MakeError(TEXT("GameMode Blueprint has no GeneratedClass after compile"));
	}

	AGameModeBase* GameModeCDO = Cast<AGameModeBase>(Blueprint->GeneratedClass->GetDefaultObject());
	if (!GameModeCDO)
	{
		return AIUEBridgeHelpers::MakeError(TEXT("Failed to get GameMode CDO"));
	}

	Blueprint->Modify();
	GameModeCDO->Modify();

	TSharedPtr<FJsonObject> Applied = MakeShared<FJsonObject>();
	FString ResolveError;
	UClass* ResolvedClass = nullptr;

	if (!ResolveOptionalClass(Params, TEXT("game_session_class"), AGameSession::StaticClass(), ResolvedClass, Applied, ResolveError))
	{
		return AIUEBridgeHelpers::MakeError(ResolveError);
	}
	if (ResolvedClass)
	{
		GameModeCDO->GameSessionClass = ResolvedClass;
	}

	if (!ResolveOptionalClass(Params, TEXT("game_state_class"), AGameStateBase::StaticClass(), ResolvedClass, Applied, ResolveError))
	{
		return AIUEBridgeHelpers::MakeError(ResolveError);
	}
	if (ResolvedClass)
	{
		GameModeCDO->GameStateClass = ResolvedClass;
	}

	if (!ResolveOptionalClass(Params, TEXT("player_controller_class"), APlayerController::StaticClass(), ResolvedClass, Applied, ResolveError))
	{
		return AIUEBridgeHelpers::MakeError(ResolveError);
	}
	if (ResolvedClass)
	{
		GameModeCDO->PlayerControllerClass = ResolvedClass;
	}

	if (!ResolveOptionalClass(Params, TEXT("player_state_class"), APlayerState::StaticClass(), ResolvedClass, Applied, ResolveError))
	{
		return AIUEBridgeHelpers::MakeError(ResolveError);
	}
	if (ResolvedClass)
	{
		GameModeCDO->PlayerStateClass = ResolvedClass;
	}

	if (!ResolveOptionalClass(Params, TEXT("hud_class"), AHUD::StaticClass(), ResolvedClass, Applied, ResolveError))
	{
		return AIUEBridgeHelpers::MakeError(ResolveError);
	}
	if (ResolvedClass)
	{
		GameModeCDO->HUDClass = ResolvedClass;
	}

	if (!ResolveOptionalClass(Params, TEXT("default_pawn_class"), APawn::StaticClass(), ResolvedClass, Applied, ResolveError))
	{
		return AIUEBridgeHelpers::MakeError(ResolveError);
	}
	if (ResolvedClass)
	{
		GameModeCDO->DefaultPawnClass = ResolvedClass;
	}

	if (!ResolveOptionalClass(Params, TEXT("spectator_class"), ASpectatorPawn::StaticClass(), ResolvedClass, Applied, ResolveError))
	{
		return AIUEBridgeHelpers::MakeError(ResolveError);
	}
	if (ResolvedClass)
	{
		GameModeCDO->SpectatorClass = ResolvedClass;
	}

	if (!ResolveOptionalClass(Params, TEXT("replay_spectator_player_controller_class"), APlayerController::StaticClass(), ResolvedClass, Applied, ResolveError))
	{
		return AIUEBridgeHelpers::MakeError(ResolveError);
	}
	if (ResolvedClass)
	{
		GameModeCDO->ReplaySpectatorPlayerControllerClass = ResolvedClass;
	}

	if (!ResolveOptionalClass(Params, TEXT("server_stat_replicator_class"), AServerStatReplicator::StaticClass(), ResolvedClass, Applied, ResolveError))
	{
		return AIUEBridgeHelpers::MakeError(ResolveError);
	}
	if (ResolvedClass)
	{
		GameModeCDO->ServerStatReplicatorClass = ResolvedClass;
	}

	FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);

	TArray<UPackage*> PackagesToSave;
	PackagesToSave.Add(Blueprint->GetOutermost());
	FEditorFileUtils::PromptForCheckoutAndSave(PackagesToSave, /*bCheckDirty=*/false, /*bPromptToSave=*/false);

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("asset_path"), Blueprint->GetPathName());
	Data->SetObjectField(TEXT("applied"), Applied);

	return AIUEBridgeHelpers::MakeSuccess(Data, TEXT("GameMode class defaults configured"));
}

FAIToolResponse FAIBlueprintTools::SetProjectDefaultGameMode(const TSharedPtr<FJsonObject>& Params)
{
	const FString GameModePath = AIUEBridgeHelpers::GetJsonStringField(Params, TEXT("game_mode_path"));
	if (GameModePath.IsEmpty())
	{
		return AIUEBridgeHelpers::MakeError(TEXT("Missing required field: game_mode_path"));
	}

	FString ResolveError;
	UClass* GameModeClass = ResolveClassOrBlueprintGeneratedClass(GameModePath, ResolveError);
	if (!GameModeClass)
	{
		return AIUEBridgeHelpers::MakeError(ResolveError);
	}
	if (!GameModeClass->IsChildOf(AGameModeBase::StaticClass()))
	{
		return AIUEBridgeHelpers::MakeError(
			FString::Printf(TEXT("game_mode_path must be a GameModeBase subclass (got %s)"), *GameModeClass->GetName()));
	}

	const FString SoftClassPath = GameModeClass->GetPathName();
	UGameMapsSettings::SetGlobalDefaultGameMode(SoftClassPath);

	UGameMapsSettings* Settings = GetMutableDefault<UGameMapsSettings>();
	if (!Settings)
	{
		return AIUEBridgeHelpers::MakeError(TEXT("Failed to get GameMapsSettings"));
	}

	const FString GameDefaultMap = AIUEBridgeHelpers::GetJsonStringField(Params, TEXT("game_default_map"));
	if (!GameDefaultMap.IsEmpty())
	{
		UGameMapsSettings::SetGameDefaultMap(GameDefaultMap);
	}

	Settings->SaveConfig();

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("global_default_game_mode"), Settings->GlobalDefaultGameMode.ToString());
	Data->SetStringField(TEXT("game_default_map"), Settings->GetGameDefaultMap());
	Data->SetStringField(TEXT("resolved_class"), SoftClassPath);

	return AIUEBridgeHelpers::MakeSuccess(Data, TEXT("Project Maps & Modes default GameMode updated"));
}

namespace
{
	FString NormalizeObjectAssetPath(const FString& AssetPath)
	{
		FString ObjectPath = AssetPath;
		ObjectPath.TrimStartAndEndInline();
		ObjectPath.ReplaceInline(TEXT("\\"), TEXT("/"));
		if (!ObjectPath.Contains(TEXT(".")))
		{
			const FString AssetName = FPaths::GetCleanFilename(ObjectPath);
			ObjectPath = FString::Printf(TEXT("%s.%s"), *ObjectPath, *AssetName);
		}
		return ObjectPath;
	}

	bool SetCDOPropertyFromJson(
		UObject* CDO,
		const FString& PropertyName,
		const TSharedPtr<FJsonValue>& JsonValue,
		FString& OutAppliedValue,
		FString& OutError)
	{
		if (!CDO || PropertyName.IsEmpty() || !JsonValue.IsValid())
		{
			OutError = TEXT("Invalid CDO/property/value");
			return false;
		}

		FProperty* Property = CDO->GetClass()->FindPropertyByName(FName(*PropertyName));
		if (!Property)
		{
			OutError = FString::Printf(TEXT("Property not found on CDO: %s"), *PropertyName);
			return false;
		}

		void* ValuePtr = Property->ContainerPtrToValuePtr<void>(CDO);

		if (FBoolProperty* BoolProp = CastField<FBoolProperty>(Property))
		{
			bool bValue = false;
			if (!JsonValue->TryGetBool(bValue))
			{
				FString AsString;
				if (JsonValue->TryGetString(AsString))
				{
					bValue = AsString.ToBool();
				}
				else
				{
					OutError = FString::Printf(TEXT("%s expects bool"), *PropertyName);
					return false;
				}
			}
			BoolProp->SetPropertyValue(ValuePtr, bValue);
			OutAppliedValue = bValue ? TEXT("true") : TEXT("false");
			return true;
		}

		if (FIntProperty* IntProp = CastField<FIntProperty>(Property))
		{
			int32 IntValue = 0;
			double NumberValue = 0.0;
			if (JsonValue->TryGetNumber(NumberValue))
			{
				IntValue = static_cast<int32>(NumberValue);
			}
			else
			{
				FString AsString;
				if (!JsonValue->TryGetString(AsString) || !AsString.IsNumeric())
				{
					OutError = FString::Printf(TEXT("%s expects int"), *PropertyName);
					return false;
				}
				IntValue = FCString::Atoi(*AsString);
			}
			IntProp->SetPropertyValue(ValuePtr, IntValue);
			OutAppliedValue = FString::FromInt(IntValue);
			return true;
		}

		if (FFloatProperty* FloatProp = CastField<FFloatProperty>(Property))
		{
			double NumberValue = 0.0;
			if (!JsonValue->TryGetNumber(NumberValue))
			{
				FString AsString;
				if (!JsonValue->TryGetString(AsString))
				{
					OutError = FString::Printf(TEXT("%s expects float"), *PropertyName);
					return false;
				}
				NumberValue = FCString::Atod(*AsString);
			}
			FloatProp->SetPropertyValue(ValuePtr, static_cast<float>(NumberValue));
			OutAppliedValue = FString::SanitizeFloat(static_cast<float>(NumberValue));
			return true;
		}

		if (FDoubleProperty* DoubleProp = CastField<FDoubleProperty>(Property))
		{
			double NumberValue = 0.0;
			if (!JsonValue->TryGetNumber(NumberValue))
			{
				FString AsString;
				if (!JsonValue->TryGetString(AsString))
				{
					OutError = FString::Printf(TEXT("%s expects double"), *PropertyName);
					return false;
				}
				NumberValue = FCString::Atod(*AsString);
			}
			DoubleProp->SetPropertyValue(ValuePtr, NumberValue);
			OutAppliedValue = FString::SanitizeFloat(NumberValue);
			return true;
		}

		if (FStrProperty* StrProp = CastField<FStrProperty>(Property))
		{
			FString StringValue;
			if (!JsonValue->TryGetString(StringValue))
			{
				OutError = FString::Printf(TEXT("%s expects string"), *PropertyName);
				return false;
			}
			StrProp->SetPropertyValue(ValuePtr, StringValue);
			OutAppliedValue = StringValue;
			return true;
		}

		if (FNameProperty* NameProp = CastField<FNameProperty>(Property))
		{
			FString StringValue;
			if (!JsonValue->TryGetString(StringValue))
			{
				OutError = FString::Printf(TEXT("%s expects name/string"), *PropertyName);
				return false;
			}
			NameProp->SetPropertyValue(ValuePtr, FName(*StringValue));
			OutAppliedValue = StringValue;
			return true;
		}

		if (FSoftClassProperty* SoftClassProp = CastField<FSoftClassProperty>(Property))
		{
			FString PathValue;
			if (!JsonValue->TryGetString(PathValue))
			{
				OutError = FString::Printf(TEXT("%s expects class path string"), *PropertyName);
				return false;
			}
			if (PathValue.IsEmpty())
			{
				SoftClassProp->SetPropertyValue(ValuePtr, FSoftObjectPtr());
				OutAppliedValue = TEXT("");
				return true;
			}

			FString ClassError;
			UClass* ResolvedClass = ResolveClassOrBlueprintGeneratedClass(PathValue, ClassError);
			if (!ResolvedClass)
			{
				OutError = ClassError;
				return false;
			}
			if (SoftClassProp->MetaClass && !ResolvedClass->IsChildOf(SoftClassProp->MetaClass))
			{
				OutError = FString::Printf(
					TEXT("%s expects subclass of %s"),
					*PropertyName,
					*SoftClassProp->MetaClass->GetName());
				return false;
			}
			SoftClassProp->SetPropertyValue(ValuePtr, FSoftObjectPtr(ResolvedClass));
			OutAppliedValue = ResolvedClass->GetPathName();
			return true;
		}

		if (FSoftObjectProperty* SoftObjProp = CastField<FSoftObjectProperty>(Property))
		{
			FString PathValue;
			if (!JsonValue->TryGetString(PathValue))
			{
				OutError = FString::Printf(TEXT("%s expects asset path string"), *PropertyName);
				return false;
			}
			if (PathValue.IsEmpty())
			{
				SoftObjProp->SetPropertyValue(ValuePtr, FSoftObjectPtr());
				OutAppliedValue = TEXT("");
				return true;
			}

			const FString ObjectPath = NormalizeObjectAssetPath(PathValue);
			UObject* Loaded = SoftObjProp->PropertyClass
				? StaticLoadObject(SoftObjProp->PropertyClass, nullptr, *ObjectPath)
				: StaticLoadObject(UObject::StaticClass(), nullptr, *ObjectPath);
			if (!Loaded)
			{
				OutError = FString::Printf(TEXT("Failed to load soft object: %s"), *ObjectPath);
				return false;
			}
			SoftObjProp->SetPropertyValue(ValuePtr, FSoftObjectPtr(Loaded));
			OutAppliedValue = Loaded->GetPathName();
			return true;
		}

		if (FClassProperty* ClassProp = CastField<FClassProperty>(Property))
		{
			FString PathValue;
			if (!JsonValue->TryGetString(PathValue))
			{
				OutError = FString::Printf(TEXT("%s expects class path string"), *PropertyName);
				return false;
			}
			if (PathValue.IsEmpty())
			{
				ClassProp->SetPropertyValue(ValuePtr, nullptr);
				OutAppliedValue = TEXT("");
				return true;
			}

			FString ClassError;
			UClass* ResolvedClass = ResolveClassOrBlueprintGeneratedClass(PathValue, ClassError);
			if (!ResolvedClass)
			{
				OutError = ClassError;
				return false;
			}
			if (ClassProp->MetaClass && !ResolvedClass->IsChildOf(ClassProp->MetaClass))
			{
				OutError = FString::Printf(
					TEXT("%s expects subclass of %s"),
					*PropertyName,
					*ClassProp->MetaClass->GetName());
				return false;
			}
			ClassProp->SetPropertyValue(ValuePtr, ResolvedClass);
			OutAppliedValue = ResolvedClass->GetPathName();
			return true;
		}

		if (FObjectPropertyBase* ObjProp = CastField<FObjectPropertyBase>(Property))
		{
			FString PathValue;
			if (!JsonValue->TryGetString(PathValue))
			{
				OutError = FString::Printf(TEXT("%s expects asset path string"), *PropertyName);
				return false;
			}
			if (PathValue.IsEmpty())
			{
				ObjProp->SetObjectPropertyValue(ValuePtr, nullptr);
				OutAppliedValue = TEXT("");
				return true;
			}

			const FString ObjectPath = NormalizeObjectAssetPath(PathValue);
			UClass* ExpectedClass = ObjProp->PropertyClass ? ObjProp->PropertyClass : UObject::StaticClass();
			UObject* Loaded = StaticLoadObject(ExpectedClass, nullptr, *ObjectPath);
			if (!Loaded)
			{
				OutError = FString::Printf(TEXT("Failed to load object: %s"), *ObjectPath);
				return false;
			}
			ObjProp->SetObjectPropertyValue(ValuePtr, Loaded);
			OutAppliedValue = Loaded->GetPathName();
			return true;
		}

		OutError = FString::Printf(
			TEXT("Unsupported property type for %s: %s"),
			*PropertyName,
			*Property->GetClass()->GetName());
		return false;
	}
}

FAIToolResponse FAIBlueprintTools::SetBlueprintDefaults(const TSharedPtr<FJsonObject>& Params)
{
	const FString AssetPath = AIUEBridgeHelpers::GetJsonStringField(Params, TEXT("asset_path"));
	if (AssetPath.IsEmpty())
	{
		return AIUEBridgeHelpers::MakeError(TEXT("Missing required field: asset_path"));
	}

	const TArray<TSharedPtr<FJsonValue>>* PropertiesArray = nullptr;
	if (!Params->TryGetArrayField(TEXT("properties"), PropertiesArray) || !PropertiesArray || PropertiesArray->Num() == 0)
	{
		return AIUEBridgeHelpers::MakeError(TEXT("Missing required field: properties (non-empty array)"));
	}

	FString LoadError;
	UBlueprint* Blueprint = AIUEBridgeHelpers::LoadBlueprintAsset(AssetPath, LoadError);
	if (!Blueprint)
	{
		return AIUEBridgeHelpers::MakeError(LoadError);
	}

	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	if (!Blueprint->GeneratedClass)
	{
		return AIUEBridgeHelpers::MakeError(TEXT("Blueprint has no GeneratedClass after compile"));
	}

	UObject* CDO = Blueprint->GeneratedClass->GetDefaultObject();
	if (!CDO)
	{
		return AIUEBridgeHelpers::MakeError(TEXT("Failed to get Blueprint CDO"));
	}

	Blueprint->Modify();
	CDO->Modify();

	TSharedPtr<FJsonObject> Applied = MakeShared<FJsonObject>();
	TArray<TSharedPtr<FJsonValue>> Errors;

	for (const TSharedPtr<FJsonValue>& EntryValue : *PropertiesArray)
	{
		const TSharedPtr<FJsonObject> Entry = EntryValue.IsValid() ? EntryValue->AsObject() : nullptr;
		if (!Entry.IsValid())
		{
			continue;
		}

		const FString PropName = AIUEBridgeHelpers::GetJsonStringField(Entry, TEXT("name"));
		if (PropName.IsEmpty())
		{
			continue;
		}

		const TSharedPtr<FJsonValue>* ValueField = Entry->Values.Find(TEXT("value"));
		if (!ValueField || !ValueField->IsValid())
		{
			TSharedPtr<FJsonObject> Err = MakeShared<FJsonObject>();
			Err->SetStringField(TEXT("name"), PropName);
			Err->SetStringField(TEXT("error"), TEXT("Missing value"));
			Errors.Add(MakeShared<FJsonValueObject>(Err));
			continue;
		}

		FString AppliedValue;
		FString PropError;
		if (!SetCDOPropertyFromJson(CDO, PropName, *ValueField, AppliedValue, PropError))
		{
			TSharedPtr<FJsonObject> Err = MakeShared<FJsonObject>();
			Err->SetStringField(TEXT("name"), PropName);
			Err->SetStringField(TEXT("error"), PropError);
			Errors.Add(MakeShared<FJsonValueObject>(Err));
			continue;
		}

		Applied->SetStringField(PropName, AppliedValue);
	}

	if (Applied->Values.Num() == 0)
	{
		TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
		Data->SetArrayField(TEXT("errors"), Errors);
		return AIUEBridgeHelpers::MakeError(
			Errors.Num() > 0
				? TEXT("Failed to set any blueprint defaults")
				: TEXT("No valid properties provided"));
	}

	FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);

	TArray<UPackage*> PackagesToSave;
	PackagesToSave.Add(Blueprint->GetOutermost());
	FEditorFileUtils::PromptForCheckoutAndSave(PackagesToSave, /*bCheckDirty=*/false, /*bPromptToSave=*/false);

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("asset_path"), Blueprint->GetPathName());
	Data->SetObjectField(TEXT("applied"), Applied);
	Data->SetArrayField(TEXT("errors"), Errors);
	Data->SetNumberField(TEXT("applied_count"), Applied->Values.Num());
	Data->SetNumberField(TEXT("error_count"), Errors.Num());

	return AIUEBridgeHelpers::MakeSuccess(
		Data,
		Errors.Num() > 0
			? TEXT("Blueprint defaults partially applied")
			: TEXT("Blueprint defaults applied"));
}

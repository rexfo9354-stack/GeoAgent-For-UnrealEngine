#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "UDTEntityComponent.generated.h"

/** Web MODEL_HIGHLIGHT.highlightType fallback: ON / BLINK / CLEAR */
UENUM(BlueprintType)
enum class EUDTHighlightType : uint8
{
	Blink UMETA(DisplayName = "BLINK"),
	On UMETA(DisplayName = "ON"),
	Clear UMETA(DisplayName = "CLEAR")
};

/** Preset shader looks for MODEL_HIGHLIGHT (Details dropdown + Web shaderEffect) */
UENUM(BlueprintType)
enum class EUDTHighlightShaderEffect : uint8
{
	SolidFill UMETA(DisplayName = "Solid Fill"),
	EmissiveGlow UMETA(DisplayName = "Emissive Glow"),
	FresnelRim UMETA(DisplayName = "Fresnel Rim"),
	XRayGhost UMETA(DisplayName = "XRay Ghost"),
	Pulse UMETA(DisplayName = "Pulse")
};

UCLASS(ClassGroup = (UDT), meta = (BlueprintSpawnableComponent, DisplayName = "UDT Business Entity"))
class GAMEBASE_API UUDTEntityComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UUDTEntityComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	/** 业务 ID = Web targetId。FString 支持中文（如「主变高压侧隔离开关」） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UDT Identity", meta = (DisplayName = "EntityId (= Web targetId)"))
	FString EntityId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UDT Identity", meta = (DisplayName = "ElementType"))
	FString ElementType = TEXT("BUILDING");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UDT Identity", meta = (DisplayName = "AutoRegister"))
	bool bAutoRegister = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UDT View", meta = (DisplayName = "RegisterFlyTarget"))
	bool bRegisterAsFlyTarget = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UDT View", meta = (DisplayName = "FlyDistance", ClampMin = "50"))
	float DefaultFlyDistance = 1200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UDT View", meta = (DisplayName = "FlyToTag"))
	FName FlyToTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UDT Bookmark", meta = (DisplayName = "RegisterBookmark"))
	bool bRegisterAsBookmark = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UDT Bookmark", meta = (DisplayName = "BookmarkId (empty=EntityId)"))
	FName BookmarkId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UDT Select", meta = (DisplayName = "Selectable"))
	bool bSelectable = true;

	/**
	 * 鼠标左键点击选中并高亮（描边）。
	 * 默认否：全体模型点击不交互高亮；仅勾选为「是」的 Actor 才响应。
	 * 与 Highlightable（Web MODEL_HIGHLIGHT）独立。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UDT Highlight", meta = (DisplayName = "选中事件"))
	bool bSelectionEvent = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UDT Highlight", meta = (DisplayName = "Highlightable"))
	bool bHighlightable = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UDT Highlight", meta = (DisplayName = "EnableCustomDepth"))
	bool bEnableCustomDepth = true;

	/** Web omits highlightType -> use this (ON/BLINK/CLEAR) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UDT Highlight", meta = (DisplayName = "DefaultHighlightType"))
	EUDTHighlightType DefaultHighlightType = EUDTHighlightType::Blink;

	/** Preset shader: Solid Fill / Emissive Glow / Fresnel Rim / XRay Ghost / Pulse */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UDT Highlight", meta = (DisplayName = "ShaderEffect Preset"))
	EUDTHighlightShaderEffect DefaultShaderEffect = EUDTHighlightShaderEffect::EmissiveGlow;

	/** Web omits color -> use this */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UDT Highlight", meta = (DisplayName = "DefaultHighlightColor"))
	FLinearColor DefaultHighlightColor = FLinearColor::Red;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UDT Carrier", meta = (DisplayName = "IsCarrier"))
	bool bIsCarrier = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UDT Carrier", meta = (DisplayName = "CarrierType", EditCondition = "bIsCarrier"))
	FString CarrierType = TEXT("ROBOT");

	UFUNCTION(BlueprintCallable, Category = "UDT")
	void RegisterWithUDT();

	UFUNCTION(BlueprintCallable, Category = "UDT")
	void UnregisterFromUDT();

	UFUNCTION(BlueprintPure, Category = "UDT")
	FName GetEffectiveBookmarkId() const;

	UFUNCTION(BlueprintPure, Category = "UDT")
	FString GetDefaultHighlightTypeString() const;

	UFUNCTION(BlueprintPure, Category = "UDT")
	FString GetDefaultShaderEffectString() const;

	UFUNCTION(BlueprintPure, Category = "UDT")
	FString GetDefaultHighlightColorHex() const;

	/** 左键点击是否允许选中高亮（无组件或未勾选「选中事件」→ false） */
	UFUNCTION(BlueprintPure, Category = "UDT")
	static bool AllowsClickSelectionHighlight(const AActor* Actor);

	/**
	 * 从点击到的 Actor 向上查找（自身 → Owner → AttachParent）带「选中事件=是」的业务组件。
	 * 解决：组件挂在父蓝图上，射线却打到子 StaticMeshActor 的情况。
	 */
	UFUNCTION(BlueprintPure, Category = "UDT")
	static UUDTEntityComponent* FindSelectionEventComponent(const AActor* HitActor);

	static EUDTHighlightShaderEffect ParseShaderEffect(const FString& In);
	static FString ShaderEffectToString(EUDTHighlightShaderEffect Effect);

protected:
	void ApplyFlyToTagToOwner();
	void ApplyCustomDepthToOwner(bool bEnable);

	FName RegisteredEntityId;
	FName RegisteredBookmarkId;
};

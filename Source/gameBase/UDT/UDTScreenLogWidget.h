#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UDTScreenLogWidget.generated.h"

class UTextBlock;
class UBorder;
class UCanvasPanel;

/** UE 视口左上角 UDT 收发日志（随 Pixel Streaming 一并显示） */
UCLASS()
class GAMEBASE_API UUDTScreenLogWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

	UFUNCTION(BlueprintCallable, Category = "UDT|Debug")
	void PushLine(const FString& Prefix, const FString& Body, FLinearColor Color = FLinearColor::White);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UDT|Debug")
	int32 MaxLines = 18;

protected:
	void BuildUI();
	void RefreshText();

	UPROPERTY()
	TObjectPtr<UTextBlock> LogText;

	TArray<FString> Lines;
};

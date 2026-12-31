#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "POIActor.h"
#include "POIMarkerWidget.generated.h"

class SBorder;
class SBox;
class STextBlock;
class SImage;
class UTexture2D;

/**
 * POI 屏幕图标外观（纯 C++ Slate）
 * 距离缩放用 UMG RenderScale；外观更新禁止 ReleaseSlateResources（避免仍在控件树中时崩溃）。
 */
UCLASS()
class GAMEBASE_API UPOIMarkerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * 应用外观。结构变化时就地替换 RootHost 内容；文字/颜色就地更新。
	 * @return 是否替换了内部布局（预览 Host 一般无需因此重挂）
	 */
	bool ApplyAppearance(
		const FText& InTitle,
		UTexture2D* InIcon,
		FLinearColor InBgColor,
		FVector2D InIconSize,
		bool bInShowLabel,
		bool bInShowIcon,
		EPowerPOIStatus InStatus,
		const FPOIMarkerTextStyle& InTextStyle,
		bool bForceRebuild = false);

	/** 仅在预览已从面板卸下后调用；真正销毁 Slate */
	void InvalidateAppearanceSlate();

	void SetVisualScale(float InScale);
	float GetVisualScale() const { return VisualScale; }
	bool HasBuiltSlate() const { return GetCachedWidget().IsValid(); }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	TSharedRef<SWidget> BuildMarkerContent();
	void RebuildBrushFromIcon();
	void ApplyLiveVisuals();
	void ReplaceMarkerContent();
	bool NeedsSlateRebuild(
		UTexture2D* InIcon,
		FVector2D InIconSize,
		bool bInShowLabel,
		bool bInShowIcon,
		const FPOIMarkerTextStyle& InTextStyle) const;
	FLinearColor ResolveStatusTint() const;
	static FText ArrangeText(const FText& InText, EPOITextDirection Direction);
	static ETextJustify::Type ToJustify(EPOIHorizontalAlign Align);
	static EHorizontalAlignment ToHAlign(EPOIHorizontalAlign Align);
	static EVerticalAlignment ToVAlign(EPOIVerticalAlign Align);
	bool IsSubtitleVisible() const;
	void ApplyTextBlockStyles();

	FText Title = FText::FromString(TEXT("兴趣点"));
	TObjectPtr<UTexture2D> Icon = nullptr;
	FLinearColor BgColor = FLinearColor(0.15f, 0.75f, 1.f, 0.95f);
	FVector2D IconDrawSize = FVector2D(36.f, 36.f);
	bool bShowLabel = true;
	bool bShowIcon = true;
	EPowerPOIStatus Status = EPowerPOIStatus::Normal;
	FPOIMarkerTextStyle TextStyle;
	float VisualScale = 1.f;

	TSharedPtr<FSlateBrush> IconBrush;
	/** 稳定根节点：外观刷新只替换其 Content，绝不 Release 整棵 UMG Slate */
	TSharedPtr<SBox> RootHost;
	TSharedPtr<SBorder> RootBorder;
	TSharedPtr<STextBlock> TitleBlock;
	TSharedPtr<STextBlock> SubtitleBlock;
	TSharedPtr<SImage> IconImage;
};

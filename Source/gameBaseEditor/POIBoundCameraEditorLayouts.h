#pragma once

#include "CoreMinimal.h"

class APOIActor;
class IDetailCategoryBuilder;
class UPOIBoundCameraComponent;

namespace POIBoundCameraEditorLayouts
{
	bool IsVideoMarkerCategory(const FString& Category);

	UPOIBoundCameraComponent* ResolveBoundCameraForPOI(const APOIActor* POI);

	bool ShouldShowBoundCameraForPOIs(const TArray<TWeakObjectPtr<APOIActor>>& POIs);

	void GatherBoundCamerasForPOIs(
		const TArray<TWeakObjectPtr<APOIActor>>& POIs,
		TArray<UObject*>& OutCameraObjects);

	void AddBoundCameraProperties(
		IDetailCategoryBuilder& Category,
		const TArray<UObject*>& CameraObjects);

	UPOIBoundCameraComponent* AddBoundCameraToAssociatedModel(APOIActor* POI);

	/** Destroy UPOIBoundCameraComponent on AssociatedModel. Returns true if removed. */
	bool RemoveBoundCameraFromAssociatedModel(APOIActor* POI);

	/**
	 * 编辑器专用：选中关联模型（出 Gizmo），并将 Level Viewport
	 * 相机放到模型处、朝向绑定相机视锥方向。不影响 PIE。
	 */
	bool SelectAndLocateAssociatedModel(APOIActor* POI);
}

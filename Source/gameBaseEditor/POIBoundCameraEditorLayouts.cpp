#include "POIBoundCameraEditorLayouts.h"

#include "POIActor.h"
#include "POIBoundCameraComponent.h"
#include "Camera/CameraComponent.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Editor.h"
#include "LevelEditorViewport.h"
#include "ScopedTransaction.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace POIBoundCameraEditorLayouts
{
	bool IsVideoMarkerCategory(const FString& Category)
	{
		return Category.TrimStartAndEnd().Equals(TEXT("\u89c6\u9891"), ESearchCase::IgnoreCase);
	}

	UPOIBoundCameraComponent* ResolveBoundCameraForPOI(const APOIActor* POI)
	{
		if (!POI)
		{
			return nullptr;
		}

		AActor* Model = POI->GetAssociatedModel();
		if (!Model)
		{
			return nullptr;
		}

		return Model->FindComponentByClass<UPOIBoundCameraComponent>();
	}

	bool ShouldShowBoundCameraForPOIs(const TArray<TWeakObjectPtr<APOIActor>>& POIs)
	{
		if (POIs.Num() != 1)
		{
			return false;
		}
		const APOIActor* POI = POIs[0].Get();
		return POI && IsVideoMarkerCategory(POI->MarkerCategory);
	}

	void GatherBoundCamerasForPOIs(
		const TArray<TWeakObjectPtr<APOIActor>>& POIs,
		TArray<UObject*>& OutCameraObjects)
	{
		OutCameraObjects.Reset();
		TSet<UPOIBoundCameraComponent*> Seen;
		for (const TWeakObjectPtr<APOIActor>& Weak : POIs)
		{
			if (UPOIBoundCameraComponent* Cam = ResolveBoundCameraForPOI(Weak.Get()))
			{
				if (!Seen.Contains(Cam))
				{
					Seen.Add(Cam);
					OutCameraObjects.Add(Cam);
				}
			}
		}
	}

	static void AddExtProp(IDetailCategoryBuilder& Category, const TArray<UObject*>& Objects, FName PropName)
	{
		if (Objects.Num() == 0)
		{
			return;
		}
		Category.AddExternalObjectProperty(Objects, PropName);
	}

	void AddBoundCameraProperties(
		IDetailCategoryBuilder& Category,
		const TArray<UObject*>& CameraObjects)
	{
		if (CameraObjects.Num() == 0)
		{
			return;
		}

		Category.AddCustomRow(FText::FromString(TEXT("\u4e91\u53f0\u81ea\u68c0")))
			.NameContent()
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("\u4e91\u53f0\u81ea\u68c0")))
			]
			.ValueContent()
			.MaxDesiredWidth(320.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(SButton)
					.Text(FText::FromString(TEXT("\u4e00\u952e\u81ea\u68c0")))
					.ToolTipText(FText::FromString(TEXT("\u504f\u822a\u626b\u6ee1\u884c\u7a0b \u2192 \u4fef\u4ef0\u4e24\u7aef \u2192 \u56de\u5230\u51fa\u5382\u4f4d\uff08\u4e0d\u6539 Actor \u4e16\u754c\u53d8\u6362\uff09")))
					.OnClicked_Lambda([CameraObjects]()
					{
						for (UObject* Obj : CameraObjects)
						{
							if (UPOIBoundCameraComponent* Cam = Cast<UPOIBoundCameraComponent>(Obj))
							{
								Cam->StartEditorSelfCheck();
							}
						}
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SButton)
					.Text(FText::FromString(TEXT("\u505c\u6b62\u5e76\u5f52\u4f4d")))
					.ToolTipText(FText::FromString(TEXT("\u7acb\u5373\u505c\u6b62\u81ea\u68c0\u5e76\u56de\u5230\u51fa\u5382\u4fef\u4ef0/\u504f\u822a")))
					.OnClicked_Lambda([CameraObjects]()
					{
						for (UObject* Obj : CameraObjects)
						{
							if (UPOIBoundCameraComponent* Cam = Cast<UPOIBoundCameraComponent>(Obj))
							{
								Cam->StopEditorSelfCheck();
							}
						}
						return FReply::Handled();
					})
				]
			];

		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, DeviceKind));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, DeviceDisplayName));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, bDeviceOnline));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, GimbalPitch));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, GimbalYaw));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, ZoomMaxFactor));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, ActivePresetIndex));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, Presets));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, bEnableWatch));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, WatchPresetIndex));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, WatchIdleSeconds));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, PanTiltSpeedDeg));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, ZoomNudgeSpeed));

		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, bShowCameraFrustum));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, CameraPayload));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, CameraZoomAlpha));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, CustomCameraDFOV));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, GimbalPitchMin));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, GimbalPitchMax));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, GimbalYawMin));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, GimbalYawMax));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, FactoryHomePitch));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, FactoryHomeYaw));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, SelfCheckYawSpeedDeg));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, SelfCheckPitchSpeedDeg));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, bSyncPayloadFovToCamera));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, bAutoZoomByTargetDistance));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, AutoZoomSubjectSizeCm));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, AutoZoomFillRatio));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, AutoZoomSpeed));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, AutoZoomFrustumOvershoot));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, bExtendFrustumToTarget));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, CameraFrustumLength));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, CameraFrustumNearDistance));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, CameraFrustumColor));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, CameraFrustumThickness));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, bShowCameraFrustumFaces));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, CameraFrustumFaceColor));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, CameraFrustumFaceOpacity));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, bShowFrustumFaceTop));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, bShowFrustumFaceBottom));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, bShowFrustumFaceLeft));
		AddExtProp(Category, CameraObjects, GET_MEMBER_NAME_CHECKED(UPOIBoundCameraComponent, bShowFrustumFaceRight));
	}

	UPOIBoundCameraComponent* AddBoundCameraToAssociatedModel(APOIActor* POI)
	{
		if (!POI)
		{
			return nullptr;
		}

		AActor* Model = POI->GetAssociatedModel();
		if (!Model)
		{
			return nullptr;
		}

		if (UPOIBoundCameraComponent* Existing = Model->FindComponentByClass<UPOIBoundCameraComponent>())
		{
			return Existing;
		}

		const FScopedTransaction Transaction(NSLOCTEXT("POIBoundCameraEditor", "AddBoundCamera", "Add POI Bound Camera"));
		Model->Modify();

		UPOIBoundCameraComponent* Comp = NewObject<UPOIBoundCameraComponent>(
			Model,
			UPOIBoundCameraComponent::StaticClass(),
			TEXT("POIBoundCamera"),
			RF_Transactional);
		if (!Comp)
		{
			return nullptr;
		}

		Model->AddInstanceComponent(Comp);
		Comp->RegisterComponent();
		Model->MarkPackageDirty();
		return Comp;
	}

	bool RemoveBoundCameraFromAssociatedModel(APOIActor* POI)
	{
		UPOIBoundCameraComponent* Comp = ResolveBoundCameraForPOI(POI);
		if (!Comp)
		{
			return false;
		}

		AActor* Model = POI->GetAssociatedModel();
		if (!Model)
		{
			return false;
		}

		const FScopedTransaction Transaction(NSLOCTEXT("POIBoundCameraEditor", "RemoveBoundCamera", "Remove POI Bound Camera"));
		Model->Modify();
		Comp->DestroyComponent();
		Model->MarkPackageDirty();
		return true;
	}

	bool SelectAndLocateAssociatedModel(APOIActor* POI)
	{
		if (!POI || !GEditor)
		{
			return false;
		}

		AActor* Model = POI->GetAssociatedModel();
		if (!IsValid(Model))
		{
			return false;
		}

		// 1) 编辑器选中关联模型 → 出现 Transform Gizmo
		GEditor->SelectNone(/*bNoteSelectionChange*/ true, /*bDeselectBSPSurfs*/ true);
		GEditor->SelectActor(Model, /*bInSelected*/ true, /*bNotify*/ true, /*bSelectEvenIfHidden*/ true);

		// 2) 视口位置 / 朝向：优先绑定相机视锥
		FVector FocusLoc = Model->GetActorLocation();
		FRotator ViewRot = Model->GetActorRotation();
		if (UPOIBoundCameraComponent* BoundCam = Model->FindComponentByClass<UPOIBoundCameraComponent>())
		{
			ViewRot = BoundCam->GetEffectiveViewRotator();
			if (const UCameraComponent* OwnerCam = BoundCam->FindOwnerCamera())
			{
				FocusLoc = OwnerCam->GetComponentLocation();
			}
			else
			{
				FocusLoc = Model->GetActorLocation();
			}
		}

		// 沿视锥反向退后，避免相机落在模型内部
		constexpr float PullBackCm = 600.f;
		const FVector ViewLoc = FocusLoc - ViewRot.Vector() * PullBackCm;

		if (GCurrentLevelEditingViewportClient)
		{
			GCurrentLevelEditingViewportClient->SetViewLocation(ViewLoc);
			GCurrentLevelEditingViewportClient->SetViewRotation(ViewRot);
			GCurrentLevelEditingViewportClient->Invalidate();
		}

		return true;
	}

}

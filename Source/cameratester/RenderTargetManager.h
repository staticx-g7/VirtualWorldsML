#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Camera/CameraComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "MediaOutput.h"
#include "MediaCapture.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "UObject/SavePackage.h"
#include "Engine/Engine.h"
#include "Editor.h"
#include "FileHelpers.h"
#include "ObjectTools.h"
#endif

#include "RenderTargetManager.generated.h"

UCLASS(BlueprintType, Blueprintable)
class CAMERATESTER_API ARenderTargetManager : public AActor
{
    GENERATED_BODY()

public:
    ARenderTargetManager();
    virtual ~ARenderTargetManager();

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    // Detection Settings
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Detection")
    TSubclassOf<AActor> TargetActorClass;

    // Render Target Settings
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Render Targets")
    int32 RenderTargetWidth = 512;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Render Targets")
    int32 RenderTargetHeight = 512;

    // ML Buffer Options
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ML Buffers")
    bool bCreateRGBBuffer = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ML Buffers")
    bool bCreateDepthBuffer = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ML Buffers")
    bool bCreateNormalBuffer = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ML Buffers")
    bool bCreateSegmentationBuffer = true;

    // Force Update Options
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Update Settings")
    bool bForceFrameUpdates = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Update Settings")
    float UpdateFrequency = 0.0f;

    // NDI Settings
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NDI Settings")
    bool bEnableNDIOutput = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NDI Settings")
    FString NDISourceBaseName = TEXT("UE_Camera");

    // Store render targets by type
    UPROPERTY(BlueprintReadOnly, Category = "ML Buffers")
    TArray<UTextureRenderTarget2D*> RGBRenderTargets;

    UPROPERTY(BlueprintReadOnly, Category = "ML Buffers")
    TArray<UTextureRenderTarget2D*> DepthRenderTargets;

    UPROPERTY(BlueprintReadOnly, Category = "ML Buffers")
    TArray<UTextureRenderTarget2D*> NormalRenderTargets;

    UPROPERTY(BlueprintReadOnly, Category = "ML Buffers")
    TArray<UTextureRenderTarget2D*> SegmentationRenderTargets;

    // Store NDI outputs and captures
#if WITH_EDITORONLY_DATA
    UPROPERTY(BlueprintReadOnly, Category = "NDI Output")
    TArray<UMediaOutput*> NDIOutputs;

    UPROPERTY(BlueprintReadOnly, Category = "NDI Output")
    TArray<UMediaCapture*> NDICaptures;
#endif

    // Timer for updates
    FTimerHandle UpdateTimer;

    // NDI to Render Target mapping
    TArray<UTextureRenderTarget2D*> NDIToRenderTargetMapping;

public:
    // Detection Functions
    UFUNCTION(BlueprintCallable, Category = "Detection")
    void DetectAndCreateRenderTargets();

    UFUNCTION(BlueprintCallable, Category = "Detection")
    TArray<AActor*> GetAllInstancesOfTargetActor();

    // Update Functions
    UFUNCTION(BlueprintCallable, Category = "Updates")
    void ForceUpdateAllRenderTargets();

    UFUNCTION(BlueprintCallable, Category = "Updates")
    void StartPeriodicUpdates();

    UFUNCTION(BlueprintCallable, Category = "Updates")
    void StopPeriodicUpdates();

    UFUNCTION(BlueprintCallable, Category = "Updates")
    void ConfigureCaptureSettings();

    // NDI Functions
    UFUNCTION(BlueprintCallable, Category = "NDI")
    void CreateNDIOutputsForAllBuffers();

    UFUNCTION(BlueprintCallable, Category = "NDI")
    void StartNDIStreaming();

    UFUNCTION(BlueprintCallable, Category = "NDI")
    void StopNDIStreaming();

    UFUNCTION(BlueprintCallable, Category = "NDI")
    void CleanupNDIAssets();

#if WITH_EDITOR
    // Editor Tools
    UFUNCTION(CallInEditor, Category = "Editor Tools")
    void CreatePersistentCameraRenderTargets();

    UFUNCTION(CallInEditor, Category = "Editor Tools") 
    void ConfigureAllSceneCaptureSettings();

    UFUNCTION(CallInEditor, Category = "Editor Tools")
    void CreateAndStartNDI();

    UFUNCTION(CallInEditor, Category = "Editor Tools")
    void StopAndCleanupNDI();

private:
    // Asset Creation Functions
    UTextureRenderTarget2D* CreateRenderTargetAsset(const FString& AssetName, ETextureRenderTargetFormat Format);
    UMediaOutput* CreateNDIOutputForRenderTarget(UTextureRenderTarget2D* RenderTarget, const FString& StreamName);
    
    // Component Assignment Functions
    void AssignRenderTargetsToSpecificComponents(AActor* Camera, int32 CameraIndex);
    USceneCaptureComponent2D* FindSceneCaptureByName(const TArray<USceneCaptureComponent2D*>& Components, const FString& SearchTerm);
    
    // Asset Management
    void DeleteAssetsByPath(const FString& AssetFolderPath);  // 🔧 FIXED: Renamed parameter
    void DeleteNDIAssets();
    void DeleteRenderTargetAssets();

    // Editor event binding
    FDelegateHandle EndPlayDelegate;
    void OnEditorEndPlay(bool bIsSimulating);  // 🔧 FIXED: Added bool parameter
#endif

private:
    // Core Functions
    void UpdateRenderTargets();
    void SetupSceneCaptureComponent(USceneCaptureComponent2D* SceneCapture, ESceneCaptureSource CaptureSource);
    void SynchronizeSceneCaptureTransform(USceneCaptureComponent2D* SceneCapture, AActor* Camera);
    void CleanupOnDestroy();
};

#include "RenderTargetManager.h"
#include "Engine/World.h"
#include "TimerManager.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "UObject/SavePackage.h"
#include "Engine/Engine.h"
#include "Editor.h"
#include "FileHelpers.h"
#include "ObjectTools.h"
#endif

ARenderTargetManager::ARenderTargetManager()
{
    PrimaryActorTick.bCanEverTick = false;
    RenderTargetWidth = 512;
    RenderTargetHeight = 512;
    bForceFrameUpdates = true;
    UpdateFrequency = 0.0f;
    bEnableNDIOutput = true;
    NDISourceBaseName = TEXT("UE_Camera");

#if WITH_EDITOR
    // 🔧 FIXED: Bind to editor end play event with correct signature
    if (GEditor)
    {
        EndPlayDelegate = FEditorDelegates::EndPIE.AddUObject(this, &ARenderTargetManager::OnEditorEndPlay);
    }
#endif
}

ARenderTargetManager::~ARenderTargetManager()
{
#if WITH_EDITOR
    if (EndPlayDelegate.IsValid() && GEditor)
    {
        FEditorDelegates::EndPIE.Remove(EndPlayDelegate);
    }
#endif
    CleanupOnDestroy();
}

void ARenderTargetManager::BeginPlay()
{
    Super::BeginPlay();
    
    FTimerHandle InitTimer;
    if (GetWorld())
    {
        GetWorld()->GetTimerManager().SetTimer(InitTimer, this, &ARenderTargetManager::DetectAndCreateRenderTargets, 5.0f, false);
        
        if (bForceFrameUpdates && UpdateFrequency > 0.0f)
        {
            StartPeriodicUpdates();
        }
    }
}

void ARenderTargetManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    StopNDIStreaming();
    CleanupOnDestroy();
    Super::EndPlay(EndPlayReason);
}

void ARenderTargetManager::DetectAndCreateRenderTargets()
{
    UE_LOG(LogTemp, Warning, TEXT("=== RenderTargetManager: Starting dynamic detection ==="));
    
    if (!IsValid(this) || !GetWorld() || !TargetActorClass)
    {
        UE_LOG(LogTemp, Error, TEXT("Invalid prerequisites for render target detection."));
        return;
    }

    TArray<AActor*> FoundActors = GetAllInstancesOfTargetActor();
    UE_LOG(LogTemp, Warning, TEXT("Found %d camera actors"), FoundActors.Num());
    
    for (int32 i = 0; i < FoundActors.Num(); i++)
    {
        AActor* Camera = FoundActors[i];
        if (!IsValid(Camera))
            continue;

        TArray<USceneCaptureComponent2D*> SceneCaptures;
        Camera->GetComponents<USceneCaptureComponent2D>(SceneCaptures);
        
        UE_LOG(LogTemp, Warning, TEXT("Camera %d (%s) has %d SceneCaptureComponent2D components"), 
               i + 1, *Camera->GetName(), SceneCaptures.Num());
        
        for (USceneCaptureComponent2D* SceneCapture : SceneCaptures)
        {
            if (IsValid(SceneCapture))
            {
                SynchronizeSceneCaptureTransform(SceneCapture, Camera);
                SetupSceneCaptureComponent(SceneCapture, ESceneCaptureSource::SCS_FinalColorLDR);
            }
        }
    }

    ConfigureCaptureSettings();
    UE_LOG(LogTemp, Warning, TEXT("=== Detection and configuration complete ==="));
}

TArray<AActor*> ARenderTargetManager::GetAllInstancesOfTargetActor()
{
    TArray<AActor*> FoundActors;
    if (GetWorld() && TargetActorClass)
    {
        UGameplayStatics::GetAllActorsOfClass(GetWorld(), TargetActorClass, FoundActors);
    }
    return FoundActors;
}

void ARenderTargetManager::ForceUpdateAllRenderTargets()
{
    TArray<AActor*> Cameras = GetAllInstancesOfTargetActor();
    int32 UpdateCount = 0;
    
    for (AActor* Camera : Cameras)
    {
        if (!IsValid(Camera))
            continue;

        TArray<USceneCaptureComponent2D*> SceneCaptures;
        Camera->GetComponents<USceneCaptureComponent2D>(SceneCaptures);
        
        for (USceneCaptureComponent2D* SceneCap : SceneCaptures)
        {
            if (IsValid(SceneCap) && IsValid(SceneCap->TextureTarget))
            {
                SynchronizeSceneCaptureTransform(SceneCap, Camera);
                
                if (!SceneCap->bCaptureEveryFrame)
                {
                    SceneCap->CaptureScene();
                    UpdateCount++;
                }
            }
        }
    }
    
    UE_LOG(LogTemp, Log, TEXT("Force updated %d scene capture components"), UpdateCount);
}

void ARenderTargetManager::StartPeriodicUpdates()
{
    if (GetWorld() && UpdateFrequency > 0.0f)
    {
        GetWorld()->GetTimerManager().SetTimer(UpdateTimer, this, &ARenderTargetManager::UpdateRenderTargets, UpdateFrequency, true);
        UE_LOG(LogTemp, Log, TEXT("Started periodic render target updates every %.2f seconds"), UpdateFrequency);
    }
}

void ARenderTargetManager::StopPeriodicUpdates()
{
    if (GetWorld() && UpdateTimer.IsValid())
    {
        GetWorld()->GetTimerManager().ClearTimer(UpdateTimer);
        UE_LOG(LogTemp, Log, TEXT("Stopped periodic render target updates"));
    }
}

void ARenderTargetManager::ConfigureCaptureSettings()
{
    TArray<AActor*> Cameras = GetAllInstancesOfTargetActor();
    
    for (AActor* Camera : Cameras)
    {
        if (!IsValid(Camera))
            continue;

        TArray<USceneCaptureComponent2D*> SceneCaptures;
        Camera->GetComponents<USceneCaptureComponent2D>(SceneCaptures);
        
        for (USceneCaptureComponent2D* SceneCap : SceneCaptures)
        {
            if (IsValid(SceneCap))
            {
                SceneCap->bCaptureEveryFrame = bForceFrameUpdates;
                SceneCap->bCaptureOnMovement = true;
                SceneCap->SetActive(true);
                SceneCap->MaxViewDistanceOverride = 100000.0f;
                SceneCap->LODDistanceFactor = 1.0f;
                
                SynchronizeSceneCaptureTransform(SceneCap, Camera);
            }
        }
    }
    
    UE_LOG(LogTemp, Log, TEXT("Configured capture settings: CaptureEveryFrame=%s"), 
           bForceFrameUpdates ? TEXT("True") : TEXT("False"));
}

void ARenderTargetManager::UpdateRenderTargets()
{
    ForceUpdateAllRenderTargets();
}

void ARenderTargetManager::SetupSceneCaptureComponent(USceneCaptureComponent2D* SceneCapture, ESceneCaptureSource CaptureSource)
{
    if (!IsValid(SceneCapture))
        return;

    SceneCapture->CaptureSource = CaptureSource;
    SceneCapture->bCaptureEveryFrame = bForceFrameUpdates;
    SceneCapture->bCaptureOnMovement = true;
    SceneCapture->SetActive(true);
    SceneCapture->MaxViewDistanceOverride = 100000.0f;
    SceneCapture->LODDistanceFactor = 1.0f;
}

void ARenderTargetManager::SynchronizeSceneCaptureTransform(USceneCaptureComponent2D* SceneCapture, AActor* Camera)
{
    if (!IsValid(SceneCapture) || !IsValid(Camera))
        return;
    
    SceneCapture->SetWorldLocationAndRotation(
        Camera->GetActorLocation(), 
        Camera->GetActorRotation()
    );
    
    if (UCameraComponent* CameraComp = Camera->FindComponentByClass<UCameraComponent>())
    {
        SceneCapture->FOVAngle = CameraComp->FieldOfView;
    }
}

void ARenderTargetManager::CreateNDIOutputsForAllBuffers()
{
#if WITH_EDITORONLY_DATA
    UE_LOG(LogTemp, Warning, TEXT("Creating NDI outputs for all render target buffers..."));
    
    // Stop existing streams and clear arrays
    StopNDIStreaming();
    NDIOutputs.Empty();
    NDIToRenderTargetMapping.Empty();

    // Create NDI outputs for RGB buffers
    for (int32 i = 0; i < RGBRenderTargets.Num(); i++)
    {
        FString StreamName = FString::Printf(TEXT("%s_RGB_%d"), *NDISourceBaseName, i + 1);
        UMediaOutput* NDIOutput = CreateNDIOutputForRenderTarget(RGBRenderTargets[i], StreamName);
        if (NDIOutput)
        {
            NDIOutputs.Add(NDIOutput);
            NDIToRenderTargetMapping.Add(RGBRenderTargets[i]);
        }
    }

    // Create NDI outputs for Depth buffers
    for (int32 i = 0; i < DepthRenderTargets.Num(); i++)
    {
        FString StreamName = FString::Printf(TEXT("%s_Depth_%d"), *NDISourceBaseName, i + 1);
        UMediaOutput* NDIOutput = CreateNDIOutputForRenderTarget(DepthRenderTargets[i], StreamName);
        if (NDIOutput)
        {
            NDIOutputs.Add(NDIOutput);
            NDIToRenderTargetMapping.Add(DepthRenderTargets[i]);
        }
    }

    // Create NDI outputs for Normal buffers
    for (int32 i = 0; i < NormalRenderTargets.Num(); i++)
    {
        FString StreamName = FString::Printf(TEXT("%s_Normal_%d"), *NDISourceBaseName, i + 1);
        UMediaOutput* NDIOutput = CreateNDIOutputForRenderTarget(NormalRenderTargets[i], StreamName);
        if (NDIOutput)
        {
            NDIOutputs.Add(NDIOutput);
            NDIToRenderTargetMapping.Add(NormalRenderTargets[i]);
        }
    }

    // Create NDI outputs for Segmentation buffers
    for (int32 i = 0; i < SegmentationRenderTargets.Num(); i++)
    {
        FString StreamName = FString::Printf(TEXT("%s_Segmentation_%d"), *NDISourceBaseName, i + 1);
        UMediaOutput* NDIOutput = CreateNDIOutputForRenderTarget(SegmentationRenderTargets[i], StreamName);
        if (NDIOutput)
        {
            NDIOutputs.Add(NDIOutput);
            NDIToRenderTargetMapping.Add(SegmentationRenderTargets[i]);
        }
    }

    UE_LOG(LogTemp, Warning, TEXT("Created %d NDI output streams with unique render target mapping"), NDIOutputs.Num());
#else
    UE_LOG(LogTemp, Warning, TEXT("NDI output creation only available in editor builds"));
#endif
}

void ARenderTargetManager::StartNDIStreaming()
{
#if WITH_EDITORONLY_DATA
    UE_LOG(LogTemp, Warning, TEXT("Starting NDI streaming from render targets..."));
    
    // Stop existing captures first
    StopNDIStreaming();
    
    int32 SuccessfulStreams = 0;
    int32 FailedStreams = 0;
    
    for (int32 i = 0; i < NDIOutputs.Num(); i++)
    {
        UMediaOutput* Output = NDIOutputs[i];
        if (!IsValid(Output) || !NDIToRenderTargetMapping.IsValidIndex(i))
            continue;

        UMediaCapture* Capture = Output->CreateMediaCapture();
        if (IsValid(Capture))
        {
            NDICaptures.Add(Capture);
            
            UTextureRenderTarget2D* TargetRT = NDIToRenderTargetMapping[i];
            
            if (IsValid(TargetRT))
            {
                // 🚀 KEY FIX: Use CaptureTextureRenderTarget2D for specific render targets
                FMediaCaptureOptions CaptureOptions;
                bool bStarted = Capture->CaptureTextureRenderTarget2D(TargetRT, CaptureOptions);
                
                if (bStarted)
                {
                    SuccessfulStreams++;
                    UE_LOG(LogTemp, Log, TEXT("✓ Started NDI stream %d from render target: %s"), 
                           i + 1, *TargetRT->GetName());
                }
                else
                {
                    FailedStreams++;
                    UE_LOG(LogTemp, Warning, TEXT("✗ Failed to start NDI stream %d from render target: %s"), 
                           i + 1, *TargetRT->GetName());
                }
            }
            else
            {
                FailedStreams++;
                UE_LOG(LogTemp, Error, TEXT("✗ Invalid render target for NDI output %d"), i + 1);
            }
        }
        else
        {
            FailedStreams++;
            UE_LOG(LogTemp, Error, TEXT("✗ Failed to create media capture for NDI output %d"), i + 1);
        }
    }
    
    UE_LOG(LogTemp, Warning, TEXT("NDI Streaming Results: %d successful, %d failed"), SuccessfulStreams, FailedStreams);
#endif
}

void ARenderTargetManager::StopNDIStreaming()
{
#if WITH_EDITORONLY_DATA
    UE_LOG(LogTemp, Warning, TEXT("Stopping all NDI streams..."));
    
    for (UMediaCapture* Capture : NDICaptures)
    {
        if (IsValid(Capture))
        {
            Capture->StopCapture(false);
            UE_LOG(LogTemp, Log, TEXT("Stopped NDI stream"));
        }
    }
    
    NDICaptures.Empty();
    UE_LOG(LogTemp, Log, TEXT("All NDI streams stopped and cleared"));
#endif
}

void ARenderTargetManager::CleanupNDIAssets()
{
#if WITH_EDITOR
    UE_LOG(LogTemp, Warning, TEXT("Cleaning up NDI assets..."));
    
    // Stop streaming first
    StopNDIStreaming();
    
    // Delete NDI assets from content browser
    DeleteNDIAssets();
    
    // Clear arrays
    NDIOutputs.Empty();
    NDIToRenderTargetMapping.Empty();
    
    UE_LOG(LogTemp, Warning, TEXT("NDI assets cleanup complete"));
#endif
}

void ARenderTargetManager::CleanupOnDestroy()
{
    StopPeriodicUpdates();
    StopNDIStreaming();
    
#if WITH_EDITOR
    // Clean up assets when stopping play in editor
    CleanupNDIAssets();
#endif
}

#if WITH_EDITOR
void ARenderTargetManager::CreatePersistentCameraRenderTargets()
{
    UE_LOG(LogTemp, Warning, TEXT("=== Creating persistent camera render targets ==="));
    
    FString OutputFolder = TEXT("/Game/RenderTargets");
    IFileManager::Get().MakeDirectory(*(FPaths::ProjectContentDir() + "RenderTargets"), true);

    // Clear existing arrays
    RGBRenderTargets.Empty();
    DepthRenderTargets.Empty();
    NormalRenderTargets.Empty();
    SegmentationRenderTargets.Empty();

    TArray<AActor*> Cameras = GetAllInstancesOfTargetActor();
    
    for (int32 i = 0; i < Cameras.Num(); ++i)
    {
        AActor* Camera = Cameras[i];
        if (!IsValid(Camera))
            continue;

        TArray<USceneCaptureComponent2D*> SceneCaptures;
        Camera->GetComponents<USceneCaptureComponent2D>(SceneCaptures);
        UE_LOG(LogTemp, Warning, TEXT("Camera %d has %d SceneCaptureComponent2D components"), i + 1, SceneCaptures.Num());

        AssignRenderTargetsToSpecificComponents(Camera, i);
    }

    // Create NDI outputs if enabled
    if (bEnableNDIOutput)
    {
        CreateNDIOutputsForAllBuffers();
    }

    ConfigureAllSceneCaptureSettings();
    
    UE_LOG(LogTemp, Warning, TEXT("=== ML Render Target Creation Complete ==="));
    UE_LOG(LogTemp, Warning, TEXT("Created %d RGB, %d Depth, %d Normal, %d Segmentation render targets"),
           RGBRenderTargets.Num(), DepthRenderTargets.Num(), NormalRenderTargets.Num(), SegmentationRenderTargets.Num());
}

void ARenderTargetManager::AssignRenderTargetsToSpecificComponents(AActor* Camera, int32 CameraIndex)
{
    TArray<USceneCaptureComponent2D*> AllCaptures;
    Camera->GetComponents<USceneCaptureComponent2D>(AllCaptures);

    // Find components by name
    USceneCaptureComponent2D* RGBComponent = FindSceneCaptureByName(AllCaptures, TEXT("RGB"));
    USceneCaptureComponent2D* DepthComponent = FindSceneCaptureByName(AllCaptures, TEXT("Depth"));
    USceneCaptureComponent2D* NormalComponent = FindSceneCaptureByName(AllCaptures, TEXT("Normal"));
    USceneCaptureComponent2D* SegmentationComponent = FindSceneCaptureByName(AllCaptures, TEXT("Segmentation"));

    // Fallback to array index if names don't match exactly
    if (AllCaptures.Num() >= 4)
    {
        if (!RGBComponent) RGBComponent = AllCaptures[0];
        if (!DepthComponent) DepthComponent = AllCaptures[1];
        if (!NormalComponent) NormalComponent = AllCaptures[2];
        if (!SegmentationComponent) SegmentationComponent = AllCaptures[3];
    }

    // Create and assign RGB render target
    if (bCreateRGBBuffer && RGBComponent)
    {
        UTextureRenderTarget2D* RGBRT = CreateRenderTargetAsset(
            FString::Printf(TEXT("RT_RGB_Camera_%d"), CameraIndex + 1),
            RTF_RGBA8
        );
        
        RGBComponent->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
        RGBComponent->TextureTarget = RGBRT;
        SynchronizeSceneCaptureTransform(RGBComponent, Camera);
        SetupSceneCaptureComponent(RGBComponent, ESceneCaptureSource::SCS_FinalColorLDR);
        RGBRenderTargets.Add(RGBRT);
        
        UE_LOG(LogTemp, Log, TEXT("✓ Assigned RGB render target to %s"), *RGBComponent->GetName());
    }

    // Create and assign Depth render target
    if (bCreateDepthBuffer && DepthComponent)
    {
        UTextureRenderTarget2D* DepthRT = CreateRenderTargetAsset(
            FString::Printf(TEXT("RT_Depth_Camera_%d"), CameraIndex + 1),
            RTF_R32f
        );
        
        DepthComponent->CaptureSource = ESceneCaptureSource::SCS_SceneDepth;
        DepthComponent->TextureTarget = DepthRT;
        SynchronizeSceneCaptureTransform(DepthComponent, Camera);
        SetupSceneCaptureComponent(DepthComponent, ESceneCaptureSource::SCS_SceneDepth);
        DepthRenderTargets.Add(DepthRT);
        
        UE_LOG(LogTemp, Log, TEXT("✓ Assigned Depth render target to %s"), *DepthComponent->GetName());
    }

    // Create and assign Normal render target
    if (bCreateNormalBuffer && NormalComponent)
    {
        UTextureRenderTarget2D* NormalRT = CreateRenderTargetAsset(
            FString::Printf(TEXT("RT_Normal_Camera_%d"), CameraIndex + 1),
            RTF_RGBA8
        );
        
        NormalComponent->CaptureSource = ESceneCaptureSource::SCS_Normal;
        NormalComponent->TextureTarget = NormalRT;
        SynchronizeSceneCaptureTransform(NormalComponent, Camera);
        SetupSceneCaptureComponent(NormalComponent, ESceneCaptureSource::SCS_Normal);
        NormalRenderTargets.Add(NormalRT);
        
        UE_LOG(LogTemp, Log, TEXT("✓ Assigned Normal render target to %s"), *NormalComponent->GetName());
    }

    // Create and assign Segmentation render target
    if (bCreateSegmentationBuffer && SegmentationComponent)
    {
        UTextureRenderTarget2D* SegmentationRT = CreateRenderTargetAsset(
            FString::Printf(TEXT("RT_Segmentation_Camera_%d"), CameraIndex + 1),
            RTF_RGBA8
        );
        
        SegmentationComponent->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
        SegmentationComponent->TextureTarget = SegmentationRT;
        SynchronizeSceneCaptureTransform(SegmentationComponent, Camera);
        SetupSceneCaptureComponent(SegmentationComponent, ESceneCaptureSource::SCS_FinalColorLDR);
        SegmentationRenderTargets.Add(SegmentationRT);
        
        UE_LOG(LogTemp, Log, TEXT("✓ Assigned Segmentation render target to %s"), *SegmentationComponent->GetName());
    }
}

USceneCaptureComponent2D* ARenderTargetManager::FindSceneCaptureByName(const TArray<USceneCaptureComponent2D*>& Components, const FString& SearchTerm)
{
    for (USceneCaptureComponent2D* Component : Components)
    {
        if (Component && Component->GetName().Contains(SearchTerm))
        {
            return Component;
        }
    }
    return nullptr;
}

void ARenderTargetManager::ConfigureAllSceneCaptureSettings()
{
    ConfigureCaptureSettings();
    
    FTimerHandle ForceUpdateTimer;
    if (GetWorld())
    {
        GetWorld()->GetTimerManager().SetTimer(ForceUpdateTimer, this, &ARenderTargetManager::ForceUpdateAllRenderTargets, 1.0f, false);
    }

    UE_LOG(LogTemp, Log, TEXT("Configured all Scene Capture settings for live updates"));
}

void ARenderTargetManager::CreateAndStartNDI()
{
    CreateNDIOutputsForAllBuffers();
    StartNDIStreaming();
}

void ARenderTargetManager::StopAndCleanupNDI()
{
    CleanupNDIAssets();
}

UTextureRenderTarget2D* ARenderTargetManager::CreateRenderTargetAsset(const FString& AssetName, ETextureRenderTargetFormat Format)
{
    FString PackageName = TEXT("/Game/RenderTargets/") + AssetName;
    UPackage* Package = CreatePackage(*PackageName);
    Package->FullyLoad();

    UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>(
        Package, *AssetName, RF_Public | RF_Standalone
    );
    
    RT->RenderTargetFormat = Format;
    RT->InitAutoFormat(RenderTargetWidth, RenderTargetHeight);
    RT->UpdateResourceImmediate(true);

    FAssetRegistryModule::AssetCreated(RT);
    Package->MarkPackageDirty();

    FString PackageFileName = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
    FSavePackageArgs SaveArgs;
    SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
    SaveArgs.SaveFlags = SAVE_None;
    UPackage::SavePackage(Package, RT, *PackageFileName, SaveArgs);

    return RT;
}

UMediaOutput* ARenderTargetManager::CreateNDIOutputForRenderTarget(UTextureRenderTarget2D* RenderTarget, const FString& StreamName)
{
    if (!IsValid(RenderTarget))
        return nullptr;

    // Create unique package name with timestamp to avoid conflicts
    int32 UniqueID = FMath::Rand();
    FString PackageName = FString::Printf(TEXT("/Game/NDI/NDI_%s_%d"), *StreamName, UniqueID);
    UPackage* Package = CreatePackage(*PackageName);

    // 🔧 FIXED: Correct StaticLoadClass template parameters for UE5
   UClass* NDIOutputClass = StaticLoadClass(UMediaOutput::StaticClass(), nullptr, TEXT("/Script/NdiMedia.NdiMediaOutput"));
   if (!NDIOutputClass)
   {
       // Alternative class names
       NDIOutputClass = StaticLoadClass(UMediaOutput::StaticClass(), nullptr, TEXT("/Script/NdiMedia.NDIIOMediaOutput"));
       if (!NDIOutputClass)
       {
           UE_LOG(LogTemp, Warning, TEXT("NDI Media Output class not found. Make sure NDI plugin is properly installed and enabled."));
           return nullptr;
       }
   }

    FString UniqueAssetName = FString::Printf(TEXT("NDI_%s_%d"), *StreamName, UniqueID);
    UMediaOutput* NDIOutput = NewObject<UMediaOutput>(Package, NDIOutputClass, *UniqueAssetName, RF_Public | RF_Standalone);
    
    if (NDIOutput)
    {
        // Try to set NDI source name using UE5 reflection system
        if (FProperty* SourceNameProperty = NDIOutputClass->FindPropertyByName(TEXT("SourceName")))
        {
            if (FStrProperty* StringProperty = CastField<FStrProperty>(SourceNameProperty))
            {
                StringProperty->SetPropertyValue_InContainer(NDIOutput, StreamName);
                UE_LOG(LogTemp, Log, TEXT("Set NDI SourceName to: %s"), *StreamName);
            }
        }
        else if (FProperty* StreamNameProperty = NDIOutputClass->FindPropertyByName(TEXT("StreamName")))
        {
            if (FStrProperty* StringProperty = CastField<FStrProperty>(StreamNameProperty))
            {
                StringProperty->SetPropertyValue_InContainer(NDIOutput, StreamName);
                UE_LOG(LogTemp, Log, TEXT("Set NDI StreamName to: %s"), *StreamName);
            }
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("Could not find SourceName or StreamName property. Using default NDI stream name."));
        }

        FAssetRegistryModule::AssetCreated(NDIOutput);
        Package->MarkPackageDirty();

        // Save the asset
        FString PackageFileName = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
        FSavePackageArgs SaveArgs;
        SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
        SaveArgs.SaveFlags = SAVE_None;
        UPackage::SavePackage(Package, NDIOutput, *PackageFileName, SaveArgs);

        UE_LOG(LogTemp, Log, TEXT("✓ Created NDI output for stream: %s (Asset: %s)"), *StreamName, *UniqueAssetName);
    }

    return NDIOutput;
}

void ARenderTargetManager::DeleteAssetsByPath(const FString& AssetFolderPath)  // 🔧 FIXED: Renamed parameter
{
    IAssetRegistry& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
    
    TArray<FAssetData> AssetsInFolder;
    AssetRegistry.GetAssetsByPath(*AssetFolderPath, AssetsInFolder, true);
    
    TArray<UObject*> AssetsToDelete;
    for (const FAssetData& AssetData : AssetsInFolder)
    {
        if (UObject* Asset = AssetData.GetAsset())
        {
            AssetsToDelete.Add(Asset);
        }
    }
    
    if (AssetsToDelete.Num() > 0)
    {
        ObjectTools::DeleteObjects(AssetsToDelete, false);
        UE_LOG(LogTemp, Log, TEXT("Deleted %d assets from %s"), AssetsToDelete.Num(), *AssetFolderPath);
    }
}

void ARenderTargetManager::DeleteNDIAssets()
{
    DeleteAssetsByPath(TEXT("/Game/NDI"));
}

void ARenderTargetManager::DeleteRenderTargetAssets()
{
    DeleteAssetsByPath(TEXT("/Game/RenderTargets"));
}

void ARenderTargetManager::OnEditorEndPlay(bool bIsSimulating)  // 🔧 FIXED: Added bool parameter
{
    UE_LOG(LogTemp, Warning, TEXT("Editor play stopped - cleaning up NDI assets"));
    CleanupNDIAssets();
}

#endif

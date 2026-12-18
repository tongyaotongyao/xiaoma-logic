#pragma once

#include "CoreMinimal.h"
#include "XiaomaMechanism.h"
#include "XiaomaStele.generated.h"

class UStaticMeshComponent;
class USceneComponent;

/**
 * 场内教学告示石碑/木牌：站在对应格按 E 在底部状态栏展示 levels.json 中配置的规则提示。
 * 使用牧场风格化木质讲台 + 柔和的金色阅读标识，纯只读展示，不写入存档。
 */
UCLASS()
class XIAOMALOGIC_API AXiaomaStele : public AXiaomaMechanism
{
    GENERATED_BODY()

public:
    AXiaomaStele();

    virtual void Tick(float DeltaTime) override;

    /** 按关卡配置与棋盘格中心世界坐标初始化风格化木牌造型 */
    void SetupStele(const FXiaomaSteleDef& InDef, const FVector& WorldLocation);

    virtual bool TryInteract(FIntPoint Cell) override;

    const FString& GetText() const { return Def.Text; }
    bool WasRead() const { return bHasBeenRead; }

private:
    FXiaomaSteleDef Def;
    bool bHasBeenRead = false;
    float HoverPhase = 0.f;
    float BaseMarkerZ = 72.f;

    UPROPERTY()
    TObjectPtr<USceneComponent> SceneRoot;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> StandMesh;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> MarkerMesh;

    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> PlaqueParts;
};

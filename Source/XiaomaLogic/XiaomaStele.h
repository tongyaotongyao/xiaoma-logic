#pragma once

#include "CoreMinimal.h"
#include "XiaomaMechanism.h"
#include "XiaomaStele.generated.h"

class UStaticMeshComponent;
class USceneComponent;

/** 独立石碑：站在对应格按 E 显示 levels.json 中配置的提示。 */
UCLASS()
class XIAOMALOGIC_API AXiaomaStele : public AXiaomaMechanism
{
    GENERATED_BODY()

public:
    AXiaomaStele();

    void SetupStele(const FXiaomaSteleDef& InDef, const FVector& WorldLocation);

    virtual bool TryInteract(FIntPoint Cell) override { return Cell == Def.Cell; }

    const FString& GetText() const { return Def.Text; }

private:
    FXiaomaSteleDef Def;

    UPROPERTY()
    TObjectPtr<USceneComponent> SceneRoot;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> BaseMesh;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> SlabMesh;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> MarkMesh;
};

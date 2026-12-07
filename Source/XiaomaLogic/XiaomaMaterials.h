#pragma once

#include "CoreMinimal.h"
#include "Materials/MaterialInterface.h"

namespace XiaomaMaterials
{
inline UMaterialInterface* LoadBaseMaterial(const TCHAR* PreferredPath)
{
    if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, PreferredPath))
    {
        return Mat;
    }
    return LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
}

/** 软糖/磨砂糖果质感棋盘格主材质（支持 Color 参数） */
inline UMaterialInterface* LoadTileBase()
{
    return LoadBaseMaterial(TEXT("/Game/Materials/M_XiaomaTile.M_XiaomaTile"));
}

/** 通用去塑料风格化主材质（支持 Color 参数） */
inline UMaterialInterface* LoadStylizedBase()
{
    return LoadBaseMaterial(TEXT("/Game/Materials/M_XiaomaStylized.M_XiaomaStylized"));
}

/** 温暖木纹材质 */
inline UMaterialInterface* LoadWoodBase()
{
    if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_XiaomaWood.M_XiaomaWood")))
    {
        return Mat;
    }
    return LoadStylizedBase();
}
}

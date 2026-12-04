#pragma once
#include "base/math.h"

namespace nx::bakedGeometry
{
    // Local normalized coordinates matching MeshData::plane and MeshData::box
    // UVs. Box order matches its six quads; face 6 is the existing plane.
    inline Vec3 point(unsigned face,float u,float v)
    {
        switch(face)
        {
        case 0:return {u-.5f,.5f-v,.5f};
        case 1:return {.5f-u,.5f-v,-.5f};
        case 2:return {.5f,.5f-v,.5f-u};
        case 3:return {-.5f,.5f-v,u-.5f};
        case 4:return {u-.5f,.5f,v-.5f};
        case 5:return {u-.5f,-.5f,.5f-v};
        default:return {u-.5f,0,v-.5f};
        }
    }
    inline Vec3 normal(unsigned face)
    {
        switch(face)
        {
        case 0:return {0,0,1};
        case 1:return {0,0,-1};
        case 2:return {1,0,0};
        case 3:return {-1,0,0};
        case 5:return {0,-1,0};
        default:return {0,1,0};
        }
    }
}

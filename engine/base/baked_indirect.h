#pragma once
#include "base/math.h"
#include <math.h>

namespace nx::bakedIndirect
{
    constexpr unsigned maxPatches=24;
    struct Patch {Vec3 place,normal,colour;float area=0;};
    // A bounded diffuse form-factor approximation. Energy is attenuated
    // by the emitting and receiving cosines and the patch's solid angle.
    template<class Visible>
    Vec3 sample(Vec3 point,Vec3 normal,const Patch* patches,unsigned count,Visible visible)
    {
        Vec3 sum;
        for(unsigned i=0;i<count;++i)
        {
            const auto& patch=patches[i];
            const Vec3 delta=patch.place-point;
            const float d2=delta.dot(delta);
            if(d2<.0001f||patch.area<=0)continue;
            const float distance=sqrtf(d2);
            const Vec3 way=delta/distance;
            const float cosine=fmaxf(0,normal.dot(way))*fmaxf(0,-patch.normal.dot(way));
            if(cosine<=0)continue;
            const float weight=cosine*patch.area/(3.14159265f*d2+patch.area);
            if(weight<.0001f||!visible(i,way,distance))continue;
            sum=sum+patch.colour*weight;
        }
        return {fminf(.35f,sum.x),fminf(.35f,sum.y),fminf(.35f,sum.z)};
    }
}

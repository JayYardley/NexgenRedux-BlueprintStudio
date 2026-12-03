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
    Vec3 sample(Vec3 point,Vec3 normal,const Patch* patches,unsigned count,Visible visible,Vec3* gradient=nullptr)
    {
        Vec3 sum;
        Vec3 slopes[3]={};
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
            if(gradient)
            {
                const float coefficient=fmaxf(0,-patch.normal.dot(way))*patch.area/(3.14159265f*d2+patch.area);
                slopes[0]=slopes[0]+way*(patch.colour.x*coefficient);
                slopes[1]=slopes[1]+way*(patch.colour.y*coefficient);
                slopes[2]=slopes[2]+way*(patch.colour.z*coefficient);
            }
        }
        if(gradient)
        {
            if(sum.x<.35f)gradient[0]=gradient[0]+slopes[0];
            if(sum.y<.35f)gradient[1]=gradient[1]+slopes[1];
            if(sum.z<.35f)gradient[2]=gradient[2]+slopes[2];
        }
        return {fminf(.35f,sum.x),fminf(.35f,sum.y),fminf(.35f,sum.z)};
    }
}

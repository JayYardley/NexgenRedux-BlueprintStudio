#pragma once
#include <math.h>

namespace nx::bakedShadow
{
    // Approximate a finite angular disk by deterministic, paired samples
    // of its projected solid angle. No GPU rays or persistent storage.
    template<class V,class Hidden>
    float visibility(V direction,float radiusDegrees,unsigned quality,float reach,const Hidden& hidden)
    {
        if(!(radiusDegrees>0)||quality==0)return hidden(direction,reach)?0.f:1.f;
        const V reference=fabsf(direction.y)<.9f?V{0,1,0}:V{1,0,0};
        const V tangent=reference.cross(direction).normalized(),bitangent=direction.cross(tangent);
        const float radius=tanf(radiusDegrees*.0174532925199433f);
        const unsigned pairs=quality==1?2u:quality==2?4u:8u;
        unsigned visible=0;
        for(unsigned i=0;i<pairs;++i)
        {
            const float r=radius*sqrtf((static_cast<float>(i)+.5f)/static_cast<float>(pairs));
            const float angle=static_cast<float>(i)*2.39996323f;
            const V offset=tangent*(r*cosf(angle))+bitangent*(r*sinf(angle));
            if(!hidden((direction+offset).normalized(),reach))++visible;
            if(!hidden((direction-offset).normalized(),reach))++visible;
        }
        return static_cast<float>(visible)/static_cast<float>(pairs*2);
    }

    // Receiver-facing disk at the local light position. Each visibility
    // ray ends at its own source sample, not at the attenuation range.
    template<class V,class Hidden>
    float localVisibility(V direction,float distance,float radius,unsigned quality,const Hidden& hidden)
    {
        if(!(radius>0)||quality==0)return hidden(direction,distance-.005f)?0.f:1.f;
        const V reference=fabsf(direction.y)<.9f?V{0,1,0}:V{1,0,0};
        const V tangent=reference.cross(direction).normalized(),bitangent=direction.cross(tangent);
        const unsigned pairs=quality==1?2u:quality==2?4u:8u;
        unsigned visible=0;
        for(unsigned i=0;i<pairs;++i)
        {
            const float r=radius*sqrtf((static_cast<float>(i)+.5f)/static_cast<float>(pairs));
            const float angle=static_cast<float>(i)*2.39996323f;
            const V offset=tangent*(r*cosf(angle))+bitangent*(r*sinf(angle));
            const V a=direction*distance+offset,b=direction*distance-offset;
            const float da=a.length(),db=b.length();
            if(!hidden(a/da,da-.005f))++visible;
            if(!hidden(b/db,db-.005f))++visible;
        }
        return static_cast<float>(visible)/static_cast<float>(pairs*2);
    }
}

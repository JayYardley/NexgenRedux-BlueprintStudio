#pragma once
#include "base/math.h"
#include <math.h>

namespace nx::bakedIndirect
{
    constexpr unsigned maxPatches=24;
    struct Patch {Vec3 place,normal,colour;float area=0;};
    // Authoring-only shortlist limits. Exported/runtime patches stay at 24.
    constexpr unsigned maxPerModel=6,maxCandidatesPerModel=12,maxCandidates=48;
    // The native document bake accepts at most 48 placed actors. All box
    // faces may compete with the bounded imported model shortlist.
    constexpr unsigned maxBoxCandidates=48*6,maxSceneCandidates=maxBoxCandidates+maxCandidates;
    inline float peak(Vec3 rgb){return fmaxf(0,fmaxf(rgb.x,fmaxf(rgb.y,rgb.z)));}
    inline float materialPriority(float area,Vec3 albedo,Vec3 emission)
    {return area*(.1f+peak(albedo)+2.f*peak(emission));}
    inline float illuminatedPriority(const Patch& patch,Vec3 reflectance)
    {
        // Retain some unlit reflectors for later bounce orders, and use
        // peak rather than luminance so saturated colour is not penalized.
        return patch.area*(peak(patch.colour)+.1f*peak(reflectance));
    }
    struct ReceiverProbe {Vec3 place,normal;unsigned source=~0u;};
    // Offline-only quadrature for an aggregated planar patch.
    constexpr unsigned maxEmitterSamples=8;
    struct EmitterSample {Vec3 place,normal;float area=0;unsigned source=~0u;};
    struct EmitterSamples {EmitterSample points[maxEmitterSamples]={};unsigned count=0;};
    // Transient final-bake geometry. Never serialized or retained by
    // runtime receivers. Each child inherits the aggregate's radiance.
    struct ExpandedPatches
    {
        static constexpr unsigned capacity=maxPatches*maxEmitterSamples;
        Patch patches[capacity]={};
        unsigned selfSource[capacity]={}; // zero external, triangle+1 internal
        unsigned count=0;
        void build(const Patch* input,unsigned length,const EmitterSamples* samples,const unsigned* selfTags=nullptr)
        {
            count=0;
            if(!input||length>maxPatches)return;
            for(unsigned i=0;i<length;++i)
            {
                const unsigned tag=selfTags?selfTags[i]:0;
                float total=0;
                unsigned valid=0;
                if(samples&&samples[i].count<=maxEmitterSamples)
                    for(unsigned k=0;k<samples[i].count;++k)
                    {
                        const auto& item=samples[i].points[k];
                        if(!(item.area>0&&item.area<=1e12f))continue;
                        if(tag&&item.source==~0u){valid=0;break;}
                        total+=item.area;++valid;
                    }
                if(valid>1&&total>0)
                {
                    for(unsigned k=0;k<samples[i].count;++k)
                    {
                        const auto& item=samples[i].points[k];
                        if(!(item.area>0&&item.area<=1e12f))continue;
                        patches[count]={item.place,item.normal,input[i].colour,input[i].area*(item.area/total)};
                        selfSource[count++]=tag?item.source+1u:0u;
                    }
                }
                else
                {
                    patches[count]=input[i];selfSource[count++]=tag;
                }
            }
        }
    };
    template<class Direct>
    Vec3 seedRadiance(const Patch& patch,Vec3 albedo,Vec3 glow,float gain,unsigned source,
        const EmitterSamples& samples,Direct direct)
    {
        const auto evaluate=[&](Vec3 place,Vec3 normal,unsigned triangle)
        {
            const Vec3 light=direct(place,normal,triangle);
            return Vec3{fminf(1,fmaxf(0,light.x*albedo.x+glow.x)),
                fminf(1,fmaxf(0,light.y*albedo.y+glow.y)),
                fminf(1,fmaxf(0,light.z*albedo.z+glow.z))};
        };
        Vec3 sum{};
        float total=0;
        if(samples.count<=maxEmitterSamples)
            for(unsigned i=0;i<samples.count;++i)
            {
                const auto& sample=samples.points[i];
                if(!(sample.area>0&&sample.area<=1e12f))continue;
                sum=sum+evaluate(sample.place,sample.normal,sample.source)*sample.area;
                total+=sample.area;
            }
        return total>0?sum*(gain/total):evaluate(patch.place,patch.normal,source)*gain;
    }
    // Use the same finite patch solid-angle and cosine approximation as
    // runtime sampling, but keep a small bounded global transport reserve.
    // A zero receiver normal denotes an unknown imported mesh orientation.
    template<class Visible>
    float receiverPriority(const Patch& patch,Vec3 reflectance,const ReceiverProbe* probes,unsigned count,Visible visible)
    {
        if(!(patch.area>0))return 0;
        const float energy=peak(patch.colour)+.1f*peak(reflectance);
        float local=0;
        for(unsigned i=0;i<count;++i)
        {
            const auto& probe=probes[i];
            const Vec3 delta=patch.place-probe.place;
            const float d2=delta.dot(delta);
            if(!(d2>=.0001f))continue;
            const float distance=sqrtf(d2);
            const Vec3 way=delta/distance;
            const float receive=probe.normal.dot(probe.normal)>0?fmaxf(0,probe.normal.dot(way)):1.f;
            const float weight=receive*fmaxf(0,-patch.normal.dot(way))*patch.area/(3.14159265f*d2+patch.area);
            if(weight>local&&visible(probe,way,distance))local=weight;
        }
        return energy*(local+.05f*patch.area/(1.f+patch.area));
    }
    template<class Owner>
    unsigned selectCandidates(const float* scores,const Owner* owners,unsigned count,unsigned capacity,unsigned* selected)
    {
        if(!scores||!owners||!selected||count>maxSceneCandidates)return 0;
        if(capacity>maxPatches)capacity=maxPatches;
        bool used[maxSceneCandidates]={};
        unsigned n=0;
        while(n<capacity)
        {
            unsigned best=count;
            for(unsigned i=0;i<count;++i)
            {
                if(used[i])continue;
                unsigned same=0;
                for(unsigned j=0;j<n;++j)if(owners[selected[j]]==owners[i])++same;
                if(same>=maxPerModel)continue;
                if(best==count||scores[i]>scores[best])best=i;
            }
            if(best==count)break;
            used[best]=true;selected[n++]=best;
        }
        return n;
    }
    // A bounded diffuse form-factor approximation. Energy is attenuated
    // by the emitting and receiving cosines and the patch's solid angle.
    template<class Visible>
    Vec3 sample(Vec3 point,Vec3 normal,const Patch* patches,unsigned count,Visible visible,Vec3* gradient=nullptr,bool normalizeTransport=false)
    {
        Vec3 sum;
        Vec3 slopes[3]={};
        float totalWeight=0;
        for(unsigned i=0;i<count;++i)
        {
            const auto& patch=patches[i];
            // Zero radiance cannot affect final RGB or directional slopes.
            // Transport normalization still needs the dark patch's weight.
            if(!normalizeTransport&&patch.colour.x==0&&patch.colour.y==0&&patch.colour.z==0)continue;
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
            if(normalizeTransport)totalWeight+=weight;
            if(gradient)
            {
                const float coefficient=fmaxf(0,-patch.normal.dot(way))*patch.area/(3.14159265f*d2+patch.area);
                slopes[0]=slopes[0]+way*(patch.colour.x*coefficient);
                slopes[1]=slopes[1]+way*(patch.colour.y*coefficient);
                slopes[2]=slopes[2]+way*(patch.colour.z*coefficient);
            }
        }
        // Independent approximate form factors can sum above one in
        // crowded geometry. Bound the incoming diffuse transfer before
        // applying the receiver's albedo in an additional bounce order.
        if(normalizeTransport&&totalWeight>1)
        {
            const float scale=1.f/totalWeight;
            sum=sum*scale;
            if(gradient)for(unsigned k=0;k<3;++k)slopes[k]=slopes[k]*scale;
        }
        if(gradient)
        {
            if(sum.x<.35f)gradient[0]=gradient[0]+slopes[0];
            if(sum.y<.35f)gradient[1]=gradient[1]+slopes[1];
            if(sum.z<.35f)gradient[2]=gradient[2]+slopes[2];
        }
        return {fminf(.35f,sum.x),fminf(.35f,sum.y),fminf(.35f,sum.z)};
    }

    // Same-owner exchange is safe only between distinct imported
    // triangles with a usable self-occlusion callback. Primitive faces
    // and unknown source IDs retain the original owner exclusion.
    template<class Owner>
    bool exchangeAllowed(Owner a,Owner b,unsigned sourceA,unsigned sourceB,bool selfVisibility)
    {
        return a!=b||(selfVisibility&&sourceA!=~0u&&sourceB!=~0u&&sourceA!=sourceB);
    }

    // Propagate only the previous reflection order, synchronously.
    template<class Incoming>
    void propagateBounces(Patch* patches,const Vec3* reflectance,unsigned count,unsigned bounces,Incoming incomingAt)
    {
        if(!patches||!reflectance||!count||count>maxPatches||bounces<2)return;
        if(bounces>4)bounces=4;
        Patch previous[maxPatches],next[maxPatches];
        for(unsigned i=0;i<count;++i)previous[i]=patches[i];
        for(unsigned order=1;order<bounces;++order)
        {
            bool any=false;
            for(unsigned i=0;i<count;++i)
            {
                const auto& p=patches[i];
                const Vec3 incoming=incomingAt(i,previous);
                const auto& r=reflectance[i];
                const Vec3 added{fminf(.5f-p.colour.x,incoming.x*fminf(.5f,fmaxf(0,r.x))),
                    fminf(.5f-p.colour.y,incoming.y*fminf(.5f,fmaxf(0,r.y))),
                    fminf(.5f-p.colour.z,incoming.z*fminf(.5f,fmaxf(0,r.z)))};
                next[i]=p;
                next[i].colour={fmaxf(0,added.x),fmaxf(0,added.y),fmaxf(0,added.z)};
                any=any||next[i].colour.dot(next[i].colour)>0;
            }
            if(!any)break;
            for(unsigned i=0;i<count;++i)
            {
                patches[i].colour=patches[i].colour+next[i].colour;
                previous[i]=next[i];
            }
        }
    }
    template<class Visible>
    void accumulateBounces(Patch* patches,const Vec3* reflectance,unsigned count,unsigned bounces,Visible visible)
    {
        propagateBounces(patches,reflectance,count,bounces,[&](unsigned i,const Patch* previous)
        {
            return sample(patches[i].place,patches[i].normal,previous,count,
                [&](unsigned j,Vec3 way,float distance){return i!=j&&visible(i,j,way,distance);},nullptr,true);
        });
    }

    // Offline transport only: integrate both endpoints of selected planar
    // aggregates, using a constant previous-order radiance per patch.
    template<class Visible>
    void accumulateSampledBounces(Patch* patches,const Vec3* reflectance,unsigned count,unsigned bounces,
        const unsigned* sources,const EmitterSamples* samples,Visible visible)
    {
        if(!patches||!reflectance||!sources||!samples||!count||count>maxPatches||bounces<2)return;
        EmitterSamples valid[maxPatches]={};
        bool aggregated=false;
        for(unsigned i=0;i<count;++i)
        {
            float total=0;
            if(samples[i].count<=maxEmitterSamples)
                for(unsigned k=0;k<samples[i].count;++k)
                {
                    const auto& item=samples[i].points[k];
                    if(!(item.area>0&&item.area<=1e12f))continue;
                    valid[i].points[valid[i].count++]=item;total+=item.area;
                }
            if(valid[i].count>1&&total>0)
            {
                aggregated=true;
                // Retain the exported patch's total area.
                for(unsigned k=0;k<valid[i].count;++k)valid[i].points[k].area*=patches[i].area/total;
            }
            else
            {
                valid[i].count=1;
                valid[i].points[0]={patches[i].place,patches[i].normal,patches[i].area,sources[i]};
            }
        }
        if(!aggregated)
        {
            accumulateBounces(patches,reflectance,count,bounces,[&](unsigned i,unsigned j,Vec3 way,float distance)
            {return visible(i,j,valid[i].points[0],valid[j].points[0],way,distance);});
            return;
        }
        // Cache geometry-only weights once, normalized per receiving
        // sample. At most 24*8*24 weights and 24*23*8*8 ray pairs.
        float weights[maxPatches][maxEmitterSamples][maxPatches]={};
        for(unsigned i=0;i<count;++i)
            for(unsigned k=0;k<valid[i].count;++k)
            {
                const auto& receiver=valid[i].points[k];
                float total=0;
                for(unsigned j=0;j<count;++j)if(i!=j)
                    for(unsigned m=0;m<valid[j].count;++m)
                    {
                        const auto& emitter=valid[j].points[m];
                        const Vec3 delta=emitter.place-receiver.place;
                        const float d2=delta.dot(delta);
                        if(!(d2>=.0001f&&emitter.area>0))continue;
                        const float distance=sqrtf(d2);
                        const Vec3 way=delta/distance;
                        const float cosine=fmaxf(0,receiver.normal.dot(way))*fmaxf(0,-emitter.normal.dot(way));
                        const float weight=cosine*emitter.area/(3.14159265f*d2+emitter.area);
                        if(weight<.0001f||!visible(i,j,receiver,emitter,way,distance))continue;
                        weights[i][k][j]+=weight;total+=weight;
                    }
                if(total>1)for(unsigned j=0;j<count;++j)weights[i][k][j]/=total;
            }
        propagateBounces(patches,reflectance,count,bounces,[&](unsigned i,const Patch* previous)
        {
            Vec3 sum{};
            float total=0;
            for(unsigned k=0;k<valid[i].count;++k)
            {
                Vec3 incoming{};
                for(unsigned j=0;j<count;++j)incoming=incoming+previous[j].colour*weights[i][k][j];
                const float area=valid[i].points[k].area;
                sum=sum+Vec3{fminf(.35f,incoming.x),fminf(.35f,incoming.y),fminf(.35f,incoming.z)}*area;
                total+=area;
            }
            return total>0?sum/total:Vec3{};
        });
    }
}

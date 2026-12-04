#pragma once
#include "assets/model.h"
#include "tools/blueprint/pose_graph.h"
#include <algorithm>

namespace nx
{
    // Bind clip names once per model. The evaluation loop holds no strings and
    // performs no allocations, script calls, time advancement or World mutations.
    struct BoundPoseStep
    {
        PoseGraphKind kind=PoseGraphKind::Rest;
        int a=-1,b=-1,dest=-1,clip=-1;
        float weight=0.5f,length=0;
    };
    struct BoundPoseGraph
    {
        const ModelData* model=nullptr; // borrowed; caller owns model lifetime
        std::array<BoundPoseStep,kPoseGraphNodes> steps{};
        unsigned count=0;
    };
    struct PoseGraphScratch
    {
        BonePose locals[kPoseGraphSlots][kModelBones];
    };

    inline bool bindPoseGraph(const PoseGraphDraft& draft,const ModelData& model,BoundPoseGraph& out,std::string& error)
    {
        PoseGraphPlan plan;
        if(!compilePoseGraph(draft,plan,error))return false;
        if(!model.bones.count()||model.bones.count()>kModelBones){error="Invalid skeleton size.";return false;}
        // Loaded models can have parents after their children; reject malformed
        // parent indices and cycles before calling the native component transform.
        for(u32 i=0;i<model.bones.count();++i)
        {
            int parent=static_cast<int>(i);u32 depth=0;
            while(parent>=0)
            {
                if(static_cast<u32>(parent)>=model.bones.count()||++depth>model.bones.count())
                {error="Invalid skeleton hierarchy.";return false;}
                parent=model.bones[static_cast<u32>(parent)].parent;
            }
            if(parent!=-1){error="Invalid skeleton parent.";return false;}
        }
        BoundPoseGraph candidate;candidate.model=&model;candidate.count=plan.count;
        for(unsigned i=0;i<plan.count;++i)
        {
            const auto& step=plan.steps[i];auto& bound=candidate.steps[i];
            bound.kind=step.kind;bound.a=step.a;bound.b=step.b;bound.dest=step.dest;bound.weight=step.weight;
            if(step.kind==PoseGraphKind::Clip)
            {
                bound.clip=model.findAnimation(step.clip.c_str());
                if(bound.clip<0){error="Missing animation clip: "+step.clip;return false;}
                const auto& animation=model.animations[static_cast<u32>(bound.clip)];
                if(!std::isfinite(animation.length)||animation.length<0||animation.first>model.channels.count()||
                   animation.count>model.channels.count()-animation.first)
                {error="Invalid animation clip: "+step.clip;return false;}
                for(u32 j=0;j<animation.count;++j)
                {
                    const auto& channel=model.channels[animation.first+j];
                    if(!channel.count||!channel.times||!channel.values){error="Invalid animation channel.";return false;}
                }
                bound.length=animation.length;
            }
        }
        out=candidate;error.clear();return true;
    }

    // A synchronized normalized phase is supplied by the owning instance.
    // Component output is model-space joint transforms, NOT world transforms
    // or inverse-bind skin matrices. Inputs must be a successfully bound graph.
    inline bool evaluatePoseGraph(const BoundPoseGraph& graph,float phase,PoseGraphScratch& scratch,Mat4 (&component)[kModelBones])
    {
        if(!graph.model||!graph.count||graph.count>kPoseGraphNodes||!std::isfinite(phase))return false;
        const auto& model=*graph.model;
        phase=std::clamp(phase,0.f,1.f);
        for(unsigned i=0;i<graph.count;++i)
        {
            const auto& step=graph.steps[i];
            switch(step.kind)
            {
                case PoseGraphKind::Rest:
                case PoseGraphKind::Clip:
                    model.sample(step.clip,phase*step.length,scratch.locals[step.dest]);break;
                case PoseGraphKind::Blend:
                {
                    auto* dest=scratch.locals[step.dest];const auto* a=scratch.locals[step.a];
                    if(dest!=a)for(u32 j=0;j<model.bones.count();++j)dest[j]=a[j];
                    if(step.a!=step.b)model.mix(dest,scratch.locals[step.b],step.weight);
                    break;
                }
                case PoseGraphKind::LocalToComponent:
                    model.place(scratch.locals[step.a],component);break;
                case PoseGraphKind::Output:break;
            }
        }
        return true;
    }
}

#pragma once
#include "scene/pose_graph_runtime.h"
#include "scene/space.h"
#include "tools/blueprint/pose_graph_asset.h"

namespace nx
{
    struct StudioPosePreview
    {
        Vec2 joints[kModelBones]{};
        int parents[kModelBones]{};
        u32 count=0;
        float duration=0;
    };

    // Rebind only when the validated draft or underlying model changes.
    // The cache key belongs to the private preview actor, not the document.
    inline bool studioBindPosePreviewActor(Space& space,u32 id,const PoseGraphAsset& asset,float phase,std::string& boundSource,std::string& error,double elapsed=-1)
    {
        auto* look=space.getAppearance(id);
        const auto* model=look&&look->model?look->model->model:nullptr;
        if(!model){error="Preview model is not loaded.";return false;}
        if(!std::isfinite(phase)){error="Invalid preview phase.";return false;}
        std::string source;
        if(!writePoseAsset(asset,source,error))return false;
        if(!look->poseGraph||look->poseGraph->graph.model!=model||source!=boundSource)
        {
            PoseGraphDraft draft;
            if(!lowerPoseAsset(asset,draft,error)||!space.setPoseGraph(id,draft,error))return false;
            boundSource=std::move(source);
        }
        const float wanted=std::clamp(phase,0.f,1.f);
        if(look->poseGraph->playback.phase!=wanted&&!space.seekActorPoseGraph(id,wanted))
        {error="Cannot seek preview pose.";return false;}
        if(look->poseGraph->playback.elapsed!=elapsed)
        {look->poseGraph->playback.elapsed=elapsed;look->bentReady=false;}
        error.clear();return true;
    }

    inline bool studioEvaluatePosePreview(const PoseGraphAsset& asset,const ModelData& model,float phase,StudioPosePreview& out,std::string& error,double elapsed=-1)
    {
        PoseGraphDraft draft;BoundPoseGraph bound;
        if(!lowerPoseAsset(asset,draft,error)||!bindPoseGraph(draft,model,bound,error))return false;
        PoseGraphScratch scratch;Mat4 component[kModelBones];
        if(!evaluatePoseGraph(bound,phase,scratch,component,elapsed)){error="Cannot evaluate pose.";return false;}
        StudioPosePreview next;next.count=model.bones.count();
        next.duration=bound.duration;
        for(u32 i=0;i<next.count;++i)
        {
            const auto v=component[i].transformPoint({0,0,0});
            // Isometric-ish orthographic projection in model space. Keep the
            // evaluated joints, never replace them with a schematic skeleton.
            next.joints[i]={v.x-v.z*0.4f,-v.y+(v.x+v.z)*0.15f};
            if(!std::isfinite(next.joints[i].x)||!std::isfinite(next.joints[i].y))
            {error="Non-finite evaluated bone.";return false;}
            next.parents[i]=model.bones[i].parent;
        }
        out=next;error.clear();return true;
    }
}

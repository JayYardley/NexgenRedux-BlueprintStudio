#pragma once
#include "scene/pose_graph_runtime.h"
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

    inline bool studioEvaluatePosePreview(const PoseGraphAsset& asset,const ModelData& model,float phase,StudioPosePreview& out,std::string& error)
    {
        PoseGraphDraft draft;BoundPoseGraph bound;
        if(!lowerPoseAsset(asset,draft,error)||!bindPoseGraph(draft,model,bound,error))return false;
        PoseGraphScratch scratch;Mat4 component[kModelBones];
        if(!evaluatePoseGraph(bound,phase,scratch,component)){error="Cannot evaluate pose.";return false;}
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

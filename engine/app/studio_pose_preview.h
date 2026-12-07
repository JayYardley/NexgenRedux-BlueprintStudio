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
        PoseIKInspection ik{};
    };

    inline Vec2 studioPoseProject(const Vec3& v)
    {return {v.x-v.z*0.4f,-v.y+(v.x+v.z)*0.15f};}

    struct StudioPoseView
    {
        Vec2 center{};
        float scale=1;
        Vec2 screen(const Vec2& v) const
        {return Vec2{1046,445}+(v-center)*scale;}
    };

    inline StudioPoseView studioPoseView(const StudioPosePreview& preview,const PoseIKSettings* ik=nullptr)
    {
        StudioPoseView view;
        if(!preview.count)return view;
        float minX=preview.joints[0].x,maxX=minX,minY=preview.joints[0].y,maxY=minY;
        const auto include=[&](const Vec2& point)
        {
            if(!std::isfinite(point.x)||!std::isfinite(point.y))return;
            minX=std::min(minX,point.x);maxX=std::max(maxX,point.x);
            minY=std::min(minY,point.y);maxY=std::max(maxY,point.y);
        };
        for(u32 i=1;i<preview.count;++i)include(preview.joints[i]);
        if(ik&&preview.ik.found)
            for(const auto* values:{ik->target,ik->pole})
                include(studioPoseProject(preview.ik.parent.transformPoint({values[0],values[1],values[2]})));
        view.center={(minX+maxX)*0.5f,(minY+maxY)*0.5f};
        view.scale=std::min(188.f/std::max(0.001f,maxX-minX),128.f/std::max(0.001f,maxY-minY));
        return view;
    }

    // Minimum-norm local-space movement matching the two-dimensional
    // orthographic drag. The unobservable local depth is preserved.
    inline bool studioPoseIKDrag(const Mat4& parent,float scale,const Vec2& pixels,const Vec3& original,Vec3& out)
    {
        if(!std::isfinite(scale)||scale<=0||!std::isfinite(pixels.x)||!std::isfinite(pixels.y)||!ikFinite(original))return false;
        const auto x=studioPoseProject(parent.transformDirection({1,0,0}));
        const auto y=studioPoseProject(parent.transformDirection({0,1,0}));
        const auto z=studioPoseProject(parent.transformDirection({0,0,1}));
        const Vec3 rowX{x.x,y.x,z.x},rowY{x.y,y.y,z.y};
        const double xx=rowX.dot(rowX),xy=rowX.dot(rowY),yy=rowY.dot(rowY);
        const double determinant=xx*yy-xy*xy;
        if(!std::isfinite(determinant)||xx<=0||yy<=0||determinant<=1.e-8*xx*yy)return false;
        const double dx=static_cast<double>(pixels.x)/scale,dy=static_cast<double>(pixels.y)/scale;
        const auto delta=rowX*static_cast<float>((yy*dx-xy*dy)/determinant)+rowY*static_cast<float>((xx*dy-xy*dx)/determinant);
        const auto result=original+delta;
        if(!ikFinite(result)||std::abs(result.x)>10000.f||std::abs(result.y)>10000.f||std::abs(result.z)>10000.f)return false;
        out=result;return true;
    }

    struct StudioPoseIKDrag
    {
        int handle=-1;
        Vec2 start{};
        Vec3 original{};
        Mat4 parent{};
        StudioPoseView view{};
        void clear(){handle=-1;}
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

    inline bool studioEvaluatePosePreview(const PoseGraphAsset& asset,const ModelData& model,float phase,StudioPosePreview& out,std::string& error,double elapsed=-1,const std::string& inspectNode={})
    {
        PoseGraphDraft draft;BoundPoseGraph bound;
        if(!lowerPoseAsset(asset,draft,error)||!bindPoseGraph(draft,model,bound,error))return false;
        PoseGraphScratch scratch;Mat4 component[kModelBones];
        StudioPosePreview next;next.ik.nodeId=inspectNode;
        const auto* locals=evaluatePoseGraphLocals(bound,phase,scratch,nullptr,elapsed,nullptr,inspectNode.empty()?nullptr:&next.ik);
        if(!locals){error="Cannot evaluate pose.";return false;}
        model.place(locals,component);
        next.count=model.bones.count();
        next.duration=bound.duration;
        for(u32 i=0;i<next.count;++i)
        {
            const auto v=component[i].transformPoint({0,0,0});
            // Isometric-ish orthographic projection in model space. Keep the
            // evaluated joints, never replace them with a schematic skeleton.
            next.joints[i]=studioPoseProject(v);
            if(!std::isfinite(next.joints[i].x)||!std::isfinite(next.joints[i].y))
            {error="Non-finite evaluated bone.";return false;}
            next.parents[i]=model.bones[i].parent;
        }
        out=next;error.clear();return true;
    }
}

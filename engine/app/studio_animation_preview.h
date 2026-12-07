#pragma once
#include "assets/assets.h"
#include "assets/model.h"
#include "scene/space.h"
#include "scene/pose_graph_runtime.h"
#include <algorithm>
#include <cmath>

namespace nx
{
    // Editor-only clip inspection. Never modifies the shared model or advances
    // a World, scripts, physics, root motion, or other actors.
    inline const ModelData* studioAnimationModel(const Appearance* look)
    {return look&&look->model?look->model->model:nullptr;}

    inline bool studioSeekPoseGraph(Appearance* look,float phase)
    {
        if(!look||!look->poseGraph||!seekPoseGraph(look->poseGraph->playback,phase))return false;
        look->bentReady=false;return true;
    }

    inline bool studioAdvancePoseGraph(Appearance* look,float seconds,bool loop)
    {
        if(!look||!look->poseGraph||!std::isfinite(seconds)||seconds<0)return false;
        auto& instance=*look->poseGraph;
        auto& transport=instance.playback;
        if(instance.graph.duration<=0)return false;
        const float previous=transport.phase;
        const double previousElapsed=transport.elapsed;
        transport.playing=true;transport.loop=loop;
        if(!advancePoseGraph(instance.graph,transport,std::min(seconds,0.1f)))return false;
        if(previous!=transport.phase||previousElapsed!=transport.elapsed)look->bentReady=false;
        return transport.playing;
    }

    inline const ModelAnimation* studioAnimationClip(const Appearance* look)
    {
        const auto* model=studioAnimationModel(look);
        if(!model||look->animation<0||static_cast<u32>(look->animation)>=model->animations.count())return nullptr;
        const auto& clip=model->animations[static_cast<u32>(look->animation)];
        return std::isfinite(clip.length)&&clip.length>=0?&clip:nullptr;
    }

    inline bool studioSeekAnimation(Appearance* look,float seconds)
    {
        const auto* clip=studioAnimationClip(look);
        if(!clip||!std::isfinite(seconds))return false;
        const float time=std::clamp(seconds,0.f,clip->length);
        if(look->time!=time||look->change!=0)look->bentReady=false;
        look->time=time;look->change=0;look->speed=0;look->loop=false;
        return true;
    }

    inline bool studioSelectAnimation(Space& space,u32 entity,u32 index)
    {
        auto* look=space.getAppearance(entity);
        const auto* model=studioAnimationModel(look);
        if(!model||index>=model->animations.count())return false;
        const auto& clip=model->animations[index];
        if(!std::isfinite(clip.length)||clip.length<0||!clip.name[0])return false;
        if(!space.play(entity,clip.name,false,0))return false;
        look->bentReady=false;
        return studioSeekAnimation(look,0);
    }

    // The engine stores blend time as normalized gait phase, not seconds.
    // This editor authors the normalized one-dimensional subset of native blends.
    // -2 is the current native blend; -3 is only an outgoing transition track.
    inline bool studioBlendAvailable(const ModelData* model,u32 a,u32 b)
    {
        if(!model||a==b||a>255||b>255||a>=model->animations.count()||b>=model->animations.count())return false;
        const auto& x=model->animations[a];const auto& y=model->animations[b];
        return x.name[0]&&y.name[0]&&model->findAnimation(x.name)==static_cast<int>(a)&&
            model->findAnimation(y.name)==static_cast<int>(b)&&std::isfinite(x.length)&&std::isfinite(y.length)&&x.length>0&&y.length>0;
    }

    inline bool studioBlendLayout(const ModelData* model,const Moves& m)
    {
        if(m.blends.plane||m.blends.count<2||m.blends.count>Moves::kBlends||m.blends.at[0]!=0||m.blends.at[m.blends.count-1]!=1)return false;
        for(u32 i=1;i<m.blends.count;++i)
        {
            if(!std::isfinite(m.blends.at[i])||m.blends.at[i]<=m.blends.at[i-1])return false;
            for(u32 j=0;j<i;++j)if(!studioBlendAvailable(model,m.blends.blend[j],m.blends.blend[i]))return false;
        }
        return true;
    }

    inline bool studioSeekBlend(Appearance* look,float phase,float weight)
    {
        const auto* model=studioAnimationModel(look);
        if(!model||!look->moves||look->animation!=-2||!std::isfinite(phase)||!std::isfinite(weight))return false;
        auto& m=*look->moves;
        if(!studioBlendLayout(model,m))return false;
        look->time=std::clamp(phase,0.f,1.f);m.blends.by=std::clamp(weight,0.f,1.f);
        look->change=0;look->speed=0;look->bentReady=false;
        return true;
    }

    inline bool studioSelectBlend(Space& space,u32 entity,u32 a,u32 b,float phase,float weight,int middle=-1)
    {
        auto* look=space.getAppearance(entity);
        const auto* model=studioAnimationModel(look);
        if(!studioBlendAvailable(model,a,b)||!std::isfinite(phase)||!std::isfinite(weight))return false;
        const char* names[]={model->animations[a].name,model->animations[b].name,nullptr};
        float at[]={0,1,1};u32 count=2;
        if(middle>=0)
        {
            const auto mid=static_cast<u32>(middle);
            if(!studioBlendAvailable(model,a,mid)||!studioBlendAvailable(model,mid,b))return false;
            names[2]=names[1];names[1]=model->animations[mid].name;at[1]=0.5f;count=3;
        }
        return space.blend(entity,names,at,count,0)&&studioSeekBlend(look,phase,weight);
    }

    // Bounded draft of the native line blend. Editing a copy is transactional:
    // invalid layouts never replace the evaluated preview.
    struct StudioBlendDraft
    {
        u32 count=0;
        u32 clips[Moves::kBlends]{};
        float points[Moves::kBlends]{};
        bool valid(const ModelData* model) const
        {
            if(count<2||count>Moves::kBlends||points[0]!=0||points[count-1]!=1)return false;
            for(u32 i=1;i<count;++i)
            {
                if(!std::isfinite(points[i])||points[i]<=points[i-1])return false;
                for(u32 j=0;j<i;++j)if(!studioBlendAvailable(model,clips[j],clips[i]))return false;
            }
            return true;
        }
        bool read(const Appearance* look)
        {
            if(!look||!look->moves||look->animation!=-2||!studioBlendLayout(studioAnimationModel(look),*look->moves))return false;
            count=look->moves->blends.count;
            for(u32 i=0;i<count;++i){clips[i]=look->moves->blends.blend[i];points[i]=look->moves->blends.at[i];}
            return true;
        }
        bool apply(Space& space,u32 entity,float phase,float weight) const
        {
            const auto* model=studioAnimationModel(space.getAppearance(entity));
            if(!valid(model)||!std::isfinite(phase)||!std::isfinite(weight))return false;
            const char* names[Moves::kBlends]{};
            for(u32 i=0;i<count;++i)names[i]=model->animations[clips[i]].name;
            return space.blend(entity,names,points,count,0)&&studioSeekBlend(space.getAppearance(entity),phase,weight);
        }
        bool unused(const ModelData* model,u32 candidate,u32 except=Moves::kBlends) const
        {
            for(u32 i=0;i<count;++i)if(i!=except&&!studioBlendAvailable(model,clips[i],candidate))return false;
            return true;
        }
        bool cycle(const ModelData* model,u32 index)
        {
            if(!valid(model)||index>=count)return false;
            const u32 limit=std::min(256u,model->animations.count());
            for(u32 n=1;n<limit;++n)
            {
                const u32 candidate=(clips[index]+n)%limit;
                if(unused(model,candidate,index)){clips[index]=candidate;return true;}
            }
            return false;
        }
        bool add(const ModelData* model,u32& selected)
        {
            if(!valid(model)||count>=Moves::kBlends)return false;
            u32 candidate=0;
            while(candidate<std::min(256u,model->animations.count())&&!unused(model,candidate))++candidate;
            if(candidate>=std::min(256u,model->animations.count()))return false;
            u32 at=1;
            for(u32 i=2;i<count;++i)if(points[i]-points[i-1]>points[at]-points[at-1])at=i;
            const float middle=(points[at]+points[at-1])*0.5f;
            if(points[at]-points[at-1]<0.02f)return false;
            for(u32 i=count;i>at;--i){clips[i]=clips[i-1];points[i]=points[i-1];}
            clips[at]=candidate;points[at]=middle;++count;selected=at;return true;
        }
        bool remove(u32 index)
        {
            if(count<=2||index==0||index>=count-1)return false;
            for(u32 i=index;i+1<count;++i){clips[i]=clips[i+1];points[i]=points[i+1];}
            --count;return true;
        }
        bool move(u32 index,float point)
        {
            if(index==0||index>=count-1||!std::isfinite(point))return false;
            const float low=points[index-1]+0.01f,high=points[index+1]-0.01f;
            if(low>high)return false;
            points[index]=std::clamp(point,low,high);return true;
        }
    };

    inline float studioBlendDuration(const Appearance* look)
    {
        const auto* model=studioAnimationModel(look);
        if(!model||!look->moves||look->animation!=-2)return 0;
        const auto& m=*look->moves;
        if(!studioBlendLayout(model,m)||!std::isfinite(m.blends.by))return 0;
        const float weight=std::clamp(m.blends.by,0.f,1.f);
        for(u32 i=1;i<m.blends.count;++i)if(weight<=m.blends.at[i])
        {
            const float a=model->animations[m.blends.blend[i-1]].length,b=model->animations[m.blends.blend[i]].length;
            return a+(b-a)*(weight-m.blends.at[i-1])/(m.blends.at[i]-m.blends.at[i-1]);
        }
        return model->animations[m.blends.blend[m.blends.count-1]].length;
    }

    inline bool studioAdvanceBlend(Appearance* look,float delta,bool loop)
    {
        const float duration=studioBlendDuration(look);
        if(duration<=0||!std::isfinite(delta)||delta<0||!std::isfinite(look->time))return false;
        float phase=look->time+std::min(delta,0.1f)/duration;
        if(loop&&phase>=1)phase=std::fmod(phase,1.f);
        return studioSeekBlend(look,phase,look->moves->blends.by)&&(loop||phase<1);
    }

    // Project each real joint once; skip points behind the camera or outside the viewport.
    struct StudioBonePoint {Vec2 screen;bool visible=false;};
    inline u32 studioProjectSkeleton(Space& space,u32 entity,StudioBonePoint (&points)[kModelBones],
        float left,float top,float right,float bottom)
    {
        Vec3 joints[kModelBones];
        const auto count=space.editorBonePositions(entity,joints);
        for(u32 i=0;i<count;++i)
        {
            auto& point=points[i];
            point.visible=space.toScreen(joints[i],point.screen)&&
                std::isfinite(point.screen.x)&&std::isfinite(point.screen.y)&&
                point.screen.x>=left&&point.screen.x<right&&point.screen.y>=top&&point.screen.y<bottom;
        }
        return count;
    }

    inline int studioPickBone(const StudioBonePoint* points,u32 count,float x,float y,float radius=10.f)
    {
        if(!points||count>kModelBones||!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(radius)||radius<=0)return -1;
        float best=radius*radius;int selected=-1;
        for(u32 i=0;i<count;++i)if(points[i].visible)
        {
            const float dx=points[i].screen.x-x,dy=points[i].screen.y-y,distance=dx*dx+dy*dy;
            if(distance<best){best=distance;selected=static_cast<int>(i);}
        }
        return selected;
    }

    inline bool studioAdvanceAnimation(Appearance* look,float delta,bool loop)
    {
        const auto* clip=studioAnimationClip(look);
        if(!clip||clip->length<=0||!std::isfinite(delta)||delta<0||!std::isfinite(look->time))return false;
        float next=look->time+std::min(delta,0.1f);
        if(loop&&next>=clip->length)next=std::fmod(next,clip->length);
        if(!studioSeekAnimation(look,next))return false;
        return loop||next<clip->length;
    }
}

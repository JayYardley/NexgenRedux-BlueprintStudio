#pragma once
#include "assets/assets.h"
#include "assets/model.h"
#include "scene/space.h"
#include <algorithm>
#include <cmath>

namespace nx
{
    // Editor-only clip inspection. Never modifies the shared model or advances
    // a World, scripts, physics, root motion, or other actors.
    inline const ModelData* studioAnimationModel(const Appearance* look)
    {return look&&look->model?look->model->model:nullptr;}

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

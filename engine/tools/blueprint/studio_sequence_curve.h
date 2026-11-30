#pragma once
#include "tools/blueprint/native_document.h"
#include <algorithm>
#include <cmath>

namespace nx
{
    // Track 1..3: camera position, 4..6: look target, 7: field of view.
    inline float studioSequenceValue(const BlueprintCameraKey& key,unsigned track)
    {return track>=1&&track<=3?key.from[track-1]:track>=4&&track<=6?key.to[track-4]:key.fov;}
    inline bool studioSetSequenceValue(std::vector<BlueprintCameraKey>& keys,size_t index,unsigned track,float value,std::string& error)
    {
        if(index>=keys.size()||track<1||track>7||!std::isfinite(value)){error="Invalid curve edit.";return false;}
        auto candidate=keys;
        auto& key=candidate[index];
        if(track<=3)key.from[track-1]=value;else if(track<=6)key.to[track-4]=value;else key.fov=value;
        std::vector<BlueprintCameraKey> checked;
        if(!blueprintCameraKeys(blueprintCameraKeyText(candidate),checked,error))return false;
        keys.swap(checked);return true;
    }
    struct StudioSequenceRange {float low=0,high=1;};
    inline StudioSequenceRange studioSequenceRange(const std::vector<BlueprintCameraKey>& keys,unsigned track)
    {
        if(keys.empty())return {};
        float low=studioSequenceValue(keys.front(),track),high=low;
        for(const auto& key:keys){const auto value=studioSequenceValue(key,track);low=std::min(low,value);high=std::max(high,value);}
        const float padding=std::max(1.f,(high-low)*0.15f);
        return {low-padding,high+padding};
    }
}

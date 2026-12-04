#pragma once
#include "base/types.h"

namespace nx
{
    // Presentation only: an entity ID is meaningful only within its world epoch.
    struct StudioTraceActorFilter
    {
        u32 epoch=0,entity=0;
        bool active()const{return epoch!=0&&entity!=0;}
        void clear(){epoch=entity=0;}
        bool select(u32 world,u32 actor)
        {
            if(!world||!actor)return false;
            epoch=world;entity=actor;return true;
        }
        bool matches(u32 world,u32 actor)const
        {
            return !active()||(world==epoch&&actor==entity);
        }
        void observeWorld(u32 world)
        {
            if(active()&&world&&world!=epoch)clear();
        }
    };
}

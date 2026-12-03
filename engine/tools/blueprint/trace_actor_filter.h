#pragma once
#include <cstdint>

namespace nx
{
    // Presentation only: an entity ID is meaningful only within its world epoch.
    struct StudioTraceActorFilter
    {
        std::uint32_t epoch=0,entity=0;
        bool active()const{return epoch!=0&&entity!=0;}
        void clear(){epoch=entity=0;}
        bool select(std::uint32_t world,std::uint32_t actor)
        {
            if(!world||!actor)return false;
            epoch=world;entity=actor;return true;
        }
        bool matches(std::uint32_t world,std::uint32_t actor)const
        {
            return !active()||(world==epoch&&actor==entity);
        }
        void observeWorld(std::uint32_t world)
        {
            if(active()&&world&&world!=epoch)clear();
        }
    };
}

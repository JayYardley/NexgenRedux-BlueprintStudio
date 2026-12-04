#pragma once
#include "bindings/bindings.h"
#include "script/script_host.h"
#include "tools/blueprint/native_compile.h"
#include "tools/blueprint/studio_script_objects.h"
#include <angelscript.h>

namespace nx
{
    // One isolated terrain module per active Studio viewport. The World owns
    // the native delegate, which keeps its script receiver and arrays alive.
    inline constexpr const char* studioTerrainPreviewModule="blueprint-terrain-preview";

    inline bool startStudioTerrainPreview(Services& services,World& world,const BlueprintDocument& document,
        size_t graph,size_t node,ScriptHost*& moduleHost,std::string& error)
    {
        if(!services.host||moduleHost||world.space().hasLand())
        {error="Terrain preview world or module is unavailable.";return false;}
        std::string source;
        if(!compileBlueprintTerrainPreview(document,graph,node,source,error))return false;
        // Only the synthetic screen's generator executes, never a project event.
        // Restore the gameplay world even if compiling or invoking the script fails.
        struct RestoreWorld
        {
            Services& services;World* previous;
            ~RestoreWorld(){services.world=previous;}
        } restore{services,services.world};
        services.world=&world;
        moduleHost=services.host;
        if(!moduleHost->compile(studioTerrainPreviewModule,"terrain-preview.as",source.data(),source.size()))
        {error="Could not compile the isolated terrain preview.";return false;}
        auto* type=moduleHost->findType(studioTerrainPreviewModule,"BP_NativeScreen");
        auto* object=type?moduleHost->create(type):nullptr;
        auto* enter=type?type->GetMethodByDecl("void onEnter()"):nullptr;
        const bool ok=object&&enter&&moduleHost->callMethod(object,enter);
        moduleHost->release(object);
        if(!ok||!world.space().hasLand())
        {error="Could not initialize the isolated terrain preview.";return false;}
        // Replay bounded native brush actions without invoking the authored continuation.
        std::vector<StudioTerrainBrush> brushes;size_t last=0;
        if(studioTerrainBrushes(document.graphs[graph],node,brushes,last))
            for(const auto& b:brushes)
            {
                auto& space=world.space();
                if(b.mode==1)space.raise(b.x,b.z,b.radius,b.amount);
                else if(b.mode==2)space.smooth(b.x,b.z,b.radius,b.amount);
                else space.paint(b.x,b.z,b.radius,{b.color[0],b.color[1],b.color[2],b.color[3]},b.amount);
            }
        error.clear();return true;
    }

    // Destruction order is important: release the delegate and its arrays before
    // discarding the script module. Also handles partially initialized previews.
    inline void releaseStudioPlacementWorld(World*& world,ScriptHost*& moduleHost)
    {
        if(world){destroy(world);world=nullptr;}
        if(moduleHost){moduleHost->discard(studioTerrainPreviewModule);moduleHost=nullptr;}
    }
}

#pragma once
#include "bindings/bindings.h"
#include "script/script_host.h"
#include "tools/blueprint/native_compile.h"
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

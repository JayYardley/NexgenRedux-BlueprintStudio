#pragma once
#include "tools/blueprint/native_document.h"
namespace nx
{
    struct BlueprintLocation { size_t graph=static_cast<size_t>(-1),node=static_cast<size_t>(-1); };
    struct BlueprintSourceSpan { size_t firstLine,lastLine; BlueprintLocation location; };
    using BlueprintSourceMap=std::vector<BlueprintSourceSpan>;
    // Map only executable statements and method headers, not unrelated closing braces.
    BlueprintLocation blueprintSourceLocation(const BlueprintSourceMap& map,size_t line);
    // A materialized local only, never a re-evaluated expression.
    std::string blueprintPausedPinLocal(const BlueprintDocument& doc,size_t graph,size_t node,const std::string& pin);
    size_t blueprintErrorLine(const std::string& error,const std::string& section);
    // Generates plain AngelScript. Source and map are unchanged on failure.
    bool compileBlueprint(const BlueprintDocument& document,std::string& source,std::string& error,
        BlueprintLocation* location=nullptr,BlueprintSourceMap* map=nullptr);
    // Compile only a unique stateless terrain callback and its bounded generator.
    // Never include authored gameplay events; source is unchanged on failure.
    bool compileBlueprintTerrainPreview(const BlueprintDocument& document,size_t graph,size_t node,std::string& source,std::string& error);
    struct BlueprintScreenOutput { std::string id,source,manifest; BlueprintSourceMap map; };
    bool compileBlueprintOwner(const BlueprintDocument& document,const std::string& owner,std::string& source,std::string& error,
        BlueprintLocation* location=nullptr,BlueprintSourceMap* map=nullptr,BlueprintBakeExport* offline=nullptr);
    bool compileBlueprintProject(const BlueprintDocument& document,std::vector<BlueprintScreenOutput>& output,std::string& error,
        BlueprintLocation* location=nullptr,BlueprintBakeExport* offline=nullptr);
    // A normal Redux screen, independent of Studio and its source format.
    bool compileBlueprintScreen(const BlueprintDocument& document,std::string& source,std::string& manifest,std::string& error,
        BlueprintLocation* location=nullptr,BlueprintSourceMap* map=nullptr);
}

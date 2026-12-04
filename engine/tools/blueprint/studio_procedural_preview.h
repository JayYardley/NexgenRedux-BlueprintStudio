#pragma once
#include "tools/blueprint/studio_script_objects.h"
#include "tools/blueprint/native_compile.h"

namespace nx
{
    inline bool studioProceduralAssetPath(const std::string& value)
    {
        const auto separator=value.find(':');
        if(separator==std::string::npos||separator+1==value.size()||value.size()>120||
           value.find("..")!=std::string::npos||value.find_first_of("\\\r\n")!=std::string::npos||
           value.find(':',separator+1)!=std::string::npos||value[separator+1]=='/')return false;
        const auto prefix=value.substr(0,separator);
        return prefix=="engine"||prefix=="shared"||prefix=="asset";
    }
    // Create a fresh document containing only the startup graph. Other lifecycle
    // events, custom constructors, behaviours, helpers and arbitrary source are
    // never executed by this bounded editor preview.
    inline bool studioProceduralPreviewSource(const BlueprintDocument& document,const std::string& owner,std::string& source,std::string& error)
    {
        const BlueprintDocument::Graph* startup=nullptr;
        for(const auto& g:document.graphs)if(g.owner==owner&&g.name=="onEnter"){startup=&g;break;}
        if(!startup){error="No startup graph.";return false;}
        if(!startup->widgetAsset.empty()||startup->sharedLibrary||startup->inlineMacro||!startup->objectType.empty())
        {error="Unsupported startup owner.";return false;}
        const auto safeType=[](const std::string& type)
        {
            for(const char* allowed:{"void","exec","bool","int","uint","float","double","string","Vec2","Vec3","Color","Entity@","Solid","Model@","Font@"})
                if(type==allowed)return true;
            return false;
        };
        for(const auto* fields:{&startup->fields,&startup->globals})
            for(const auto& field:*fields)
            {
                if(!safeType(field.type))
                {error="Unsupported startup field: "+field.name;return false;}
                if(field.initialized&&blueprintAssetDefaultType(field.type))
                {
                    std::vector<std::string> parts;
                    if(!blueprintFieldDefaultParts(field.type,field.value,parts)||parts.empty()||!studioProceduralAssetPath(parts[0]))
                    {error="Asset initializer is not a local project/engine path: "+field.name;return false;}
                    if(field.type=="Font@")
                    {
                        float size=0;
                        if(parts.size()!=2||!studioScriptNumber(parts[1],size)||size<1||size>128)
                        {error="Preview font initializer must be bounded.";return false;}
                    }
                }
            }
        const auto sites=studioScriptObjects(document,owner);
        unsigned landCount=0;
        for(size_t n=0;n<startup->nodes.size();++n)
        {
            const auto& node=startup->nodes[n];const auto& k=node.kind;
            const auto* base=blueprintSpec(k);BlueprintNodeSpec spec;
            if(!document.nodeSpec(*startup,node,spec))
            {error="Unresolved startup node: "+k;return false;}
            if(k=="space:sourced-land"||k=="space:sourced-region")
            {error="Sourced terrain retains a live script callback. Use Play; the isolated startup snapshot cannot retain it.";return false;}
            bool allowed=k=="entry"||k=="branch"||k=="sequence"||k=="repeat"||k=="flow:for-int"||k=="flow:for-uint"||
                k=="make:Vec2"||k=="make:Vec3"||k=="make:Color"||k=="null:entity"||
                k.starts_with("literal:")||k.starts_with("constant:color:")||k.starts_with("select:")||
                k.starts_with("capture:")||k.starts_with("local:set:")||k.starts_with("var:get:")||k.starts_with("var:set:")||
                k.starts_with("typed:")||(base&&!base->operation.empty());
            for(const char* api:{"api:Space:Space::spawn:Vec3","api:Space:Space::height:float,float",
                "api:Space:Space::land:uint,uint,float,float,float,bool","api:Space:Space::landColors:Color,Color,Color,Color,float,float",
                "api:Space:Space::sky:Color,Color","api:Space:Space::sun:Vec3,Color","api:Space:Space::fog:Color,float,float",
                "api:Space:Space::ground:float","api:Space:Space::shadows:float,float","api:Space:Space::farthest:float","api:Space:Space::set_impostors:float",
                "api:Maths:random:","api:Maths:random:float,float",
                "api:Entity:shape:Entity@,Solid,Color","api:Entity:model:Entity@,Model@","api:Entity:set_name:Entity@,string",
                "api:Entity:set_color:Entity@,Color","api:Entity:set_place:Entity@,Vec3","api:Entity:set_angles:Entity@,Vec3",
                "api:Entity:set_size:Entity@,Vec3","api:Entity:set_impostor:Entity@,bool","api:Entity:set_sway:Entity@,float",
                "api:Entity:get_place:Entity@","api:Entity:get_size:Entity@","api:Entity:get_angles:Entity@",
                "api:Assets:Assets::model:string","api:Assets:Assets::font:string,uint"})
                if(k==api){allowed=true;break;}
            if(!allowed||std::any_of(spec.inputs.begin(),spec.inputs.end(),[&](const auto& p){return !safeType(p.type);})||
                std::any_of(spec.outputs.begin(),spec.outputs.end(),[&](const auto& p){return !safeType(p.type);}))
            {error="Runtime-only or unsupported startup node: "+k;return false;}
            if(k=="api:Assets:Assets::model:string"||k=="api:Assets:Assets::font:string,uint")
            {
                std::string asset;
                if(!studioScriptInput(*startup,n,"name",asset))
                    for(const auto& link:startup->links)if(link.to==n&&link.input=="name"&&link.from<startup->nodes.size()&&
                        link.output=="value"&&startup->nodes[link.from].kind=="literal:string")asset=startup->nodes[link.from].ref;
                if(!studioProceduralAssetPath(asset)){error="Preview asset name must be a local literal.";return false;}
                if(k=="api:Assets:Assets::font:string,uint")
                {
                    float size=0;
                    if(!studioScriptScalar(*startup,n,"size",size)||size<1||size>128)
                    {error="Preview font size must be a bounded literal.";return false;}
                }
            }
            if(k=="api:Space:Space::land:uint,uint,float,float,float,bool")
            {
                const auto site=std::find_if(sites.begin(),sites.end(),[&](const auto& item)
                    {return item.graph<document.graphs.size()&& &document.graphs[item.graph]==startup&&item.node==n&&item.terrain;});
                if(++landCount>1||site==sites.end())
                {error="Preview supports one bounded, literal terrain generator.";return false;}
            }
        }
        BlueprintDocument isolated;isolated.create();
        for(auto& g:isolated.graphs)g.owner=owner;
        isolated.graphs.front()=*startup;
        return compileBlueprintOwner(isolated,owner,source,error);
    }
}

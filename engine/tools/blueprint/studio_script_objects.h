#pragma once
// Editor-only source-site inventory. Never executes AngelScript or alters the document.
#include "tools/blueprint/native_document.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace nx
{
    struct StudioScriptObject
    {
        size_t graph=0,node=0;
        std::string label,reason;
        bool marker=false,terrain=false,endless=false,callbackTerrain=false;
        float xyz[3]={};
        unsigned seed=0,squares=0,reach=2;
        float spacing=1,height=0,roughness=0.5f;
        bool island=false;
    };
    inline bool studioScriptNumber(const std::string& text,float& value)
    {
        char* end=nullptr;value=std::strtof(text.c_str(),&end);
        return end!=text.c_str()&&*end=='\0'&&std::isfinite(value);
    }
    inline bool studioScriptInput(const BlueprintDocument::Graph& g,size_t n,const std::string& pin,std::string& value)
    {
        if(n>=g.nodes.size())return false;
        if(std::any_of(g.links.begin(),g.links.end(),[&](const auto& l){return l.to==n&&l.input==pin;}))return false;
        for(const auto& v:g.nodes[n].values)if(v.pin==pin){value=v.value;return true;}
        return false;
    }
    inline bool studioScriptScalar(const BlueprintDocument::Graph& g,size_t n,const std::string& pin,float& value)
    {
        std::string v;
        if(studioScriptInput(g,n,pin,v))return studioScriptNumber(v,value);
        for(const auto& l:g.links)if(l.to==n&&l.input==pin&&l.from<g.nodes.size())
        {
            const auto& from=g.nodes[l.from];
            if(l.output!="value"||!(from.kind=="literal:float"||from.kind=="literal:int"||from.kind=="literal:uint"))return false;
            return studioScriptNumber(from.ref,value);
        }
        return false;
    }
    inline bool studioScriptPosition(const BlueprintDocument::Graph& g,size_t n,float* xyz)
    {
        std::string v;
        if(studioScriptInput(g,n,"place",v))
        {
            std::vector<std::string> parts;
            if(!blueprintInputComponents("Vec3",v,parts)||parts.size()!=3)return false;
            for(size_t i=0;i<3;++i)if(!studioScriptNumber(parts[i],xyz[i]))return false;
            return true;
        }
        for(const auto& l:g.links)if(l.to==n&&l.input=="place"&&l.from<g.nodes.size()&&l.output=="result"&&g.nodes[l.from].kind=="make:Vec3")
            return studioScriptScalar(g,l.from,"x",xyz[0])&&studioScriptScalar(g,l.from,"y",xyz[1])&&studioScriptScalar(g,l.from,"z",xyz[2]);
        return false;
    }
    // Only the unique, direct entry chain is eligible for static previews.
    // Branches, loops, disconnected nodes and functions remain source-site rows.
    inline std::vector<bool> studioScriptEntryChain(const BlueprintDocument::Graph& g)
    {
        std::vector<bool> direct(g.nodes.size(),false);
        if(g.name!="onEnter"||g.nodes.empty()||g.nodes[0].kind!="entry")return direct;
        size_t current=0;
        for(size_t i=0;i<g.nodes.size();++i)
        {
            if(direct[current])break;
            direct[current]=true;
            const auto& k=g.nodes[current].kind;
            if(k=="branch"||k=="sequence"||k=="repeat"||k.starts_with("flow:"))break;
            size_t next=g.nodes.size(),count=0;
            for(const auto& l:g.links)if(l.from==current&&l.output=="then"&&l.input=="in"&&l.to<g.nodes.size()){next=l.to;++count;}
            if(count!=1)break;
            size_t incoming=0;
            for(const auto& l:g.links)if(l.to==next&&l.input=="in")++incoming;
            if(incoming!=1)break;
            current=next;
        }
        return direct;
    }
    inline bool studioSeededTerrain(const std::string& k)
    {return k=="api:Space:Space::land:uint,uint,float,float,float,bool"||k=="api:Space:Space::endlessLand:uint,float,float,float,uint";}
    inline bool studioCallbackTerrain(const std::string& k)
    {return k=="space:sourced-land"||k=="space:sourced-region";}
    inline bool studioEditableTerrain(const StudioScriptObject& site)
    {return site.terrain||(site.callbackTerrain&&site.endless);}
    struct StudioTerrainBrush
    {
        unsigned mode=0; // 1 raise/lower, 2 smooth, 3 paint
        float x=0,z=0,radius=0,amount=0,color[4]={};
        size_t node=0;
    };
    inline unsigned studioTerrainBrushMode(const std::string& kind)
    {
        if(kind=="api:Space:Space::raise:float,float,float,float")return 1;
        if(kind=="api:Space:Space::smooth:float,float,float,float")return 2;
        if(kind=="api:Space:Space::paint:float,float,float,Color,float")return 3;
        return 0;
    }
    // Only literal consecutive brush actions immediately following the unique land
    // generator can be replayed without executing user code. Other terrain edits remain graph-only.
    inline bool studioTerrainBrushes(const BlueprintDocument::Graph& g,size_t terrain,std::vector<StudioTerrainBrush>& brushes,size_t& last)
    {
        brushes.clear();last=terrain;
        if(terrain>=g.nodes.size()||(!studioSeededTerrain(g.nodes[terrain].kind)&&!studioCallbackTerrain(g.nodes[terrain].kind)))return false;
        const auto direct=studioScriptEntryChain(g);
        if(!direct[terrain])return false;
        for(size_t i=0;i<512;++i)
        {
            size_t next=g.nodes.size();
            for(const auto& l:g.links)if(l.from==last&&l.output=="then"&&l.input=="in")next=l.to;
            if(next>=g.nodes.size())break;
            const auto mode=studioTerrainBrushMode(g.nodes[next].kind);
            if(!mode)break;
            StudioTerrainBrush b;b.mode=mode;b.node=next;
            if(!direct[next]||!studioScriptScalar(g,next,"x",b.x)||!studioScriptScalar(g,next,"z",b.z)||
                !studioScriptScalar(g,next,"radius",b.radius)||!studioScriptScalar(g,next,mode==1?"by":"amount",b.amount)||
                std::abs(b.x)>100000||std::abs(b.z)>100000||b.radius<=0||b.radius>100||
                (mode==1?std::abs(b.amount)>100:b.amount<0||b.amount>1))return false;
            if(mode==3)
            {
                std::string raw;std::vector<std::string> parts;
                if(!studioScriptInput(g,next,"color",raw)||!blueprintInputComponents("Color",raw,parts)||parts.size()!=4)return false;
                for(size_t j=0;j<4;++j)if(!studioScriptNumber(parts[j],b.color[j])||b.color[j]<0||b.color[j]>1)return false;
            }
            brushes.push_back(b);last=next;
        }
        for(size_t i=0;i<g.nodes.size();++i)
        {
            const auto& k=g.nodes[i].kind;
            if(studioTerrainBrushMode(k)&&std::none_of(brushes.begin(),brushes.end(),[&](const StudioTerrainBrush& b){return b.node==i;}))return false;
            if(k=="api:Space:Space::level:float,float,float,float,float"||k=="api:Space:Space::hole:float,float,float,bool"||
                (i!=terrain&&(studioCallbackTerrain(k)||studioSeededTerrain(k)))||k.starts_with("api:Space:Space::flatten:"))return false;
        }
        return true;
    }
    inline std::vector<StudioScriptObject> studioScriptObjects(const BlueprintDocument& doc,const std::string& owner)
    {
        std::vector<StudioScriptObject> rows;
        for(size_t gi=0;gi<doc.graphs.size();++gi)
        {
            const auto& g=doc.graphs[gi];
            if(g.owner!=owner&&doc.moduleForOwner(g.owner)!=owner)continue;
            const auto direct=studioScriptEntryChain(g);
            for(size_t ni=0;ni<g.nodes.size();++ni)
            {
                const auto& n=g.nodes[ni];const auto& k=n.kind;
                const auto* spec=blueprintSpec(k);
                const std::string call=spec?spec->call:std::string();
                const bool spawn3=call=="Space::spawn"||k=="spawn:box"||k=="spawn:plane";
                const bool spawn2=call=="Scene::spawn";
                const bool asset=k=="actor:spawn-asset";
                const bool land=studioSeededTerrain(k);
                const bool generator=land||k=="space:sourced-land"||k=="space:sourced-region"||k=="space:add-copy"||k=="space:set-copy"||call=="Space::endlessLand"||call=="Space::voxelHills"||call=="Space::voxels"||call=="Space::grass";
                const bool load=call=="Scene::load"||call=="Space::load";
                const bool drawing=k.starts_with("api:Canvas:")&&spec&&!spec->pure&&
                    (call=="rect"||call=="rectLine"||call=="roundRect"||call=="line"||call=="circle"||call=="image"||call=="imagePart"||call=="text"||call=="triangle"||call=="polygon");
                if(!(spawn3||spawn2||asset||generator||load||drawing))continue;
                if(asset&&g.owner==owner&&g.name=="onEnter")
                {
                    // Existing authored placement UI already represents valid constant asset sites.
                    std::string id,place;std::vector<std::string> parts;
                    const bool noPlaceLink=std::none_of(g.links.begin(),g.links.end(),[&](const auto& l){return l.to==ni&&l.input=="place";});
                    if(studioScriptInput(g,ni,"id",id)&&doc.visualAsset(id)&&noPlaceLink&&
                       (!studioScriptInput(g,ni,"place",place)||blueprintInputComponents("Vec3",place,parts)))continue;
                }
                StudioScriptObject row;row.graph=gi;row.node=ni;
                row.label=spec?spec->title:k;
                if(!n.displayName.empty())row.label=n.displayName;
                const bool startup=g.owner==owner&&g.name=="onEnter"&&direct[ni];
                if(drawing)row.reason="Draw command; no actor identity";
                else if(load)row.reason="Scene asset; inspect native scene";
                else if(k=="space:sourced-land"||k=="space:sourced-region")
                {
                    row.callbackTerrain=true;
                    // Direct, literal callback inputs permit isolated brush replay.
                    float reach=0;
                    const bool literal=std::none_of(g.links.begin(),g.links.end(),[&](const auto& l){return l.to==ni&&l.input!="in";});
                    std::string spacingText="2",reachText="2";
                    studioScriptInput(g,ni,"spacing",spacingText);studioScriptInput(g,ni,"reach",reachText);
                    if(startup&&g.kind=="event"&&g.widgetAsset.empty()&&!g.owner.starts_with("behaviour:")&&literal&&
                        studioScriptNumber(spacingText,row.spacing)&&row.spacing>=0.25f&&row.spacing<=100.f&&
                        studioScriptNumber(reachText,reach)&&reach>=1&&reach<=12&&std::floor(reach)==reach)
                    {row.endless=true;row.reach=static_cast<unsigned>(reach);}
                    row.reason=startup?"Callback terrain; isolated preview candidate":"Conditional callback; Play to evaluate";
                }
                else if(k=="space:add-copy"||k=="space:set-copy")row.reason="Native mesh copies; not independent actors";
                else if(!startup)row.reason="Dynamic / conditional / runtime site";
                else if(spawn3&&studioScriptPosition(g,ni,row.xyz))
                {row.marker=true;row.reason="Literal spawn site; graph editable";}
                else if(land)
                {
                    float seed=0,squares=0,reach=0;std::string island="false";
                    row.endless=call=="Space::endlessLand";
                    const bool dimensions=row.endless?
                        (studioScriptScalar(g,ni,"reach",reach)&&reach>=1&&reach<=12&&std::floor(reach)==reach):
                        (studioScriptScalar(g,ni,"squares",squares)&&squares>=32&&squares<=256&&std::floor(squares)==squares&&
                         (studioScriptInput(g,ni,"island",island)||
                          (std::none_of(g.links.begin(),g.links.end(),[&](const auto& l){return l.to==ni&&l.input=="island";})&&(island="false")=="false"))&&
                         (island=="true"||island=="false"));
                    if(dimensions&&studioScriptScalar(g,ni,"seed",seed)&&studioScriptScalar(g,ni,"spacing",row.spacing)&&
                       studioScriptScalar(g,ni,"height",row.height)&&studioScriptScalar(g,ni,"roughness",row.roughness)&&
                       seed>=0&&seed<=16777216.f&&std::floor(seed)==seed&&row.spacing>=0.25f&&row.spacing<=100&&
                       std::abs(row.height)<=1000&&row.roughness>=0&&row.roughness<=1)
                    {
                        row.terrain=true;row.seed=static_cast<unsigned>(seed);
                        row.squares=row.endless?0u:std::clamp((static_cast<unsigned>(squares)+63u)/64u*64u,64u,256u);
                        row.reach=row.endless?static_cast<unsigned>(reach):2u;
                        row.island=island=="true";row.reason=row.endless?"Seeded streamed terrain; preview eligible":"Literal terrain site; preview eligible";
                    }
                    else row.reason="Terrain inputs not statically resolved";
                }
                else if(generator)row.reason="Generator; requires isolated execution";
                else if(spawn2)row.reason="2D spawn; requires 2D preview";
                else row.reason="Unresolved position / asset; no fake actor";
                rows.push_back(std::move(row));
            }
        }
        return rows;
    }
}

#pragma once
#include "gpu/gpu.h"
#include "base/json_tree.h"
#include <string>
#include <cmath>

namespace nx::studioAppearance
{
    using gpu::Color;
    constexpr unsigned themeCount=5, visionCount=4;
    inline const char* themeName(unsigned i)
    {
        const char* names[]={"Dark","Light","Neutral grey","Xbox green","High contrast"};
        return names[i<themeCount?i:0];
    }
    inline const char* visionName(unsigned i)
    {
        const char* names[]={"Standard","Protanopia-friendly","Deuteranopia-friendly","Tritanopia-friendly"};
        return names[i<visionCount?i:0];
    }
    struct Palette
    {
        Color text,muted,accent,canvas,chrome,panel,raised,border,field,action,selected,node;
        Color hover{},grid{},gridMajor{},success{},warning{},danger{};
    };
    inline Color mix(Color a,Color b,float t)
    {return {a.r+(b.r-a.r)*t,a.g+(b.g-a.g)*t,a.b+(b.b-a.b)*t,1};}
    inline Palette palette(unsigned theme)
    {
        // Theme indices are part of saved editor preferences and shared profiles.
        // Keep surfaces quiet; the accent identifies the current action/selection.
        Palette p{};
        switch(theme)
        {
        case 1:p={{.105f,.125f,.16f,1},{.34f,.37f,.42f,1},{.13f,.35f,.63f,1},
            {.92f,.925f,.932f,1},{.965f,.966f,.97f,1},{.952f,.954f,.96f,1},{.995f,.995f,1,1},
            {.71f,.735f,.77f,1},{.99f,.99f,.995f,1},{.82f,.875f,.95f,1},{.75f,.835f,.94f,1},{.99f,.995f,1,1}};break;
        case 2:p={{.94f,.94f,.95f,1},{.70f,.70f,.73f,1},{.69f,.76f,.94f,1},
            {.092f,.09f,.099f,1},{.121f,.119f,.13f,1},{.16f,.155f,.174f,1},{.205f,.20f,.22f,1},
            {.31f,.30f,.34f,1},{.108f,.105f,.12f,1},{.235f,.24f,.30f,1},{.26f,.27f,.35f,1},{.138f,.133f,.152f,1}};break;
        case 3:p={{.93f,.96f,.91f,1},{.67f,.73f,.65f,1},{.58f,.86f,.30f,1},
            {.06f,.07f,.062f,1},{.084f,.097f,.086f,1},{.112f,.126f,.114f,1},{.158f,.175f,.151f,1},
            {.27f,.30f,.26f,1},{.07f,.085f,.073f,1},{.19f,.27f,.14f,1},{.22f,.32f,.15f,1},{.095f,.111f,.097f,1}};break;
        case 4:p={{1,1,1,1},{.86f,.86f,.86f,1},{1,.88f,.15f,1},
            {0,0,0,1},{.025f,.025f,.025f,1},{.06f,.06f,.06f,1},{.12f,.12f,.12f,1},
            {.78f,.78f,.78f,1},{0,0,0,1},{.17f,.21f,.27f,1},{.20f,.28f,.36f,1},{.035f,.035f,.035f,1}};break;
        default:p={{.91f,.93f,.95f,1},{.66f,.69f,.74f,1},{.49f,.74f,1,1},
            {.065f,.073f,.086f,1},{.085f,.095f,.11f,1},{.112f,.124f,.143f,1},{.155f,.172f,.196f,1},
            {.255f,.282f,.32f,1},{.075f,.085f,.101f,1},{.16f,.25f,.37f,1},{.19f,.29f,.43f,1},{.103f,.116f,.137f,1}};break;
        }
        p.hover=mix(p.raised,p.text,theme==4?.10f:.055f);
        p.grid=mix(p.canvas,p.text,theme==4?.045f:.025f);
        p.gridMajor=mix(p.canvas,p.text,theme==4?.11f:.065f);
        p.success=theme==1?Color{.12f,.39f,.27f,1}:Color{.48f,.80f,.62f,1};
        p.warning=theme==1?Color{.46f,.28f,.04f,1}:Color{.93f,.75f,.42f,1};
        p.danger=theme==1?Color{.67f,.17f,.22f,1}:Color{.99f,.53f,.55f,1};
        return p;
    }
    inline float luminance(Color c)
    {
        const auto linear=[](float v){return v<=.04045f?v/12.92f:powf((v+.055f)/1.055f,2.4f);};
        return .2126f*linear(c.r)+.7152f*linear(c.g)+.0722f*linear(c.b);
    }
    inline float contrast(Color a,Color b)
    {
        const float x=luminance(a),y=luminance(b);
        return (fmaxf(x,y)+.05f)/(fminf(x,y)+.05f);
    }
    inline Color readable(Color fill)
    {
        return luminance(fill)>.179f?Color{0,0,0,1}:Color{1,1,1,1};
    }
    inline Color onSurface(Color ink,Color surface,float minimum=4.5f)
    {
        const Color toward=readable(surface),original=ink;
        for(unsigned i=0;i<20&&contrast(ink,surface)<minimum;++i)
            ink=mix(original,toward,static_cast<float>(i+1)/20.f);
        return ink;
    }
    // Store RGB as 1 + the packed value, reserving 0 for the preset accent.
    inline bool parseAccent(const std::string& value,unsigned& result)
    {
        if(value.empty()||value=="Default"){result=0;return true;}
        const size_t start=value[0]=='#'?1u:0u;
        if(value.size()!=start+6)return false;
        unsigned rgb=0;
        for(size_t i=start;i<value.size();++i)
        {
            const char c=value[i];
            const unsigned digit=c>='0'&&c<='9'?static_cast<unsigned>(c-'0'):
                c>='a'&&c<='f'?static_cast<unsigned>(c-'a'+10):
                c>='A'&&c<='F'?static_cast<unsigned>(c-'A'+10):16u;
            if(digit>=16)return false;
            rgb=rgb*16+digit;
        }
        result=rgb+1;return true;
    }
    inline std::string accentText(unsigned value)
    {
        if(!value||value>0x1000000u)return "Default";
        const unsigned rgb=value-1;const char digits[]="0123456789ABCDEF";
        std::string text="#000000";
        for(unsigned i=0;i<6;++i)text[6-i]=digits[(rgb>>(i*4))&15u];
        return text;
    }
    inline Palette customized(unsigned theme,unsigned accent)
    {
        auto p=palette(theme);
        if(!accent||accent>0x1000000u)return p;
        const unsigned rgb=accent-1;
        const Color raw={static_cast<float>((rgb>>16)&255u)/255.f,
            static_cast<float>((rgb>>8)&255u)/255.f,static_cast<float>(rgb&255u)/255.f,1};
        const Color toward=readable(p.raised);
        p.action=mix(p.raised,raw,.20f);p.selected=mix(p.raised,raw,.28f);
        if(contrast(p.text,p.action)<4.5f)p.action=p.raised;
        if(contrast(p.text,p.selected)<4.5f)p.selected=p.raised;
        p.accent=raw;
        for(unsigned i=0;i<20;++i)
        {
            if(contrast(p.accent,p.raised)>=4.5f&&contrast(p.accent,p.canvas)>=4.5f&&
               contrast(p.accent,p.field)>=4.5f&&contrast(p.accent,p.hover)>=4.5f&&
               contrast(p.accent,p.action)>=4.5f&&contrast(p.accent,p.selected)>=4.5f)break;
            p.accent=mix(raw,toward,static_cast<float>(i+1)/20.f);
        }
        return p;
    }
    struct Profile
    {
        unsigned theme=0,vision=0,accent=0,wireWidth=1;
        bool shapes=false;
    };
    inline std::string exportProfile(const Profile& p)
    {
        return "{\"version\":1,\"kind\":\"StudioAppearance\",\"theme\":"+std::to_string(p.theme)+
            ",\"vision\":"+std::to_string(p.vision)+",\"accent\":\""+accentText(p.accent)+
            "\",\"wireWidth\":"+std::to_string(p.wireWidth)+",\"shapes\":"+(p.shapes?"true":"false")+"}\n";
    }
    inline bool importProfile(const char* bytes,size_t length,Profile& result)
    {
        JsonTree tree;
        if(!bytes||!length||length>4096||!tree.parse(bytes,length))return false;
        const auto root=tree.root();
        if(!root["version"].isNumber()||root["version"].number()!=1||!root["kind"].isString()||
            std::string(root["kind"].text())!="StudioAppearance"||
            root["shapes"].type()!=JsonTree::Type::Bool||!root["accent"].isString())return false;
        Profile staged;
        const auto read=[&](const char* key,unsigned lo,unsigned hi,unsigned& out)
        {
            const auto v=root[key];const float n=v.number();
            if(!v.isNumber()||!std::isfinite(n)||n<static_cast<float>(lo)||n>static_cast<float>(hi)||floorf(n)!=n)return false;
            out=static_cast<unsigned>(n);return true;
        };
        if(!read("theme",0,themeCount-1,staged.theme)||!read("vision",0,visionCount-1,staged.vision)||
            !read("wireWidth",1,3,staged.wireWidth)||!parseAccent(root["accent"].text(),staged.accent))return false;
        staged.shapes=root["shapes"].flag();result=staged;return true;
    }
    // Semantic groups: boolean, string, decimal, integer, vector, object.
    // These palettes aid discrimination; they are not simulated vision or a
    // claim of clinical accessibility. Shapes provide an independent cue.
    inline Color pin(unsigned group,unsigned vision,unsigned theme)
    {
        const Color normal[]={{.95f,.39f,.45f,1},{.84f,.47f,.90f,1},{.46f,.83f,.48f,1},{.34f,.82f,.81f,1},{.96f,.71f,.32f,1},{.27f,.65f,.98f,1}};
        const Color rg[]={{.97f,.65f,.10f,1},{.76f,.63f,.95f,1},{.23f,.73f,.94f,1},{.94f,.91f,.32f,1},{.91f,.56f,.78f,1},{.64f,.78f,.90f,1}};
        const Color by[]={{.96f,.45f,.37f,1},{.92f,.62f,.79f,1},{.28f,.83f,.64f,1},{.67f,.85f,.84f,1},{.98f,.76f,.62f,1},{.73f,.77f,.92f,1}};
        const unsigned at=group<6?group:5;
        Color result=vision==3?by[at]:vision==1||vision==2?rg[at]:normal[at];
        if(theme==1){result.r*=.52f;result.g*=.52f;result.b*=.52f;}
        return result;
    }
}

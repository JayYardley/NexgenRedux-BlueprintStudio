#pragma once
#include "gpu/gpu.h"
#include <math.h>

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
    };
    inline Palette palette(unsigned theme)
    {
        switch(theme)
        {
        case 1:return {{.10f,.13f,.17f,1},{.30f,.34f,.40f,1},{.04f,.29f,.58f,1},
            {.94f,.95f,.97f,1},{.88f,.90f,.93f,1},{.91f,.92f,.94f,1},{.80f,.84f,.89f,1},
            {.49f,.55f,.63f,1},{.98f,.98f,.99f,1},{.66f,.79f,.92f,1},{.60f,.75f,.90f,1},{.96f,.97f,.99f,1}};
        case 2:return {{.94f,.94f,.94f,1},{.70f,.70f,.70f,1},{.72f,.84f,.97f,1},
            {.10f,.10f,.10f,1},{.15f,.15f,.15f,1},{.19f,.19f,.19f,1},{.25f,.25f,.25f,1},
            {.38f,.38f,.38f,1},{.12f,.12f,.12f,1},{.25f,.32f,.40f,1},{.28f,.36f,.45f,1},{.13f,.13f,.13f,.96f}};
        case 3:return {{.93f,.97f,.92f,1},{.65f,.77f,.64f,1},{.64f,.91f,.28f,1},
            {.04f,.08f,.04f,1},{.07f,.13f,.07f,1},{.10f,.16f,.10f,1},{.15f,.23f,.13f,1},
            {.29f,.42f,.23f,1},{.06f,.12f,.06f,1},{.23f,.37f,.12f,1},{.26f,.40f,.16f,1},{.06f,.12f,.07f,.96f}};
        case 4:return {{1,1,1,1},{.86f,.86f,.86f,1},{1,.88f,.15f,1},
            {0,0,0,1},{.04f,.04f,.04f,1},{.08f,.08f,.08f,1},{.14f,.14f,.14f,1},
            {.78f,.78f,.78f,1},{0,0,0,1},{.20f,.25f,.32f,1},{.22f,.30f,.40f,1},{0,0,0,1}};
        default:return {{.88f,.91f,.96f,1},{.57f,.65f,.76f,1},{.27f,.65f,.98f,1},
            {.043f,.063f,.095f,1},{.075f,.105f,.155f,1},{.095f,.125f,.175f,1},{.135f,.18f,.245f,1},
            {.23f,.31f,.42f,1},{.065f,.09f,.135f,1},{.12f,.30f,.52f,1},{.15f,.31f,.50f,1},{.065f,.095f,.145f,.96f}};
        }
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

#pragma once
#include <vector>

namespace nx::studioProjects
{
    // One catalogue drives the native picker, its descriptions and hit targets.
    // Illustration IDs retain the existing authored thumbnail identities.
    struct Starter
    {
        const char* id;
        const char* name;
        const char* summary;
        const char* description;
        const char* controls;
        unsigned illustration,category;
    };
    inline constexpr Starter starters[]={
        {"blank","My Project","An open canvas","A clean project with editable lifecycle graphs. Build your own scene and gameplay.","Start with the node library.",0,0},
        {"first-person","First Person","Movement, aim and fire","A playable training range with first-person movement, targets and an editable weapon system.","WASD move / mouse look\nSpace jump / F fire\nShift aim",1,1},
        {"third-person","Third Person","Character and chase camera","A character arena with traversal, a following camera and target practice.","WASD move / mouse look\nSpace jump / F fire\nShift aim",2,1},
        {"flight","Flight","Aerial checkpoint course","Fly an ordered checkpoint course with boost, a timer and an editable aircraft.","WASD move / mouse steer\nSpace boost / Shift restart",4,1},
        {"rolling-ball","Rolling Ball","Momentum and checkpoints","A physics course with a rolling ball, obstacles, ordered checkpoints and a timer.","WASD roll / Space jump\nShift restart",5,1},
        {"cinematic","Cinematic Showcase","Camera and stage lighting","An editable camera sequence, staged reveal and animated lighting cues.","Space replays the sequence.",3,2},
        {"hud-health","Segmented Health HUD","Responsive game interface","A segmented health display with editable styling, layout and gameplay bindings.","Open the UI tab to design.",6,2},
        {"bouncing-sphere","Bouncing Sphere","Physics and material study","A compact physics scene with a bouncing sphere, reset controls and a motion readout.","Play to explore the physics.",7,3},
        {"redux-tiles","Nexgen Redux Tiles","Editable tilemap game","Build and paint a native tilemap with editable map and gameplay nodes.","Space water / Shift path\nBackspace grass",8,1},
        {"digger","Digger","Grid puzzle and movement","An editable digging puzzle with gems, rocks, gravity and restart logic.","Arrow keys move\nSpace restart after a round",9,1},
        {"lighting-lab","Lighting Lab","Materials and illumination","A material gallery with moving lights, day/night controls and reflection comparisons.","Play to compare the materials.",10,3},
        {"physics-playground","Physics Playground","Constraints and impulses","A native physics workshop with rope, spring and hinge experiments.","Play to try the constraints.",11,3},
        {"terrain-lab","Terrain Lab","Terrain and mesh instances","A bounded terrain study with height and biome graphs, an orbit camera and LOD controls.","Play to explore the terrain.",12,3}
    };
    inline constexpr unsigned count=static_cast<unsigned>(sizeof(starters)/sizeof(starters[0]));
    inline constexpr unsigned pageSize=6,categoryCount=4;
    inline const char* categoryName(unsigned category)
    {
        const char* names[]={"All starters","Games","UI & scenes","Labs"};
        return names[category<categoryCount?category:0];
    }
    inline const char* label(unsigned index)
    {return index==0?"Blank":starters[index<count?index:0].name;}
    inline std::vector<unsigned> visible(unsigned category)
    {
        std::vector<unsigned> result;
        for(unsigned i=0;i<count;++i)if(!category||starters[i].category==category)result.push_back(i);
        return result;
    }
    struct Bounds
    {
        float x,y,width,height;
        bool contains(float px,float py) const
        {return px>=x&&px<x+width&&py>=y&&py<y+height;}
    };
    inline Bounds card(unsigned slot)
    {return {280.f+344.f*static_cast<float>(slot%2),208.f+102.f*static_cast<float>(slot/2),332,94};}
    inline Bounds categoryTab(unsigned category)
    {return {280.f+172.f*static_cast<float>(category),166,160,30};}
    inline constexpr Bounds previousPage{824,514,62,28},nextPage{896,514,62,28};
    inline constexpr Bounds nameField{280,574,678,38},createButton{984,574,250,38};
}

#include "scene/offline_model_bake.h"
#include "assets/asset_scope.h"
#include <cstdlib>
#include <angelscript.h>
#include "app/blueprint_workspace.h"
#include "tools/blueprint/native_compile.h"
#include "tools/blueprint/native_assets.h"
#include "studio_deploy_embedded.h"
#include "tools/blueprint/graph_geometry.h"
#include "tools/blueprint/studio_diff.h"
#include "tools/blueprint/studio_appearance.h"
#include "tools/blueprint/native_import.h"
#include "tools/blueprint/studio_script_objects.h"
#include "tools/blueprint/studio_forest_preview.h"
#include "tools/blueprint/studio_procedural_preview.h"
#include "script/script_host.h"
#include "script/debugger.h"
#include "script/breakpoint_value.h"
#include "script/source_fingerprint.h"
#include "screens/screens.h"
#include "bindings/bindings.h"
#include "assets/assets.h"
#include "assets/model.h"
#include "base/log.h"
#include "base/memory.h"
#include "audio/audio.h"
#include "base/json_tree.h"
#include "base/curve.h"
#include "base/json_value.h"
#include "scene/world.h"
#include "ui/ui.h"
#include "canvas/canvas.h"
#include "input/input.h"
#include "platform/platform.h"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <cstring>
#include <cstdio>
#include <unordered_map>
#include <cctype>

namespace nx
{
    namespace
    {
        constexpr float kTop = 76;
        // Shared menu-bar geometry for class tools, in logical Studio coordinates.
        struct ClassToolButton { StudioPanel panel; const char* label; float x,width; };
        constexpr ClassToolButton classToolButtons[]={
            {StudioPanel::ClassDefaults,"Class Defaults",340,124},
            {StudioPanel::ClassSettings,"Class Settings",470,124},
            {StudioPanel::Events,"Events",600,80}
        };
        constexpr float classFindX=686,classFindWidth=80,classContextX=776,graphBackX=776,graphForwardX=818,graphHistoryWidth=38,graphMarkX=866,graphMarkWidth=96,graphMarksX=968,graphMarksWidth=76,graphFocusX=1050,graphFocusWidth=76,graphContextX=1132;
        constexpr float kBaseWidth=1280,kBaseHeight=720;
        constexpr float kNodeWidth = 196, kNodeHeight = 72;
        // Each native pin is provided by the generated catalogue.
        constexpr float kPinStart=38, kPinStep=22;
        constexpr const char* variableTypes[]={"bool","int","uint","int64","uint64","float","double","string","Vec2","Vec3","Color","Quat","Playlist@","WebSocket@","Widget@","Thread@","Channel@","Samples@","AudioStream@","Sound@","Voice","Curve@","Batch@","Packed@","Zip@","Font@","Texture@","Model@","array<int>","array<uint>","array<float>","array<bool>","array<string>","array<Vec2>","array<Color>","array<Entity@>","array<Texture@>","array<Model@>","array<Sound@>","array<Font@>","array<Widget@>","BP_MapInt","BP_MapString","BP_SetInt","BP_SetString"};
        // Single active Studio workspace (the platform owns its editor lease).
        studioAppearance::Palette g_studioPalette=studioAppearance::palette(0);
        unsigned appearanceTheme=0,appearanceVision=0,appearanceWireWidth=1,appearanceAccent=0;
        bool appearanceShapes=false;
        const Color& text=g_studioPalette.text;
        const Color& muted=g_studioPalette.muted;
        const Color& accent=g_studioPalette.accent;
        const Color& studioCanvas=g_studioPalette.canvas;
        const Color& studioChrome=g_studioPalette.chrome;
        const Color& studioPanel=g_studioPalette.panel;
        const Color& studioRaised=g_studioPalette.raised;
        const Color& studioBorder=g_studioPalette.border;
        const Color& studioField=g_studioPalette.field;
        const Color& studioAction=g_studioPalette.action;
        const Color& studioSelected=g_studioPalette.selected;
        const Color& studioNodeBody=g_studioPalette.node;
        void applyAppearance(unsigned theme,unsigned vision,bool shapes,unsigned customAccent,unsigned wireWidth)
        {
            appearanceTheme=theme;appearanceVision=vision;appearanceShapes=shapes;
            appearanceAccent=customAccent;appearanceWireWidth=wireWidth;
            g_studioPalette=studioAppearance::customized(theme,customAccent);
        }
        unsigned studioPropertyColumns(bool wide,float){return wide?1u:3u;}
        const char* studioPropertyLabel(const char* name)
        {
            const std::string key=name;
            if(key=="minWidth")return "Min width";
            if(key=="maxWidth")return "Max width";
            if(key=="minHeight")return "Min height";
            if(key=="maxHeight")return "Max height";
            if(key=="columnWidth")return "Column width";
            if(key=="rowHeight")return "Row height";
            if(key=="gridSlot")return "Grid slot";
            if(key=="scaleMode")return "Scale mode";
            if(key=="grow")return "Fill weight";
            if(key=="self")return "Self alignment";
            return name;
        }
        Color studioShade(Color color,float scale,float alpha=1)
        {return {std::clamp(color.r*scale,0.f,1.f),std::clamp(color.g*scale,0.f,1.f),std::clamp(color.b*scale,0.f,1.f),alpha};}
        Color studioCategory(const std::string& kind,const BlueprintNodeSpec* spec)
        {
            if(kind=="entry"||kind.rfind("event:",0)==0)return {0.83f,0.45f,0.10f,1};
            if(kind=="branch"||kind=="sequence"||kind=="repeat"||kind.rfind("flow:",0)==0||(spec&&spec->category=="Logic"))return {0.75f,0.20f,0.40f,1};
            if(kind=="camera:sequence"||kind.rfind("timeline:",0)==0||kind.rfind("curve:",0)==0)return {0.53f,0.33f,0.83f,1};
            if(kind.rfind("var:",0)==0||kind.rfind("global:",0)==0||kind.rfind("typed:",0)==0||kind.rfind("literal:",0)==0||(spec&&spec->pure))return {0.15f,0.56f,0.34f,1};
            return {0.13f,0.43f,0.78f,1};
        }
        void studioButton(Canvas& c,float x,float y,float w,float h,Color fill,Color edge=studioBorder)
        {c.roundRect(x,y,w,h,5,fill);c.roundLine(x,y,w,h,5,1,edge);}
        constexpr float comboRowHeight=24;
        float comboMenuTop(float y,float height,unsigned rows,float bottom)
        {
            const float listHeight=comboRowHeight*rows;
            return y+height+listHeight<=bottom?y+height:y-listHeight;
        }
        void studioCombo(Canvas& c,Asset& font,float x,float y,float width,const std::string& value,float height=comboRowHeight)
        {
            c.rect(x,y,width,height,studioField);
            c.roundLine(x,y,width,height,2,1,studioBorder);
            c.push();c.clip(x+4,y,std::max(0.f,width-24),height);
            c.text(font,value.c_str(),x+6,y+std::max(0.f,(height-18)*0.5f),text);
            c.pop();
            const float arrow=x+width-12,mid=y+height*0.5f;
            c.line(arrow-4,mid-2,arrow,mid+2,1.5f,text);
            c.line(arrow,mid+2,arrow+4,mid-2,1.5f,text);
        }
        void studioComboOption(Canvas& c,Asset& font,float x,float y,float width,const std::string& label,bool selected,bool hover,float height=comboRowHeight)
        {
            c.rect(x,y,width,height,hover?studioAction:selected?studioSelected:studioChrome);
            c.push();c.clip(x+4,y,std::max(0.f,width-24),height);
            c.text(font,label.c_str(),x+7,y+(height-18)*0.5f,text);
            c.pop();
            if(selected)
            {
                c.line(x+width-17,y+12,x+width-13,y+16,1.5f,accent);
                c.line(x+width-13,y+16,x+width-6,y+8,1.5f,accent);
            }
        }
        void studioSection(Canvas& c,float x,float y,float w,float h)
        {c.gradient(x,y,w,h,studioRaised,studioPanel);c.rect(x,y+h-1,w,1,studioBorder);}
        // Native, lightweight illustrated starter thumbnails; not gameplay screenshots.
        void studioTemplateThumbnail(Canvas& c,unsigned type,float x,float y,float w,float h)
        {
            c.push();c.clip(x,y,w,h);c.translate(x,y);c.scale(w/100.f,h/64.f);
            const Color cyan{0.28f,0.75f,0.97f,1},green{0.30f,0.78f,0.50f,1},gold{0.96f,0.68f,0.28f,1},violet{0.65f,0.44f,0.94f,1};
            c.gradient(0,0,100,64,{0.13f,0.26f,0.40f,1},studioCanvas);
            if(type==0)
            {
                for(unsigned i=0;i<5;++i)c.line(10+20.f*i,0,10+20.f*i,64,1,studioBorder);
                for(unsigned i=0;i<4;++i)c.line(0,8+16.f*i,100,8+16.f*i,1,studioBorder);
                c.roundLine(14,18,72,28,4,1.5f,cyan);c.line(44,32,56,32,2,cyan);c.line(50,26,50,38,2,cyan);
            }
            else if(type==6)
            {
                c.roundRect(8,8,84,48,5,studioChrome);
                for(unsigned i=0;i<7;++i)c.rect(14+10.5f*i,16,8,8,i<5?green:studioBorder);
                c.roundRect(14,32,30,16,3,studioRaised);c.roundRect(50,32,36,16,3,studioAction);
            }
            else if(type==12)
            {
                c.circle(80,12,6,gold);
                c.triangle({0,56},{24,20},{60,56},green,studioRaised,green);
                c.triangle({36,56},{68,30},{100,56},green,cyan,studioRaised);
                c.rect(0,56,100,8,studioChrome);
                for(unsigned i=0;i<4;++i)c.circle(12+22.f*i,49-3.f*(i%2),3,studioBorder);
            }
            else if(type==11)
            {
                c.rect(0,54,100,10,studioChrome);c.line(10,8,90,8,3,studioRaised);c.line(22,8,33,40,2,cyan);c.circle(33,40,7,cyan);
                for(unsigned i=0;i<6;++i)c.line(51+(i%2?5.f:-5.f),12+5.f*i,51+(i%2?-5.f:5.f),17+5.f*i,1.5f,gold);
                c.rect(45,42,12,10,gold);c.rect(73,17,14,36,violet);
            }
            else if(type==10)
            {
                c.rect(0,36,100,28,studioChrome);c.circle(20,13,6,gold);
                for(unsigned i=0;i<3;++i){c.rect(15+30.f*i,45,15,7,studioRaised);c.circle(22+30.f*i,33,11,i==0?cyan:i==1?gold:violet);c.circle(19+30.f*i,29,3,Color{0.96f,0.96f,1,1});}
            }
            else if(type>=8)
            {
                for(unsigned row=0;row<4;++row)for(unsigned col=0;col<7;++col)
                {
                    const bool stone=(row==3||((row+col*3)%7==0));const bool tile=type==8;
                    c.rect(2+14.f*col,3+15.f*row,13,14,stone?studioBorder:tile?Color{0.19f,0.44f,0.30f,1}:Color{0.42f,0.26f,0.15f,1});
                }
                c.rect(17,18,11,12,gold);c.circle(65,25,5,cyan);c.circle(79,40,6,type==8?green:Color{0.65f,0.64f,0.60f,1});
            }
            else
            {
                c.rect(0,35,100,29,{0.10f,0.17f,0.22f,1});
                for(unsigned i=0;i<6;++i)c.line(50,35,static_cast<float>(i)*25-12,64,1,studioBorder);
                for(unsigned i=0;i<4;++i)c.line(0,38+static_cast<float>(i*i)*3,100,38+static_cast<float>(i*i)*3,1,studioBorder);
                if(type==1||type==2)
                {
                    c.rect(12,18,16,23,studioRaised);c.rect(74,24,14,18,studioBorder);
                    if(type==1){c.line(44,30,56,30,1.5f,cyan);c.line(50,24,50,36,1.5f,cyan);c.rect(63,48,26,16,studioRaised);}
                    else {c.circle(50,26,5,gold);c.roundRect(44,32,12,16,3,cyan);c.line(47,47,42,57,3,cyan);c.line(53,47,58,57,3,cyan);}
                }
                else if(type==3)
                {
                    c.roundLine(11,9,78,46,2,1.5f,cyan);c.rect(17,13,12,9,violet);c.triangle({29,15},{37,12},{37,24},violet,violet,violet);
                    for(unsigned i=0;i<3;++i){c.circle(24+26.f*i,47-6.f*(i%2),3,gold);if(i)c.line(24+26.f*(i-1),47-6.f*((i-1)%2),24+26.f*i,47-6.f*(i%2),1.5f,gold);}
                }
                else if(type==4)
                {
                    c.triangle({50,12},{18,38},{82,38},cyan,studioAction,studioAction);c.triangle({50,12},{41,42},{59,42},gold,gold,gold);
                    c.line(44,45,37,58,2,violet);c.line(56,45,63,58,2,violet);
                }
                else
                {
                    const float bx=type==5?30.f:66.f,by=type==5?43.f:23.f;
                    if(type==5){c.line(8,55,46,38,4,green);c.line(46,38,92,52,4,green);}
                    else for(unsigned i=0;i<5;++i)c.circle(17+11.f*i,47-0.8f*static_cast<float>(i*i),1.6f,gold);
                    c.circle(bx,by,10,cyan);c.circle(bx-3,by-3,3,{0.79f,0.92f,1,1});
                }
            }
            c.pop();c.roundLine(x,y,w,h,4,1,studioBorder);
        }
        std::string projectGameFolder(const std::string& name)
        {return "bp-game-"+scriptFingerprint(name.data(),name.size());}
        bool in(float x, float y, float left, float top, float right, float bottom)
        { return x >= left && x < right && y >= top && y < bottom; }
        constexpr Color nodeColours[]={{0.20f,0.34f,0.48f,1},{0.59f,0.23f,0.24f,1},{0.25f,0.47f,0.31f,1},{0.63f,0.40f,0.17f,1},{0.35f,0.30f,0.57f,1},{0.18f,0.48f,0.51f,1},{0.54f,0.29f,0.46f,1},{0.35f,0.37f,0.40f,1}};
        Color rgbColour(unsigned colour,Color fallback)
        {
            if(!colour)return fallback;
            if(colour<8)return nodeColours[colour];
            return {static_cast<float>((colour>>16)&255u)/255.f,static_cast<float>((colour>>8)&255u)/255.f,static_cast<float>(colour&255u)/255.f,1};
        }
        std::string title(const BlueprintDocument::Node& node)
        {
            if(!node.displayName.empty())return node.displayName;
            if(node.kind=="camera:orbit-timed")return "Orbit camera (timed)";
            if(node.kind=="spawn:plane")return "Spawn floor plane";
            if(node.kind=="render:space")return "Render 3D scene";
            if(node.kind.rfind("capture:",0)==0)return "Capture "+node.ref;
            if(node.kind.rfind("typed:",0)==0)return std::string(node.kind.ends_with(":get")?"Get ":"Set ")+node.ref;
            if(node.kind.rfind("global:",0)==0)return (node.kind.rfind("global:get:",0)==0?"Get global ":"Set global ")+node.ref;
            if(node.kind.rfind("var:",0)==0)return (node.kind.rfind("var:get:",0)==0?"Get ":"Set ")+node.ref;
            if(blueprintNamedCall(node.kind)||node.kind.rfind("data:",0)==0||node.kind=="actor:is-class"||node.kind=="actor:cast-class")
                if(const auto* spec=blueprintSpec(node.kind))return spec->title+": "+node.ref;
            if(node.kind=="attach:behaviour")return "Attach "+node.ref;
            if(node.kind=="attach:direct")return "Attach directly: "+node.ref;
            if(node.kind=="level:attach")return "Attach named: "+node.ref;
            if(const auto* spec=blueprintSpec(node.kind))return spec->title;
            if (node.kind.rfind("api:", 0) == 0)
            {
                const auto start = node.kind.find(':', 4);
                if (start != std::string::npos)
                {
                    // Native qualified names contain ::; retain the original signature in Details.
                    const auto end = node.kind.rfind(':');
                    if (end > start) return node.kind.substr(start + 1, end - start - 1);
                }
            }
            return node.kind;
        }
        float pinY(size_t row){return kPinStart+static_cast<float>(row)*kPinStep;}
        unsigned pinGroup(const std::string& type)
        {
            if(type=="bool")return 0;
            if(type=="string")return 1;
            if(type=="float"||type=="double")return 2;
            if(type=="int"||type=="uint"||type=="int64"||type=="uint64")return 3;
            if(type=="Vec2"||type=="Vec3"||type=="Color"||type=="Quat"||type.rfind("local:",0)==0)return 4;
            return 5;
        }
        Color pinColor(const std::string& type)
        {
            if(type=="exec")return text;
            if(!appearanceVision&&appearanceAccent&&pinGroup(type)==5)return accent;
            if(!appearanceVision&&!appearanceTheme)
            {
                if(type.rfind("local:",0)==0)return {0.95f,0.68f,0.35f,1};
                if(pinGroup(type)==5)return accent;
            }
            return studioAppearance::pin(pinGroup(type),appearanceVision,appearanceTheme);
        }
        bool appendCharacter(std::string& value,u32 ch,size_t limit)
        {
            if(ch<32||ch==127||ch>0x10ffff||(ch>=0xd800&&ch<=0xdfff))return false;
            char bytes[4];size_t count=0;
            if(ch<0x80)bytes[count++]=static_cast<char>(ch);
            else if(ch<0x800){bytes[count++]=static_cast<char>(0xc0|(ch>>6));bytes[count++]=static_cast<char>(0x80|(ch&63));}
            else if(ch<0x10000){bytes[count++]=static_cast<char>(0xe0|(ch>>12));bytes[count++]=static_cast<char>(0x80|((ch>>6)&63));bytes[count++]=static_cast<char>(0x80|(ch&63));}
            else{bytes[count++]=static_cast<char>(0xf0|(ch>>18));bytes[count++]=static_cast<char>(0x80|((ch>>12)&63));bytes[count++]=static_cast<char>(0x80|((ch>>6)&63));bytes[count++]=static_cast<char>(0x80|(ch&63));}
            if(value.size()+count>limit)return false;
            value.append(bytes,count);return true;
        }
        std::string shorten(const std::string& s, size_t length)
        {
            if (s.size() <= length) return s;
            size_t cut = length;
            while (cut && (static_cast<unsigned char>(s[cut]) & 0xc0) == 0x80) --cut;
            return s.substr(0, cut) + "...";
        }
    }

    void BlueprintWorkspace::open(Services& s,bool projects)
    {
        if (active()) return;
        if(!s.platform->acquireBlueprintLease())
        {
            m_status="Cannot open Blueprint Studio: save directory is busy or unavailable.";
            NX_ERROR("Blueprint Studio: %s",m_status.c_str());return;
        }
        m_font = s.assets->font("engine/freesans.sfn", 16);
        if (!m_font || m_font->failed)
        {
            if (m_font) s.assets->release(m_font);
            m_font = nullptr;
            s.platform->releaseBlueprintLease();
            NX_ERROR("Blueprint Studio: cannot load the native workspace font.");
            return;
        }
        m_measureCanvas=s.canvas;
        s.platform->setEditorChrome(true);
        m_wantedPointer = s.input->wantsPointer();
        s.input->setWantsPointer(true);
        s.platform->lockMouse(false);
        s.input->consume();
        m_left = m_pan = m_drag = false;
        m_shortcuts = 0;
        m_previousTyping=s.input->typing();m_focus=0;m_browsing=false;m_assetBrowser=false;m_actorEditor=false;m_actorTabId.clear();m_actorTabScreen.clear();m_contentDrawer=false;m_contentFirst=0;m_contentDrag.clear();m_actorDetailsScroll=0;m_splitter=0;s.input->setTyping(false);
        loadLayout(s);resizeWorkspace(*s.canvas);
        if(m_document.graphs.empty())
        {
            FileData recovery;
            const bool exists=s.platform->fileTime("own/blueprint-recovery.bp.json")!=0;
            const bool readable=exists&&s.platform->readFile("own/blueprint-recovery.bp.json",recovery,MemTag::General);
            const bool found=exists&&(!readable||recovery.size>0);
            m_protectDamagedRecovery=false;
            m_checkpointBytes.clear();
            if(readable&&recovery.size)
                m_checkpointBytes.assign(reinterpret_cast<const char*>(recovery.data),recovery.size);
            if(readable&&recovery.size>0&&m_document.load(reinterpret_cast<const char*>(recovery.data),recovery.size,m_status))
            {
                m_document.markRecovered();m_checkpointPresent=true;m_checkpointRevision=m_document.revision();
                selectGraph(0);m_status="Recovered unsaved Blueprint. Save as to keep it.";
            }
            else
            {
                m_document.create();selectGraph(0);
                m_protectDamagedRecovery=found;
                m_status=found?"Recovery damaged or unreadable. Original will be archived before autosave.":"New Blueprint. Search the node library to start.";
            }
        }
        if(!m_document.graphs.empty()&&m_graphTabs.empty())selectGraph(std::min(m_graph,m_document.graphs.size()-1));
        filterCatalogue();
        if(projects)browseFiles(s);
        NX_INFO("Blueprint Studio: workspace ready (%s)",m_status.c_str());
    }

    void BlueprintWorkspace::close(Services& s)
    {
        closeForestPreview();
        releaseSceneTexturePicker(s);
        if (!active()) return;
        stopPreview(s);
        m_restoreFloatPanels|=m_floatPanels&~1u;
        s.platform->closeStudioPanels();m_floatPanels=0;m_detachLeft=m_detachRight=m_panelShortcut=false;m_panelRefresh=0;m_floatingSequence.clear();
        m_tileActive=false;m_tileUndo.clear();m_tileLayers.clear();
        s.platform->closeStudioDebugger();m_detachedDebugger=false;
        releaseRemotePreview(s);m_device.disconnect();m_deviceAddressEditing=m_deviceWatchEditing=false;m_deployPassword="xbox";m_deployField=-1;
        stopTone(s);m_audioEditor=false;m_toneWav.clear();m_clipSource.clear();m_audioClip=BlueprintAudioClip{};
        s.platform->setEditorChrome(false);
        saveActorTab();cancelActorDrag();m_actorOrbit=false;m_splitter=0;m_actorEditor=false;m_contentDrag.clear();m_contentPanelDrag=false;releaseContentPreviews();
        m_dockedClass=0;m_classEditKey.clear();m_classSearch=false;m_classFilter.clear();m_classFirst=0;m_outputOpen=false;
        releaseWidgetPreview();releasePlacementPreview();m_widgetDesigner=m_visualPlacement=false;
        checkpoint(s,true);saveLayout(s);
        cancelDrag();clearWire();m_quickDrag=m_quickMenu=m_pinMenu=m_rightDown=m_pinContext=false;m_layoutMenu=m_layoutDragging=false;m_graphBack.clear();m_focus=0;m_browsing=false;m_assetBrowser=false;s.input->setTyping(m_previousTyping);
        s.assets->release(m_font);
        m_font = nullptr;m_measureCanvas=nullptr;
        s.platform->releaseBlueprintLease();
        s.input->setWantsPointer(m_wantedPointer);
        s.input->consume();
    }

    std::string BlueprintWorkspace::layoutBytes() const
    {
        return "{\"version\":1,\"left\":"+std::to_string(m_leftPanel)+",\"graphRight\":"+std::to_string(m_graphRightPanel)+
            ",\"actorRight\":"+std::to_string(m_actorRightPanel)+",\"scale\":"+std::to_string(m_uiScale)+
            ",\"componentRows\":"+std::to_string(m_componentRowBias)+",\"navRows\":"+std::to_string(m_navRowBias)+",\"paletteRows\":"+std::to_string(m_paletteRowBias)+
            ",\"appearanceTheme\":"+std::to_string(m_appearanceTheme)+",\"appearanceVision\":"+std::to_string(m_appearanceVision)+",\"appearanceShapes\":"+(m_appearanceShapes?"true":"false")+",\"appearanceAccent\":"+std::to_string(m_appearanceAccent)+",\"appearanceWireWidth\":"+std::to_string(m_appearanceWireWidth)+
            ",\"sceneFlightSpeed\":"+std::to_string(m_sceneFlightSpeed)+",\"sceneCameraFov\":"+std::to_string(m_sceneCameraFov)+
            ",\"autosaveSeconds\":"+std::to_string(m_autosaveSeconds)+",\"autosaveProject\":"+(m_autosaveProject?"true":"false")+",\"sceneDefaultPlane\":"+std::to_string(m_sceneDefaultPlane)+",\"sceneFreeLook\":"+(m_sceneFreeLook?"true":"false")+
            ",\"sceneSky\":"+(m_sceneSky?"true":"false")+",\"sceneGrid\":"+(m_sceneGrid?"true":"false")+",\"sceneSelectedCollision\":"+(m_sceneSelectedCollision?"true":"false")+
            ",\"sceneInvertYaw\":"+(m_sceneInvertYaw?"true":"false")+",\"sceneInvertPitch\":"+(m_sceneInvertPitch?"true":"false")+
            ",\"sceneLeft\":"+std::to_string(m_sceneLeftWidth)+",\"sceneRight\":"+std::to_string(m_sceneRightWidth)+",\"sceneContent\":"+std::to_string(m_sceneContentHeight)+",\"sceneDetails\":"+std::to_string(m_sceneDetailsHeight)+
            ",\"widgetLeft\":"+std::to_string(m_widgetLeftWidth)+",\"widgetRight\":"+std::to_string(m_widgetRightWidth)+",\"widgetTimeline\":"+std::to_string(m_widgetTimelineHeight)+",\"widgetPaletteFraction\":"+std::to_string(m_widgetPaletteFraction)+
            ",\"collapsed\":"+std::to_string(m_actorCollapsed)+",\"content\":"+(m_contentDrawer?"true":"false")+
            ",\"contentFloating\":"+(m_contentFloating?"true":"false")+",\"contentX\":"+std::to_string(m_contentPanelX)+
            ",\"contentY\":"+std::to_string(m_contentPanelY)+",\"contentWidth\":"+std::to_string(m_contentPanelWidth)+
            ",\"contentTop\":"+(m_contentDockTop?"true":"false")+",\"contentHeight\":"+std::to_string(m_contentPanelHeight)+
            ",\"graphCategories\":"+(m_graphTree?"true":"false")+",\"contentSide\":"+std::to_string(m_contentDockSide)+
            ",\"contentSideWidth\":"+std::to_string(m_contentSideWidth)+",\"minimap\":"+(m_minimap?"true":"false")+
            ",\"floatingTools\":"+std::to_string((m_floatPanels|m_restoreFloatPanels)&~1u)+
            ",\"hideGraphLeft\":"+(m_graphHideLeft?"true":"false")+",\"hideGraphRight\":"+(m_graphHideRight?"true":"false")+",\"wireStyle\":"+std::to_string(m_wireStyle)+",\"confirmDelete\":"+(m_confirmDelete?"true":"false")+"}\n";
    }
    void BlueprintWorkspace::loadLayout(Services& s)
    {
        m_leftPanel=248;m_graphRightPanel=268;m_actorRightPanel=310;m_uiScale=0;m_actorCollapsed=0;m_contentDrawer=false;m_contentFloating=false;m_contentPanelX=0.25f;m_contentPanelY=0.65f;m_contentPanelWidth=620;m_contentDockTop=false;m_contentPanelHeight=174;m_contentDockSide=0;m_contentSideWidth=300;
        m_restoreFloatPanels=0;m_floatPanels=0;
        m_graphTree=true;m_minimap=m_minimapDragging=false;m_graphHideLeft=m_graphHideRight=false;m_navigationFirst=0;m_navigationCollapsed.clear();
        m_componentRowBias=m_navRowBias=m_paletteRowBias=0;
        m_widgetLeftWidth=330;m_widgetRightWidth=370;m_widgetTimelineHeight=194;m_widgetPaletteFraction=0.38f;m_widgetSplitter=0;m_sceneLeftWidth=224;m_sceneRightWidth=300;m_sceneContentHeight=112;m_sceneDetailsHeight=280;m_sceneSplitter=0;
        m_wireStyle=0;m_confirmDelete=true;m_skipDeleteConfirmation=false;m_deleteSelection.clear();
        m_appearanceTheme=m_appearanceVision=m_appearanceAccent=0;m_appearanceWireWidth=1;m_appearanceShapes=false;
        m_sceneFlightSpeed=12.f;m_sceneCameraFov=55.f;m_sceneSky=m_sceneGrid=m_sceneInvertYaw=m_sceneSelectedCollision=true;m_sceneInvertPitch=false;m_sceneFreeLook=true;m_sceneDefaultPlane=0;m_autosaveSeconds=2.f;m_autosaveProject=false;
        FileData file;JsonTree tree;
        if(s.platform->readFile("own/blueprint-editor-layout.json",file,MemTag::General)&&file.size&&file.size<=4096&&
            tree.parse(reinterpret_cast<const char*>(file.data),file.size))
        {
            const auto root=tree.root();
            if(root["version"].isNumber()&&root["version"].number()==1)
            {
                const auto bounded=[&](const char* field,float fallback,float lo,float hi)
                {
                    const auto v=root[field];const float n=v.number(fallback);
                    return v.isNumber()&&std::isfinite(n)&&n>=lo&&n<=hi?n:fallback;
                };
                m_leftPanel=bounded("left",248,220,400);m_graphRightPanel=bounded("graphRight",268,250,420);
                m_widgetLeftWidth=bounded("widgetLeft",330,220,1100);m_widgetRightWidth=bounded("widgetRight",370,260,1100);m_widgetTimelineHeight=bounded("widgetTimeline",194,150,700);m_widgetPaletteFraction=bounded("widgetPaletteFraction",0.38f,0.10f,0.75f);
                m_sceneLeftWidth=bounded("sceneLeft",224,180,320);m_sceneRightWidth=bounded("sceneRight",300,240,400);
                m_sceneContentHeight=bounded("sceneContent",112,112,220);m_sceneDetailsHeight=bounded("sceneDetails",280,260,380);
                m_sceneFlightSpeed=bounded("sceneFlightSpeed",12.f,0.1f,2000.f);m_sceneCameraFov=bounded("sceneCameraFov",55.f,30.f,100.f);
                m_sceneDefaultPlane=bounded("sceneDefaultPlane",0,-100000,100000);m_autosaveSeconds=bounded("autosaveSeconds",2,0,3600);m_autosaveProject=root["autosaveProject"].flag();m_sceneFreeLook=root["sceneFreeLook"].type()!=JsonTree::Type::Bool||root["sceneFreeLook"].flag();
                m_sceneSky=root["sceneSky"].type()!=JsonTree::Type::Bool||root["sceneSky"].flag();m_sceneGrid=root["sceneGrid"].type()!=JsonTree::Type::Bool||root["sceneGrid"].flag();
                m_sceneSelectedCollision=root["sceneSelectedCollision"].type()!=JsonTree::Type::Bool||root["sceneSelectedCollision"].flag();
                m_sceneInvertYaw=root["sceneInvertYaw"].type()!=JsonTree::Type::Bool||root["sceneInvertYaw"].flag();m_sceneInvertPitch=root["sceneInvertPitch"].flag();
                m_componentRowBias=static_cast<int>(bounded("componentRows",0,-2,8));m_navRowBias=static_cast<int>(bounded("navRows",0,-2,12));m_paletteRowBias=static_cast<int>(bounded("paletteRows",0,-6,20));
                m_actorRightPanel=bounded("actorRight",310,310,440);m_uiScale=static_cast<unsigned>(bounded("scale",0,0,3));
                m_actorCollapsed=static_cast<unsigned>(bounded("collapsed",0,0,63));
                m_contentDrawer=root["content"].flag();m_contentFloating=root["contentFloating"].flag();
                m_contentPanelX=bounded("contentX",0.25f,0,1);m_contentPanelY=bounded("contentY",0.65f,0,1);
                m_contentPanelWidth=bounded("contentWidth",620,460,1000);
                m_contentDockTop=root["contentTop"].flag();m_contentPanelHeight=bounded("contentHeight",174,174,510);
                m_graphTree=root["graphCategories"].type()!=JsonTree::Type::Bool||root["graphCategories"].flag();m_minimap=root["minimap"].flag();
                m_graphHideLeft=root["hideGraphLeft"].flag();m_graphHideRight=root["hideGraphRight"].flag();
                m_wireStyle=static_cast<unsigned>(bounded("wireStyle",0,0,2));
                m_appearanceTheme=static_cast<unsigned>(bounded("appearanceTheme",0,0,studioAppearance::themeCount-1));
                m_appearanceVision=static_cast<unsigned>(bounded("appearanceVision",0,0,studioAppearance::visionCount-1));
                m_appearanceShapes=root["appearanceShapes"].flag();
                m_appearanceAccent=static_cast<unsigned>(bounded("appearanceAccent",0,0,16777216.f));
                m_appearanceWireWidth=static_cast<unsigned>(bounded("appearanceWireWidth",1,1,3));
                m_confirmDelete=root["confirmDelete"].type()!=JsonTree::Type::Bool||root["confirmDelete"].flag();
                m_contentDockSide=static_cast<unsigned>(bounded("contentSide",0,0,2));
                m_contentSideWidth=bounded("contentSideWidth",300,260,480);
                m_restoreFloatPanels=static_cast<unsigned>(bounded("floatingTools",0,0,static_cast<float>((1u<<static_cast<unsigned>(StudioPanel::Count))-1u)))&~1u;
                NX_INFO("Blueprint Studio: restored editor layout");
            }
        }
        applyAppearance(m_appearanceTheme,m_appearanceVision,m_appearanceShapes,m_appearanceAccent,m_appearanceWireWidth);
        m_layoutBaseline=layoutBytes();
    }
    void BlueprintWorkspace::saveLayout(Services& s)
    {
        if(m_splitter||m_widgetSplitter||m_sceneSplitter||m_contentPanelDrag||m_contentResize)return; // persist the final divider position, not every intermediate frame.
        const auto bytes=layoutBytes();if(bytes==m_layoutBaseline)return;
        const auto previous=m_status;
        if(writeVerified(s,"own/blueprint-editor-layout.json",bytes))m_layoutBaseline=bytes;
        else NX_ERROR("Blueprint Studio: editor layout could not be saved");
        m_status=previous;
    }
    bool BlueprintWorkspace::studioMenuAvailable() const
    {
        return !m_playing&&!m_browsing&&!m_focus&&!m_visualInput&&!m_sceneDeleteConfirm&&!m_tileActive&&m_notice.empty()&&
            !m_drag&&!m_marquee&&!m_pinMenu&&!m_pinContext&&!m_quickMenu&&!m_nodeContext&&!m_placementDragging&&
            !m_widgetDragging&&!m_widgetPreviewDrag&&m_widgetPaletteDrag.empty()&&m_actorDragAxis<0&&
            (!m_assetBrowser||m_actorEditor||(visualTabOpen()&&m_visualWorkspace));
    }
    std::vector<std::string> BlueprintWorkspace::studioMenuItems(unsigned group) const
    {
        const bool graph=!m_actorEditor&&!visualTabOpen()&&!m_document.graphs.empty()&&m_graph<m_document.graphs.size();
        const auto on=[](bool value){return value?"On":"Off";};
        if(group==0)return {"Projects / new / open","Save    Ctrl+S","Save as...","Export project","Return to Nexgen Redux"};
        if(group==1)return {"Undo    Ctrl+Z","Redo    Ctrl+Y",graph?"Graph layout and commands":"Graph commands (Graph tab)","Function signature / level events","Toggle public / private","Editor settings..."};
        if(group==2)return {"Floating panels    Ctrl+Shift+P","Graph overview: "+std::string(on(m_minimap)),"Navigator: "+std::string(on(!m_graphHideLeft)),"Node library: "+std::string(on(!m_graphHideRight)),"Hide Unrelated: "+std::string(on(m_hideUnrelated)),"Output Log...","Blueprint Diff..."};
        if(group==3)return {"Project assets","Xbox debugger","Build / export manager","Input actions","New behaviour","Toggle selected node watch","Trace: "+std::string(on(m_device.ready()?m_device.tracing():m_traceEnabled)),"My Blueprint...","Class Defaults...","Class Settings...","Events...","Construction Script","Compile Blueprint",std::string("Desktop trace: ")+on(m_traceEnabled),"Inspect Xbox runtime actors..."};
        return {"Editor controls","About Blueprint Studio (Beta)"};
    }
    bool BlueprintWorkspace::updateStudioMenu(Services& s,float x,float y,bool click)
    {
        if(!studioMenuAvailable()){m_studioMenu=-1;return false;}
        if(m_layoutMenu)return false;
        constexpr float first=38,popupWidth=286,rowHeight=28;
        constexpr float edges[]={38,88,138,212,274,332};
        if(in(x,y,first,4,edges[5],34))
        {
            int group=0;while(group<4&&x>=edges[group+1])++group;
            if(click)m_studioMenu=m_studioMenu==group?-1:group;
            else if(m_studioMenu>=0)m_studioMenu=group;
            return true;
        }
        if(m_studioMenu<0)
        {
            const bool graph=!m_actorEditor&&!visualTabOpen()&&m_graph<m_document.graphs.size();
            if(click&&(m_actorEditor||graph))
            {
                for(const auto& tool:classToolButtons)if(in(x,y,tool.x,4,tool.x+tool.width,34))
                {
                    const auto panel=static_cast<unsigned>(tool.panel);
                    const auto view=floatingPanelView(panel);
                    if(view.enabled||m_dockedClass==panel)toggleClassDock(s,panel);
                    else m_status=view.help.empty()?"This class tool is unavailable in the current context.":view.help;
                    return true;
                }
                if(graph&&in(x,y,classFindX,4,classFindX+classFindWidth,34))
                {m_focus=20;m_findText.clear();m_findFirst=0;s.input->setTyping(true);return true;}
                if(graph&&in(x,y,graphBackX,4,graphBackX+graphHistoryWidth,34))
                {if(graphNavigationAvailable())navigateGraphLocation(false);return true;}
                if(graph&&in(x,y,graphForwardX,4,graphForwardX+graphHistoryWidth,34))
                {if(graphNavigationAvailable())navigateGraphLocation(true);return true;}
                if(graph&&in(x,y,graphMarkX,4,graphMarkX+graphMarkWidth,34))
                {if(graphNavigationAvailable())addGraphBookmark(s);return true;}
                if(graph&&in(x,y,graphMarksX,4,graphMarksX+graphMarksWidth,34))
                {if(graphNavigationAvailable())openFloatingPanel(s,static_cast<unsigned>(StudioPanel::Graphs));return true;}
                if(graph&&in(x,y,graphFocusX,4,graphFocusX+graphFocusWidth,34))
                {
                    if(graphNavigationAvailable()){m_hideUnrelated=!m_hideUnrelated;m_status=m_hideUnrelated?"Hide Unrelated enabled: select nodes to focus their dependencies.":"Hide Unrelated disabled.";}
                    return true;
                }
            }
            // Prevent invisible legacy graph toolbar hit targets from receiving clicks.
            return click&&!m_actorEditor&&!visualTabOpen()&&y<35;
        }
        const auto group=static_cast<unsigned>(m_studioMenu);
        const float left=edges[group];
        const auto items=studioMenuItems(group);
        if(!click)return true;
        m_studioMenu=-1;
        if(!in(x,y,left,35,left+popupWidth,35+rowHeight*static_cast<float>(items.size())))return true;
        const auto row=static_cast<unsigned>((y-35)/rowHeight);
        if(row>=items.size())return true;
        const bool graph=!m_actorEditor&&!visualTabOpen()&&!m_document.graphs.empty()&&m_graph<m_document.graphs.size();
        const auto graphOnly=[&](){if(graph)return true;m_status="Open a graph tab for this command.";return false;};
        const auto leave=[&](){if(m_actorEditor)leaveActorViewport(false);if(visualTabOpen())leaveVisualTab();};
        if(group==0)
        {
            if(row==0){leave();browseFiles(s);}
            else if(row==1){if(m_filePath.empty())beginSaveDialog(s,false);else saveCurrent(s,true);}
            else if(row==2)beginSaveDialog(s,true);
            else if(row==3)compileAndExport(s);
            else returnToRedux(s);
        }
        else if(group==1)
        {
            if(row==0||row==1)
            {
                const bool changed=row==0?m_document.undo():m_document.redo();
                if(changed){if(graph)selectGraph(std::min(m_graph,m_document.graphs.size()-1));m_status=row==0?"Undid edit.":"Redid edit.";}
            }
            else if(row==2&&graphOnly()){m_layoutMenu=true;clearWire();}
            else if(row==3&&graphOnly())
            {
                if(m_document.graphs[m_graph].kind=="function")
                {m_edit=m_document.functionSignature(m_graph);m_focus=9;s.input->setTyping(true);m_status="Edit the function signature.";}
                else if(m_document.graphs[m_graph].owner.rfind("behaviour:",0)!=0)
                {
                    const auto owner=m_document.graphs[m_graph].owner;const auto& graphs=m_document.graphs;
                    const auto found=std::find_if(graphs.begin(),graphs.end(),[&](const BlueprintDocument::Graph& entry){return entry.owner==owner&&entry.name=="onLevelTouch";});
                    const size_t index=found==graphs.end()?graphs.size():static_cast<size_t>(found-graphs.begin());
                    if(m_document.addLevelEvents(owner,m_status)||index<m_document.graphs.size())selectGraph(index);
                }
            }
            else if(row==5)openFloatingPanel(s,static_cast<unsigned>(StudioPanel::EditorSettings));
            else if(row==4&&graphOnly())
            {
                if(!m_document.widgetGraphAssets()[m_graph].empty())
                {const bool enable=!m_document.graphs[m_graph].widgetPrivate;if(m_document.setWidgetFunctionPrivate(m_graph,enable,m_status)){rebuildPins();filterCatalogue();}}
                else m_status="Select a widget function.";
            }
        }
        else if(group==2)
        {
            if(row==0)openFloatingPanel(s,0);
            else if(row==5){leave();openOutput(s);}
            else if(row==6){leave();openDiff(s);}
            else if(graphOnly())
            {
                if(row==4){if(graphNavigationAvailable()){m_hideUnrelated=!m_hideUnrelated;m_status=m_hideUnrelated?"Hide Unrelated enabled: select nodes to focus their dependencies.":"Hide Unrelated disabled.";}}
                else {if(row==1)m_minimap=!m_minimap;else if(row==2)m_graphHideLeft=!m_graphHideLeft;else if(row==3)m_graphHideRight=!m_graphHideRight;saveLayout(s);}
            }
        }
        else if(group==3)
        {
            if(row==0){leave();browseAssets(s);}
            else if(row==1){leave();m_focus=27;}
            else if(row==2){leave();m_focus=24;}
            else if(row==3){leave();m_focus=23;}
            else if(row==4&&graphOnly()){m_edit.clear();m_focus=8;s.input->setTyping(true);m_status="Type a behaviour name, then Enter.";}
            else if(row==5&&graphOnly()){if(m_document.toggleWatch(m_graph,m_selection)){m_traceEnabled=true;m_status="Toggled node watch.";}else m_status="Select an execution node to watch.";}
            else if(row==6){if(m_device.ready())toggleRemoteTrace();else{m_traceEnabled=!m_traceEnabled;m_status=m_traceEnabled?"Trace enabled.":"Trace disabled.";}}
            else if(row==7&&graphOnly())openFloatingPanel(s,static_cast<unsigned>(StudioPanel::Graphs));
            else if(row==8)toggleClassDock(s,static_cast<unsigned>(StudioPanel::ClassDefaults));
            else if(row==9)toggleClassDock(s,static_cast<unsigned>(StudioPanel::ClassSettings));
            else if(row==10)toggleClassDock(s,static_cast<unsigned>(StudioPanel::Events));
            else if(row==11)openClassGraph("Construction",true);
            else if(row==12&&graphOnly())compileOnly(s);
            else if(row==13){m_traceEnabled=!m_traceEnabled;m_status=m_traceEnabled?"Desktop preview trace enabled for next play test.":"Desktop preview trace disabled for next play test.";}
            else if(row==14)
            {
                if(!m_device.ready()||!m_device.actorsSupported()){m_status="Connect to an Xbox runtime that supports actor inspection.";return true;}
                leave();m_focus=29;m_actorFirst=m_actorPropertyFirst=0;m_actorEditName.clear();m_device.requestActors(0,s.platform->seconds());
            }
        }
        else if(row==0)m_notice="Scene: WASD flies in view direction; Shift accelerates; wheel while flying changes speed; wheel at rest zooms. Right drag looks/orbits; middle drag pans; Space focuses actor; E cycles gizmos. Drag gizmo handles to transform; Shift snaps. Ctrl+S saves, Ctrl+Z/Y undoes/redoes, Ctrl+Shift+P opens floating panels.";
        else m_notice="Nexgen Redux Blueprint Studio — Beta. Native graph, scene and widget authoring. Keep project backups and test exported projects on the target hardware.";
        if(group==4&&m_actorEditor)leaveActorViewport(false); // shared help dialog uses the main workspace overlay
        return true;
    }
    void BlueprintWorkspace::drawStudioMenu(Canvas& c)
    {
        if(!studioMenuAvailable()&&!m_layoutMenu)return;
        constexpr float popupWidth=286,rowHeight=28;
        constexpr float edges[]={38,88,138,212,274,332};
        const char* groups[]={"File","Edit","Window","Tools","Help"};
        const float barWidth=kWidth;
        c.rect(0,0,barWidth,35,studioChrome);c.rect(0,34,barWidth,1,studioBorder);
        c.roundRect(9,8,23,22,5,studioAction);c.line(15,15,25,23,1.5f,text);c.circle(15,15,2,text);c.circle(25,23,2,text);
        for(unsigned group=0;group<5;++group)
        {
            const float xx=edges[group],width=edges[group+1]-xx;
            if(m_studioMenu==static_cast<int>(group)||in(m_studioPointerX,m_studioPointerY,xx,4,xx+width,34))c.roundRect(xx,4,width-2,28,3,studioRaised);
            c.text(*m_font,groups[group],xx+width*.5f,9,text,Align::Center);
        }
        const bool graph=!m_actorEditor&&!visualTabOpen()&&m_graph<m_document.graphs.size();
        if(m_actorEditor||graph)
        {
            const auto actor=classPanelActor();
            const auto* asset=m_document.visualAsset(actor);
            const auto owner=graph?m_document.graphs[m_graph].owner:std::string{};
            const bool behaviour=owner.rfind("behaviour:",0)==0;
            const auto widget=graph?m_document.widgetGraphAssets()[m_graph]:std::string{};
            const auto screens=m_document.screens();
            const bool screen=std::find(screens.begin(),screens.end(),owner)!=screens.end();
            const auto shortcut=[&](float x,float width,const char* label,bool enabled,bool active)
            {
                const bool hover=enabled&&in(m_studioPointerX,m_studioPointerY,x,4,x+width,34);
                studioButton(c,x,4,width,28,active||hover?studioSelected:studioRaised,active||hover?accent:studioBorder);
                c.clip(x+3,4,width-6,28);c.text(*m_font,label,x+width*.5f,8,enabled?text:muted,Align::Center);c.noClip();
            };
            for(const auto& tool:classToolButtons)
            {
                const bool enabled=tool.panel==StudioPanel::ClassDefaults?asset!=nullptr:
                    tool.panel==StudioPanel::ClassSettings?(asset!=nullptr||behaviour):
                    widget.empty()&&(asset!=nullptr||behaviour||screen);
                shortcut(tool.x,tool.width,tool.label,enabled,m_dockedClass==static_cast<unsigned>(tool.panel)||(m_floatPanels&(1u<<static_cast<unsigned>(tool.panel)))!=0);
            }
            if(graph)
            {
                shortcut(classFindX,classFindWidth,"Find",true,false);
                const bool ready=graphNavigationAvailable();
                shortcut(graphBackX,graphHistoryWidth,"<",ready&&hasGraphLocation(m_locationBack),false);
                shortcut(graphForwardX,graphHistoryWidth,">",ready&&hasGraphLocation(m_locationForward),false);
                shortcut(graphMarkX,graphMarkWidth,"Mark +",ready,false);
                shortcut(graphMarksX,graphMarksWidth,"Marks",ready,false);
                shortcut(graphFocusX,graphFocusWidth,"Focus",ready,m_hideUnrelated);
            }
            std::string context;
            if(asset)
            {
                context=asset->title;
                if(!asset->dependencies.empty())if(const auto* parent=m_document.visualAsset(asset->dependencies.front()))
                    context+=" / Parent: "+parent->title;
            }
            else if(graph)
            {
                const auto* page=widget.empty()?nullptr:m_document.visualAsset(widget);
                context=page?page->title:behaviour?owner.substr(10):owner;
            }
            if(graph){if(!context.empty())context+=" / ";context+=m_document.graphs[m_graph].name;}
            const float end=m_actorEditor?kWidth-250:kWidth-12;
            const float contextX=graph?graphContextX:classContextX;
            c.clip(contextX,4,std::max(1.f,end-contextX),28);
            c.text(*m_font,context.c_str(),contextX+4,9,muted);c.noClip();
            if(m_actorEditor)
                shortcut(kWidth-244,236,m_actorConstructionPreview?"Construction preview: ON":"Construction preview: OFF",true,m_actorConstructionPreview);
        }
        else if(!visualTabOpen())c.text(*m_font,"Nexgen Redux Blueprint Studio  /  BETA",kWidth-12,9,muted,Align::Right);
        if(m_studioMenu<0)return;
        const auto group=static_cast<unsigned>(m_studioMenu);const auto items=studioMenuItems(group);
        const float xx=edges[group],hh=rowHeight*static_cast<float>(items.size());
        c.roundRect(xx,35,popupWidth,hh+2,4,studioChrome);c.roundLine(xx,35,popupWidth,hh+2,4,1,studioBorder);
        for(size_t row=0;row<items.size();++row)
        {
            const float yy=35+rowHeight*static_cast<float>(row);
            const bool enabled=group!=1||(row==0?m_document.canUndo():row==1?m_document.canRedo():true);
            if(enabled&&in(m_studioPointerX,m_studioPointerY,xx,yy,xx+popupWidth,yy+rowHeight))c.rect(xx+2,yy,popupWidth-4,rowHeight,studioSelected);
            c.clip(xx+5,yy,popupWidth-10,rowHeight);c.text(*m_font,items[row].c_str(),xx+10,yy+5,enabled?text:muted);c.noClip();
        }
    }
    void BlueprintWorkspace::resizeWorkspace(const Canvas& c)
    {
        const float w=c.pixelWidth(),h=c.pixelHeight();
        const float automatic=std::max(1.f,std::min(w/1920.f,h/1200.f));
        const float requested=m_uiScale==0?automatic:m_uiScale==1?1.f:m_uiScale==2?1.25f:1.5f;
        const float density=std::min(requested,std::min(w/kBaseWidth,h/kBaseHeight));
        const float width=density>0?w/density:kBaseWidth;
        const float height=density>0?h/density:kBaseHeight;
        // Keep legacy letterboxing for small clients to preserve every control.
        const bool small=w<kBaseWidth||h<kBaseHeight;
        const float logicalWidth=small?kBaseWidth:width,logicalHeight=small?kBaseHeight:height;
        if(std::abs(logicalWidth-kWidth)>0.5f||std::abs(logicalHeight-kHeight)>0.5f)
        {
            cancelDrag();clearWire();m_layoutDragging=m_quickDrag=m_quickMenu=m_pan=false;
            cancelVisualPlacement();m_sceneOrbit=m_scenePan=false;cancelActorDrag();m_contentDrag.clear();m_contentPanelDrag=m_contentResize=false;m_splitter=m_widgetSplitter=m_sceneSplitter=0;m_actorOrbit=false;m_widgetPreviewDrag=m_widgetDragging=false;m_placementReady=false;
        }
        kWidth=logicalWidth;kHeight=logicalHeight;kLeft=m_leftPanel;kRight=kWidth-m_graphRightPanel;kBottom=kHeight-46;
        const float extra=std::max(0.f,kHeight-kBaseHeight);
        m_componentRows=static_cast<size_t>(std::clamp(3+m_componentRowBias,1,std::max(1,static_cast<int>((kBottom-kTop-260.f)/29.f))));
        kNavTop=kTop+67.f+29.f*static_cast<float>(m_componentRows);
        const int navMaximum=std::max(1,static_cast<int>((kBottom-135.f-kNavTop)/31.f));
        kRows=static_cast<size_t>(std::clamp(4+static_cast<int>(extra/62.f)+m_navRowBias,1,navMaximum));
        kVariableTop=kNavTop+31.f*static_cast<float>(kRows)+32.f;
        kVariableRows=static_cast<size_t>(std::max(1.f,std::floor((kBottom-72.f-kVariableTop)/31.f)));
        kVariableBottom=kVariableTop+31.f*static_cast<float>(kVariableRows);
        kPaletteRows=static_cast<size_t>(std::clamp(10+static_cast<int>(extra/26.f)+m_paletteRowBias,4,std::max(4,static_cast<int>((kBottom-kTop-288.f)/26.f))));
        kPaletteExtra=26.f*(static_cast<float>(kPaletteRows)-10.f);
        if(m_graph<m_document.graphs.size()&&m_graph>=m_first+kRows)m_first=m_graph-kRows+1;
    }
    bool BlueprintWorkspace::resizePanels(float x,float y,bool left,bool click,bool actor)
    {
        const float right=actor?kWidth-m_actorRightPanel:kRight;
        if(click&&y>=kTop&&y<kBottom)
        {
            if((actor||!graphLeftHidden())&&std::abs(x-kLeft)<=4)m_splitter=1;
            else if((actor||!graphRightHidden())&&std::abs(x-right)<=4)m_splitter=2;
            else if(!actor&&!graphLeftHidden()&&x<kLeft&&std::abs(y-(kNavTop-31))<=4){m_splitter=3;m_splitStartBias=m_componentRowBias;}
            else if(!actor&&!graphLeftHidden()&&x<kLeft&&std::abs(y-(kVariableTop-27))<=4){m_splitter=4;m_splitStartBias=m_navRowBias;}
            else if(!actor&&!classDockVisible()&&!graphRightHidden()&&x>kRight&&std::abs(y-(kTop+374+kPaletteExtra))<=4){m_splitter=5;m_splitStartBias=m_paletteRowBias;}
            if(m_splitter>=3)m_splitStartY=y;
        }
        if(!m_splitter)return false;
        if(left)
        {
            if(m_splitter==3)m_componentRowBias=std::clamp(m_splitStartBias+static_cast<int>(std::round((y-m_splitStartY)/29.f)),-2,8);
            else if(m_splitter==4)m_navRowBias=std::clamp(m_splitStartBias+static_cast<int>(std::round((y-m_splitStartY)/31.f)),-2,12);
            else if(m_splitter==5)m_paletteRowBias=std::clamp(m_splitStartBias+static_cast<int>(std::round((y-m_splitStartY)/26.f)),-6,20);
            else if(m_splitter==1)m_leftPanel=std::clamp(x,220.f,400.f);
            else if(actor)m_actorRightPanel=std::clamp(kWidth-x,310.f,440.f);
            else m_graphRightPanel=std::clamp(kWidth-x,250.f,420.f);
            kLeft=m_leftPanel;kRight=kWidth-m_graphRightPanel;m_placementReady=false;
        }
        else m_splitter=0;
        return true;
    }
    bool BlueprintWorkspace::modalOpen() const
    {return m_assetBrowser||m_browsing||m_focus==5||m_focus==6||m_focus==9||m_focus==10||m_focus==11||m_focus==12||m_focus==13||m_focus==14||m_focus==15||m_focus==17||m_focus==18||m_focus==20||m_focus==21||m_focus==22||m_focus==23||m_focus==24||m_focus==25||m_focus==26||m_focus==27||m_focus==28||m_focus==29||m_focus==30||m_focus==31;}
    void BlueprintWorkspace::resetGraphTabs()
    {
        m_compileRevision=static_cast<size_t>(-1);m_compileSucceeded=false;
        m_outputEntries.clear();m_diffEntries.clear();m_outputDiff=false;m_outputOpen=false;m_outputQuery.clear();m_outputFirst=0;m_outputSelected=static_cast<size_t>(-1);
        m_locationBack.clear();m_locationForward.clear();m_graphBookmarks.clear();m_restoringLocation=false;
        m_traceRunFiltered=false;m_traceRunFilter=0;m_traceActorEpoch=m_traceActorEntity=0;
        m_nextBookmark=1;m_bookmarkBaseline.clear();m_bookmarkProtected=false;
        m_dockedClass=0;m_classFirst=0;m_classFilter.clear();m_classEditKey.clear();m_classSearch=false;m_classAxes.clear();m_classCollapsed.clear();
        releaseContentPreviews();m_graphTabs.clear();m_actorTabs.clear();m_visualTabs.clear();m_activeVisualTab={};m_activeTab={};m_tabFirst=0;
        m_sceneMulti.clear();m_sceneHidden.clear();m_sceneLocked.clear();m_sceneCollapsed.clear();m_sceneSolo.clear();m_sceneFolders.clear();m_sceneLayers.clear();m_sceneFolderOrder.clear();m_sceneLayerOrder.clear();m_sceneHiddenLayers.clear();m_sceneLockedLayers.clear();m_sceneLayerView=false;m_sceneScriptView=false;m_sceneScriptFirst=0;m_sceneFolderDrag.clear();m_sceneFolderDragging=false;m_sceneOrganizationRoot.clear();m_scenePendingDelete.clear();m_sceneDeleteConfirm=false;m_sceneClassDetails=false;m_sceneComponent=m_sceneDetailsFirst=0;
    }
    size_t BlueprintWorkspace::graphTabIndex(const GraphTab& tab) const
    {
        const auto found=std::find_if(m_document.graphs.begin(),m_document.graphs.end(),[&](const BlueprintDocument::Graph& g){return g.owner==tab.owner&&g.name==tab.name;});
        return static_cast<size_t>(found-m_document.graphs.begin());
    }
    void BlueprintWorkspace::pruneGraphTabs()
    {
        m_graphTabs.erase(std::remove_if(m_graphTabs.begin(),m_graphTabs.end(),[&](const GraphTab& tab){return graphTabIndex(tab)>=m_document.graphs.size();}),m_graphTabs.end());
        m_actorTabs.erase(std::remove_if(m_actorTabs.begin(),m_actorTabs.end(),[&](const ActorTab& tab){const auto* asset=m_document.visualAsset(tab.id);return !asset||asset->kind!="actor";}),m_actorTabs.end());
        if(!m_actorTabId.empty()&&!m_document.visualAsset(m_actorTabId))m_actorTabId.clear();
        const auto screens=m_document.screens();
        m_visualTabs.erase(std::remove_if(m_visualTabs.begin(),m_visualTabs.end(),[&](const VisualTab& tab)
        {
            if(std::find(screens.begin(),screens.end(),tab.screen)==screens.end())return true;
            if(!tab.widget)return false;
            const auto* asset=m_document.visualAsset(tab.id);return !asset||asset->kind!="widget";
        }),m_visualTabs.end());
        if(m_tabFirst>=m_graphTabs.size()+m_actorTabs.size()+m_visualTabs.size())m_tabFirst=0;
    }
    std::vector<BlueprintWorkspace::ComponentNavRow> BlueprintWorkspace::componentNavigation() const
    {
        std::vector<ComponentNavRow> rows;
        const auto& owner=m_document.graphs[m_graph].owner;
        for(const auto& asset:m_document.visualAssets())
        {
            if(asset.kind!="actor")continue;
            const auto behaviour=m_document.actorBehaviour(asset.id);
            if(owner.rfind("behaviour:",0)==0&&behaviour!=owner&&"behaviour:"+behaviour!=owner)continue;
            if(owner.rfind("behaviour:",0)!=0&&asset.id!=m_actorTabId&&m_document.moduleForOwner(behaviour)!=owner)continue;
            rows.push_back({asset.id,asset.title,static_cast<size_t>(-1),0});
            std::string resolved,error;JsonTree tree;if(!m_document.visualActorSource(asset.id,resolved,error)||!tree.parse(resolved.data(),resolved.size()))continue;
            const auto entities=tree.root()["entities"],parents=tree.root()["parents"];
            for(size_t i=0;i<entities.count();++i){const auto item=entities[static_cast<u32>(i)];unsigned depth=1;int parent=static_cast<int>(parents[static_cast<u32>(i)].number(-1));for(unsigned j=0;parent>=0&&static_cast<size_t>(parent)<i&&j<8;++j){++depth;parent=static_cast<int>(parents[static_cast<u32>(parent)].number(-1));}rows.push_back({asset.id,std::string(item["name"].text("Component"))+" / "+item["shape"].text(item["camera"].exists()?"camera":"model"),i,depth});}
        }
        return rows;
    }
    std::vector<BlueprintWorkspace::NavigationRow> BlueprintWorkspace::navigationRows() const
    {
        std::vector<NavigationRow> result;
        const auto& graphs=m_document.graphs;
        if(!m_graphTree)
        {
            for(size_t i=0;i<graphs.size();++i)result.push_back({"",graphs[i].owner+" / "+graphs[i].name,i,0});
            return result;
        }
        const auto collapsed=[&](const std::string& key){return std::find(m_navigationCollapsed.begin(),m_navigationCollapsed.end(),key)!=m_navigationCollapsed.end();};
        const auto category=[](const BlueprintDocument::Graph& g)->unsigned
        {
            if(g.dataRole=="enum"||g.dataRole=="struct")return 6;
            if(g.sharedLibrary)return 5;
            if(g.inlineMacro)return 3;
            if(g.dataRole=="event")return 4;
            if(g.kind=="event"||g.dataRole=="customEvent")return 0;
            if(g.name=="Construction")return 1;
            return 2;
        };
        const auto widgetOwners=m_document.widgetGraphAssets();
        const auto widgetGroup=std::string("widgets");
        if(std::any_of(m_document.visualAssets().begin(),m_document.visualAssets().end(),[](const BlueprintDocument::VisualAsset& a){return a.kind=="widget";}))
        {
            result.push_back({widgetGroup,"Widgets",static_cast<size_t>(-1),0});
            if(!collapsed(widgetGroup))for(const auto& asset:m_document.visualAssets())if(asset.kind=="widget")
            {
                const auto key="widget:"+asset.id;
                result.push_back({key,asset.title,static_cast<size_t>(-1),1});
                if(collapsed(key))continue;
                for(size_t i=0;i<graphs.size();++i)if(widgetOwners[i]==asset.id)
                    result.push_back({"",graphs[i].name+" / "+graphs[i].owner,i,2});
            }
        }
        const char* labels[]={"Events","Construction","Functions","Macros","Event dispatchers","Shared library","Types"};
        for(unsigned c=0;c<7;++c)
        {
            bool any=false;
            for(size_t i=0;i<graphs.size();++i)if(widgetOwners[i].empty()&&category(graphs[i])==c){any=true;break;}
            if(!any)continue;
            const auto group="category:"+std::to_string(c);
            result.push_back({group,labels[c],static_cast<size_t>(-1),0});
            if(collapsed(group))continue;
            for(size_t i=0;i<graphs.size();++i)if(widgetOwners[i].empty()&&category(graphs[i])==c)
            {
                const auto& g=graphs[i];
                const auto owner=g.owner.rfind("behaviour:",0)==0?g.owner.substr(10):g.owner;
                result.push_back({"",owner+" / "+g.name,i,1});
            }
        }
        return result;
    }
    void BlueprintWorkspace::revealNavigationGraph(size_t index)
    {
        if(!m_graphTree||index>=m_document.graphs.size())return;
        auto rows=navigationRows();
        auto found=std::find_if(rows.begin(),rows.end(),[&](const NavigationRow& row){return row.graph==index;});
        if(found==rows.end())
        {
            m_navigationCollapsed.clear();
            rows=navigationRows();found=std::find_if(rows.begin(),rows.end(),[&](const NavigationRow& row){return row.graph==index;});
        }
        if(found==rows.end())return;
        const size_t row=static_cast<size_t>(found-rows.begin());
        if(row<m_navigationFirst)m_navigationFirst=row;
        if(row>=m_navigationFirst+kRows)m_navigationFirst=row-kRows+1;
    }
    BlueprintWorkspace::GraphLocation BlueprintWorkspace::graphLocation() const
    {
        GraphLocation location;
        location.view={m_activeTab.first,m_activeTab.second,m_x,m_y,m_zoom,true};
        const auto index=graphTabIndex(location.view);
        if(index!=m_graph||index>=m_document.graphs.size())return location;
        const auto& nodes=m_document.graphs[index].nodes;
        for(const auto node:m_selectedNodes)if(node<nodes.size())location.selected.push_back(nodes[node].id);
        if(m_selection<nodes.size())location.primary=nodes[m_selection].id;
        return location;
    }
    bool BlueprintWorkspace::hasGraphLocation(const std::vector<GraphLocation>& history) const
    {
        return std::any_of(history.begin(),history.end(),[&](const GraphLocation& location)
        {return graphTabIndex(location.view)<m_document.graphs.size();});
    }
    void BlueprintWorkspace::rememberGraphLocation(std::vector<GraphLocation>& history)
    {
        auto location=graphLocation();
        if(graphTabIndex(location.view)>=m_document.graphs.size())return;
        if(history.size()>=64)history.erase(history.begin());
        history.push_back(std::move(location));
    }
    bool BlueprintWorkspace::graphNavigationAvailable() const
    {
        return studioMenuAvailable()&&!m_actorEditor&&!modalOpen()&&m_graph<m_document.graphs.size()&&
            !m_pinDrag&&!m_pan&&!m_quickDrag&&!m_layoutDragging&&!m_layoutMenu&&!m_minimapDragging&&
            m_moveWire==static_cast<size_t>(-1);
    }
    bool BlueprintWorkspace::restoreGraphLocation(const GraphLocation& location)
    {
        const auto index=graphTabIndex(location.view);
        if(index>=m_document.graphs.size())return false;
        m_restoringLocation=true;selectGraph(index);m_restoringLocation=false;
        m_x=location.view.x;m_y=location.view.y;m_zoom=location.view.zoom;
        const auto& nodes=m_document.graphs[index].nodes;
        for(size_t i=0;i<nodes.size();++i)
        {
            if(std::find(location.selected.begin(),location.selected.end(),nodes[i].id)!=location.selected.end())m_selectedNodes.push_back(i);
            if(nodes[i].id==location.primary)m_selection=i;
        }
        if(m_selection>=nodes.size()&&!m_selectedNodes.empty())m_selection=m_selectedNodes.back();
        return true;
    }
    void BlueprintWorkspace::loadGraphBookmarks(Services& s)
    {
        m_graphBookmarks.clear();m_nextBookmark=1;m_bookmarkBaseline.clear();m_bookmarkProtected=false;
        if(m_filePath.empty())return;
        const auto path=m_filePath+".studio-bookmarks.json";
        if(!s.platform->fileTime(path.c_str()))return;
        FileData file;JsonTree tree;
        if(!s.platform->readFile(path.c_str(),file,MemTag::General)||!file.size||file.size>256*1024||
            !tree.parse(reinterpret_cast<const char*>(file.data),file.size))
        {m_bookmarkProtected=true;return;}
        m_bookmarkBaseline.assign(reinterpret_cast<const char*>(file.data),file.size);
        const auto root=tree.root();
        if(root["version"].number()!=1||!root["assetRoot"].isString()||!root["bookmarks"].isArray())
        {m_bookmarkProtected=true;return;}
        // A newly-created project may reuse an old filename, but must not inherit its marks.
        if(m_document.assetRoot!=root["assetRoot"].text()){m_bookmarkProtected=true;return;}
        const auto str=[](JsonTree::Value v,size_t limit)
        {return v.isString()&&std::strlen(v.text())<=limit?std::string(v.text()):std::string{};};
        for(auto item=root["bookmarks"].first();item.exists()&&m_graphBookmarks.size()<32;item=item.next())
        {
            GraphLocation location;
            location.view.owner=str(item["owner"],256);location.view.name=str(item["graph"],256);
            const auto name=str(item["name"],128);
            if(location.view.owner.empty()||location.view.name.empty()||name.empty())continue;
            const float x=item["x"].number(),y=item["y"].number(),zoom=item["zoom"].number(1);
            if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(zoom)||std::abs(x)>1e7f||std::abs(y)>1e7f||zoom<0.1f||zoom>4.f)continue;
            location.view.x=x;location.view.y=y;location.view.zoom=zoom;location.view.viewed=true;
            location.primary=str(item["primary"],128);
            for(auto node=item["selected"].first();node.exists()&&location.selected.size()<256;node=node.next())
            {const auto id=str(node,128);if(!id.empty())location.selected.push_back(id);}
            m_graphBookmarks.push_back({m_nextBookmark++,std::move(location),name});
        }
    }
    bool BlueprintWorkspace::saveGraphBookmarks(Services& s)
    {
        if(m_filePath.empty())return true;
        if(m_bookmarkProtected)return false;
        const auto path=m_filePath+".studio-bookmarks.json";
        JsonValue root;root.put("version")->setNumber(1);root.put("assetRoot")->setText(m_document.assetRoot);
        auto* marks=root.put("bookmarks");marks->setArray();
        for(const auto& mark:m_graphBookmarks)
        {
            const auto& location=mark.location;
            auto* entry=marks->add();
            entry->put("name")->setText(mark.name);
            entry->put("owner")->setText(location.view.owner);entry->put("graph")->setText(location.view.name);
            entry->put("x")->setNumber(location.view.x);entry->put("y")->setNumber(location.view.y);entry->put("zoom")->setNumber(location.view.zoom);
            entry->put("primary")->setText(location.primary);
            auto* selected=entry->put("selected");selected->setArray();
            for(size_t i=0;i<location.selected.size()&&i<256;++i)selected->add()->setText(location.selected[i]);
        }
        const auto bytes=root.write(true);
        if(bytes==m_bookmarkBaseline)return true;
        if(bytes.size()>256*1024)return false;
        if(s.platform->fileTime(path.c_str()))
        {
            FileData current;
            if(m_bookmarkBaseline.empty()||!s.platform->readFile(path.c_str(),current,MemTag::General)||
                current.size!=m_bookmarkBaseline.size()||std::memcmp(current.data,m_bookmarkBaseline.data(),current.size)!=0)
            {m_bookmarkProtected=true;return false;}
        }
        else if(!m_bookmarkBaseline.empty()){m_bookmarkProtected=true;return false;}
        const auto previous=m_status;
        if(!writeVerified(s,path,bytes))return false;
        m_bookmarkBaseline=bytes;m_status=previous;return true;
    }
    void BlueprintWorkspace::addGraphBookmark(Services& s)
    {
        if(!graphNavigationAvailable())return;
        const auto location=graphLocation();
        if(graphTabIndex(location.view)!=m_graph)return;
        if(m_graphBookmarks.size()>=32){m_status="Bookmark limit reached. Remove a bookmark in Marks first.";return;}
        const auto id=m_nextBookmark++;
        m_graphBookmarks.push_back({id,location,"Bookmark "+std::to_string(id)});
        m_status="Saved graph bookmark. Open Marks to rename or return to it.";
        if(!saveGraphBookmarks(s))m_status="Bookmark retained in memory; bookmark file could not be saved.";
        else if(m_filePath.empty())m_status+=" Save the project to retain it.";
    }
    void BlueprintWorkspace::activateGraphBookmark(Services& s,const std::string& key,const std::string& value)
    {
        if(!graphNavigationAvailable())return;
        if(key=="mark:add"){addGraphBookmark(s);return;}
        for(auto it=m_graphBookmarks.begin();it!=m_graphBookmarks.end();++it)
        {
            const auto id=std::to_string(it->id);
            if(key=="mark:remove:"+id)
            {
                m_graphBookmarks.erase(it);m_status="Removed graph bookmark.";
                if(!saveGraphBookmarks(s))m_status="Bookmark removed in memory; bookmark file could not be saved.";
                return;
            }
            if(key=="mark:rename:"+id)
            {
                if(value.empty()||value.size()>128||std::any_of(value.begin(),value.end(),[](unsigned char ch){return ch<32||ch==127;}))
                {m_status="Bookmark name must contain 1–128 printable bytes.";return;}
                it->name=value;m_status="Renamed graph bookmark.";
                if(!saveGraphBookmarks(s))m_status="Bookmark renamed in memory; bookmark file could not be saved.";
                return;
            }
            if(key!="mark:open:"+id)continue;
            const auto location=it->location;
            if(graphTabIndex(location.view)>=m_document.graphs.size()){m_status="Bookmarked graph no longer exists.";return;}
            rememberGraphLocation(m_locationBack);m_locationForward.clear();
            if(restoreGraphLocation(location))m_status="Opened graph bookmark.";
            return;
        }
    }
    void BlueprintWorkspace::navigateGraphLocation(bool forward)
    {
        auto& source=forward?m_locationForward:m_locationBack;
        auto& destination=forward?m_locationBack:m_locationForward;
        while(!source.empty())
        {
            auto location=std::move(source.back());source.pop_back();
            const auto index=graphTabIndex(location.view);
            if(index>=m_document.graphs.size())continue;
            rememberGraphLocation(destination);
            if(restoreGraphLocation(location)){m_status=forward?"Graph history: forward.":"Graph history: back.";return;}
        }
        m_status=forward?"No later graph location.":"No earlier graph location.";
    }
    void BlueprintWorkspace::selectGraph(size_t index)
    {
        if (index >= m_document.graphs.size()) return;
        const auto& next=m_document.graphs[index];
        if(!m_restoringLocation&&!m_playing&&m_activeTab!=std::make_pair(next.owner,next.name))
        {
            rememberGraphLocation(m_locationBack);m_locationForward.clear();
        }
        pruneGraphTabs();
        for(auto& tab:m_graphTabs)if(tab.owner==m_activeTab.first&&tab.name==m_activeTab.second)
        {tab.x=m_x;tab.y=m_y;tab.zoom=m_zoom;tab.viewed=true;}
        const auto& target=m_document.graphs[index];
        m_activeTab={target.owner,target.name};
        auto found=std::find_if(m_graphTabs.begin(),m_graphTabs.end(),[&](const GraphTab& tab){return tab.owner==target.owner&&tab.name==target.name;});
        if(found==m_graphTabs.end())
        {
            if(m_graphTabs.size()>=32)m_graphTabs.erase(m_graphTabs.begin());
            m_graphTabs.push_back({target.owner,target.name});found=m_graphTabs.end()-1;
        }
        revealTab(static_cast<size_t>(found-m_graphTabs.begin()));
        cancelDrag();clearWire();m_highlightWire=m_moveWire=m_lastClickedWire=static_cast<size_t>(-1);m_nodeClickTime=m_wireClickTime=-1;m_diagnostic={};
        m_quickDrag=m_quickMenu=m_pinMenu=m_rightDown=m_pinContext=false;m_pinHover.clear();m_quickVariableFirst=0;
        m_componentNavFirst=0;m_nodeContext=false;m_rgbOpen=false;m_commentResize=0;m_layoutMenu=m_layoutDragging=false;m_layoutComment=m_layoutLink=static_cast<size_t>(-1);m_selectedNodes.clear();
        m_graph = index; m_selection = static_cast<size_t>(-1);
        rebuildPins();fitGraph();filterCatalogue();
        if(found->viewed){m_x=found->x;m_y=found->y;m_zoom=found->zoom;}
        if (index < m_first) m_first = index;
        if (index >= m_first + kRows) m_first = index - kRows + 1;
        revealNavigationGraph(index);
    }

    bool BlueprintWorkspace::visualTabOpen() const
    {return !m_actorEditor&&m_assetBrowser&&m_assetLibrary&&(m_widgetDesigner||m_visualPlacement);}
    void BlueprintWorkspace::rememberVisualTab()
    {
        if(!visualTabOpen()){m_activeVisualTab={};return;}
        const auto screen=assetScreen();
        if(screen.empty())return;
        const bool widget=m_widgetDesigner;
        const auto id=widget?m_visualSelection:screen;
        const auto key=std::make_pair(widget,id);
        pruneGraphTabs();
        auto found=std::find_if(m_visualTabs.begin(),m_visualTabs.end(),[&](const VisualTab& tab){return tab.widget==widget&&tab.id==id&&tab.screen==screen;});
        if(found==m_visualTabs.end())
        {
            if(m_visualTabs.size()>=16)m_visualTabs.erase(m_visualTabs.begin());
            VisualTab tab;tab.widget=widget;tab.id=id;tab.screen=screen;
            m_visualTabs.push_back(std::move(tab));found=m_visualTabs.end()-1;
        }
        found->graph=m_activeTab;found->asset=m_visualSelection;
        found->selection=m_widgetSelection;found->instance=m_placementSelectedId;
        found->first=widget?m_widgetFirst:m_placementFirst;
        found->fourThree=m_widgetFourThree;found->threeD=m_placement3D;found->outliner=m_placementOutliner;found->workspace=m_visualWorkspace;
        found->yaw=m_placementYaw;found->distance=m_placementDistance;found->height=m_placementHeight;found->mode=m_gizmoMode;
        found->focusX=m_sceneFocusX;found->focusY=m_sceneFocusY;found->focusZ=m_sceneFocusZ;found->pitch=m_scenePitch;
        found->sceneView=m_sceneView;found->orthoScale=m_sceneOrthoScale;found->orthoX=m_sceneOrthoX;found->orthoY=m_sceneOrthoY;
        if(!widget){storeSceneCamera();for(unsigned i=0;i<4;++i)found->cameras[i]=m_sceneCameras[i];found->fourViews=m_sceneFourViews;}
        if(m_activeVisualTab!=key)
        {
            m_activeVisualTab=key;
            revealTab(m_graphTabs.size()+m_actorTabs.size()+static_cast<size_t>(found-m_visualTabs.begin()));
        }
    }
    void BlueprintWorkspace::leaveVisualTab()
    {
        rememberVisualTab();
        m_widgetDesigner=m_visualPlacement=m_assetBrowser=false;m_visualWorkspace=false;
        m_widgetDragging=m_widgetPreviewDrag=m_widgetTimelinePlay=false;m_widgetPaletteDrag.clear();
        m_widgetDragId.clear();cancelVisualPlacement();releaseWidgetPreview();releasePlacementPreview();
        m_activeVisualTab={};
    }
    void BlueprintWorkspace::openVisualTab(const VisualTab& original)
    {
        const VisualTab tab=original;
        if(m_actorEditor)leaveActorViewport(false);
        if(visualTabOpen())leaveVisualTab();
        auto found=std::find_if(m_document.graphs.begin(),m_document.graphs.end(),[&](const BlueprintDocument::Graph& graph)
        {return graph.owner==tab.graph.first&&graph.name==tab.graph.second;});
        if(found==m_document.graphs.end()||found->owner!=tab.screen)
            found=std::find_if(m_document.graphs.begin(),m_document.graphs.end(),[&](const BlueprintDocument::Graph& graph){return graph.owner==tab.screen;});
        if(found==m_document.graphs.end())return;
        selectGraph(static_cast<size_t>(found-m_document.graphs.begin()));
        m_assetBrowser=m_assetLibrary=true;m_visualInput=0;m_visualSelection=tab.asset;
        m_widgetMulti.clear();m_widgetAppearance=false;m_widgetThemeEditId.clear();m_widgetZoom=1;m_widgetPanX=m_widgetPanY=0;m_widgetPanning=m_widgetMarquee=false;m_widgetChoiceProperty.clear();m_widgetPaletteQuery.clear();m_widgetHierarchyQuery.clear();m_widgetPropertyQuery.clear();m_widgetPropertyFirst=0;m_widgetDesigner=tab.widget;m_visualPlacement=!tab.widget;m_visualWorkspace=tab.workspace;m_widgetPaletteFirst=0;m_widgetPaletteCategory=0;m_widgetPaletteDrag.clear();
        m_widgetPalette=m_widgetEvents=m_widgetNavigation=m_widgetUnbind=m_widgetAnchors=m_widgetTimeline=m_widgetTimelinePlay=false;
        m_widgetTimelineTime=0;m_widgetSelection=tab.selection;m_widgetFirst=tab.widget?tab.first:0;
        m_widgetFourThree=tab.fourThree;
        m_placementSelectedOwner=tab.screen;m_placementSelectedId=tab.instance;m_sceneMulti.clear();m_sceneSolo.clear();m_sceneDeleteConfirm=false;m_sceneClassDetails=false;m_sceneComponent=m_sceneDetailsFirst=0;
        m_placementFirst=tab.widget?0:tab.first;m_placement3D=tab.threeD;m_placementOutliner=tab.outliner;
        m_sceneView=tab.threeD?0u:std::max(1u,tab.sceneView);m_sceneOrthoScale=tab.orthoScale;m_sceneOrthoX=tab.orthoX;m_sceneOrthoY=tab.orthoY;m_sceneViewMenu=false;m_sceneCollisionMenu=false;
        m_placementYaw=tab.yaw;m_placementDistance=tab.distance;m_placementHeight=tab.height;m_gizmoMode=tab.mode;
        m_sceneFocusX=tab.focusX;m_sceneFocusY=tab.focusY;m_sceneFocusZ=tab.focusZ;m_scenePitch=tab.pitch;m_sceneOrbit=m_scenePan=false;
        if(!tab.widget){for(unsigned i=0;i<4;++i)m_sceneCameras[i]=tab.cameras[i];m_sceneFourViews=tab.fourViews;storeSceneCamera();}
        rememberVisualTab();
        m_status=tab.widget?"Widget designer tab restored.":"Scene placement tab restored.";
    }

    void BlueprintWorkspace::openSceneWorkspace(Services& s)
    {
        if(m_document.graphs.empty())return;
        auto screen=assetScreen();if(screen.empty())screen=m_document.moduleForOwner(m_document.graphs[m_graph].owner);
        const auto screens=m_document.screens();if(screen.empty())screen=m_actorTabScreen.empty()?(screens.empty()?std::string():screens.front()):m_actorTabScreen;
        if(screen.empty())return;
        if(m_actorEditor)leaveActorViewport(false);
        if(visualTabOpen())leaveVisualTab();
        const auto found=std::find_if(m_visualTabs.begin(),m_visualTabs.end(),[&](const VisualTab& tab){return !tab.widget&&tab.screen==screen;});
        if(found!=m_visualTabs.end()){auto tab=*found;tab.workspace=true;openVisualTab(tab);return;}
        for(size_t i=0;i<m_document.graphs.size();++i)if(m_document.graphs[i].owner==screen&&m_document.graphs[i].name=="onEnter"){selectGraph(i);break;}
        if(!ensureDraftAssets(s))return;
        VisualTab tab;tab.id=tab.screen=screen;tab.graph=m_activeTab;tab.workspace=tab.threeD=tab.outliner=true;tab.height=m_sceneDefaultPlane;openVisualTab(tab);frameScenePlacement();
        m_status="Scene workspace | Drag a primitive or actor from Content into the viewport.";
    }
    void BlueprintWorkspace::openWidgetWorkspace(Services& s,bool createNew)
    {
        if(m_document.graphs.empty())return;
        auto screen=assetScreen();if(screen.empty())screen=m_document.moduleForOwner(m_document.graphs[m_graph].owner);
        const auto screens=m_document.screens();if(screen.empty())screen=m_actorTabScreen.empty()?(screens.empty()?std::string():screens.front()):m_actorTabScreen;
        if(screen.empty())return;
        std::string id;
        if(!createNew&&m_widgetDesigner&&m_document.visualAsset(m_visualSelection))id=m_visualSelection;
        if(!createNew&&id.empty()&&m_graph<m_document.graphs.size())id=m_document.widgetGraphAssets()[m_graph];
        if(!createNew&&id.empty())for(const auto& graph:m_document.graphs)if(graph.owner==screen)for(const auto& n:graph.nodes)if(n.kind=="ui:load-asset")for(const auto& v:n.values)if(v.pin=="id"&&m_document.visualAsset(v.value))id=v.value;
        if(!createNew&&id.empty())for(const auto& asset:m_document.visualAssets())if(asset.kind=="widget"){id=asset.id;break;}
        if(m_actorEditor)leaveActorViewport(false);
        if(visualTabOpen())leaveVisualTab();
        for(size_t i=0;i<m_document.graphs.size();++i)if(m_document.graphs[i].owner==screen&&m_document.graphs[i].name=="onEnter"){selectGraph(i);break;}
        if(!ensureDraftAssets(s))return;
        if(id.empty()&&!m_document.createVisualAsset("widget",id,m_status))return;
        const auto found=std::find_if(m_visualTabs.begin(),m_visualTabs.end(),[&](const VisualTab& tab){return tab.widget&&tab.id==id&&tab.screen==screen;});
        if(found!=m_visualTabs.end()){auto tab=*found;tab.workspace=true;openVisualTab(tab);return;}
        VisualTab tab;tab.id=tab.asset=id;tab.screen=screen;tab.graph=m_activeTab;tab.workspace=tab.widget=true;openVisualTab(tab);
        m_status="UI Designer | Add widgets, link to screen, and edit callbacks in Graph.";
    }
    void BlueprintWorkspace::drawWorkspaceAction(Canvas& c,float x,float width,const char* label,bool play,bool enabled)
    {
        const Color ink=enabled?(play?Color{0.45f,0.90f,0.59f,1}:text):muted;
        const bool hover=enabled&&in(m_studioPointerX,m_studioPointerY,x,39,x+width,69);
        const Color fill=play?Color{0.085f,0.25f,0.16f,1}:studioRaised;
        studioButton(c,x,39,width,30,hover?studioShade(fill,1.28f):fill,hover?accent:play?Color{0.19f,0.65f,0.39f,1}:studioBorder);
        const float a=x+12,b=54;
        if(play){c.line(a-3,b-6,a+6,b,2,ink);c.line(a+6,b,a-3,b+6,2,ink);c.line(a-3,b+6,a-3,b-6,2,ink);}
        else if(x==130){c.line(a-5,b,a+5,b,2,ink);c.line(a,b-5,a,b+5,2,ink);}
        else if(x==8){c.roundLine(a-6,b-5,9,7,2,1,ink);c.roundLine(a-1,b-1,9,7,2,1,ink);}
        else {c.line(a,b+4,a,b-6,2,ink);c.line(a,b-6,a-4,b-2,2,ink);c.line(a,b-6,a+4,b-2,2,ink);c.line(a-5,b+6,a+5,b+6,2,ink);}
        c.clip(x+22,39,width-25,30);c.text(*m_font,label,x+width*0.5f+9,44,enabled?text:muted,Align::Center);c.noClip();
    }
    void BlueprintWorkspace::drawWorkspaceModes(Canvas& c)
    {
        const char* names[]={"Graph","Scene","UI Designer"};
        for(unsigned i=0;i<3;++i)
        {
            const float x=252+82.f*i;const bool selected=i==0?!visualTabOpen():i==1?m_visualPlacement:m_widgetDesigner;
            studioButton(c,x,39,78,30,selected?studioSelected:studioRaised,selected?accent:studioBorder);
            const Color ink=selected?accent:muted;
            if(i==0){c.roundLine(x+7,47,7,6,1,1,ink);c.roundLine(x+14,57,7,6,1,1,ink);c.line(x+12,53,x+17,57,1,ink);}
            else if(i==1){c.roundLine(x+8,46,12,13,1,1,ink);c.line(x+8,50,x+14,54,1,ink);c.line(x+14,54,x+20,50,1,ink);c.line(x+14,54,x+14,59,1,ink);}
            else {c.roundLine(x+7,47,14,13,1,1,ink);c.line(x+7,51,x+21,51,1,ink);c.line(x+12,51,x+12,60,1,ink);}
            c.text(*m_font,i==2?"UMG":names[i],x+26,45,text);
        }
    }
    bool BlueprintWorkspace::updateWorkspaceModes(Services& s,float x,float y,bool click)
    {
        if(!click||!in(x,y,252,39,498,69)||m_focus||m_visualInput||m_actorEditor||m_browsing||m_layoutMenu||m_pinMenu||m_pinContext||m_nodeContext||m_placementDragging||m_widgetDragging||!m_widgetPaletteDrag.empty()||m_widgetPreviewDrag||(m_assetBrowser&&!visualTabOpen()))return false;
        if(x<334)
        {
            if(m_widgetDesigner&&visualTabOpen())
            {
                const auto page=m_visualSelection,screen=assetScreen();
                const auto owners=m_document.widgetGraphAssets();
                size_t target=m_document.graphs.size();
                for(size_t i=0;i<owners.size();++i)if(owners[i]==page&&m_document.graphs[i].owner==screen)
                {target=i;if(m_document.graphs[i].name.rfind("WidgetGraph_",0)==0)break;}
                if(target==m_document.graphs.size())
                {
                    std::string name="WidgetGraph_"+page;
                    for(char& ch:name)if(ch=='-')ch='_';
                    const auto base=name;
                    for(unsigned n=2;m_document.function(screen,name);++n)name=base+"_"+std::to_string(n);
                    if(!m_document.addFunction(name,m_status,screen,page))return true;
                    target=m_document.graphs.size()-1;
                }
                leaveVisualTab();selectGraph(target);
                m_status="Widget graph | Functions grouped by widget; callbacks run through the linked screen.";
            }
            else if(visualTabOpen())leaveVisualTab();
        }
        else if(x<416)openSceneWorkspace(s);
        else openWidgetWorkspace(s);
        return true;
    }
    void BlueprintWorkspace::playWorkspace(Services& s)
    {
        if(m_document.graphs.empty())return;
        const auto selected=m_document.graphs[m_graph].owner,scope=m_document.moduleForOwner(selected);
        const auto owner=scope.empty()?m_document.screens().front():scope;
        m_previewVisualReturn=visualTabOpen();
        if(m_previewVisualReturn){rememberVisualTab();const auto found=std::find_if(m_visualTabs.begin(),m_visualTabs.end(),[&](const VisualTab& tab){return tab.widget==m_activeVisualTab.first&&tab.id==m_activeVisualTab.second;});if(found!=m_visualTabs.end())m_previewReturnTab=*found;else m_previewVisualReturn=false;leaveVisualTab();}
        BlueprintLocation location;m_diagnostic={};m_previewOutputs.clear();checkpoint(s,true);
        if(!compileBlueprintProject(m_document,m_previewOutputs,m_status,&location)){focusDiagnostic(location);appendOutput("Preview compile",m_status,true,location);}
        else if(validateProject(s,m_previewOutputs))
        {
            if(!m_document.assetRoot.empty()&&!s.platform->fileTime(("own/"+m_document.assetRoot).c_str()))m_status="Project asset folder is missing. Restore it before play testing.";
            else launchCompiledPreview(s,owner);
        }
        if(!m_playing)m_previewVisualReturn=false;
    }
    bool BlueprintWorkspace::contentSideActive() const
    {return !m_actorEditor&&!visualTabOpen()&&m_contentDrawer&&!m_contentFloating&&m_contentDockSide!=0;}
    float BlueprintWorkspace::graphBaseLeft() const
    {return !m_actorEditor&&!visualTabOpen()&&graphLeftHidden()?0.f:kLeft;}
    float BlueprintWorkspace::graphBaseRight() const
    {return !m_actorEditor&&!visualTabOpen()&&graphRightHidden()?kWidth:kRight;}
    float BlueprintWorkspace::graphAreaLeft() const
    {return contentSideActive()&&m_contentDockSide==1?contentBounds().right:graphBaseLeft();}
    float BlueprintWorkspace::graphAreaRight() const
    {return contentSideActive()&&m_contentDockSide==2?contentBounds().left:graphBaseRight();}
    float BlueprintWorkspace::tabLeft() const
    {return graphAreaLeft();}
    float BlueprintWorkspace::tabRight() const
    {return m_actorEditor?kWidth-m_actorRightPanel:graphAreaRight();}
    float BlueprintWorkspace::tabTop() const
    {return kBottom-(!m_actorEditor&&!visualTabOpen()&&m_contentDrawer&&!m_contentFloating&&!m_contentDockSide&&!m_contentDockTop?contentBounds().bottom-contentBounds().top:0.f)-30.f;}
    float BlueprintWorkspace::graphAreaTop() const
    {return !m_actorEditor&&!visualTabOpen()&&m_contentDrawer&&!m_contentFloating&&!m_contentDockSide&&m_contentDockTop?contentBounds().bottom:kTop;}
    void BlueprintWorkspace::revealTab(size_t index)
    {
        const size_t visible=static_cast<size_t>(std::max(1.f,(tabRight()-tabLeft()-8)/146.f));
        if(index<m_tabFirst)m_tabFirst=index;
        if(index>=m_tabFirst+visible)m_tabFirst=index-visible+1;
    }
    bool BlueprintWorkspace::updateGraphTabs(Services& s,float x,float y,bool click)
    {
        const float top=tabTop(),right=tabRight();
        if(!in(x,y,tabLeft(),top,right,top+30))return false;
        pruneGraphTabs();
        const auto visible=static_cast<size_t>(std::max(1.f,(right-tabLeft()-8)/146.f)),count=m_graphTabs.size()+m_actorTabs.size()+m_visualTabs.size();
        if(s.input->wheel()<0&&m_tabFirst+visible<count)++m_tabFirst;
        if(s.input->wheel()>0&&m_tabFirst)--m_tabFirst;
        if(!click||x<tabLeft()+4)return true;
        const auto slot=static_cast<size_t>((x-tabLeft()-4)/146.f),index=m_tabFirst+slot;
        if(slot>=visible||index>=count)return true;
        const bool close=x>=tabLeft()+4+146.f*static_cast<float>(slot)+119&&count>1;
        if(index>=m_graphTabs.size()+m_actorTabs.size())
        {
            const auto tab=m_visualTabs[index-m_graphTabs.size()-m_actorTabs.size()];
            if(close)
            {
                if(visualTabOpen()&&m_activeVisualTab==std::make_pair(tab.widget,tab.id)&&assetScreen()==tab.screen)leaveVisualTab();
                m_visualTabs.erase(std::remove_if(m_visualTabs.begin(),m_visualTabs.end(),[&](const VisualTab& item)
                {return item.widget==tab.widget&&item.id==tab.id&&item.screen==tab.screen;}),m_visualTabs.end());
                if(m_tabFirst>=m_graphTabs.size()+m_actorTabs.size()+m_visualTabs.size())m_tabFirst=0;
            }
            else openVisualTab(tab);
            return true;
        }
        if(index>=m_graphTabs.size())
        {
            const auto actorIndex=index-m_graphTabs.size();const auto id=m_actorTabs[actorIndex].id;
            if(close)
            {
                if(m_actorEditor&&id==m_actorTabId)leaveActorViewport(false);
                m_actorTabs.erase(std::remove_if(m_actorTabs.begin(),m_actorTabs.end(),[&](const ActorTab& tab){return tab.id==id;}),m_actorTabs.end());
                if(m_actorTabId==id)m_actorTabId=m_actorTabs.empty()?std::string():m_actorTabs.back().id;
                if(m_tabFirst>=m_graphTabs.size()+m_actorTabs.size()+m_visualTabs.size())m_tabFirst=0;
            }
            else if(!m_actorEditor||m_actorTabId!=id){if(visualTabOpen())leaveVisualTab();openActorViewport(id);}
            return true;
        }
        const auto tab=m_graphTabs[index];const auto graph=graphTabIndex(tab);
        if(graph>=m_document.graphs.size())return true;
        if(close&&m_graphTabs.size()>1)
        {
            const bool active=!visualTabOpen()&&tab.owner==m_activeTab.first&&tab.name==m_activeTab.second;
            m_graphTabs.erase(m_graphTabs.begin()+static_cast<std::ptrdiff_t>(index));
            if(m_tabFirst>=m_graphTabs.size()+m_actorTabs.size()+m_visualTabs.size())m_tabFirst=0;
            if(active)
            {
                if(m_actorEditor)leaveActorViewport(false);
                m_activeTab={};selectGraph(graphTabIndex(m_graphTabs[std::min(index,m_graphTabs.size()-1)]));
            }
        }
        else if(!close)
        {
            if(m_actorEditor)leaveActorViewport(false);
            if(visualTabOpen())leaveVisualTab();
            selectGraph(graph);
        }
        return true;
    }
    void BlueprintWorkspace::drawGraphTabs(Canvas& c)
    {
        const float top=tabTop(),right=tabRight();
        c.rect(tabLeft(),top,right-tabLeft(),30,{0.15f,0.15f,0.16f,1});
        const auto visible=static_cast<size_t>(std::max(1.f,(right-tabLeft()-8)/146.f)),count=m_graphTabs.size()+m_actorTabs.size()+m_visualTabs.size();
        for(size_t i=0;i<visible&&m_tabFirst+i<count;++i)
        {
            const auto index=m_tabFirst+i;const float x=tabLeft()+4+146.f*static_cast<float>(i);std::string label;bool selected=false;
            if(index<m_graphTabs.size())
            {
                const auto& tab=m_graphTabs[index];selected=!m_actorEditor&&!visualTabOpen()&&tab.owner==m_activeTab.first&&tab.name==m_activeTab.second;
                label=(tab.owner.rfind("behaviour:",0)==0?tab.owner.substr(10):tab.owner)+"/"+tab.name;
            }
            else if(index<m_graphTabs.size()+m_actorTabs.size())
            {
                const auto& tab=m_actorTabs[index-m_graphTabs.size()];const auto* asset=m_document.visualAsset(tab.id);
                selected=m_actorEditor&&m_actorTabId==tab.id;label=asset?"3D / "+asset->title:"Closed actor";
            }
            else
            {
                const auto& tab=m_visualTabs[index-m_graphTabs.size()-m_actorTabs.size()];
                const auto* asset=tab.widget?m_document.visualAsset(tab.id):nullptr;
                selected=visualTabOpen()&&m_activeVisualTab==std::make_pair(tab.widget,tab.id)&&assetScreen()==tab.screen;
                label=tab.widget?(asset?"UI / "+asset->title:"Closed widget"):"Scene / "+tab.screen;
            }
            studioButton(c,x,top+3,142,27,selected?studioSelected:studioPanel,selected?accent:studioBorder);
            if(selected)c.rect(x+5,top+28,132,2,accent);
            c.clip(x+5,top+5,112,23);c.text(*m_font,label.c_str(),x+6,top+7,text);c.noClip();
            if(count>1&&(index>=m_graphTabs.size()||m_graphTabs.size()>1)){c.line(x+125,top+11,x+133,top+19,1,muted);c.line(x+133,top+11,x+125,top+19,1,muted);}
        }
    }
    void BlueprintWorkspace::openSelectedFunction()
    {
        const auto& g=m_document.graphs[m_graph];
        if(m_selection>=g.nodes.size()){m_status="Select a function call first.";return;}
        const auto& n=g.nodes[m_selection];
        if(n.kind!="data:method-call"&&n.kind!="data:method-value"&&n.kind!="data:new-object"&&n.kind!="call:function"&&n.kind!="call:expression"&&n.kind!="call:library"&&n.kind!="call:parent"&&n.kind!="call:event"&&n.kind!="async:start"){m_status="Select a function call first.";return;}
        const auto* target=n.kind=="data:method-call"||n.kind=="data:method-value"?m_document.objectMethodGraph(n.ref):n.kind=="data:new-object"?m_document.objectMethod(n.ref,"constructor"):n.kind=="call:library"?m_document.libraryFunction(n.ref):n.kind=="call:parent"?m_document.function(m_document.parentBehaviour(g.owner),g.name):m_document.function(g.owner,n.ref);
        if(!target){m_status="Function target is missing.";return;}
        if(m_graphBack.size()>=32)m_graphBack.erase(m_graphBack.begin());
        m_graphBack.emplace_back(g.owner,g.name);selectGraph(static_cast<size_t>(target-m_document.graphs.data()));m_status="Opened function. Back returns to caller.";
    }
    void BlueprintWorkspace::returnToCaller()
    {
        while(!m_graphBack.empty())
        {
            const auto key=m_graphBack.back();m_graphBack.pop_back();
            const auto found=std::find_if(m_document.graphs.begin(),m_document.graphs.end(),[&](const BlueprintDocument::Graph& g){return g.owner==key.first&&g.name==key.second;});
            if(found!=m_document.graphs.end()){selectGraph(static_cast<size_t>(found-m_document.graphs.begin()));m_status="Returned to caller.";return;}
        }
        m_status="No previous caller.";
    }
    void BlueprintWorkspace::rebuildPins()
    {
        m_rows.clear();m_wirePins.clear();
        const auto& graph=m_document.graphs[m_graph];
        m_rows.resize(graph.nodes.size());
        m_wirePins.reserve(graph.links.size());
        struct Lookup { std::unordered_map<std::string,size_t> inputs,outputs; };
        std::vector<Lookup> lookup(graph.nodes.size());
        const auto add=[](std::vector<std::string>& rows,std::unordered_map<std::string,size_t>& index,const std::string& pin)
        {
            auto result=index.emplace(pin,rows.size());
            if(result.second)rows.push_back(pin);
            return result.first->second;
        };
        for(size_t i=0;i<graph.nodes.size();++i)
        {
            BlueprintNodeSpec resolved;
            if(m_document.nodeSpec(graph,graph.nodes[i],resolved))
            {
                const auto* spec=&resolved;
                for(const auto& pin:spec->inputs){add(m_rows[i].inputs,lookup[i].inputs,pin.name);m_rows[i].inputTypes.push_back(pin.type);}
                for(const auto& pin:spec->outputs){add(m_rows[i].outputs,lookup[i].outputs,pin.name);m_rows[i].outputTypes.push_back(pin.type);}
            }
        }
        for(const auto& link:graph.links)
            m_wirePins.push_back({add(m_rows[link.from].outputs,lookup[link.from].outputs,link.output),
                                  add(m_rows[link.to].inputs,lookup[link.to].inputs,link.input)});
        std::vector<std::vector<bool>> connected(m_rows.size());
        for(size_t i=0;i<m_rows.size();++i)connected[i].resize(m_rows[i].inputs.size(),false);
        for(size_t i=0;i<graph.links.size();++i)connected[graph.links[i].to][m_wirePins[i].input]=true;
        const auto measure=[&](const std::string& value)
        {return m_measureCanvas&&m_font?m_measureCanvas->measure(*m_font,value.c_str()).x:8.f*static_cast<float>(value.size());};
        for(size_t i=0;i<m_rows.size();++i)
        {
            auto& row=m_rows[i];const auto& n=graph.nodes[i];
            row.height=std::max(kNodeHeight,kPinStart+kPinStep*static_cast<float>(std::max(row.inputs.size(),row.outputs.size()))+8);
            const auto& alias=n.displayName;
            row.title=graph.collapsed&&n.kind=="entry"?"Input tunnel":graph.collapsed&&n.kind=="return:function"?"Output tunnel":n.kind=="call:function"&&m_document.function(graph.owner,n.ref)&&m_document.function(graph.owner,n.ref)->collapsed?"Collapsed "+n.ref:!alias.empty()?alias:n.kind=="call:function"&&m_document.function(graph.owner,n.ref)&&m_document.function(graph.owner,n.ref)->inlineMacro?"Macro "+n.ref:title(n);
            row.width=std::max(kNodeWidth,measure(row.title)*1.45f+54);
            // A stable field column, shared by rendering and pointer hit testing.
            const auto details=inputDetails(i);
            float column=88.f;
            for(const auto& detail:details)if(detail.editable)column=std::max(column,measure(detail.name)+29.f);
            for(size_t p=0;p<row.inputs.size();++p)
            {
                const auto& pin=row.inputs[p];std::string value;
                const auto detail=std::find_if(details.begin(),details.end(),[&](const InputDetail& item){return item.name==pin;});
                const bool editable=!connected[i][p]&&detail!=details.end()&&detail->editable;
                if(editable)value=detail->value;
                for(char& ch:value)if(ch=='\n'||ch=='\r'||ch=='\t')ch=' ';
                row.fieldValue.push_back(value);
                row.fieldX.push_back(editable?column:0.f);
                const float outputSpace=p<row.outputs.size()?measure(row.outputs[p])+25.f:0.f;
                const auto components=editable?blueprintInputComponentLabels(row.inputTypes[p]).size():0;
                const float left=editable?column+std::max(components?74.f*static_cast<float>(components):65.f,measure(value)+12.f):measure(pin)+20.f;
                row.width=std::max(row.width,left+outputSpace+20.f);
            }
            for(const auto& output:row.outputs)row.width=std::max(row.width,measure(output)+40.f);
            if(n.kind.rfind("literal:",0)==0&&row.inputs.empty()&&!row.outputs.empty())row.width=std::max(row.width,measure(row.outputs.front())+std::max(std::max(75.f,74.f*static_cast<float>(blueprintInputComponentLabels(row.outputTypes.front()).size())),measure(n.ref)+15.f)+55.f);
            if(!n.comment.empty()){row.height+=24.f;row.width=std::max(row.width,std::min(400.f,measure(n.comment)+24.f));}
            row.width=std::clamp(row.width,kNodeWidth,640.f);
            for(size_t p=0;p<row.inputs.size();++p){const float outputSpace=p<row.outputs.size()?measure(row.outputs[p])+25.f:0.f;row.fieldW.push_back(row.fieldX[p]>0?std::max(0.f,row.width-13.f-row.fieldX[p]-outputSpace):0.f);}
            if(n.kind.rfind("literal:",0)==0&&row.inputs.empty()&&!row.outputs.empty())row.literalFieldW=std::max(0.f,row.width-26.f-measure(row.outputs.front())-25.f);
        }
    }

    namespace
    {
        constexpr const char* paletteGroups[]={"Events & flow","Variables & data","Math & logic","Actors & gameplay","Physics & collision","Camera & rendering","UI & input","Audio & music","Assets & media","Networking","System & platform","Other"};
        unsigned paletteGroup(const BlueprintNodeSpec& node)
        {
            const auto& c=node.category;const auto& id=node.id;
            const auto is=[&](std::initializer_list<const char*> names){return std::any_of(names.begin(),names.end(),[&](const char* n){return c==n;});};
            if(is({"Events","Events / Dispatchers","Flow","Time / Async","Time / Animation","Tween","Functions","Functions / Libraries","Thread","Channel"}))return 0;
            if(is({"Values","Variables","Module variables","Custom types","Arrays","Collections","Json","Data","Packed","Zip","Save"}))return 1;
            if(is({"Math","Maths","Math / Vector","Math / Quaternion","Math / Camera","Logic","String","Conversions","Vec2","Random","Curve","Curve / Visual","Path","Paths and noise","Color"}))return 2;
            if(is({"Level","Behaviours","Actors / Character","Space / Blueprint Classes","Space / Primitives","Entity","Scene","Space"}))
            {
                if(id.find(":Entity:convex:")!=std::string::npos||id.find("::get_showShapes:")!=std::string::npos||id.find("::set_showShapes:")!=std::string::npos)return 4;
                if(id.find("::get_rayTracing:")!=std::string::npos||id.find("::set_rayTracing:")!=std::string::npos||id.find("::get_rayReflections:")!=std::string::npos||id.find("::set_rayReflections:")!=std::string::npos||id.find("::get_raySamples:")!=std::string::npos||id.find("::set_raySamples:")!=std::string::npos||id.find("::get_raySunSize:")!=std::string::npos||id.find("::set_raySunSize:")!=std::string::npos||id.find("::get_rayLightSize:")!=std::string::npos||id.find("::set_rayLightSize:")!=std::string::npos||id.find("::get_rayOcclusion:")!=std::string::npos||id.find("::set_rayOcclusion:")!=std::string::npos||id.find("::get_canTrace:")!=std::string::npos||id.find("::get_traced:")!=std::string::npos||id.find(":Entity:material:")!=std::string::npos)return 5;
                for(const char* term:{"::hinge","::join","::weld","::rope","::spring","::slider","::motor","::wheel","::drag","::unjoin","::gravity","::raycast","::sphereCast","::spherePick","::pick","::body","::collider","::force","::impulse","::velocity","::mass","::friction","::bounce"})
                    if(id.find(term)!=std::string::npos)return 4;
                for(const char* term:{"::camera","::draw","::light","::sun","::fog","::shadow","::sky","::ambient","::fieldLook"})
                    if(id.find(term)!=std::string::npos)return 5;
                return 3;
            }
            if(is({"Space / Camera","Space / Rendering","Canvas","Batch","Look","Effect"}))return 5;
            if(is({"Widget","Ui","Ui / Designer","Input"}))return 6;
            if(is({"Audio","Audio / Synthesis","Sound","Voice","Samples","AudioStream","Playlist"}))return 7;
            if(is({"Assets","Texture","Model","Mesh","Font","Video","Pixels"}))return 8;
            if(is({"Message","Room","Request","WebSocket","Connection","Datagrams","Net"}))return 9;
            if(is({"System","Window","Windows","Mac","Linux","Xbox","Xbox360","XboxOne","Screens","App"}))return 10;
            return 11;
        }
    }
    void BlueprintWorkspace::rebuildPaletteRows()
    {
        m_paletteRows.clear();m_paletteFirst=0;
        if(!m_query.empty()||!m_paletteGroup.empty())
        {
            std::vector<const BlueprintNodeSpec*> sorted;
            for(const auto* n:m_palette)if(!m_query.empty()||m_paletteGroup==paletteGroups[paletteGroup(*n)])sorted.push_back(n);
            std::stable_sort(sorted.begin(),sorted.end(),[](const auto* a,const auto* b)
            {if(a->category!=b->category)return a->category<b->category;return a->title<b->title;});
            // Exact ID/name searches stay first, including automation and expert workflows.
            if(!m_query.empty())std::stable_partition(sorted.begin(),sorted.end(),[&](const auto* n){return n->id==m_query||n->title==m_query;});
            for(const auto* n:sorted)m_paletteRows.push_back({n,n->category+" / "+n->title,""});
        }
        else for(unsigned i=0;i<sizeof(paletteGroups)/sizeof(paletteGroups[0]);++i)
        {
            const auto count=std::count_if(m_palette.begin(),m_palette.end(),[&](const auto* n){return paletteGroup(*n)==i;});
            if(count)m_paletteRows.push_back({nullptr,std::string(paletteGroups[i])+" ("+std::to_string(count)+")",paletteGroups[i]});
        }
    }
    std::vector<const BlueprintNodeSpec*> BlueprintWorkspace::compatibleCatalogue() const
    {
        std::vector<const BlueprintNodeSpec*> result;
        if(m_graph>=m_document.graphs.size())return result;
        const auto& graph=m_document.graphs[m_graph];const bool behaviour=graph.owner.rfind("behaviour:",0)==0;
        const auto behaviours=m_document.behaviours();
        const bool hasBehaviours=std::any_of(behaviours.begin(),behaviours.end(),[&](const std::string& name){return m_document.canAttach(graph.owner,name);});
        const auto& globals=m_document.moduleGlobals(graph.owner);
        for(const auto& node:blueprintCatalogue())
            if((node.id.rfind("global:",0)!=0||std::any_of(globals.begin(),globals.end(),[&](const BlueprintDocument::Field& f){return f.type==node.id.substr(11);}))&&node.id!="entry"&&(node.id!="return:function"||(graph.kind=="function"&&!graph.inlineMacro))&&(node.id!="call:parent"||(graph.kind=="function"&&m_document.function(m_document.parentBehaviour(graph.owner),graph.name)))&&(node.id!="event:entity"||behaviour)&&
                (node.id!="event:other"||(behaviour&&(graph.name=="onHit"||graph.name=="onLeave")))&&
                (node.id!="event:levelName"||(!behaviour&&(graph.name=="onLevelTouch"||graph.name=="onLevelAgent")))&&
                (node.id!="event:levelWho"||(!behaviour&&graph.name=="onLevelTouch"))&&
                (node.id!="event:levelWhat"||(!behaviour&&graph.name=="onLevelAgent"))&&
                ((node.id!="attach:behaviour"&&node.id!="level:attach")||(!behaviour&&hasBehaviours))&&(node.id!="attach:direct"||hasBehaviours)&&(!behaviour||node.id.rfind("level:",0)!=0)&&(node.id!="event:delta"||m_document.graphs[m_graph].name=="update")&&
                (node.id!="event:canvas"||m_document.graphs[m_graph].name=="draw")&&
                ((node.id!="async:wait"&&node.id!="async:next")||graph.dataRole=="coroutine")&&
                (node.id!="camera:sequence"||(!behaviour&&graph.name=="update"))&&((node.id!="time:timeline"&&node.id!="camera:orbit-timed")||graph.name=="update")&&(node.id!="render:space"||(!behaviour&&graph.name=="draw")))result.push_back(&node);
        return result;
    }
    void BlueprintWorkspace::filterCatalogue()
    {
        m_palette.clear();m_paletteRows.clear();m_contextResults.clear();m_paletteFirst=0;
        if(m_graph>=m_document.graphs.size())return;
        auto lower=[](std::string value){for(char& c:value)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));return value;};
        const auto query=lower(m_query);
        const auto contextQuery=lower(m_pinQuery);
        const auto& graph=m_document.graphs[m_graph];
        for(const auto* node:compatibleCatalogue())
            if(m_pinMenu||lower(node->category+" "+node->title+" "+node->id).find(query)!=std::string::npos)m_palette.push_back(node);
        if(!m_pinMenu){rebuildPaletteRows();return;}
        const auto namedVariables=m_document.widgetGraphAssets()[m_graph].empty()?variableRows():std::vector<VariableRow>{};
        const auto behaviours=m_document.behaviours();
        auto consider=[&](const BlueprintNodeSpec& spec,const std::string& reference,const std::string& label)
        {
            if(lower(spec.category+" "+label+" "+spec.id).find(contextQuery)==std::string::npos)return;
            const auto& pins=m_pendingOutput?spec.inputs:spec.outputs;
            if(m_pinType.empty()){m_contextResults.push_back({spec.id,reference,label,"",false});return;}
            // Show all matching pins, so a user can deliberately choose an argument.
            for(const auto& p:pins)
            {
                const bool exact=p.type==m_pinType;
                if(exact||(m_pendingOutput?m_document.canAutoConvertPin(m_graph,m_pending,m_pendingPin,p.type):(blueprintLosslessConversion(p.type,m_pinType)||m_document.classAssignable(p.type,m_pinType))))
                    m_contextResults.push_back({spec.id,reference,label+" / "+p.name+(exact?"":" (convert)"),p.name,!exact});
            }
        };
        for(const auto* base:m_palette)
        {
            if(blueprintNamedCall(base->id))
            {
                for(const auto& fn:m_document.graphs)if(fn.kind=="function"&&!fn.collapsed&&(&fn!=&graph)&&
                    (base->id=="call:library"?m_document.libraryFunction(fn.name)==&fn:(m_document.function(graph.owner,fn.name)==&fn&&m_document.canCallFunction(m_graph,fn.name))))
                {
                    BlueprintNodeSpec resolved;
                    if(m_document.nodeSpec(graph,{"",base->id,fn.name},resolved))consider(resolved,fn.name,(fn.inlineMacro?"Macro":base->title)+" "+fn.name);
                }
            }
            else if(base->id=="data:method-call"||base->id=="data:method-value")
            {
                for(const auto& method:m_document.graphs)if(!method.objectType.empty())
                {BlueprintNodeSpec resolved;if(m_document.nodeSpec(graph,{"",base->id,method.name},resolved))consider(resolved,method.name,resolved.title);}
            }
            else if(base->id.rfind("data:",0)==0)
            {
                for(const auto& declaration:m_document.graphs)if(m_document.dataType(declaration.name)==&declaration)
                {BlueprintNodeSpec resolved;if(m_document.nodeSpec(graph,{"",base->id,declaration.name},resolved))consider(resolved,declaration.name,base->title+" "+declaration.name);}
            }
            else if(base->id.rfind("typed:",0)==0)
            {
                for(const auto& row:namedVariables)if(row.global==(base->id.rfind("typed:global:",0)==0))
                {BlueprintNodeSpec resolved;if(m_document.nodeSpec(graph,{"",base->id,row.field.name},resolved))consider(resolved,row.field.name,base->title+" "+row.field.name);}
            }
            else if(base->id=="actor:is-class"||base->id=="actor:cast-class"||base->id=="actor:class-entity")
            {
                for(const auto& name:behaviours)if(m_document.canAttach(graph.owner,name))
                {BlueprintNodeSpec resolved;if(m_document.nodeSpec(graph,{"",base->id,name},resolved))consider(resolved,name,base->title+" "+name);}
            }
            else if(base->id=="return:function"||base->id=="call:parent")
            {
                BlueprintNodeSpec resolved;if(m_document.nodeSpec(graph,{"",base->id,""},resolved))consider(resolved,"",base->title);
            }
            else if(base->id.rfind("var:",0)==0||base->id.rfind("global:",0)==0)
            {
                for(const auto& row:namedVariables)
                {
                    const bool isGlobal=base->id.rfind("global:",0)==0;
                    if(row.global==isGlobal&&row.field.type==base->id.substr(isGlobal?11:8))
                        consider(*base,row.field.name,std::string(base->id.find(":set:")!=std::string::npos?"Set ":"Get ")+(isGlobal?"global ":"")+row.field.name);
                }
                if(base->id.rfind("var:",0)==0)consider(*base,"",base->title);
            }
            else consider(*base,"",base->title);
        }
        if(m_pinType.empty()&&graph.owner.rfind("behaviour:",0)==0)
        {
            for(const auto& event:m_document.graphs)if(event.owner==graph.owner&&event.kind=="event")
            {
                const std::string label=event.name=="start"?"Event Begin Play":event.name=="update"?"Event Tick":event.name=="onHit"?"Event On Hit":event.name=="onLeave"?"Event On Leave":event.name=="onGone"?"Event On Gone":"Event "+event.name;
                if(lower(label+" "+event.name+" Actor").find(contextQuery)!=std::string::npos)m_contextResults.push_back({"open:actor-event",event.name,label+" (open graph)","",false});
            }
        }
        std::stable_sort(m_contextResults.begin(),m_contextResults.end(),[](const ContextResult& a,const ContextResult& b){return a.conversion<b.conversion;});
    }

    void BlueprintWorkspace::openPinMenu(float x,float y)
    {
        m_pinType.clear();
        if(m_pending<m_rows.size())
        {
            const auto& row=m_rows[m_pending];const auto& pins=m_pendingOutput?row.outputs:row.inputs;
            const auto pin=std::find(pins.begin(),pins.end(),m_pendingPin);if(pin==pins.end())return;
            m_pinType=(m_pendingOutput?row.outputTypes:row.inputTypes)[static_cast<size_t>(pin-pins.begin())];
        }
        m_pinQuery.clear();m_pinX=x;m_pinY=y;m_pinMenuX=std::clamp(x,kLeft+4,kRight-304);m_pinMenuY=std::clamp(y,kTop+4,kBottom-324);
        m_pinMenu=true;m_pinDrag=false;m_pan=false;filterCatalogue();m_status=m_pinType.empty()?"Choose a node to place.":"Choose a compatible node for "+m_pendingPin+".";
    }
    void BlueprintWorkspace::closePinMenu(Services& s)
    {
        m_pinMenu=false;m_rightDown=false;clearWire();s.input->setTyping(false);filterCatalogue();
    }
    bool BlueprintWorkspace::graphMap(GraphMap& map) const
    {
        if(!m_minimap||m_actorEditor||visualTabOpen()||m_graph>=m_document.graphs.size())return false;
        const auto& graph=m_document.graphs[m_graph];if(graph.nodes.empty()||m_rows.size()!=graph.nodes.size())return false;
        const float availableWidth=graphAreaRight()-graphAreaLeft(),availableHeight=tabTop()-graphAreaTop();
        if(availableWidth<340||availableHeight<240)return false;
        map.w=std::min(220.f,availableWidth*0.35f);map.h=120;
        map.x=graphAreaRight()-map.w-12;map.y=tabTop()-map.h-12;
        float loX=graph.nodes.front().x,loY=graph.nodes.front().y,hiX=loX+kNodeWidth,hiY=loY+kNodeHeight;
        for(size_t i=0;i<graph.nodes.size();++i)
        {
            const auto& node=graph.nodes[i];
            loX=std::min(loX,node.x);loY=std::min(loY,node.y);
            hiX=std::max(hiX,node.x+m_rows[i].width);hiY=std::max(hiY,node.y+m_rows[i].height);
        }
        for(const auto& link:graph.links)for(const auto& point:link.route)
        {loX=std::min(loX,point.x);loY=std::min(loY,point.y);hiX=std::max(hiX,point.x);hiY=std::max(hiY,point.y);}
        map.left=loX-24;map.top=loY-24;hiX+=24;hiY+=24;
        const float width=hiX-map.left,height=hiY-map.top;
        map.scale=std::min((map.w-12)/width,(map.h-32)/height);
        map.ox=map.x+(map.w-width*map.scale)*0.5f;
        map.oy=map.y+20+(map.h-20-height*map.scale)*0.5f;
        return std::isfinite(map.scale)&&map.scale>0;
    }
    bool BlueprintWorkspace::updateGraphMap(float x,float y,bool left,bool click)
    {
        GraphMap map;
        if(!graphMap(map)){m_minimapDragging=false;return false;}
        if(!m_minimapDragging&&(!click||!in(x,y,map.x,map.y+20,map.x+map.w,map.y+map.h)))return false;
        if(!left){m_minimapDragging=false;NX_INFO("Blueprint Studio: minimap navigation completed");return true;}
        m_minimapDragging=true;clearWire();m_pan=false;
        const float gx=map.left+(std::clamp(x,map.x,map.x+map.w)-map.ox)/map.scale;
        const float gy=map.top+(std::clamp(y,map.y+20,map.y+map.h)-map.oy)/map.scale;
        m_x=(graphAreaLeft()+graphAreaRight())*0.5f-kLeft-gx*m_zoom;
        m_y=(graphAreaTop()+tabTop())*0.5f-kTop-gy*m_zoom;
        m_status="Graph minimap navigation.";
        return true;
    }
    void BlueprintWorkspace::drawGraphMap(Canvas& c)
    {
        GraphMap map;if(!graphMap(map))return;
        const auto& graph=m_document.graphs[m_graph];
        studioButton(c,map.x,map.y,map.w,map.h,studioChrome);
        studioSection(c,map.x+2,map.y+2,map.w-4,18);
        c.clip(map.x+6,map.y+1,map.w-12,19);
        c.text(*m_font,"GRAPH OVERVIEW",map.x+6,map.y+1,muted);c.noClip();
        c.clip(map.x+2,map.y+20,map.w-4,map.h-22);
        const auto px=[&](float v){return map.ox+(v-map.left)*map.scale;};
        const auto py=[&](float v){return map.oy+(v-map.top)*map.scale;};
        for(const auto& link:graph.links)
        {
            if(link.from>=graph.nodes.size()||link.to>=graph.nodes.size())continue;
            const auto& from=graph.nodes[link.from];const auto& to=graph.nodes[link.to];
            float x=px(from.x+m_rows[link.from].width),y=py(from.y+24);
            for(const auto& point:link.route){const float xx=px(point.x),yy=py(point.y);c.line(x,y,xx,yy,1,{0.46f,0.48f,0.52f,1});x=xx;y=yy;}
            c.line(x,y,px(to.x),py(to.y+24),1,{0.46f,0.48f,0.52f,1});
        }
        for(size_t i=0;i<graph.nodes.size();++i)
        {
            const auto& node=graph.nodes[i];const bool selected=i==m_selection;
            const auto* spec=blueprintSpec(node.kind);
            const Color color=selected?accent:rgbColour(node.colour,studioCategory(node.kind,spec));
            c.rect(px(node.x),py(node.y),std::max(2.f,m_rows[i].width*map.scale),std::max(2.f,m_rows[i].height*map.scale),color);
        }
        const float left=px((graphAreaLeft()-kLeft-m_x)/m_zoom),top=py((graphAreaTop()-kTop-m_y)/m_zoom);
        const float right=px((graphAreaRight()-kLeft-m_x)/m_zoom),bottom=py((tabTop()-kTop-m_y)/m_zoom);
        c.roundLine(left,top,right-left,bottom-top,1,1.5f,{0.92f,0.85f,0.52f,1});
        c.noClip();
    }
    void BlueprintWorkspace::fitGraph()
    {
        m_zoom=1; m_x=m_y=0;
        if(m_graph>=m_document.graphs.size())return;
        const auto& graph=m_document.graphs[m_graph];const auto& nodes=graph.nodes;
        if(nodes.empty())return;
        const auto& rows=m_rows;
        float left=nodes.front().x,top=nodes.front().y,right=left+kNodeWidth,bottom=top+kNodeHeight;
        for(size_t i=0;i<nodes.size();++i)
        {
            const auto& n=nodes[i];left=std::min(left,n.x);top=std::min(top,n.y);
            right=std::max(right,n.x+rows[i].width);bottom=std::max(bottom,n.y+rows[i].height);
        }
        for(const auto& l:graph.links)for(const auto& p:l.route){left=std::min(left,p.x-6);top=std::min(top,p.y-6);right=std::max(right,p.x+6);bottom=std::max(bottom,p.y+6);}
        if(!graph.comments.empty()){left-=18;top-=44;right+=18;bottom+=18;}
        m_zoom=std::clamp(std::min((graphAreaRight()-graphAreaLeft()-48)/(right-left),(tabTop()-graphAreaTop()-48)/(bottom-top)),0.35f,1.0f);
        m_x=graphAreaLeft()-kLeft+24-left*m_zoom;m_y=graphAreaTop()-kTop+24-top*m_zoom;
    }

    bool BlueprintWorkspace::writeVerified(Services& s,const std::string& path,const std::string& bytes)
    {
        if(!s.platform->writeFile(path.c_str(),bytes.data(),bytes.size()))
        {m_status="Save failed. Changes remain in memory.";return false;}
        FileData check;
        if(!s.platform->readFile(path.c_str(),check,MemTag::General)||check.size!=bytes.size()||
            std::memcmp(check.data,bytes.data(),bytes.size())!=0)
        {m_status="Could not verify written file. Changes remain in memory.";return false;}
        return true;
    }
    namespace
    {
        bool recoveryArchiveName(const std::string& file)
        {
            const std::string damaged="blueprint-recovery-damaged-",conflict="blueprint-recovery-conflict-";
            const size_t prefix=file.rfind(damaged,0)==0?damaged.size():file.rfind(conflict,0)==0?conflict.size():0;
            if(!prefix||file.size()>96||file.size()<=prefix+4||!file.ends_with(".bak"))return false;
            const auto stamp=file.substr(prefix,file.size()-prefix-4);
            const auto separator=stamp.find('-');
            return separator!=std::string::npos&&separator>0&&separator+1<stamp.size()&&
                stamp.substr(0,separator).find_first_not_of("0123456789")==std::string::npos&&
                stamp.substr(separator+1).find_first_not_of("0123456789")==std::string::npos;
        }
        bool managedProjectFile(const std::string& file)
        {
            constexpr size_t prefix=18,suffix=8;
            if(file.rfind("blueprint-project-",0)!=0||!file.ends_with(".bp.json")||file.size()<=prefix+suffix)return false;
            std::string expected;
            return blueprintManagedName(file.substr(prefix,file.size()-prefix-suffix),expected)&&expected==file;
        }
        std::string projectDisplayName(const std::string& file)
        {return managedProjectFile(file)?file.substr(18,file.size()-26):file;}
        bool deletedProjectArchiveName(const std::string& file)
        {
            constexpr size_t prefix=18;
            if(file.rfind("blueprint-deleted-",0)!=0||!file.ends_with(".bak"))return false;
            const auto split=file.find('-',prefix);
            if(split==std::string::npos||split==prefix||file.substr(prefix,split-prefix).find_first_not_of("0123456789")!=std::string::npos)return false;
            return managedProjectFile("blueprint-project-"+file.substr(split+1,file.size()-split-5));
        }
        bool projectFolderName(const std::string& folder)
        {return blueprintImportProjectFolderName(folder);}
        bool standaloneSourceName(const std::string& file)
        {
            return file.size()>3&&file.size()<=128&&file.front()!='.'&&file.ends_with(".as")&&
                file.find_first_of("/\\:")==std::string::npos&&file.find("..")==std::string::npos&&
                std::none_of(file.begin(),file.end(),[](unsigned char c){return c<32||c==127;});
        }
        bool expandImportSource(Platform& platform,const std::string& source,const std::string& label,const std::string& localAssets,const std::string& sharedAssets,std::string& expanded,std::string& error)
        {
            return resolveBlueprintIncludes(source,label,[&](const std::string& name,std::string& bytes)
            {
                std::string path;
                if(name.rfind("asset:",0)==0)path=localAssets+"/"+name.substr(6);
                else
                {
                    const auto relative=name.substr(7);
                    if(engineAssetName(name.c_str()))path="engine/"+relative;
                    else
                    {
                        path=sharedAssets.empty()?"showcase/shared/"+relative:sharedAssets+"/"+relative;
                        if(!sharedAssets.empty()&&!platform.fileTime(path.c_str()))path="showcase/shared/"+relative;
                    }
                }
                FileData file;
                if(!platform.readFile(path.c_str(),file,MemTag::General)||!file.size||file.size>512*1024)return false;
                bytes.assign(reinterpret_cast<const char*>(file.data),file.size);return true;
            },expanded,error);
        }
    }

    bool BlueprintWorkspace::importSource(Services& s,const std::string& file)
    {
        if(!preserveBeforeSwitch(s))return false;
        if(!standaloneSourceName(file))
        {m_status="Drop a standalone AngelScript .as file.";return false;}
        FileData data;
        if(!s.platform->readFile(("own/"+file).c_str(),data,MemTag::General)||data.size>512*1024)
        {m_status="Cannot read source or file exceeds import limit.";return false;}
        const std::string source(reinterpret_cast<const char*>(data.data),data.size);
        std::string expanded;
        const auto stem=file.substr(0,file.size()-3);
        if(!expandImportSource(*s.platform,source,file,"own/"+stem+"/asset","",expanded,m_status))return false;
        BlueprintDocument candidate;
        if(!importBlueprintScreen(expanded,candidate,m_status))return false;
        // Validate the expanded original as well as the conversion using the installed engine.
        if(!s.screens->validateBlueprintSource(expanded,m_status)){m_status="Original source: "+m_status;return false;}
        std::vector<BlueprintScreenOutput> output;
        if(!compileBlueprintProject(candidate,output,m_status))return false;
        for(const auto& screen:output)
            if(!s.screens->validateBlueprintSource(screen.source,m_status)){m_status="Converted source: "+m_status;return false;}
        if(!blueprintImportSourceAssets(*s.platform,file,candidate.assetRoot,m_status))
        {m_status="Companion assets: "+m_status;return false;}
        resetGraphTabs();m_actorTabId.clear();m_actorTabScreen.clear();m_document=std::move(candidate);m_filePath.clear();m_fileBaseline.clear();
        m_checkpointRevision=static_cast<size_t>(-1);m_graphBack.clear();m_first=0;selectGraph(0);m_browsing=false;
        m_status="Imported "+file+(m_document.assetRoot.empty()?" as editable graphs.":" with companion assets.")+" Save as a new project.";
        NX_INFO("Blueprint Studio: %s",m_status.c_str());
        checkpoint(s,true);return true;
    }

    bool BlueprintWorkspace::importProjectFolder(Services& s,const std::string& folder)
    {
        if(!preserveBeforeSwitch(s))return false;
        if(!projectFolderName(folder)){m_status="Invalid project folder.";return false;}
        std::string sourceRoot,projectTitle,homeScreen;
        if(!blueprintResolveImportLayout(*s.platform,folder,sourceRoot,projectTitle,homeScreen,m_status))return false;
        const std::string base="own/"+sourceRoot;
        std::vector<std::string> owners;
        bool overflow=false;
        struct Listing {std::vector<std::string>& names;bool& overflow;} listing{owners,overflow};
        s.platform->listFolders(base.c_str(),[](const char* name,void* user)
        {
            auto& state=*static_cast<Listing*>(user);
            if(std::strcmp(name,"_global")==0||std::strcmp(name,"shared")==0)return;
            if(state.names.size()>=10)state.overflow=true;
            else state.names.emplace_back(name);
        },&listing);
        if(overflow||owners.empty()){m_status="Import requires 1-10 native screen folders.";return false;}
        std::sort(owners.begin(),owners.end());
        if(std::adjacent_find(owners.begin(),owners.end())!=owners.end())
        {m_status="Duplicate screen folder.";return false;}
        // A manifest chooses the home screen; older flat exports conventionally boot main.
        const auto home=std::find(owners.begin(),owners.end(),homeScreen.empty()?"main":homeScreen);
        if(!homeScreen.empty()&&home==owners.end()){m_status="game.json home screen does not exist.";return false;}
        if(home!=owners.end())std::rotate(owners.begin(),home,home+1);
        BlueprintDocument candidate;candidate.name=projectTitle;
        for(const auto& owner:owners)
        {
            // Validate against an empty document: the canonical initial Screen ID
            // is legal, but create() would pre-populate it and reject it as a duplicate.
            BlueprintDocument probe;std::string error;
            if(!probe.addScreen(owner,error)){m_status=owner+": "+error;return false;}
            FileData data;
            if(!s.platform->readFile((base+"/"+owner+"/main.as").c_str(),data,MemTag::General)||
                data.size>512*1024)
            {m_status=owner+": missing or oversized main.as.";return false;}
            const std::string source(reinterpret_cast<const char*>(data.data),data.size);
            std::string expanded;
            BlueprintDocument screen;
            if(!expandImportSource(*s.platform,source,owner+"/main.as",base+"/"+owner+"/asset",s.platform->fileTime((base+"/shared").c_str())?base+"/shared":base+"/_global",expanded,error)||
                !importBlueprintScreen(expanded,screen,error)||!s.screens->validateBlueprintSource(expanded,error))
            {m_status=owner+": "+error;return false;}
            if(!mergeImportedBlueprintScreen(candidate,std::move(screen),owner,m_status))
            {m_status=owner+": "+m_status;return false;}
            const auto manifestPath=base+"/"+owner+"/screen.json";
            if(s.platform->fileTime(manifestPath.c_str()))
            {
                FileData manifest;
                if(!s.platform->readFile(manifestPath.c_str(),manifest,MemTag::General)||!manifest.size||manifest.size>64*1024)
                {m_status=owner+": cannot read screen.json or exceeds 64 KiB.";return false;}
                if(!candidate.importScreenManifest(owner,std::string(reinterpret_cast<const char*>(manifest.data),manifest.size),m_status))return false;
            }
        }
        std::vector<BlueprintScreenOutput> outputs;
        if(!compileBlueprintProject(candidate,outputs,m_status))return false;
        for(const auto& output:outputs)
            if(!s.screens->validateBlueprintSource(output.source,m_status))
            {m_status=output.id+": "+m_status;return false;}
        if(!blueprintImportFolderAssets(*s.platform,folder,owners,candidate.assetRoot,m_status))return false;
        std::string bytes;
        if(!candidate.serialize(bytes,m_status))return false;
        BlueprintDocument verified;
        if(!verified.load(bytes.data(),bytes.size(),m_status))return false;
        verified.markRecovered();resetGraphTabs();m_actorTabId.clear();m_actorTabScreen.clear();m_document=std::move(verified);m_filePath.clear();m_fileBaseline.clear();
        m_checkpointRevision=static_cast<size_t>(-1);m_graphBack.clear();m_first=0;selectGraph(0);m_browsing=false;
        m_status="Imported "+std::to_string(owners.size())+" screens from "+folder+". Save as a new project.";
        NX_INFO("Blueprint Studio: %s",m_status.c_str());
        checkpoint(s,true);return true;
    }

    bool BlueprintWorkspace::openFile(Services& s,const std::string& file,bool managed)
    {
        if(blueprintFileName(file)&&file.ends_with(".bplib.bp.json"))
        {
            FileData data;
            if(!s.platform->readFile(("own/"+file).c_str(),data,MemTag::General)){m_status="Could not read library package.";return false;}
            if(!m_document.importLibrary(reinterpret_cast<const char*>(data.data),data.size,m_document.graphs[m_graph].owner,m_status))return false;
            m_browsing=false;selectGraph(m_graph);checkpoint(s,true);m_status="Imported library "+file;return true;
        }
        if(!preserveBeforeSwitch(s))return false;
        if(blueprintPackageName(file))
        {
            BlueprintDocument candidate;
            if(!blueprintImportPackage(*s.platform,file,candidate,m_status))return false;
            resetGraphTabs();m_actorTabId.clear();m_actorTabScreen.clear();m_contentFirst=0;m_contentDrag.clear();
            m_document=std::move(candidate);m_filePath.clear();m_fileBaseline.clear();m_checkpointRevision=static_cast<size_t>(-1);
            m_graphBack.clear();m_first=0;selectGraph(0);m_browsing=false;checkpoint(s,true);
            m_status="Imported "+file+". Save as a new project.";return true;
        }
        m_actorTabId.clear();m_actorTabScreen.clear();m_contentFirst=0;m_contentDrag.clear();
        const bool archive=recoveryArchiveName(file)||deletedProjectArchiveName(file);
        if(!blueprintFileName(file)&&!archive){m_status="Choose a Blueprint or recovery archive.";return false;}
        const std::string path="own/"+file;
        FileData data;
        if(!s.platform->readFile(path.c_str(),data,MemTag::General))
        {m_status="Could not read Blueprint.";return false;}
        if(!m_document.load(reinterpret_cast<const char*>(data.data),data.size,m_status))return false;
        resetGraphTabs();m_filePath.clear();m_fileBaseline.clear();
        std::string expected;
        if(!archive&&managed&&blueprintManagedName(m_document.name,expected)&&file==expected)
        {
            m_filePath=path;
            m_fileBaseline.assign(reinterpret_cast<const char*>(data.data),data.size);
            loadGraphBookmarks(s);
        }
        m_checkpointRevision=static_cast<size_t>(-1);
        m_graphBack.clear();m_first=0;selectGraph(0);m_browsing=false;
        if(archive)
        {
            m_document.markRecovered();
            m_status="Opened recovery archive "+file+". Save as a new project.";
        }
        else m_status="Opened "+file;
        if(m_bookmarkProtected)m_status+=" | Existing bookmark file protected (invalid or belongs to another project).";
        NX_INFO("Blueprint Studio: %s",m_status.c_str());
        if(archive)checkpoint(s,true);
        return true;
    }
    bool BlueprintWorkspace::createTemplate(Services& s,const std::string& id,const std::string& name)
    {
        if(!preserveBeforeSwitch(s))return false;
        std::string file;
        if(!blueprintManagedName(name,file)){m_status="Enter a valid project name (1-64 letters, digits, spaces, _ or -).";return false;}
        const auto path="own/"+file;
        if(s.platform->fileTime(path.c_str())){m_status="A project with that name already exists.";return false;}
        BlueprintDocument candidate;
        if(!blueprintProjectTemplate(id,candidate,m_status))return false;
        candidate.name=name;
        std::vector<BlueprintScreenOutput> outputs;
        if(!compileBlueprintProject(candidate,outputs,m_status))return false;
        for(const auto& output:outputs)
            if(!s.screens->validateBlueprintSource(output.source,m_status))return false;
        if(!blueprintCreateAssetRoot(*s.platform,candidate.assetRoot,m_status)||
            !blueprintStageTemplateMedia(*s.platform,candidate.assetRoot,id,m_status))return false;
        std::string bytes;
        if(!candidate.serialize(bytes,m_status)||!writeVerified(s,path,bytes))return false;
        candidate.markSaved();
        resetGraphTabs();m_actorTabId.clear();m_actorTabScreen.clear();m_contentFirst=0;m_contentDrag.clear();
        m_document=std::move(candidate);m_filePath=path;m_fileBaseline=std::move(bytes);
        m_checkpointRevision=static_cast<size_t>(-1);m_graphBack.clear();m_first=0;
        m_browsing=false;m_projectCreate=0;m_projectName.clear();s.input->setTyping(false);
        selectGraph(0);checkpoint(s,true);m_status="Created "+m_document.name+" from "+id+" (native source compiled).";
        NX_INFO("Blueprint Studio: %s",m_status.c_str());return true;
    }
    std::vector<size_t> BlueprintWorkspace::visibleReferences() const
    {
        const auto lower=[](std::string value){for(char& ch:value)ch=static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));return value;};
        const auto query=lower(m_referenceQuery);
        for(size_t i=0;i<m_references.size();++i)if(query==m_references[i].id)return {i};
        std::vector<size_t> rows;
        for(size_t i=0;i<m_references.size();++i)
        {
            const auto& entry=m_references[i];
            if(query.empty()||lower(entry.id+" "+entry.title+" "+entry.category+" "+entry.description).find(query)!=std::string::npos)rows.push_back(i);
        }
        return rows;
    }
    void BlueprintWorkspace::closeForestPreview()
    {
        if(m_forestWorld){destroy(m_forestWorld);m_forestWorld=nullptr;}
        m_forestIds.clear();m_forestExcluded.clear();m_forestSelected=0;m_forestOrbit=false;
    }

    bool BlueprintWorkspace::regenerateForestPreview(Services& s)
    {
        // Only byte-for-byte reviewed bundled source may execute here. Never execute
        // arbitrary imported scripts, lifecycle updates, draw, or callbacks.
        std::string preview,folder;
        if(!s.platform||!s.host||!s.solids||!s.assets)return false;
        if(m_forestReference)
        {
            FileData bytes;
            if(!s.platform->readFile("showcase/forest/main.as",bytes,MemTag::General)||!bytes.size||bytes.size>65536||
               !studioForestPreviewSource(std::string(reinterpret_cast<const char*>(bytes.data),bytes.size),m_forestXbox,preview))
            {m_status="Forest source differs from reviewed revision; preview blocked. Original retained.";return false;}
            if(!s.platform->fileTime("showcase/shared/model/pine.glb")||!s.platform->fileTime("showcase/shared/model/oak.glb"))
            {m_status="Forest models missing; preview blocked.";return false;}
            folder="showcase/forest";
        }
        else
        {
            if(!studioProceduralPreviewSource(m_document,m_forestOwner,preview,m_status))return false;
            folder="own/"+m_document.assetRoot+"/"+m_forestOwner;
        }
        if(folder.size()>=sizeof(s.folder)){m_status="Preview asset folder too long.";return false;}
        constexpr const char* module="blueprint-forest-preview";
        World* candidate=create<World>(MemTag::Scene,*s.assets,*s.host,module,4096,0);
        if(!candidate){m_status="Forest preview allocation failed.";return false;}
        candidate->space().init(s.solids);
        auto* priorWorld=s.world;const u32 priorRandom=s.random;
        char priorFolder[sizeof(s.folder)];std::memcpy(priorFolder,s.folder,sizeof(s.folder));
        std::snprintf(s.folder,sizeof(s.folder),"%s",folder.c_str());
        const u32 priorLimit=s.host->statementLimit();
        s.host->setStatementLimit(std::min(priorLimit,250000u));
        s.world=candidate;s.random=m_forestSeed;
        bool ok=false;
        if(s.host->compile(module,"forest-preview.as",preview.data(),preview.size()))
        {
            auto* type=s.host->findType(module,m_forestReference?"ForestScreen":"BP_NativeScreen");
            auto* object=type?s.host->create(type):nullptr;
            if(object)
            {
                auto* enter=type->GetMethodByDecl("void onEnter()");
                ok=enter&&s.host->callMethod(object,enter);
                s.host->release(object);
            }
        }
        s.host->discard(module);s.host->setStatementLimit(priorLimit);s.world=priorWorld;s.random=priorRandom;
        std::memcpy(s.folder,priorFolder,sizeof(s.folder));
        const u32 expected=m_forestXbox?500u:2000u;
        if(!ok||(m_forestReference&&(candidate->count()!=expected||!candidate->space().hasLand())))
        {destroy(candidate);m_status="Construction failed, exceeded budget or produced unexpected entities. Nothing replaced.";return false;}
        std::vector<u32> ids;bool valid=true;
        const auto bounded=[](const Vec3& v)
        {return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&std::abs(v.x)<=100000.f&&std::abs(v.y)<=100000.f&&std::abs(v.z)<=100000.f;};
        candidate->eachEntity([&](u32 id,const World::Entity&)
        {
            const auto* spatial=candidate->space().getSpatial(id);
            if(!spatial||!bounded(spatial->place)||!bounded(spatial->size)||!bounded(spatial->turn.angles())){valid=false;return;}
            candidate->space().transform(id&0xffffu);ids.push_back(id);
        });
        if(!valid){destroy(candidate);m_status="Construction produced an unsupported or non-finite transform.";return false;}
        closeForestPreview();m_forestWorld=candidate;m_forestIds=std::move(ids);
        m_forestStatus="Original construction preview; changes apply to snapshot only.";
        m_status=m_forestStatus;
        NX_INFO("Blueprint Studio: isolated procedural preview ready (%u entities, seed %u)",candidate->count(),m_forestSeed);
        return true;
    }

    void BlueprintWorkspace::openForestPreview(Services& s)
    {
        m_forestReference=true;m_forestOwner.clear();m_forestXbox=m_document.target().xbox();m_forestSeed=2463534242u;
        m_forestYaw=0.65f;m_forestPitch=0.85f;m_forestDistance=260.f;
        m_forestFocus=Vec3(0,0,0);
        if(regenerateForestPreview(s)){m_forestFocus.y=m_forestWorld->space().heightAt(0,0);s.input->setTyping(false);}
    }

    void BlueprintWorkspace::openScriptConstructionPreview(Services& s)
    {
        if(!ensureDraftAssets(s))return;
        m_forestReference=false;m_forestOwner=assetScreen();m_forestSeed=2463534242u;
        m_forestYaw=0.65f;m_forestPitch=0.75f;m_forestDistance=25.f;m_forestFocus=Vec3();
        if(regenerateForestPreview(s))
        {
            if(m_forestWorld->space().hasLand())
            {m_forestFocus.y=m_forestWorld->space().heightAt(0,0);m_forestDistance=std::max(25.f,m_forestWorld->space().landSize()*0.6f);}
            else if(!m_forestIds.empty())m_forestFocus=m_forestWorld->space().worldPlace(m_forestIds.front());
            s.input->setTyping(false);
        }
    }

    void BlueprintWorkspace::bakeForestPreview(Services& s)
    {
        if(!m_forestWorld)return;
        // Native Space::load format. Keep the procedural terrain/environment separate;
        // this is an explicit snapshot of renderable instances, not a runtime conversion.
        JsonValue root;auto* entities=root.put("entities");entities->setArray();
        auto& space=m_forestWorld->space();
        const auto vector=[](JsonValue* json,const Vec3& value)
        {json->setArray();json->add()->setNumber(value.x);json->add()->setNumber(value.y);json->add()->setNumber(value.z);};
        unsigned count=0;
        for(const auto id:m_forestIds)
        {
            if(std::find(m_forestExcluded.begin(),m_forestExcluded.end(),id)!=m_forestExcluded.end())continue;
            const auto* spatial=space.getSpatial(id);const auto* appearance=space.getAppearance(id);
            const auto* entity=m_forestWorld->find(id);
            if(!spatial||!appearance||!entity||appearance->custom||appearance->sprite||appearance->texture||appearance->effect)
            {m_forestStatus="Bake stopped: an instance has unsupported appearance data.";return;}
            auto* item=entities->add();
            ++count;item->put("name")->setText(entity->name[0]?std::string(entity->name):(m_forestReference?"Tree_":"Generated_")+std::to_string(count));
            if(appearance->model)
            {
                const std::string modelPath=appearance->model->path;
                const std::string privateShared="own/"+m_document.assetRoot+"/_global/",privateAsset="own/"+m_document.assetRoot+"/"+m_forestOwner+"/asset/";
                std::string model;
                if(m_forestReference&&modelPath.starts_with("showcase/shared/"))model="shared:"+modelPath.substr(16);
                else if(!m_forestReference&&modelPath.starts_with(privateShared))model="shared:"+modelPath.substr(privateShared.size());
                else if(!m_forestReference&&modelPath.starts_with(privateAsset))model="asset:"+modelPath.substr(privateAsset.size());
                else if(modelPath.starts_with("engine/"))model="engine:"+modelPath.substr(7);
                if(!studioProceduralAssetPath(model)){m_forestStatus="Bake stopped: unexpected model path.";return;}
                item->put("model")->setText(model);
            }
            else
            {
                constexpr const char* shapes[]={"none","box","sphere","cylinder","cone","torus","capsule","plane"};
                const auto shape=static_cast<size_t>(appearance->solid);
                if(!shape||shape>=sizeof(shapes)/sizeof(shapes[0])){m_forestStatus="Bake stopped: no supported shape or model.";return;}
                item->put("shape")->setText(shapes[shape]);
            }
            vector(item->put("place"),spatial->place);vector(item->put("angles"),spatial->turn.angles());vector(item->put("size"),spatial->size);
            auto* color=item->put("color");color->setArray();color->add()->setNumber(appearance->color.r);color->add()->setNumber(appearance->color.g);color->add()->setNumber(appearance->color.b);color->add()->setNumber(appearance->color.a);
            item->put("sway")->setNumber(appearance->sway);item->put("impostor")->setFlag(appearance->impostor);
        }
        const auto stamp=std::to_string(static_cast<long long>(std::time(nullptr)));
        const auto file=m_forestReference?"forest-baked-"+std::to_string(m_forestSeed)+"-"+(m_forestXbox?"xbox-":"desktop-")+stamp+".json":
            m_document.assetRoot+"/"+m_forestOwner+"/asset/procedural-baked-"+std::to_string(m_forestSeed)+"-"+stamp+".json";
        const auto path="own/"+file;
        if(s.platform->fileTime(path.c_str())){m_forestStatus="Snapshot filename exists; choose Bake again.";return;}
        if(writeVerified(s,path,root.write(false)))m_forestStatus="Saved own/"+file+" ("+std::to_string(count)+" instances; terrain remains procedural).";
        else m_forestStatus=m_status;
    }

    void BlueprintWorkspace::updateForestPreview(Services& s)
    {
        auto& input=*s.input;const auto& raw=input.raw();auto& canvas=*s.canvas;
        const float scale=std::min(canvas.pixelWidth()/kWidth,canvas.pixelHeight()/kHeight);
        if(!(scale>0))return;
        const float x=(raw.mouseX-(canvas.pixelWidth()-kWidth*scale)*0.5f)/scale;
        const float y=(raw.mouseY-(canvas.pixelHeight()-kHeight*scale)*0.5f)/scale;
        const bool left=raw.mouseButtons[0],click=left&&!m_left,right=raw.mouseButtons[1];m_left=left;
        if(input.pressed(Action::Menu)||(click&&in(x,y,12,12,124,44))){closeForestPreview();return;}
        if(m_forestReference&&click&&in(x,y,136,12,290,44))
        {
            m_forestXbox=!m_forestXbox;
            if(!regenerateForestPreview(s)){m_forestXbox=!m_forestXbox;m_forestStatus=m_status;}return;
        }
        if(click&&in(x,y,302,12,442,44))
        {
            const u32 prior=m_forestSeed;
            m_forestSeed=m_forestSeed==0xffffffffu?1u:m_forestSeed+1u;
            if(!regenerateForestPreview(s)){m_forestSeed=prior;m_forestStatus=m_status;}return;
        }
        if(click&&in(x,y,454,12,590,44)){if(!regenerateForestPreview(s))m_forestStatus=m_status;return;}
        if(click&&in(x,y,602,12,768,44)){bakeForestPreview(s);return;}
        if(click&&in(x,y,780,12,900,44)){openFloatingPanel(s,static_cast<unsigned>(StudioPanel::Lighting));return;}
        const float viewportRight=kWidth-270;
        auto& space=m_forestWorld->space();
        if(right&&in(x,y,8,82,viewportRight,kBottom))
        {
            if(m_forestOrbit)
            {m_forestYaw+=(x-m_forestPointerX)*0.008f;m_forestPitch=std::clamp(m_forestPitch+(y-m_forestPointerY)*0.006f,0.12f,1.5f);}
            m_forestOrbit=true;m_forestPointerX=x;m_forestPointerY=y;
        }
        else m_forestOrbit=false;
        if(in(x,y,8,82,viewportRight,kBottom)&&input.wheel()!=0)
            m_forestDistance=std::clamp(m_forestDistance*std::pow(0.85f,static_cast<float>(input.wheel())),8.f,650.f);
        if(click&&in(x,y,8,82,viewportRight,kBottom))
        {
            const Vec3 eye=space.cameraPlace(),ray=space.rayThrough({x,y});
            float distance=10000.f;u32 selected=0;
            for(const u32 id:m_forestIds)if(std::find(m_forestExcluded.begin(),m_forestExcluded.end(),id)==m_forestExcluded.end()&&space.pickSurface(id,eye,ray,distance))selected=id;
            m_forestSelected=selected;
        }
        if(click&&x>viewportRight+8&&y>=120&&y<154&&!m_forestIds.empty())
        {
            const auto it=std::find(m_forestIds.begin(),m_forestIds.end(),m_forestSelected);
            const size_t index=it==m_forestIds.end()?0:static_cast<size_t>(it-m_forestIds.begin());
            m_forestSelected=m_forestIds[(index+(x<viewportRight+135?m_forestIds.size()-1:1))%m_forestIds.size()];
        }
        auto* selected=space.getSpatial(m_forestSelected);
        if(!selected)return;
        if(click&&in(x,y,viewportRight+8,164,kWidth-8,196))
        {m_forestFocus=selected->place;m_forestDistance=20.f;return;}
        if(click&&x>viewportRight+8&&x<kWidth-8&&y>=230&&y<230+5*42)
        {
            const unsigned axis=static_cast<unsigned>((y-230)/42);const float delta=x<viewportRight+135?-1.f:1.f;
            if(axis==0)selected->place.x+=delta;
            else if(axis==1)selected->place.y+=delta;
            else if(axis==2)selected->place.z+=delta;
            else if(axis==3)selected->turn=Quat::fromAngles(selected->turn.angles()+Vec3(0,delta*15.f,0));
            else selected->size=selected->size*(delta<0?0.9f:1.f/0.9f);
            space.transform(m_forestSelected&0xffffu);m_forestStatus="Preview adjusted. Regenerate to see the original placement.";
        }
        if(click&&in(x,y,viewportRight+8,450,kWidth-8,482))
        {
            const auto it=std::find(m_forestExcluded.begin(),m_forestExcluded.end(),m_forestSelected);
            const bool exclude=it==m_forestExcluded.end();
            if(exclude)m_forestExcluded.push_back(m_forestSelected);else m_forestExcluded.erase(it);
            if(auto* entity=m_forestWorld->find(m_forestSelected))entity->visible=entity->shown=!exclude;
            m_forestStatus=exclude?"Instance excluded from snapshot.":"Instance restored to snapshot.";
        }
    }

    void BlueprintWorkspace::drawLitPreview(Space& space,Canvas& c,float x,float y,float width,float height,bool perspective)
    {
        // Preserve the authored settings of the isolated world, including original procedural demos.
        const bool oldRays=space.rays(),oldReflections=space.rayReflections(),oldCopyDetail=space.copyDetail();
        space.setCopyDetail(oldCopyDetail||m_sceneCopyDetail);
        const auto oldSamples=space.raySamples();
        const float oldSun=space.raySunSize(),oldLight=space.rayLightSize(),oldRadius=space.rayOcclusion();
        const auto oldLook=space.m_editorLighting;
        const auto* authored=(!m_actorEditor&&!m_forestWorld&&m_visualWorkspace)?m_document.sceneLighting(assetScreen()):nullptr;
        const bool authoredMode=authored&&authored->mode!="inherit";
        space.setRays(perspective&&(authoredMode?authored->mode=="automatic":m_sceneRayPreview));
        space.setRayReflections(authoredMode?true:m_sceneRayReflections);
        space.setRaySamples(m_sceneRaySamples);
        space.setRaySunSize(m_sceneRaySunSize);space.setRayLightSize(m_sceneRayLightSize);
        space.setRayOcclusion(m_sceneRayOcclusion?m_sceneRayRadius:0.f);
        space.m_editorLighting=perspective?m_previewLighting:gpu::EditorLightingLook{};
        if(authoredMode)
        {
            space.setSun({0.4f,0.8f,0.45f},{0.9f*authored->sun,0.86f*authored->sun,0.78f*authored->sun,1});
            space.setAmbient({0.38f*authored->ambient,0.44f*authored->ambient,0.55f*authored->ambient,1},{0.2f*authored->ambient,0.19f*authored->ambient,0.17f*authored->ambient,1});
            space.setShadows(authored->shadows,authored->shadowDistance);
            const bool enhanced=perspective&&(authored->mode=="enhanced"||authored->mode=="automatic");
            space.m_editorLighting={};space.m_editorLighting.reflections=space.m_editorLighting.smartLighting=enhanced;
            space.m_editorLighting.reflectionStrength=authored->reflections;space.m_editorLighting.occlusionStrength=authored->ao;
            space.m_editorLighting.occlusionRadius=authored->aoRadius;space.m_editorLighting.exposure=authored->exposure;
            space.m_editorLighting.exposureRange=authored->exposureRange;
        }
        space.draw(c,x,y,width,height);
        if(perspective){m_sceneRayTraced=space.traced();m_previewDepthAvailable=space.seesDepth();}
        space.m_editorLighting=oldLook;
        space.setCopyDetail(oldCopyDetail);
        space.setRays(oldRays);space.setRayReflections(oldReflections);space.setRaySamples(oldSamples);
        space.setRaySunSize(oldSun);space.setRayLightSize(oldLight);space.setRayOcclusion(oldRadius);
    }
    std::string BlueprintWorkspace::previewLightingStatus(bool perspective) const
    {
        if(!perspective)return "Lighting: perspective only";
        const auto* authored=(!m_actorEditor&&!m_forestWorld&&m_visualWorkspace)?m_document.sceneLighting(assetScreen()):nullptr;
        if(authored&&authored->mode!="inherit")return "Scene "+authored->mode+(m_sceneRayTraced?" | rays active":m_previewDepthAvailable?" | raster":" | basic raster");
        std::string label=m_sceneRayPreview?(m_sceneRayTraced?"Rays active":"Rays unavailable / raster"):"Raster";
        if(m_previewLighting.reflections)label+=m_sceneRayTraced&&m_sceneRayReflections?" | traced reflections":m_previewDepthAvailable?" | SSR":" | SSR unavailable";
        if(m_previewLighting.smartLighting)label+=m_previewDepthAvailable?" | smart lighting":" | depth effects unavailable";
        return label;
    }
    void BlueprintWorkspace::drawForestPreview(Canvas& c)
    {
        c.rect(0,0,kWidth,kHeight,studioCanvas);
        const auto button=[&](float x,float y,float w,const char* label)
        {studioButton(c,x,y,w,32,studioRaised);c.clip(x+3,y,w-6,32);c.text(*m_font,label,x+w*0.5f,y+6,text,Align::Center);c.noClip();};
        button(12,12,112,"Close");button(136,12,154,m_forestReference?(m_forestXbox?"Xbox / 500":"Desktop / 2000"):"Bounded startup");
        button(302,12,140,"Next seed");button(454,12,136,"Regenerate");button(602,12,166,"Export snapshot");button(780,12,120,"Lighting...");
        c.clip(12,48,kWidth-24,30);c.text(*m_font,(std::string(m_forestReference?"FOREST / reviewed original script":"SCENE / isolated startup graph")+" | seed "+std::to_string(m_forestSeed)+" | "+std::to_string(m_forestIds.size())+" generated actors | Right drag orbit, wheel zoom").c_str(),12,52,accent);c.noClip();
        const float viewportRight=kWidth-270;
        auto& space=m_forestWorld->space();const float horizontal=m_forestDistance*std::cos(m_forestPitch);
        space.setCamera(m_forestFocus+Vec3(std::sin(m_forestYaw)*horizontal,m_forestDistance*std::sin(m_forestPitch),std::cos(m_forestYaw)*horizontal),m_forestFocus,55.f);
        space.setFar(std::max(400.f,m_forestDistance*4.f));
        drawLitPreview(space,c,8,82,viewportRight-8,kBottom-82,true);
        c.rect(viewportRight+1,82,269,kBottom-82,studioPanel);
        c.text(*m_font,"GENERATED ACTORS",viewportRight+12,88,accent);
        button(viewportRight+8,120,120,"Previous");button(viewportRight+140,120,120,"Next");
        const auto* selected=space.getSpatial(m_forestSelected);
        if(selected)
        {
            const auto it=std::find(m_forestIds.begin(),m_forestIds.end(),m_forestSelected);
            c.text(*m_font,(std::string(m_forestReference?"Tree ":"Instance ")+std::to_string(static_cast<size_t>(it-m_forestIds.begin())+1)).c_str(),viewportRight+12,202,text);
            button(viewportRight+8,164,252,"Focus selected actor");
            const char* labels[]={"X","Y","Z","Yaw","Scale X"};
            const float values[]={selected->place.x,selected->place.y,selected->place.z,selected->turn.angles().y,selected->size.x};
            for(unsigned i=0;i<5;++i)
            {
                const float yy=230+42.f*i;
                button(viewportRight+8,yy,120,(std::string(labels[i])+" -").c_str());
                button(viewportRight+140,yy,120,(std::string(labels[i])+" +").c_str());
                c.text(*m_font,std::to_string(values[i]).c_str(),viewportRight+134,yy+28,muted,Align::Center);
            }
            button(viewportRight+8,450,252,std::find(m_forestExcluded.begin(),m_forestExcluded.end(),m_forestSelected)==m_forestExcluded.end()?"Exclude from snapshot":"Restore to snapshot");
            Vec2 point;if(space.toScreen(selected->place,point)&&in(point.x,point.y,8,82,viewportRight,kBottom))
                c.roundLine(point.x-9,point.y-9,18,18,3,2,accent);
        }
        else c.paragraph(*m_font,"Click an actor in the viewport, or select an instance using Previous / Next.",viewportRight+12,170,244,muted);
        c.paragraph(*m_font,"Preview only. Regenerate or close to discard adjustments. Edit the generator in code or nodes to change the project.",viewportRight+12,490,244,muted);
        c.clip(12,kBottom+4,kWidth-24,24);c.text(*m_font,(previewLightingStatus(true)+" | "+m_forestStatus).c_str(),12,kBottom+5,muted);c.noClip();
    }

    bool BlueprintWorkspace::openReference(Services& s,size_t index)
    {
        if(index>=m_references.size())return false;
        const auto entry=m_references[index];
        BlueprintDocument candidate;std::string original,expanded;bool adapted=false;
        if(!blueprintReferenceDocument(*s.platform,entry.id,candidate,original,expanded,adapted,m_status))
        {m_referenceStates[index]="Needs importer work";m_status=entry.title+": "+m_status+" | Not actorised; original reference retained.";NX_INFO("Redux reference %s: %s",entry.id.c_str(),m_status.c_str());return false;}
        if(!s.screens->validateBlueprintSource(expanded,m_status))
        {m_referenceStates[index]="Original compile failed";m_status=entry.title+": "+m_status;NX_INFO("Redux reference %s: %s",entry.id.c_str(),m_status.c_str());return false;}
        std::vector<BlueprintScreenOutput> outputs;
        if(!compileBlueprintProject(candidate,outputs,m_status))return false;
        for(const auto& output:outputs)if(!s.screens->validateBlueprintSource(output.source,m_status))
        {m_referenceStates[index]="Converted compile failed";return false;}
        if(!preserveBeforeSwitch(s))return false;
        if(!blueprintCreateAssetRoot(*s.platform,candidate.assetRoot,m_status)||!blueprintStageReferenceMedia(*s.platform,candidate.assetRoot,entry.id,m_status))
        {m_referenceStates[index]="Needs asset tooling";return false;}
        m_referenceStates[index]=adapted?"Editable adaptation":"Direct import / compiled";
        resetGraphTabs();m_actorTabId.clear();m_actorTabScreen.clear();m_contentFirst=0;m_contentDrag.clear();
        m_document=std::move(candidate);m_filePath.clear();m_fileBaseline.clear();m_checkpointRevision=static_cast<size_t>(-1);m_graphBack.clear();m_first=0;
        m_browsing=false;m_projectCreate=0;s.input->setTyping(false);selectGraph(0);checkpoint(s,true);
        m_status="Opened "+entry.title+" reference as a private editable copy. Save as your own project; the bundled reference is permanent.";
        NX_INFO("Blueprint Studio: opened Redux reference %s (%s)",entry.id.c_str(),adapted?"adapted":"direct");return true;
    }
    void BlueprintWorkspace::browseFiles(Services& s)
    {
        m_projectCreate=0;m_projectPage=0;m_projectName.clear();m_projectDelete.clear();m_projectDeleteBaseline.clear();s.input->setTyping(false);
        m_files.clear();m_fileFirst=0;m_referenceExpanded=false;m_referenceFirst=0;m_referenceQuery.clear();m_referenceSearch=false;
        if(m_references.empty())
        {
            m_references=blueprintReferenceCatalogue(*s.platform);
            m_referenceStates.assign(m_references.size(),"Try original import");
        }
        s.platform->list("own",false,[](const char* name,void* user)
        {
            auto& files=*static_cast<std::vector<std::string>*>(user);
            if(files.size()<4096&&(blueprintFileName(name)||blueprintPackageName(name)||recoveryArchiveName(name)||deletedProjectArchiveName(name)||standaloneSourceName(name)))files.emplace_back(name);
        },&m_files);
        s.platform->listFolders("own",[](const char* name,void* user)
        {
            auto& files=*static_cast<std::vector<std::string>*>(user);
            if(files.size()<4096&&projectFolderName(name))files.emplace_back(name);
        },&m_files);
        std::sort(m_files.begin(),m_files.end(),[](const std::string& a,const std::string& b)
        {
            const auto rank=[](const std::string& file){return blueprintFileName(file)?0:recoveryArchiveName(file)?1:standaloneSourceName(file)?2:3;};
            return rank(a)!=rank(b)?rank(a)<rank(b):a<b;
        });
        m_files.erase(std::unique(m_files.begin(),m_files.end()),m_files.end());
        m_browsing=true;clearWire();cancelDrag();
        m_status="Choose a template or project. Unsaved changes are saved or archived before switching.";
        NX_INFO("Blueprint Studio: project library opened");
    }
    std::vector<std::string> BlueprintWorkspace::visibleProjectFiles() const
    {
        std::vector<std::string> result;
        for(const auto& file:m_files)
            if(m_projectPage==0?managedProjectFile(file):!managedProjectFile(file))result.push_back(file);
        return result;
    }
    std::string BlueprintWorkspace::assetScreen() const
    {
        if(m_graph>=m_document.graphs.size())return "";
        const auto& owner=m_document.graphs[m_graph].owner;
        return owner.rfind("behaviour:",0)==0?"":owner;
    }
    void BlueprintWorkspace::browseAssets(Services& s)
    {
        const auto screen=assetScreen();
        if(screen.empty()){m_status="Select a screen graph to manage its assets.";return;}
        if(!ensureDraftAssets(s))return;
        if(!blueprintEnsureAssetFolder(*s.platform,m_document.assetRoot,screen,m_status)||
            !blueprintListAssets(*s.platform,m_document.assetRoot,screen,m_assetFiles,m_status))return;
        stopTone(s);m_audioEditor=false;m_sharedMedia=false;
        m_visualWorkspace=false;m_assetBrowser=true;m_assetLibrary=false;m_widgetDesigner=false;releaseWidgetPreview();m_visualPlacement=false;cancelVisualPlacement();m_assetFirst=0;m_visualInput=0;clearWire();cancelDrag();
        m_status="Drop a native asset or scene JSON into this window.";
    }
    bool BlueprintWorkspace::publishVisualWidget(Services& s)
    {
        const auto* page=m_document.visualAsset(m_visualSelection);
        const auto screen=assetScreen();
        if(!page||page->kind!="widget"||screen.empty()||m_document.assetRoot.empty())
        {m_status="Select a widget page and a named screen.";return false;}
        if(!blueprintEnsureAssetFolder(*s.platform,m_document.assetRoot,screen,m_status))return false;
        std::string resolved;if(!m_document.visualWidgetPage(page->id,resolved,m_status))return false;
        const auto filename="ui_"+page->id+".json";
        const auto path="own/"+m_document.assetRoot+"/"+screen+"/asset/"+filename;
        if(s.platform->fileTime(path.c_str()))
        {
            FileData old;
            if(!s.platform->readFile(path.c_str(),old,MemTag::General)||old.size!=resolved.size()||
                std::memcmp(old.data,resolved.data(),old.size)!=0)
            {m_status="Page already exists with different contents. Existing file preserved.";return false;}
        }
        else if(!writeVerified(s,path,resolved))return false;
        if(!blueprintListAssets(*s.platform,m_document.assetRoot,screen,m_assetFiles,m_status))return false;
        m_status="Copied asset:"+filename+". Use Ui::load and Ui::draw in your graph.";
        return true;
    }
    namespace
    {
        // This is a plan view of authored linked placements, not a second
        // scene renderer. Runtime-generated and wired coordinates are omitted.
        constexpr float planScale=14;
        struct ActorMarker {size_t graph,node;std::string asset,id,label;float x,y,z;};
        std::vector<ActorMarker> actorMarkers(const BlueprintDocument& doc,const std::string& owner)
        {
            std::vector<ActorMarker> result;
            for(size_t g=0;g<doc.graphs.size();++g)
            {
                const auto& graph=doc.graphs[g];if(graph.owner!=owner||graph.name!="onEnter")continue;
                for(size_t n=0;n<graph.nodes.size();++n)
                {
                    const auto& node=graph.nodes[n];if(node.kind!="actor:spawn-asset")continue;
                    if(std::any_of(graph.links.begin(),graph.links.end(),[&](const BlueprintDocument::Link& link)
                        {return link.to==n&&(link.input=="place"||link.input=="id");}))continue;
                    std::string asset,position="0,0,0",label;
                    for(const auto& value:node.values){if(value.pin=="id")asset=value.value;else if(value.pin=="place")position=value.value;else if(value.pin=="instanceName")label=value.value;}
                    std::vector<std::string> xyz;
                    if(!doc.visualAsset(asset)||!blueprintInputComponents("Vec3",position,xyz))continue;
                    if(label.empty())label=doc.visualAsset(asset)->title;
                    result.push_back({g,n,asset,node.id,label,std::strtof(xyz[0].c_str(),nullptr),std::strtof(xyz[1].c_str(),nullptr),std::strtof(xyz[2].c_str(),nullptr)});
                }
            }
            return result;
        }
    }
    namespace
    {
        constexpr const char* sceneInstanceProperties[]={"place","rotationOverride","sizeOverride","instanceName"};
        std::string sceneNumber(float value)
        {
            char buffer[40];std::snprintf(buffer,sizeof(buffer),"%.7g",static_cast<double>(value));return buffer;
        }
        std::vector<std::string> sceneInstanceValues(const BlueprintDocument& doc,const ActorMarker& marker,const std::string& owner,unsigned row)
        {
            const auto& values=doc.graphs[marker.graph].nodes[marker.node].values;
            if(row==3)
            {
                for(const auto& v:values)if(v.pin=="instanceName"&&!v.value.empty())return {v.value};
                return {""};
            }
            if(row==0)return {sceneNumber(marker.x),sceneNumber(marker.y),sceneNumber(marker.z)};
            const float fallback=row==2?1.f:0.f;
            std::vector<std::string> result(3,sceneNumber(fallback));
            std::string json,error;JsonTree tree;
            if(doc.visualActorInstance(marker.asset,owner,values,json,error)&&tree.parse(json.data(),json.size()))
            {
                const auto item=tree.root()["entities"][0u][row==1?"angles":"size"];
                for(u32 axis=0;axis<3;++axis)result[axis]=sceneNumber(item.isArray()?item[axis].number(fallback):item.isNumber()?(row==1?(axis==1?item.number():0.f):item.number()):fallback);
            }
            return result;
        }
        Vec3 sceneAxisVector(unsigned axis){return Vec3(axis==0?1.f:0.f,axis==1?1.f:0.f,axis==2?1.f:0.f);}
        Quat sceneActorTurn(const BlueprintDocument& doc,const ActorMarker& marker,const std::string& owner)
        {
            const auto angles=sceneInstanceValues(doc,marker,owner,1);return Quat::fromAngles(Vec3(std::strtof(angles[0].c_str(),nullptr),std::strtof(angles[1].c_str(),nullptr),std::strtof(angles[2].c_str(),nullptr)));
        }
        bool sceneInstanceWired(const BlueprintDocument& doc,const ActorMarker& marker,unsigned row)
        {
            const auto& links=doc.graphs[marker.graph].links;
            return std::any_of(links.begin(),links.end(),[&](const BlueprintDocument::Link& link){return link.to==marker.node&&link.input==sceneInstanceProperties[row];});
        }
    }
    // Keep filtering separate from the full placement set so a search never changes
    // scene geometry, transform edits or viewport picking.
    static bool outlinerMatch(const std::string& label,const std::string& id,const std::string& asset,const std::string& query)
    {
        const auto lower=[](std::string value){for(char& ch:value)ch=static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));return value;};
        return lower(label+" "+id+" "+asset).find(lower(query))!=std::string::npos;
    }
    namespace
    {
        bool sceneHas(const std::vector<std::string>& values,const std::string& key){return std::find(values.begin(),values.end(),key)!=values.end();}
        void sceneToggle(std::vector<std::string>& values,const std::string& key){const auto i=std::find(values.begin(),values.end(),key);if(i==values.end())values.push_back(key);else values.erase(i);}
        struct SceneOutlinerRow {std::string id,label,asset,folder;unsigned depth=0;bool group=false;};
        std::string sceneOrderKey(const std::string& owner,const SceneOutlinerRow& row)
        {return row.group?row.id:owner+"/"+row.id;}
        std::string sceneParentPath(const std::string& path)
        {const auto slash=path.rfind('/');return slash==std::string::npos?std::string{}:path.substr(0,slash);}
        std::vector<SceneOutlinerRow> sceneOutlinerRows(const std::vector<ActorMarker>& markers,const std::string& owner,const std::vector<std::pair<std::string,std::string>>& assignments,const std::vector<std::string>& collapsed,const std::string& query,const std::vector<std::string>& order,bool layerView=false)
        {
            std::vector<SceneOutlinerRow> rows;
            std::unordered_map<std::string,std::vector<SceneOutlinerRow>> children;
            std::unordered_map<std::string,size_t> ranks;
            for(size_t i=0;i<order.size();++i)ranks.emplace(order[i],i);
            for(const auto& marker:markers)
            {
                const auto found=std::find_if(assignments.begin(),assignments.end(),[&](const auto& item){return item.first==owner+"/"+marker.id;});
                const std::string path=found==assignments.end()?"":found->second;
                if(!outlinerMatch(marker.label,marker.id,marker.asset+" "+path,query))continue;
                std::string prefix;unsigned depth=0;
                for(size_t at=0;at<path.size();)
                {
                    const auto end=path.find('/',at);
                    const auto name=path.substr(at,end==std::string::npos?end:end-at);
                    const auto parent=prefix;if(!prefix.empty())prefix+="/";
                    prefix+=name;
                    const auto key=owner+(layerView?"/layer/":"/folder/")+prefix;
                    auto& siblings=children[parent];
                    if(std::none_of(siblings.begin(),siblings.end(),[&](const SceneOutlinerRow& row){return row.id==key;}))
                        siblings.push_back({key,name,"",prefix,depth,true});
                    ++depth;
                    if(end==std::string::npos)break;
                    at=end+1;
                }
                children[path].push_back({marker.id,marker.label,marker.asset,path,depth,false});
            }
            const auto rank=[&](const SceneOutlinerRow& row){const auto found=ranks.find(sceneOrderKey(owner,row));return found==ranks.end()?order.size():found->second;};
            const auto emit=[&](const auto& self,const std::string& path)->void
            {
                auto found=children.find(path);if(found==children.end())return;
                auto& siblings=found->second;
                std::stable_sort(siblings.begin(),siblings.end(),[&](const SceneOutlinerRow& a,const SceneOutlinerRow& b){
                    const auto ar=rank(a),br=rank(b);if(ar!=br)return ar<br;
                    if(a.group!=b.group)return !a.group;
                    return a.group&&a.folder<b.folder;
                });
                for(const auto& row:siblings)
                {
                    rows.push_back(row);
                    if(row.group&&(!query.empty()||!sceneHas(collapsed,row.id)))self(self,row.folder);
                }
            };
            emit(emit,"");return rows;
        }
        struct SceneOutlinerDrop
        {
            std::string path,anchor,label;
            float lineY=0;
            unsigned depth=0;
            bool valid=false,inside=false,after=false;
        };
        SceneOutlinerDrop sceneOutlinerDrop(const std::vector<SceneOutlinerRow>& rows,size_t first,float x,float y,float right,float width,float bottom,const std::vector<std::string>& selected)
        {
            SceneOutlinerDrop drop;
            if(x<right||x>=width||y<144||y>=bottom)return drop;
            const auto index=first+static_cast<size_t>((y-144)/28);
            drop.valid=true;drop.lineY=std::min(bottom-2,144+28.f*static_cast<float>(index-first));
            if(index>=rows.size()){drop.label="Move to Root";drop.after=true;return drop;}
            const auto& row=rows[index];const float offset=y-drop.lineY;
            if(!row.group&&sceneHas(selected,row.id)){drop.valid=false;drop.label="Already selected";return drop;}
            if(row.group&&offset>=7&&offset<21)
            {
                drop.path=row.folder;drop.inside=true;drop.depth=row.depth+1;drop.label="Move into "+row.label;return drop;
            }
            drop.path=row.group?sceneParentPath(row.folder):row.folder;
            drop.anchor=row.id;drop.after=offset>=14;drop.depth=row.depth;
            if(drop.after)
            {
                size_t next=index+1;
                if(row.group)while(next<rows.size()&&rows[next].depth>row.depth)++next;
                drop.lineY=std::min(bottom-2,144+28.f*static_cast<float>(next-first)-1.f);
            }
            drop.label=std::string(drop.after?"After ":"Before ")+row.label;
            return drop;
        }
        struct ScenePaletteItem {std::string id,primitive,label,category;};
        const char* scenePaletteCategories[]={"All","Basic","Lights","Gameplay","Classes"};
        std::vector<ScenePaletteItem> scenePalette(const BlueprintDocument& doc,unsigned category,const std::string& query)
        {
            std::vector<ScenePaletteItem> rows={{"","box","Cube","Basic"},{"","sphere","Sphere","Basic"},{"","capsule","Capsule","Basic"},{"","plane","Plane","Basic"},{"","light","Point Light","Lights"},{"","spotlight","Spot Light","Lights"},{"","reflectionProbe","Reflection Probe","Lights"},{"","camera","Camera","Gameplay"},{"","trigger","Box Trigger","Gameplay"}};
            for(const auto& asset:doc.visualAssets())if(asset.kind=="actor")rows.push_back({asset.id,"",asset.title,"Classes"});
            std::erase_if(rows,[&](const ScenePaletteItem& item){return (category&&item.category!=scenePaletteCategories[category])||!outlinerMatch(item.label,item.id,item.primitive+" "+item.category,query);});
            return rows;
        }
        void sceneActorIcon(Canvas& c,const std::string& kind,float x,float y,Color ink)
        {
            if(kind=="light"||kind=="spotlight"||kind=="reflectionProbe"){c.circle(x+10,y+9,5,ink);for(unsigned n=0;n<8;++n){const float a=static_cast<float>(n)*0.785398f;c.line(x+10+7*std::cos(a),y+9+7*std::sin(a),x+10+10*std::cos(a),y+9+10*std::sin(a),1,ink);}}
            else if(kind=="camera"){c.roundLine(x,y+3,13,13,2,1.5f,ink);c.line(x+13,y+7,x+20,y+3,1.5f,ink);c.line(x+20,y+3,x+20,y+16,1.5f,ink);c.line(x+20,y+16,x+13,y+12,1.5f,ink);}
            else if(kind=="sphere")c.roundLine(x+1,y+1,18,18,9,1.5f,ink);
            else if(kind=="capsule")c.roundLine(x+5,y,10,20,5,1.5f,ink);
            else if(kind=="plane"){c.line(x,y+13,x+9,y+6,1.5f,ink);c.line(x+9,y+6,x+20,y+6,1.5f,ink);c.line(x+20,y+6,x+11,y+13,1.5f,ink);c.line(x+11,y+13,x,y+13,1.5f,ink);}
            else {c.roundLine(x+2,y+5,16,14,2,1.5f,ink);c.line(x+2,y+5,x+10,y,1.5f,ink);c.line(x+10,y,x+18,y+5,1.5f,ink);c.line(x+10,y,x+10,y+14,1,ink);}
        }
#if __has_include("scene/hulls.h")
        constexpr bool nativeConvexAvailable=true;
#else
        constexpr bool nativeConvexAvailable=false;
#endif
        struct CollisionChoice {const char* label;const char* value;};
        constexpr CollisionChoice placedCollisionChoices[]={
            {"Inherit class",""},{"None","none"},{"Box","box:1,1,1"},
            {"Sphere","sphere:0.5"},{"Capsule","capsule:0.5,2"},
            {"Auto convex / Low","convex:12,1"},{"Auto convex / Medium","convex:24,8"},
            {"Auto convex / High","convex:48,16"}
        };
        constexpr unsigned placedCollisionCount=nativeConvexAvailable?8:5;
        struct SceneClassProperty {const char* key;const char* label;unsigned category;};
        constexpr SceneClassProperty sceneClassProperties[]={{"name","Component name",0},{"model","Mesh / model",1},{"animate","Animation",1},{"camera","Vertical FOV",1},{"skin","Texture / skin",1},{"color","Tint RGBA",1},{"shine","Shine",1},{"glowing","Glow",1},{"twoSided","Two sided",1},{"shadow","Cast shadow",1},{"collision","Collision shape",2},{"wall","Solid collision",2},{"group","Collision group",2},{"hits","Overlap group",2},{"mass","Mass",2},{"friction","Friction",2},{"bounce","Bounce",2},{"gravity","Gravity",2},{"drag","Drag",2},{"light","Light RGBA",3},{"lightIntensity","Light intensity",3},{"range","Light radius",3},{"lightShadows","Cast light shadows",3},{"spotAngle","Spot cone degrees (0 = point)",3},{"spotSoftness","Spot edge softness",3},{"bakeSourceRadius","Baked source radius (0 = hard)",3},{"probeRadius","Probe influence radius",3},{"probeAmbient","Probe ambient contribution",3},{"probeRefresh","Probe refresh seconds (0 = static)",3},{"probeBox","Probe box half extents XYZ",3}};
        std::string sceneClassValue(JsonTree::Value item,const std::string& key)
        {
            if(key=="collision")
            {
                const auto convex=item["convex"];
                if(convex.isArray()||convex.flag())
                {
                    const auto corners=static_cast<unsigned>(std::clamp(convex[0u].number(24),4.f,64.f));
                    const auto pieces=static_cast<unsigned>(std::clamp(convex[1u].number(8),1.f,32.f));
                    return "convex:"+std::to_string(corners)+","+std::to_string(pieces);
                }
                if(item["exact"].flag())return "exact";
                for(const char* shape:{"cube","sphere","capsule"})
                {
                    const auto field=item[shape];if(!field.exists())continue;
                    const std::string name=shape;
                    std::string value=(name=="cube"?"box":name)+":";
                    for(unsigned i=0;i<(name=="cube"?3u:name=="capsule"?2u:1u);++i){if(i)value+=",";value+=sceneNumber(field.isArray()?field[i].number(1):field.number(1));}
                    return value;
                }
                return "none";
            }
            const auto field=item[key.c_str()];
            if((key=="color"||key=="light")&&field.isArray()){std::string rgba;for(u32 k=0;k<4;++k){if(k)rgba+=",";rgba+=sceneNumber(field[k].number(1));}return rgba;}
            if(!field.exists()&&key=="probeAmbient"&&item["probeRadius"].exists())return "0.15";
            if(!field.exists()&&key=="probeRefresh"&&item["probeRadius"].exists())return "0";
            if(key=="probeBox"&&item["probeRadius"].exists()){std::string xyz;for(u32 k=0;k<3;++k){if(k)xyz+=",";xyz+=sceneNumber(field[k].number(0));}return xyz;}
            if(!field.exists()&&item["light"].exists()){if(key=="lightIntensity")return "1";if(key=="range")return "8";if(key=="spotAngle")return "0";if(key=="spotSoftness")return "0.3";if(key=="bakeSourceRadius")return "0";if(key=="lightShadows")return "false";}
            return field.isNumber()?sceneNumber(field.number()):field.type()==JsonTree::Type::Bool?(field.flag()?"true":"false"):field.text();
        }
        constexpr size_t scenePropertyCount=sizeof(sceneClassProperties)/sizeof(sceneClassProperties[0]);
        constexpr const char* scenePropertyGroups[]={"Identity","Rendering / material / camera","Physics / collision","Lighting"};
        std::vector<size_t> sceneClassRows(unsigned category,const std::string& query,unsigned collapsed)
        {
            std::vector<size_t> result;
            for(unsigned group=0;group<4;++group)
            {
                if(category&&category!=group)continue;
                std::vector<size_t> members;
                for(size_t i=0;i<scenePropertyCount;++i)
                {
                    const auto& prop=sceneClassProperties[i];
                    if(prop.category==group&&outlinerMatch(prop.label,prop.key,"",query))members.push_back(i);
                }
                if(members.empty())continue;
                result.push_back(scenePropertyCount+group);
                if(!query.empty()||!(collapsed&(1u<<group)))result.insert(result.end(),members.begin(),members.end());
            }
            return result;
        }
    }
    void BlueprintWorkspace::loadSceneOrganization(Services& s)
    {
        const auto root=m_document.assetRoot;
        if(root==m_sceneOrganizationRoot||!blueprintAssetRoot(root))return;
        m_sceneOrganizationRoot=root;m_sceneFolders.clear();m_sceneLayers.clear();m_sceneFolderOrder.clear();m_sceneLayerOrder.clear();m_sceneHiddenLayers.clear();m_sceneLockedLayers.clear();m_sceneHidden.clear();m_sceneLocked.clear();m_sceneCollapsed.clear();m_sceneSolo.clear();
        FileData file;JsonTree tree;
        if(!s.platform->readFile(("own/"+root+"/studio-scene-organization.json").c_str(),file,MemTag::General)||file.size>256*1024||!tree.parse(reinterpret_cast<const char*>(file.data),file.size))return;
        const auto data=tree.root();if(data["version"].number()!=1)return;
        const auto readList=[&](const char* field,std::vector<std::string>& list){for(auto v=data[field].first();v.exists()&&list.size()<4096;v=v.next())if(v.isString()&&std::strlen(v.text())<=256)list.emplace_back(v.text());};
        readList("hidden",m_sceneHidden);readList("locked",m_sceneLocked);readList("collapsed",m_sceneCollapsed);readList("hiddenLayers",m_sceneHiddenLayers);readList("lockedLayers",m_sceneLockedLayers);readList("folderOrder",m_sceneFolderOrder);readList("layerOrder",m_sceneLayerOrder);
        const auto readAssignments=[&](const char* field,auto& assignments){for(auto v=data[field].first();v.exists()&&assignments.size()<4096;v=v.next())if(v["id"].isString()&&v["path"].isString()&&std::strlen(v["id"].text())<=256&&std::strlen(v["path"].text())<=96)assignments.emplace_back(v["id"].text(),v["path"].text());};
        readAssignments("folders",m_sceneFolders);readAssignments("layers",m_sceneLayers);
    }
    void BlueprintWorkspace::saveSceneOrganization(Services& s)
    {
        if(!blueprintAssetRoot(m_document.assetRoot))return;
        JsonValue root;root.put("version")->setNumber(1);
        const auto writeList=[&](const char* field,const std::vector<std::string>& list){auto* array=root.put(field);array->setArray();for(const auto& key:list)array->add()->setText(key);};
        writeList("hidden",m_sceneHidden);writeList("locked",m_sceneLocked);writeList("collapsed",m_sceneCollapsed);writeList("hiddenLayers",m_sceneHiddenLayers);writeList("lockedLayers",m_sceneLockedLayers);writeList("folderOrder",m_sceneFolderOrder);writeList("layerOrder",m_sceneLayerOrder);
        const auto writeAssignments=[&](const char* field,const auto& assignments){auto* array=root.put(field);array->setArray();for(const auto& item:assignments){auto* v=array->add();v->put("id")->setText(item.first);v->put("path")->setText(item.second);}};
        writeAssignments("folders",m_sceneFolders);writeAssignments("layers",m_sceneLayers);
        const auto previous=m_status;
        if(!writeVerified(s,"own/"+m_document.assetRoot+"/studio-scene-organization.json",root.write(true)))NX_ERROR("Blueprint Studio: could not save scene organization");
        else m_status=previous;
    }
    static bool sceneLayerFlag(const std::vector<std::pair<std::string,std::string>>& assignments,const std::vector<std::string>& flags,const std::string& owner,const std::string& id)
    {
        const auto item=std::find_if(assignments.begin(),assignments.end(),[&](const auto& entry){return entry.first==owner+"/"+id;});
        if(item==assignments.end())return false;
        std::string path=item->second;
        while(!path.empty()){if(sceneHas(flags,owner+"/layer/"+path))return true;const auto slash=path.rfind('/');if(slash==std::string::npos)break;path.resize(slash);}
        return false;
    }
    bool BlueprintWorkspace::sceneHidden(const std::string& id) const
    {
        if(!m_visualWorkspace||!m_visualPlacement)return false;
        const auto key=assetScreen()+"/"+id;
        return sceneHas(m_sceneHidden,key)||sceneLayerFlag(m_sceneLayers,m_sceneHiddenLayers,assetScreen(),id)||(!m_sceneSolo.empty()&&!sceneHas(m_sceneSolo,key));
    }
    bool BlueprintWorkspace::sceneLocked(const std::string& id) const
    {
        return m_visualWorkspace&&m_visualPlacement&&(sceneHas(m_sceneLocked,assetScreen()+"/"+id)||sceneLayerFlag(m_sceneLayers,m_sceneLockedLayers,assetScreen(),id));
    }
    void BlueprintWorkspace::selectSceneActor(const std::string& id,const std::string& asset,bool extend)
    {
        if(extend){if(m_sceneMulti.empty()&&!m_placementSelectedId.empty())m_sceneMulti.push_back(m_placementSelectedId);sceneToggle(m_sceneMulti,id);}
        else m_sceneMulti={id};
        m_placementSelectedId=m_sceneMulti.empty()?"":sceneHas(m_sceneMulti,id)?id:m_sceneMulti.back();
        m_placementSelectedOwner=assetScreen();m_visualSelection=asset;
        if(m_placementSelectedId!=id)for(const auto& marker:actorMarkers(m_document,assetScreen()))if(marker.id==m_placementSelectedId)m_visualSelection=marker.asset;
        m_sceneComponent=m_sceneDetailsFirst=0;
    }
    std::vector<std::string> BlueprintWorkspace::sceneSelection() const
    {
        auto ids=m_sceneMulti;if(ids.empty()&&!m_placementSelectedId.empty())ids.push_back(m_placementSelectedId);
        const auto markers=actorMarkers(m_document,assetScreen());
        std::erase_if(ids,[&](const std::string& id){return std::none_of(markers.begin(),markers.end(),[&](const ActorMarker& marker){return marker.id==id;});});
        return ids;
    }
    void BlueprintWorkspace::editSceneSelection(bool duplicate)
    {
        const auto ids=duplicate?sceneSelection():m_scenePendingDelete;
        if(std::any_of(ids.begin(),ids.end(),[&](const std::string& id){return sceneLocked(id);})){m_status="Unlock selected actors before editing.";return;}
        std::vector<std::string> created;
        if(!m_document.editSceneActorSet(assetScreen(),ids,duplicate,created,m_status))return;
        m_sceneMulti=created;m_placementSelectedId=created.empty()?"":created.back();
        if(!created.empty())for(const auto& marker:actorMarkers(m_document,assetScreen()))if(marker.id==created.back())m_visualSelection=marker.asset;
        rebuildPins();filterCatalogue();m_placementReady=false;m_status=duplicate?"Duplicated selected actors; Ctrl+Z undoes.":"Deleted selected actors; Ctrl+Z restores.";
        NX_INFO("Blueprint Studio: scene actor set %s",duplicate?"duplicated":"deleted");
    }
    void BlueprintWorkspace::releasePlacementPreview()
    {
        m_placementRoots.clear();m_sceneNativeEntities.clear();m_sceneNativeShown=m_sceneNativeOmitted=0;m_sceneNativeError.clear();m_sceneOrbit=m_scenePan=m_sceneCameraMoving=false;
        if(m_placementWorld){destroy(m_placementWorld);m_placementWorld=nullptr;}
        m_placementReady=false;m_placementRevision=static_cast<size_t>(-1);m_placementScreen.clear();m_actorPreviewId.clear();m_actorPreviewRoot=0;
    }
    void BlueprintWorkspace::runConstructionPreview(Services& s,const std::string& owner,const std::string& id,const std::string& actorJson,const std::string& folder)
    {
        m_actorConstructionApplied=false;m_actorConstructionStatus.clear();
        const auto classOwner=m_document.actorBehaviour(id);
        std::string source,why;
        if(!m_document.validateEditorConstruction(classOwner,why))
        {m_actorConstructionStatus=why;return;}
        if(!compileBlueprintOwner(m_document,owner,source,why))
        {m_actorConstructionStatus="Construction preview compile: "+why;return;}
        JsonTree tree;if(!tree.parse(actorJson.data(),actorJson.size()))return;
        World* candidate=create<World>(MemTag::Scene,*s.assets,*s.host,"blueprint-construct",4096,0);
        if(!candidate){m_actorConstructionStatus="Construction preview allocation failed.";return;}
        candidate->space().init(s.solids);
        const u32 root=candidate->space().makeActor(tree.root(),folder.c_str(),{0,0,0});
        if(!root){destroy(candidate);m_actorConstructionStatus="Construction actor creation failed.";return;}
        // This object is deliberately never installed as a world Behaviour:
        // no start/update/onGone callbacks execute, including on destruction.
        // Its entity property points only to the isolated candidate world.
        constexpr const char* module="blueprint-construct";
        auto* oldWorld=s.world;s.world=candidate;
        const bool compiled=s.host->compile(module,"construction.as",source.data(),source.size());
        bool ok=false;
        if(compiled)
        {
            const std::string name="BP_Behaviour_"+classOwner.substr(10);
            auto* type=s.host->findType(module,name.c_str());
            auto* object=type?s.host->create(type):nullptr;
            if(object)
            {
                for(asUINT i=0;i<type->GetPropertyCount();++i)
                {
                    const char* property=nullptr;type->GetProperty(i,&property);
                    if(!property||std::strcmp(property,"entity")!=0)continue;
                    auto** target=static_cast<EntityRef**>(object->GetAddressOfProperty(i));
                    if(*target)(*target)->release();
                    *target=candidate->ref(root);
                    auto* method=type->GetMethodByDecl("void bp_fn_Construction()");
                    if(*target&&method)ok=s.host->callMethod(object,method);
                    break;
                }
                s.host->release(object);
            }
        }
        s.host->discard(module);s.world=oldWorld;
        if(!ok)
        {
            destroy(candidate);m_actorConstructionStatus="Construction preview failed; showing authored defaults.";
            NX_ERROR("Blueprint Studio: isolated Construction preview failed: %s",id.c_str());return;
        }
        candidate->eachEntity([&](u32 entity,const World::Entity&){candidate->space().transform(entity&0xffffu);});
        destroy(m_placementWorld);m_placementWorld=candidate;m_actorPreviewRoot=root;
        m_actorConstructionApplied=true;m_actorConstructionStatus="Construction preview applied (not saved).";
        NX_INFO("Blueprint Studio: isolated Construction preview ready: %s",id.c_str());
    }

    void BlueprintWorkspace::refreshPlacementPreview(Services& s)
    {
        const bool classPreview=m_actorEditor&&m_assetBrowser&&m_assetLibrary;
        if(!classPreview&&(!m_assetBrowser||!m_assetLibrary||!m_visualPlacement||(!m_placement3D&&!m_visualWorkspace)))
        {if(m_placementWorld)releasePlacementPreview();return;}
        const auto owner=classPreview&&!m_actorTabScreen.empty()?m_actorTabScreen:assetScreen();const auto previewId=classPreview?m_visualSelection:std::string();
        if(!classPreview&&m_visualWorkspace)loadSceneOrganization(s);
        if(m_placementWorld&&m_placementRevision==m_document.revision()&&m_placementScreen==owner&&m_actorPreviewId==previewId)return;
        releasePlacementPreview();
        if(!s.assets||!s.host||!s.solids||owner.empty())return;
        m_placementWorld=create<World>(MemTag::Scene,*s.assets,*s.host,"blueprint-placement",4096,0);
        if(!m_placementWorld){m_status="Could not allocate native viewport.";return;}
        m_placementRevision=m_document.revision();m_placementScreen=owner;m_actorPreviewId=previewId;
        auto& space=m_placementWorld->space();space.init(s.solids);
        const auto folder="own/"+m_document.assetRoot+"/"+owner;
        unsigned shown=0,failed=0;
        m_sceneScriptTerrain=false;m_sceneTerrainEditable=false;
        if(!classPreview&&m_visualWorkspace)
        {
            const auto sites=studioScriptObjects(m_document,owner);
            const StudioScriptObject* terrain=nullptr;unsigned count=0;
            for(const auto& site:sites)if(site.terrain){terrain=&site;++count;}
            if(count==1&&terrain)
            {
                m_sceneScriptTerrain=space.makeLand(terrain->seed,terrain->squares,terrain->spacing,terrain->height,terrain->roughness,terrain->island);
                std::vector<StudioTerrainBrush> brushes;size_t last=0;
                m_sceneTerrainEditable=m_sceneScriptTerrain&&studioTerrainBrushes(m_document.graphs[terrain->graph],terrain->node,brushes,last);
                if(m_sceneTerrainEditable)for(const auto& b:brushes)
                {
                    if(b.mode==1)space.raise(b.x,b.z,b.radius,b.amount);
                    else if(b.mode==2)space.smooth(b.x,b.z,b.radius,b.amount);
                    else space.paint(b.x,b.z,b.radius,{b.color[0],b.color[1],b.color[2],b.color[3]},b.amount);
                }
            }
        }
        if(classPreview)
        {
            std::string json,why;JsonValue root;
            if(m_document.visualActorSource(previewId,json,why)&&root.parse(json.data(),json.size(),why))
            {
                if(auto* entities=root.find("entities"))for(u32 i=0;i<entities->count();++i)
                    for(const char* field:{"behaviour","sound","camera","group","hits","onLand","mass","friction","bounce","gravity","drag","walker","animate"})entities->at(i)->remove(field);
                json=root.write(true);JsonTree tree;
                if(tree.parse(json.data(),json.size()))m_actorPreviewRoot=space.makeActor(tree.root(),folder.c_str(),{0,0,0});
                m_actorConstructionApplied=false;m_actorConstructionStatus.clear();
                if(m_actorPreviewRoot&&m_actorConstructionPreview)runConstructionPreview(s,owner,previewId,json,folder);
            }
            m_placementOmitted=m_actorPreviewRoot?0u:1u;
            if(m_actorPreviewRoot)NX_INFO("Blueprint Studio: Actor class preview ready: %s",previewId.c_str());
            return;
        }
        if(s.platform)
        {
            // Optional screen-local, equirectangular preview sky imported through
            // the existing native media browser. No scripts or runtime changes.
            for(const char* filename:{"sky.png","sky.jpg","sky.jpeg","sky.dds","sky.tga"})
            {
                const auto picture=folder+"/asset/picture/"+filename;
                if(!s.platform->fileTime(picture.c_str()))continue;
                auto* sky=s.assets->texture(picture.c_str());
                space.setSkyPicture(sky);s.assets->release(sky);
                NX_INFO("Blueprint Studio: scene sky asset %s",filename);break;
            }
            std::string nativeJson;
            if(blueprintScenePreview(*s.platform,m_document.assetRoot,owner,nativeJson,m_sceneNativeOmitted,m_sceneNativeError))
            {
                JsonTree nativeTree;
                if(nativeTree.parse(nativeJson.data(),nativeJson.size())&&nativeTree.root().isArray())
                    for(auto entity=nativeTree.root().first();entity.exists();entity=entity.next())
                    {
                        const auto id=space.make(entity,folder.c_str(),{0,0,0});
                        if(id){m_sceneNativeEntities.push_back(id);++m_sceneNativeShown;}else ++m_sceneNativeOmitted;
                    }
                if(m_sceneNativeShown)NX_INFO("Blueprint Studio: native scene context ready: %u entities",m_sceneNativeShown);
            }
        }
        for(const auto& marker:actorMarkers(m_document,owner))
        {
            if(sceneHidden(marker.id))continue;
            if(shown>=120){++failed;continue;}
            std::string json,error;
            if(!m_document.visualActorInstance(marker.asset,owner,m_document.graphs[marker.graph].nodes[marker.node].values,json,error)){++failed;continue;}
            if(!m_document.bakeActorLightmap(m_document.graphs[marker.graph],marker.node,json,error)){++failed;continue;}
            JsonValue root;if(!root.parse(json.data(),json.size(),error)){++failed;continue;}
            auto* entities=root.find("entities");if(!entities){++failed;continue;}
            for(u32 i=0;i<entities->count();++i)
            {
                auto* entity=entities->at(i);
                // The isolated editor world retains native collider geometry for
                // selection overlays, but never runs callbacks, physics bodies,
                // gameplay cameras or sounds from the authored project.
                for(const char* field:{"behaviour","sound","camera","group","hits","onLand","mass","friction","bounce","gravity","drag"})
                    entity->remove(field);
            }
            json=root.write(true);JsonTree tree;
            if(!tree.parse(json.data(),json.size())){++failed;continue;}
            const auto rootId=space.makeActor(tree.root(),folder.c_str(),{marker.x,marker.y,marker.z});
            if(!rootId){++failed;continue;}
            m_placementRoots.emplace_back(rootId,marker.id);++shown;
        }
        m_placementOmitted=failed;
    }
    BlueprintWorkspace::SceneLayout BlueprintWorkspace::sceneLayout(bool full) const
    {
        SceneLayout layout;
        if(m_visualWorkspace&&m_visualPlacement)
        {
            const float ox=modalX(),oy=modalY();layout.wide=true;layout.left=m_sceneLeftWidth+4-ox;layout.right=kWidth-m_sceneRightWidth-8-ox;
            layout.top=112-oy;layout.bottom=kBottom-m_sceneContentHeight-42-oy;layout.toolsDx=layout.left-630;layout.toolsDy=76-oy-208;layout.bottomDy=layout.bottom+4-551;
            if(m_sceneFourViews&&!full){const float midX=(layout.left+layout.right)*0.5f,midY=(layout.top+layout.bottom)*0.5f;if(m_sceneView%2==0)layout.right=midX-2;else layout.left=midX+2;if(m_sceneView<2)layout.bottom=midY-2;else layout.top=midY+2;}
            return layout;
        }
        if(!m_visualWorkspace&&(kWidth<1500||kHeight<720))return layout;
        layout.wide=true;
        const float ox=modalX(),oy=modalY();
        layout.sideDx=12-ox-280;layout.sideDy=96-oy-156;
        layout.left=354-ox;layout.right=kWidth-12-ox;
        layout.top=144-oy;layout.bottom=kBottom-102-oy;
        layout.toolsDx=layout.left-630;layout.toolsDy=96-oy-208;
        layout.bottomDy=layout.bottom+4-551;
        return layout;
    }
    Vec3 BlueprintWorkspace::sceneGroupPivot() const
    {
        Vec3 sum;unsigned count=0;
        const auto ids=sceneSelection();
        for(const auto& marker:actorMarkers(m_document,assetScreen()))if(sceneHas(ids,marker.id)){sum=sum+Vec3(marker.x,marker.y,marker.z);++count;}
        return count?sum/static_cast<float>(count):sum;
    }
    bool BlueprintWorkspace::sceneGroupTransform(unsigned mode) const
    {return m_visualWorkspace&&m_sceneSharedPivot&&mode>0&&m_gizmoAxis>=0&&sceneSelection().size()>1;}
    Quat BlueprintWorkspace::sceneGroupRotation(const float* values) const
    {
        const auto axis=static_cast<unsigned>(m_gizmoAxis);
        Vec3 direction=sceneAxisVector(axis);
        if(m_sceneLocalAxes)for(const auto& marker:actorMarkers(m_document,assetScreen()))if(marker.id==m_placementSelectedId){direction=sceneActorTurn(m_document,marker,assetScreen()).rotate(direction);break;}
        const float angle=m_sceneLocalAxes?m_sceneAngleDelta:values[axis]-m_gizmoInitial[axis];
        return Quat::axisAngle(direction,angle*0.01745329252f);
    }
    Vec3 BlueprintWorkspace::sceneGroupPosition(const Vec3& position,unsigned mode,const float* values) const
    {
        const auto pivot=sceneGroupPivot();const auto offset=position-pivot;
        if(mode==1)return pivot+sceneGroupRotation(values).rotate(offset);
        Quat frame;
        if(m_sceneLocalAxes)for(const auto& marker:actorMarkers(m_document,assetScreen()))if(marker.id==m_placementSelectedId){frame=sceneActorTurn(m_document,marker,assetScreen());break;}
        const auto local=frame.conjugate().rotate(offset);
        return pivot+frame.rotate(Vec3(local.x*values[0]/std::max(0.01f,m_gizmoInitial[0]),local.y*values[1]/std::max(0.01f,m_gizmoInitial[1]),local.z*values[2]/std::max(0.01f,m_gizmoInitial[2])));
    }
    bool BlueprintWorkspace::applySceneProperty(const std::string& owner,const std::string& primary,unsigned row,int axis,const std::string& value,bool relative)
    {
        const auto markers=actorMarkers(m_document,owner);
        const auto ids=m_visualWorkspace&&row<3?sceneSelection():std::vector<std::string>{primary};
        std::vector<std::pair<std::string,std::string>> edits;
        std::vector<BlueprintDocument::SceneActorEdit> transforms;
        const bool group=relative&&sceneGroupTransform(row);
        for(const auto& id:ids)
        {
            if(sceneLocked(id)){m_status="Unlock all selected actors before editing.";return false;}
            const auto item=std::find_if(markers.begin(),markers.end(),[&](const ActorMarker& marker){return marker.id==id;});
            if(item==markers.end()||sceneInstanceWired(m_document,*item,row)){m_status="A selected property is unavailable or wired.";return false;}
            if(group)
            {
                const auto position=sceneGroupPosition(Vec3(item->x,item->y,item->z),row,m_sceneDragValues);
                transforms.push_back({id,"place",sceneNumber(position.x)+","+sceneNumber(position.y)+","+sceneNumber(position.z)});
            }
            std::string result=value;
            if(axis>=0)
            {
                auto components=sceneInstanceValues(m_document,*item,owner,row);
                components[static_cast<size_t>(axis)]=value;
                result=components[0]+","+components[1]+","+components[2];
            }
            else if(relative)
            {
                auto components=sceneInstanceValues(m_document,*item,owner,row);
                if(group&&row==1)
                {
                    const auto turn=(sceneGroupRotation(m_sceneDragValues)*sceneActorTurn(m_document,*item,owner)).angles();components={sceneNumber(turn.x),sceneNumber(turn.y),sceneNumber(turn.z)};
                }
                else if(row==1&&m_sceneLocalAxes&&m_gizmoAxis>=0)
                {
                    const auto turn=(sceneActorTurn(m_document,*item,owner)*Quat::axisAngle(sceneAxisVector(static_cast<unsigned>(m_gizmoAxis)),m_sceneAngleDelta*0.01745329252f)).angles();
                    components={sceneNumber(turn.x),sceneNumber(turn.y),sceneNumber(turn.z)};
                }
                else for(unsigned k=0;k<3;++k)
                {
                    const float initial=std::strtof(components[k].c_str(),nullptr);
                    const float next=row==2?initial*m_sceneDragValues[k]/std::max(0.01f,m_gizmoInitial[k]):initial+m_sceneDragValues[k]-m_gizmoInitial[k];
                    components[k]=sceneNumber(next);
                }
                result=components[0]+","+components[1]+","+components[2];
            }
            if(group)transforms.push_back({id,sceneInstanceProperties[row],result});else edits.emplace_back(id,result);
        }
        if(group)return m_document.editSceneActorTransforms(owner,transforms,m_status);
        return m_document.editSceneActorProperties(owner,edits,sceneInstanceProperties[row],m_status);
    }
    void BlueprintWorkspace::frameScenePlacement()
    {
        const auto markers=actorMarkers(m_document,assetScreen());
        bool found=false;float loX=0,hiX=0,loY=0,hiY=0,loZ=0,hiZ=0;
        const auto include=[&](float x,float y,float z,float r)
        {
            if(!found){loX=x-r;hiX=x+r;loY=y-r;hiY=y+r;loZ=z-r;hiZ=z+r;found=true;return;}
            loX=std::min(loX,x-r);hiX=std::max(hiX,x+r);
            loY=std::min(loY,y-r);hiY=std::max(hiY,y+r);
            loZ=std::min(loZ,z-r);hiZ=std::max(hiZ,z+r);
        };
        for(const auto& marker:markers)if(!sceneHidden(marker.id)&&(m_placementSelectedId.empty()||marker.id==m_placementSelectedId||sceneHas(m_sceneMulti,marker.id)))
            include(marker.x,marker.y,marker.z,1);
        if(m_placementWorld)
        {
            auto& world=*m_placementWorld;auto& space=world.space();
            world.eachEntity([&](u32 id,const World::Entity& e)
            {
                if(!e.shown||e.dying)return;
                u32 root=id;
                for(unsigned depth=0;depth<64;++depth)
                {const auto parent=world.parentOf(root);if(!parent)break;root=parent;}
                const auto item=std::find_if(m_placementRoots.begin(),m_placementRoots.end(),[&](const auto& entry){return entry.first==root;});
                const bool nativeContext=m_placementSelectedId.empty()&&std::find(m_sceneNativeEntities.begin(),m_sceneNativeEntities.end(),root)!=m_sceneNativeEntities.end();
                if(!nativeContext&&(item==m_placementRoots.end()||(!m_placementSelectedId.empty()&&item->second!=m_placementSelectedId)))return;
                if(const auto* spatial=space.getSpatial(id))
                {
                    const auto pos=space.worldPlace(id);const auto& w=spatial->world;
                    const float radius=std::max({1.f,Vec3(w.m[0],w.m[1],w.m[2]).length(),Vec3(w.m[4],w.m[5],w.m[6]).length(),Vec3(w.m[8],w.m[9],w.m[10]).length()});
                    include(pos.x,pos.y,pos.z,radius);
                }
            });
        }
        m_sceneFocusX=found?(loX+hiX)*0.5f:0;
        m_sceneFocusZ=found?(loZ+hiZ)*0.5f:0;
        m_sceneFocusY=found?(loY+hiY)*0.5f:0;
        m_placementDistance=found?std::clamp(std::max({hiX-loX,hiY-loY,hiZ-loZ})*2.2f,4.f,10000.f):25;
        if(m_visualWorkspace&&!m_placement3D){m_sceneOrthoX=m_sceneView==3?-m_sceneFocusZ:m_sceneFocusX;m_sceneOrthoY=m_sceneView>=2?-m_sceneFocusY:m_sceneFocusZ;const auto layout=sceneLayout();m_sceneOrthoScale=std::clamp(std::min(layout.right-layout.left,layout.bottom-layout.top)/std::max(4.f,m_placementDistance),0.1f,200.f);}
        m_placementReady=false;
        m_status=found?"Framed scene actors.":"Reset empty scene view.";
        NX_INFO("Blueprint Studio: %s",m_status.c_str());
    }
    namespace
    {
        constexpr float sceneSnapSteps[3][4]={{0.f,0.1f,1.f,5.f},{0.f,5.f,15.f,45.f},{0.f,0.1f,0.25f,0.5f}};
        constexpr const char* sceneSnapLabels[3][4]={{"Shift off","Shift .1","Shift 1","Shift 5"},{"Shift off","Shift 5 deg","Shift 15 deg","Shift 45 deg"},{"Shift off","Shift .1","Shift .25","Shift .5"}};
        float sceneSnapValue(float value,float step){return step>0?std::round(value/step)*step:value;}
        float sceneSegmentDistance(float x,float y,float ax,float ay,float bx,float by)
        {
            const float dx=bx-ax,dy=by-ay,den=dx*dx+dy*dy;
            const float t=den>0.0001f?std::clamp(((x-ax)*dx+(y-ay)*dy)/den,0.f,1.f):0.f;
            return std::hypot(x-ax-t*dx,y-ay-t*dy);
        }
    }
    void BlueprintWorkspace::storeSceneCamera()
    {
        m_sceneCameras[m_sceneView]={m_placementYaw,m_scenePitch,m_placementDistance,m_sceneFocusX,m_sceneFocusY,m_sceneFocusZ,m_sceneOrthoScale,m_sceneOrthoX,m_sceneOrthoY,true};
    }
    void BlueprintWorkspace::restoreSceneCamera(unsigned mode)
    {
        if(!m_sceneCameras[mode].initialized)
        {
            auto camera=m_sceneCameras[m_sceneView];camera.initialized=true;
            if(mode){camera.orthoX=mode==3?-camera.focusZ:camera.focusX;camera.orthoY=mode>=2?-camera.focusY:camera.focusZ;camera.orthoScale=14.f;}
            m_sceneCameras[mode]=camera;
        }
        const auto& camera=m_sceneCameras[mode];m_sceneView=mode;m_placement3D=mode==0;
        m_placementYaw=camera.yaw;m_scenePitch=camera.pitch;m_placementDistance=camera.distance;m_sceneFocusX=camera.focusX;m_sceneFocusY=camera.focusY;m_sceneFocusZ=camera.focusZ;m_sceneOrthoScale=camera.orthoScale;m_sceneOrthoX=camera.orthoX;m_sceneOrthoY=camera.orthoY;
    }
    void BlueprintWorkspace::setSceneView(unsigned mode)
    {
        storeSceneCamera();restoreSceneCamera(std::min(mode,3u));m_placement3D=m_sceneView==0;m_sceneViewMenu=false;m_sceneOrbit=m_scenePan=false;m_placementReady=false;
        const char* names[]={"Perspective","Top","Front","Right"};m_status=std::string("Viewport: ")+names[m_sceneView];
        NX_INFO("Blueprint Studio: scene viewport %s",names[m_sceneView]);
    }
    bool BlueprintWorkspace::sceneWorldPoint(float x,float y,float depth,float* values) const
    {
        if(m_visualWorkspace&&!m_placement3D)
        {
            const auto layout=sceneLayout();
            const float u=(x-(layout.left+layout.right)*0.5f)/m_sceneOrthoScale+m_sceneOrthoX;
            const float v=(y-(layout.top+layout.bottom)*0.5f)/m_sceneOrthoScale+m_sceneOrthoY;
            if(m_sceneView==2){values[0]=u;values[1]=-v;values[2]=depth;}
            else if(m_sceneView==3){values[0]=depth;values[1]=-v;values[2]=-u;}
            else {values[0]=u;values[1]=depth;values[2]=v;}
            return std::isfinite(u)&&std::isfinite(v)&&std::abs(u)<=100000.f&&std::abs(v)<=100000.f;
        }
        values[1]=depth;return placementPoint(x,y,depth,values[0],values[2]);
    }
    bool BlueprintWorkspace::sceneSurfacePoint(float x,float y,float* values) const
    {
        if(!m_visualWorkspace||!m_sceneSurfaceSnap||!m_placementWorld||!m_placementReady)return false;
        auto& world=*m_placementWorld;auto& space=world.space();
        Vec3 eye=space.cameraPlace(),ray=space.rayThrough({x+modalX(),y+modalY()});
        if(!m_placement3D){float point[3]={};if(!sceneWorldPoint(x,y,200000.f,point))return false;eye=Vec3(point[0],point[1],point[2]);ray=m_sceneView==2?Vec3(0,0,-1):m_sceneView==3?Vec3(-1,0,0):Vec3(0,-1,0);}
        const auto selection=sceneSelection();float distance=m_placement3D?100000.f:400001.f;bool hit=false;Space::SurfaceTriangle triangle;
        world.eachEntity([&](u32 id,const World::Entity& e)
        {
            if(!e.shown||e.dying)return;
            u32 root=id;for(unsigned depth=0;depth<64;++depth){const auto parent=world.parentOf(root);if(!parent)break;root=parent;}
            const auto entry=std::find_if(m_placementRoots.begin(),m_placementRoots.end(),[&](const auto& item){return item.first==root;});
            if(entry!=m_placementRoots.end()&&sceneHas(selection,entry->second))return;
            if(space.pickSurface(id,eye,ray,distance,&triangle))hit=true;
        });
        if(!hit)return false;
        Vec3 point=eye+ray*distance;
        if(m_sceneSnapGeometry==1||m_sceneSnapGeometry==2)
        {
            const Vec3 vertices[]={triangle.a,triangle.b,triangle.c};float best=18.f;
            for(unsigned i=0;i<3;++i)
            {
                Vec3 candidate=vertices[i];float sx=0,sy=0;
                if(m_sceneSnapGeometry==2)
                {
                    const auto edge=vertices[(i+1)%3]-candidate;const float den=edge.dot(edge);if(den>0.000001f)candidate=candidate+edge*std::clamp((point-candidate).dot(edge)/den,0.f,1.f);
                }
                if(placementProject(candidate.x,candidate.y,candidate.z,sx,sy)){const float gap=std::hypot(sx-x,sy-y);if(gap<best){best=gap;values[0]=candidate.x;values[1]=candidate.y;values[2]=candidate.z;}}
            }
            if(best<18.f)return true;
        }
        else if(m_sceneSnapGeometry==3&&m_placementGraph!=static_cast<size_t>(-1))
        {
            auto normal=(triangle.b-triangle.a).cross(triangle.c-triangle.a).normalized();if(normal.dot(ray)>0)normal=-normal;
            const Vec3 pivot(m_sceneDragValues[0],m_sceneDragValues[1],m_sceneDragValues[2]);float support=0;bool bounded=false;
            world.eachEntity([&](u32 id,const World::Entity& e)
            {
                if(!e.shown||e.dying)return;
                u32 root=id;for(unsigned depth=0;depth<64;++depth){const auto parent=world.parentOf(root);if(!parent)break;root=parent;}
                const auto entry=std::find_if(m_placementRoots.begin(),m_placementRoots.end(),[&](const auto& item){return item.first==root;});
                if(entry==m_placementRoots.end()||!sceneHas(selection,entry->second))return;
                Vec3 low,high;if(!space.editorMeshBounds(id,low,high))return;
                const Vec3 corner(normal.x>=0?low.x:high.x,normal.y>=0?low.y:high.y,normal.z>=0?low.z:high.z);
                const float extent=(corner-pivot).dot(normal);if(!bounded||extent<support){support=extent;bounded=true;}
            });
            if(bounded)point=point-normal*support;
        }
        values[0]=point.x;values[1]=point.y;values[2]=point.z;return true;
    }
    bool BlueprintWorkspace::placementPoint(float x,float y,float height,float& wx,float& wz) const
    {
        const auto layout=sceneLayout();
        const float planCenterX=(layout.left+layout.right)*0.5f,planCenterY=(layout.top+layout.bottom)*0.5f;
        if(!m_placement3D){wx=(x-planCenterX)/planScale;wz=(y-planCenterY)/planScale;return true;}
        if(!m_placementWorld||!m_placementReady)return false;
        const auto& space=m_placementWorld->space();
        const auto ray=space.rayThrough({x+modalX(),y+modalY()}),eye=space.cameraPlace();
        if(std::abs(ray.y)<0.00001f)return false;
        const float t=(height-eye.y)/ray.y;
        if(!(t>0&&t<10000))return false;
        wx=eye.x+ray.x*t;wz=eye.z+ray.z*t;
        return std::isfinite(wx)&&std::isfinite(wz)&&std::abs(wx)<=100000&&std::abs(wz)<=100000;
    }
    bool BlueprintWorkspace::placementProject(float wx,float wy,float wz,float& x,float& y) const
    {
        const auto layout=sceneLayout();
        const float planCenterX=(layout.left+layout.right)*0.5f,planCenterY=(layout.top+layout.bottom)*0.5f;
        if(!m_placement3D){const float scale=m_visualWorkspace?m_sceneOrthoScale:planScale;const float u=m_visualWorkspace&&m_sceneView==3?-wz:wx,v=m_visualWorkspace&&m_sceneView>=2?-wy:wz;x=planCenterX+(u-(m_visualWorkspace?m_sceneOrthoX:0.f))*scale;y=planCenterY+(v-(m_visualWorkspace?m_sceneOrthoY:0.f))*scale;return true;}
        if(!m_placementReady||!m_placementWorld)return false;
        Vec2 p;if(!m_placementWorld->space().toScreen({wx,wy,wz},p))return false;
        x=p.x-modalX();y=p.y-modalY();return std::isfinite(x)&&std::isfinite(y);
    }
    bool BlueprintWorkspace::gizmoAxis(float wx,float wy,float wz,unsigned axis,float& x,float& y,float& dx,float& dy)const
    {
        float endX=0,endY=0;
        auto direction=sceneAxisVector(axis);
        if(m_sceneLocalAxes&&m_visualWorkspace)for(const auto& marker:actorMarkers(m_document,assetScreen()))if(marker.id==m_placementSelectedId){direction=sceneActorTurn(m_document,marker,assetScreen()).rotate(direction);break;}
        if(!placementProject(wx,wy,wz,x,y)||!placementProject(wx+direction.x,wy+direction.y,wz+direction.z,endX,endY))return false;
        dx=endX-x;dy=endY-y;
        return dx*dx+dy*dy>0.25f;
    }
    bool BlueprintWorkspace::sceneRingBasis(float wx,float wy,float wz,unsigned axis,float& ox,float& oy,float& ax,float& ay,float& bx,float& by)const
    {
        float dummyX=0,dummyY=0;
        if(!gizmoAxis(wx,wy,wz,(axis+1)%3,ox,oy,ax,ay)||!gizmoAxis(wx,wy,wz,(axis+2)%3,dummyX,dummyY,bx,by))return false;
        const float extent=std::max(std::hypot(ax,ay),std::hypot(bx,by));
        if(extent<0.5f)return false;
        const float factor=56.f/extent;ax*=factor;ay*=factor;bx*=factor;by*=factor;
        return true;
    }
    bool BlueprintWorkspace::sceneRingAngle(float x,float y,float& angle)const
    {
        const float det=m_sceneRingAX*m_sceneRingBY-m_sceneRingAY*m_sceneRingBX;
        if(std::abs(det)<100.f)return false;
        const float px=x-m_sceneRingCenterX,py=y-m_sceneRingCenterY;
        const float a=(px*m_sceneRingBY-py*m_sceneRingBX)/det,b=(m_sceneRingAX*py-m_sceneRingAY*px)/det;
        if(a*a+b*b<0.01f)return false;
        angle=std::atan2(b,a);return true;
    }
    void BlueprintWorkspace::beginSceneTransform(double now)
    {
        m_sceneDragAt=now;m_sceneDragLastX=m_placementStartX;m_sceneDragLastY=m_placementStartY;m_sceneDragAccum=0;m_sceneAngleDelta=m_scenePreviewAngle=0;
        for(unsigned i=0;i<3;++i)m_sceneDragValues[i]=m_gizmoInitial[i];
        m_sceneDragPreview=false;m_sceneSnapTarget.clear();
        m_sceneRotateTracking=m_gizmoAxis>=0&&m_gizmoMode==1&&sceneRingAngle(m_placementStartX,m_placementStartY,m_sceneRotateLast);
    }
    void BlueprintWorkspace::previewSceneTransform(float x,float y,double now,bool coarse)
    {
        const auto markers=actorMarkers(m_document,assetScreen());
        const auto selected=std::find_if(markers.begin(),markers.end(),[&](const ActorMarker& item){return item.graph==m_placementGraph&&item.node==m_placementNode;});
        if(selected==markers.end()||sceneLocked(selected->id)||sceneHidden(selected->id))return;
        const unsigned mode=m_gizmoAxis<0?0:m_gizmoMode;
        if(sceneInstanceWired(m_document,*selected,mode))return;
        const auto selection=m_visualWorkspace?sceneSelection():std::vector<std::string>{selected->id};
        for(const auto& member:markers)if(sceneHas(selection,member.id)&&(sceneLocked(member.id)||sceneHidden(member.id)||sceneInstanceWired(m_document,member,mode)))return;
        const bool group=sceneGroupTransform(mode);
        float values[3]={m_gizmoInitial[0],m_gizmoInitial[1],m_gizmoInitial[2]};
        const float step=coarse||(m_visualWorkspace&&m_sceneContinuousSnap)||(!m_visualWorkspace&&!m_placement3D&&m_gizmoAxis<0)?sceneSnapSteps[mode][m_sceneSnap[mode]]:0.f;
        const float dt=static_cast<float>(std::clamp(now-m_sceneDragAt,0.008,0.1));
        const float motionX=x-m_sceneDragLastX,motionY=y-m_sceneDragLastY;
        const float speed=std::hypot(motionX,motionY)/dt;
        // Bounded velocity-dependent gain; stationary pointer adds nothing.
        const float gain=0.45f+1.55f*std::clamp((speed-75.f)/850.f,0.f,1.f);
        m_sceneDragAt=now;m_sceneDragLastX=x;m_sceneDragLastY=y;
        if(m_gizmoAxis>=0)
        {
            const auto axis=static_cast<unsigned>(m_gizmoAxis);
            const float denom=m_gizmoDx*m_gizmoDx+m_gizmoDy*m_gizmoDy;
            if(denom<0.0001f)return;
            float delta=(motionX*m_gizmoDx+motionY*m_gizmoDy)/denom;
            if(mode==1&&m_sceneRotateTracking)
            {
                float angle=0;delta=0;
                if(sceneRingAngle(x,y,angle)){delta=std::remainder(angle-m_sceneRotateLast,6.28318530718f)*57.2957795131f;m_sceneRotateLast=angle;}
            }
            if(mode==2)delta*=0.25f;
            m_sceneDragAccum+=delta*gain;
            const float amount=sceneSnapValue(m_sceneDragAccum,step);
            if(m_sceneLocalAxes&&m_visualWorkspace&&mode==0)
            {
                const auto direction=sceneActorTurn(m_document,*selected,assetScreen()).rotate(sceneAxisVector(axis));
                values[0]+=direction.x*amount;values[1]+=direction.y*amount;values[2]+=direction.z*amount;
            }
            else if(m_sceneLocalAxes&&m_visualWorkspace&&mode==1)
            {
                m_sceneAngleDelta=amount;const auto turn=(sceneActorTurn(m_document,*selected,assetScreen())*Quat::axisAngle(sceneAxisVector(axis),amount*0.01745329252f)).angles();values[0]=turn.x;values[1]=turn.y;values[2]=turn.z;
            }
            else values[axis]+=amount;
        }
        else
        {
            const unsigned depthAxis=m_visualWorkspace&&!m_placement3D?(m_sceneView==2?2u:m_sceneView==3?0u:1u):1u;
            if(!sceneSurfacePoint(x,y,values))
            {
                if(!sceneWorldPoint(x,y,m_gizmoInitial[depthAxis],values))return;
                const float offsets[]={m_placementGrabWorldX,m_sceneGrabY,m_placementGrabWorldZ};
                for(unsigned axis=0;axis<3;++axis)if(axis!=depthAxis)values[axis]=sceneSnapValue(values[axis]+offsets[axis],step);
            }
        }
        m_sceneSnapTarget.clear();
        bool geometricSnap=false;
        if(mode==0&&m_gizmoAxis>=0&&m_visualWorkspace&&m_sceneSurfaceSnap)
        {
            float hit[3]={};
            if(sceneSurfacePoint(x,y,hit))
            {
                Vec3 direction=sceneAxisVector(static_cast<unsigned>(m_gizmoAxis));
                if(m_sceneLocalAxes)direction=sceneActorTurn(m_document,*selected,assetScreen()).rotate(direction);
                const Vec3 origin(m_gizmoInitial[0],m_gizmoInitial[1],m_gizmoInitial[2]);
                const auto point=origin+direction*(Vec3(hit[0],hit[1],hit[2])-origin).dot(direction);
                values[0]=point.x;values[1]=point.y;values[2]=point.z;geometricSnap=true;
            }
        }
        if(mode==0&&m_sceneActorSnap&&!geometricSnap&&!(m_sceneLocalAxes&&m_gizmoAxis>=0)&&!(m_sceneSurfaceSnap&&m_gizmoAxis<0))
        {
            // Align selected pivot coordinates to nearby authored actor pivots.
            // Screen-space tolerance keeps this stable while zooming.
            float best=10.f;unsigned bestAxis=0;float bestValue=0;
            for(const auto& other:markers)if(!sceneHas(selection,other.id)&&!sceneHidden(other.id))
            {
                const float target[]={other.x,other.y,other.z};
                for(unsigned axis=0;axis<3;++axis)
                {
                    if(m_gizmoAxis>=0?axis!=static_cast<unsigned>(m_gizmoAxis):axis==(m_visualWorkspace&&!m_placement3D?(m_sceneView==2?2u:m_sceneView==3?0u:1u):1u))continue;
                    float ox=0,oy=0,dx=0,dy=0;
                    if(!gizmoAxis(values[0],values[1],values[2],axis,ox,oy,dx,dy))continue;
                    const float gap=std::abs(target[axis]-values[axis])*std::hypot(dx,dy);
                    if(gap<best){best=gap;bestAxis=axis;bestValue=target[axis];m_sceneSnapTarget=other.id;}
                }
            }
            if(!m_sceneSnapTarget.empty())values[bestAxis]=bestValue;
        }
        for(unsigned i=0;i<3;++i)values[i]=std::clamp(values[i],mode==2?0.01f:-100000.f,100000.f);
        if(!std::isfinite(values[0])||!std::isfinite(values[1])||!std::isfinite(values[2]))return;
        if(!m_sceneDragPreview&&std::hypot(x-m_placementStartX,y-m_placementStartY)<1.f)return;
        if(m_sceneDragPreview&&values[0]==m_sceneDragValues[0]&&values[1]==m_sceneDragValues[1]&&values[2]==m_sceneDragValues[2])return;
        if(m_placementWorld&&m_placementReady)
        {
            auto& space=m_placementWorld->space();
            for(const auto& member:markers)if(sceneHas(selection,member.id))
            {
                const auto root=std::find_if(m_placementRoots.begin(),m_placementRoots.end(),[&](const auto& item){return item.second==member.id;});
                if(root==m_placementRoots.end())continue;
                if(auto* spatial=space.getSpatial(root->first))
                {
                    if(mode==0)spatial->place=spatial->place+Vec3(values[0]-m_sceneDragValues[0],values[1]-m_sceneDragValues[1],values[2]-m_sceneDragValues[2]);
                    else
                    {
                        if(group){const Vec3 originalPlace(member.x,member.y,member.z);const auto nextPlace=sceneGroupPosition(originalPlace,mode,values);const float angle=m_sceneAngleDelta;m_sceneAngleDelta=m_scenePreviewAngle;const auto oldPlace=sceneGroupPosition(originalPlace,mode,m_sceneDragValues);m_sceneAngleDelta=angle;spatial->place=spatial->place+nextPlace-oldPlace;}
                        const auto original=sceneInstanceValues(m_document,member,assetScreen(),mode);
                        float next[3]={};
                        for(unsigned k=0;k<3;++k){const float initial=std::strtof(original[k].c_str(),nullptr);next[k]=mode==2?initial*values[k]/std::max(0.01f,m_gizmoInitial[k]):initial+values[k]-m_gizmoInitial[k];}
                        if(mode==1){if(group)spatial->turn=sceneGroupRotation(values)*sceneActorTurn(m_document,member,assetScreen());else if(m_sceneLocalAxes&&m_visualWorkspace&&m_gizmoAxis>=0)spatial->turn=sceneActorTurn(m_document,member,assetScreen())*Quat::axisAngle(sceneAxisVector(static_cast<unsigned>(m_gizmoAxis)),m_sceneAngleDelta*0.01745329252f);else spatial->turn=Quat::fromAngles(Vec3(next[0],next[1],next[2]));}
                        else spatial->size=Vec3(next[0],next[1],next[2]);
                    }
                }
            }
            m_placementWorld->eachEntity([&](u32 entity,const World::Entity&){space.transform(entity&0xffffu);});
            if(!m_sceneDragPreview)NX_INFO("Blueprint Studio: scene transform live preview mode %u",mode);
        }
        for(unsigned i=0;i<3;++i)m_sceneDragValues[i]=values[i];
        m_scenePreviewAngle=m_sceneAngleDelta;m_sceneDragPreview=true;
    }
    void BlueprintWorkspace::updateVisualPlacement(Services& s,float x,float y,bool left,bool click)
    {
        const auto layout=sceneLayout();
        const float planLeft=layout.left,planTop=layout.top,planRight=layout.right,planBottom=layout.bottom;
        m_placementX=x;m_placementY=y;
        if(m_placementDragging)
        {
            if(m_document.revision()!=m_placementDragRevision){cancelVisualPlacement();m_status="Placement cancelled: document changed.";return;}
            const bool insideDrag=in(x,y,planLeft,planTop,planRight,planBottom);
            if(m_placementGraph!=static_cast<size_t>(-1)&&insideDrag)previewSceneTransform(x,y,s.platform->seconds(),s.input->raw().keys[static_cast<size_t>(Key::Shift)]);
            if(left)return;
            if(m_placementGraph!=static_cast<size_t>(-1)&&!m_sceneDragPreview){cancelVisualPlacement();return;}
            if(insideDrag)
            {
                bool ok=false;
                if(m_placementGraph!=static_cast<size_t>(-1))
                {
                    const auto markers=actorMarkers(m_document,assetScreen());
                    for(const auto& marker:markers)if(marker.graph==m_placementGraph&&marker.node==m_placementNode)
                    {
                        const unsigned mode=m_gizmoAxis<0?0:m_gizmoMode;
                        bool changed=false;for(unsigned i=0;i<3;++i)changed|=std::abs(m_sceneDragValues[i]-m_gizmoInitial[i])>0.0001f;
                        if(changed)
                        {
                            ok=applySceneProperty(assetScreen(),marker.id,mode,-1,"",true);
                            if(ok)NX_INFO("Blueprint Studio: scene transform committed mode %u",mode);
                            else NX_WARN("Blueprint Studio: scene transform rejected: %s",m_status.c_str());
                        }
                        else NX_INFO("Blueprint Studio: scene transform unchanged");
                        break;
                    }
                }
                else
                {
                    const float height=m_placement3D||m_visualWorkspace?m_placementHeight:0;float point[3]={};
                    const bool surfaceHit=sceneSurfacePoint(x,y,point);
                    if(surfaceHit||sceneWorldPoint(x,y,height,point))
                    {
                        const float step=sceneSnapSteps[0][m_sceneSnap[0]];
                        const unsigned depthAxis=m_visualWorkspace&&!m_placement3D?(m_sceneView==2?2u:m_sceneView==3?0u:1u):1u;
                        for(unsigned i=0;!surfaceHit&&i<3;++i)if(i!=depthAxis)point[i]=sceneSnapValue(point[i],step);
                        const auto place=std::to_string(point[0])+","+std::to_string(point[1])+","+std::to_string(point[2]);
                        if(m_placementPrimitive.empty())ok=m_document.placeVisualActor(assetScreen(),m_placementAsset,place,m_status);
                        else ok=m_document.createPlacedPrimitive(assetScreen(),m_placementPrimitive,place,m_visualSelection,m_status);
                        if(ok&&m_visualWorkspace){const auto markers=actorMarkers(m_document,assetScreen());if(!markers.empty()){selectSceneActor(markers.back().id,markers.back().asset,false);}NX_INFO("Blueprint Studio: scene palette placement committed");}
                    }
                    else m_status="No forward intersection with placement plane.";
                }
                if(ok){rebuildPins();filterCatalogue();m_diagnostic={};m_status="Linked placement updated. Ctrl+Z undoes it.";}
            }
            else m_status="Placement cancelled.";
            cancelVisualPlacement();return;
        }
        const float pointerX=x,pointerY=y;
        const bool inside=in(x,y,planLeft,planTop,planRight,planBottom);
        const auto& raw=s.input->raw();
        const bool orbit=m_placement3D&&raw.mouseButtons[1],pan=(m_placement3D||m_visualWorkspace)&&(raw.mouseButtons[2]||(!m_placement3D&&raw.mouseButtons[1]));
        if(!orbit&&m_sceneOrbit){m_sceneOrbit=false;NX_INFO("Blueprint Studio: scene orbit completed");}
        if(!pan&&m_scenePan){m_scenePan=false;NX_INFO("Blueprint Studio: scene pan completed");}
        if(m_placement3D&&(m_sceneOrbit||m_scenePan||inside))
        {
            const auto held=[&](Key key){return raw.keys[static_cast<size_t>(key)];};
            const float forward=static_cast<float>(held(Key::W))-static_cast<float>(held(Key::S));
            const float side=static_cast<float>(held(Key::D))-static_cast<float>(held(Key::A));
            const double now=s.platform->seconds();
            const bool navigating=!s.input->typing()&&!held(Key::Control)&&!held(Key::Alt)&&(forward!=0||side!=0);
            const float dt=m_sceneCameraMoving?static_cast<float>(std::clamp(now-m_sceneCameraAt,0.0,0.05)):0.f;
            m_sceneCameraAt=now;
            const bool adjustFlightSpeed=navigating||(m_visualWorkspace&&orbit&&!s.input->typing()&&!held(Key::Control)&&!held(Key::Alt));
            if(adjustFlightSpeed)
            {
                const float flightWheel=s.input->wheel();
                if(flightWheel!=0)
                {
                    m_sceneFlightSpeed=std::clamp(m_sceneFlightSpeed*std::pow(1.25f,std::clamp(flightWheel,-8.f,8.f)),0.1f,2000.f);
                    m_status="Camera speed: "+sceneNumber(m_sceneFlightSpeed)+" units/s";saveLayout(s);
                    NX_INFO("Blueprint Studio: scene flight speed %.3f",static_cast<double>(m_sceneFlightSpeed));
                }
            }
            if(navigating)
            {
                const float units=m_sceneFlightSpeed*dt*(held(Key::Shift)?3.f:1.f)/std::max(1.f,std::hypot(forward,side));
                const float horizontal=std::cos(m_scenePitch);
                m_sceneFocusX=std::clamp(m_sceneFocusX+units*(side*std::cos(m_placementYaw)-forward*std::sin(m_placementYaw)*horizontal),-100000.f,100000.f);
                m_sceneFocusY=std::clamp(m_sceneFocusY-units*forward*std::sin(m_scenePitch),-100000.f,100000.f);
                m_sceneFocusZ=std::clamp(m_sceneFocusZ+units*(-side*std::sin(m_placementYaw)-forward*std::cos(m_placementYaw)*horizontal),-100000.f,100000.f);
                m_placementReady=false;
                if(!m_sceneCameraMoving)NX_INFO("Blueprint Studio: scene keyboard navigation Y %.6f",static_cast<double>(m_sceneFocusY));
            }
            else if(m_sceneCameraMoving)NX_INFO("Blueprint Studio: scene keyboard stop Y %.6f",static_cast<double>(m_sceneFocusY));
            m_sceneCameraMoving=navigating;
            if(orbit||pan)
            {
                if(m_sceneOrbit||m_scenePan)
                {
                    const float dx=x-m_scenePointerX,dy=y-m_scenePointerY;
                    if(orbit){const auto offset=[&](){return Vec3(std::sin(m_placementYaw)*std::cos(m_scenePitch),std::sin(m_scenePitch),std::cos(m_placementYaw)*std::cos(m_scenePitch))*m_placementDistance;};const auto before=offset();m_placementYaw+=(m_sceneInvertYaw?-1.f:1.f)*dx*0.008f;m_scenePitch=std::clamp(m_scenePitch+(m_sceneInvertPitch?-1.f:1.f)*dy*0.008f,-1.45f,1.45f);if(m_sceneFreeLook&&m_visualWorkspace){const auto change=before-offset();m_sceneFocusX+=change.x;m_sceneFocusY+=change.y;m_sceneFocusZ+=change.z;}}
                    else
                    {
                        const float units=m_placementDistance/std::max(1.f,planBottom-planTop);
                        m_sceneFocusX=std::clamp(m_sceneFocusX+(-dx*std::cos(m_placementYaw)-dy*std::sin(m_placementYaw))*units,-100000.f,100000.f);
                        m_sceneFocusZ=std::clamp(m_sceneFocusZ+(dx*std::sin(m_placementYaw)-dy*std::cos(m_placementYaw))*units,-100000.f,100000.f);
                    }
                }
                m_sceneOrbit=orbit;m_scenePan=pan;m_scenePointerX=x;m_scenePointerY=y;m_placementReady=false;return;
            }
            const float wheel=s.input->wheel();
            if(inside&&wheel!=0&&!navigating){const float factor=std::pow(0.88f,std::clamp(wheel,-8.f,8.f));if(m_visualWorkspace&&m_sceneFreeLook){const Vec3 backward(std::sin(m_placementYaw)*std::cos(m_scenePitch),std::sin(m_scenePitch),std::cos(m_placementYaw)*std::cos(m_scenePitch));const Vec3 focus(m_sceneFocusX,m_sceneFocusY,m_sceneFocusZ),eye=focus+backward*m_placementDistance;Vec3 direction=-backward*std::max(2.f,m_sceneFlightSpeed*0.75f);for(const auto& marker:actorMarkers(m_document,assetScreen()))if(marker.id==m_placementSelectedId){direction=Vec3(marker.x,marker.y,marker.z)-eye;break;}const auto delta=direction*(1.f-factor);m_sceneFocusX+=delta.x;m_sceneFocusY+=delta.y;m_sceneFocusZ+=delta.z;}else m_placementDistance=std::clamp(m_placementDistance*factor,2.f,10000.f);m_placementReady=false;NX_INFO("Blueprint Studio: scene wheel zoom");return;}
        }
        if(m_visualWorkspace&&!m_placement3D&&(inside||m_scenePan))
        {
            const bool panning=raw.mouseButtons[2]||raw.mouseButtons[1];
            if(panning){if(m_scenePan){m_sceneOrthoX-=(x-m_scenePointerX)/m_sceneOrthoScale;m_sceneOrthoY-=(y-m_scenePointerY)/m_sceneOrthoScale;}m_scenePointerX=x;m_scenePointerY=y;m_scenePan=true;return;}
            const float wheel=s.input->wheel();if(wheel!=0){m_sceneOrthoScale=std::clamp(m_sceneOrthoScale*std::pow(1.2f,std::clamp(wheel,-8.f,8.f)),0.1f,200.f);return;}
        }
        if(!inside&&!m_sceneOrbit&&!m_scenePan)m_sceneCameraMoving=false;
        if(m_visualWorkspace){x=-10000;y=-10000;}
        else if(layout.wide)
        {
            if(in(x,y,280+layout.sideDx,156+layout.sideDy,610+layout.sideDx,590+layout.sideDy))
            {x-=layout.sideDx;y-=layout.sideDy;}
            else if(in(x,y,630+layout.toolsDx,208+layout.toolsDy,1000+layout.toolsDx,241+layout.toolsDy))
            {x-=layout.toolsDx;y-=layout.toolsDy;}
            else if(in(x,y,630+layout.toolsDx,551+layout.bottomDy,1000+layout.toolsDx,598+layout.bottomDy))
            {x-=layout.toolsDx;y-=layout.bottomDy;}
            else {x=-10000;y=-10000;}
        }
        const auto owner=assetScreen();
        if(m_placementSelectedOwner!=owner){m_placementSelectedId.clear();m_placementSelectedOwner=owner;m_placementFirst=0;m_outlinerQuery.clear();}
        const auto listed=actorMarkers(m_document,owner);
        auto filtered=listed;std::erase_if(filtered,[&](const ActorMarker& item){return !outlinerMatch(item.label,item.id,item.asset,m_outlinerQuery);});
        if(m_placementFirst>=filtered.size())m_placementFirst=0;
        if(m_placementOutliner&&in(x,y,280,234,610,486))
        {
            if(s.input->wheel()<0&&m_placementFirst+7<filtered.size())++m_placementFirst;
            if(s.input->wheel()>0&&m_placementFirst)--m_placementFirst;
        }
        if(!m_placementOutliner&&in(x,y,280,198,610,522))
        {
            const auto count=m_document.visualAssets().size();
            if(s.input->wheel()<0&&m_visualFirst+9<count)++m_visualFirst;
            if(s.input->wheel()>0&&m_visualFirst)--m_visualFirst;
        }
        if(!click)return;
        if(in(x,y,280,156,610,189)){m_placementOutliner=x>=449;return;}
        if(m_placementOutliner&&in(x,y,280,198,610,231))
        {
            if(x>=550){m_outlinerQuery.clear();m_placementFirst=0;return;}
            m_visualText=m_outlinerQuery;m_visualProperty="FILTER WORLD OUTLINER";m_visualInput=11;s.input->setTyping(true);return;
        }
        if(m_placementOutliner&&in(x,y,280,234,610,486))
        {
            const size_t index=m_placementFirst+static_cast<size_t>((y-234)/36);
            if(index<filtered.size()){const auto& marker=filtered[index];m_placementSelectedId=marker.id;m_visualSelection=marker.asset;m_status="Instance selected.";}
            return;
        }
        if(m_placementOutliner&&in(x,y,280,490,610,560))
        {
            const auto it=std::find_if(listed.begin(),listed.end(),[&](const ActorMarker& marker){return marker.id==m_placementSelectedId;});
            if(it==listed.end()){m_status="Select an instance in the outliner.";return;}
            const char* pins[]={"place","rotationOverride","sizeOverride","instanceName"};
            const unsigned index=(y>=526?2u:0u)+(x>=449?1u:0u);
            m_visualProperty=pins[index];m_visualText.clear();
            const auto& node=m_document.graphs[it->graph].nodes[it->node];
            for(const auto& value:node.values)if(value.pin==m_visualProperty)m_visualText=value.value;
            if(index==0&&m_visualText.empty())m_visualText="0,0,0";
            m_visualInput=10;s.input->setTyping(true);m_status=index==0?"Enter world X,Y,Z.":"Enter instance override; blank inherits class default.";return;
        }
        if(in(x,y,825,208,1000,241)){m_placement3D=!m_placement3D;releasePlacementPreview();if(m_placement3D)frameScenePlacement();return;}
        if(in(x,y,630,208,825,241)){m_visualPlacement=false;releasePlacementPreview();return;}
        if(m_placement3D&&in(x,y,630,551,1000,573))
        {
            const unsigned button=static_cast<unsigned>((x-630)/74);
            if(button==0)m_placementYaw-=0.35f;else if(button==1)m_placementYaw+=0.35f;
            else if(button==2)m_placementDistance=std::max(2.f,m_placementDistance*0.8f);
            else if(button==3)m_placementDistance=std::min(10000.f,m_placementDistance*1.25f);
            else frameScenePlacement();
            m_placementReady=false;return;
        }
        if(m_placement3D&&in(x,y,630,575,1000,598))
        {
            if(x<740)m_placementHeight=std::max(-100.f,m_placementHeight-1);
            else if(x>890)m_placementHeight=std::min(100.f,m_placementHeight+1);
            else m_gizmoMode=(m_gizmoMode+1)%3;
            return;
        }
        const auto& assets=m_document.visualAssets();
        if(!m_placementOutliner&&in(x,y,280,198,610,522))
        {
            const size_t row=m_visualFirst+static_cast<size_t>((y-198)/36);
            if(row<assets.size()&&assets[row].kind=="actor")
            {
                m_visualSelection=assets[row].id;m_placementAsset=assets[row].id;
                m_placementDragging=true;m_placementDragRevision=m_document.revision();m_status="Drag actor to the viewport; release to place.";
            }
            return;
        }
        x=pointerX;y=pointerY;
        if(!in(x,y,planLeft,planTop,planRight,planBottom))return;
        if((m_placement3D||m_visualWorkspace)&&!m_placementSelectedId.empty())for(const auto& marker:listed)if(marker.id==m_placementSelectedId&&!sceneLocked(marker.id)&&!sceneHidden(marker.id))
        {
            const Vec3 pivot=m_visualWorkspace&&m_sceneSharedPivot&&m_gizmoMode>0&&sceneSelection().size()>1?sceneGroupPivot():Vec3(marker.x,marker.y,marker.z);
            int hit=-1;float best=9.f,hitDx=0,hitDy=0;
            for(unsigned axis=0;axis<3;++axis)
            {
                float ox=0,oy=0,dx=0,dy=0;
                if(m_gizmoMode==1)
                {
                    float ax=0,ay=0,bx=0,by=0;
                    if(!sceneRingBasis(pivot.x,pivot.y,pivot.z,axis,ox,oy,ax,ay,bx,by))continue;
                    for(unsigned n=0;n<64;++n)
                    {
                        const float t=6.28318530718f*static_cast<float>(n)/64.f,u=6.28318530718f*static_cast<float>(n+1)/64.f;
                        const float gap=sceneSegmentDistance(x,y,ox+ax*std::cos(t)+bx*std::sin(t),oy+ay*std::cos(t)+by*std::sin(t),ox+ax*std::cos(u)+bx*std::sin(u),oy+ay*std::cos(u)+by*std::sin(u));
                        const float mid=(t+u)*0.5f;
                        dx=(-ax*std::sin(mid)+bx*std::cos(mid))*0.01745329252f;dy=(-ay*std::sin(mid)+by*std::cos(mid))*0.01745329252f;
                        if(gap<best&&dx*dx+dy*dy>0.0001f){best=gap;hit=static_cast<int>(axis);hitDx=dx;hitDy=dy;m_sceneRingCenterX=ox;m_sceneRingCenterY=oy;m_sceneRingAX=ax;m_sceneRingAY=ay;m_sceneRingBX=bx;m_sceneRingBY=by;}
                    }
                }
                else
                {
                    if(!gizmoAxis(pivot.x,pivot.y,pivot.z,axis,ox,oy,dx,dy))continue;
                    const float len=std::hypot(dx,dy),ex=ox+56*dx/len,ey=oy+56*dy/len;
                    const float gap=sceneSegmentDistance(x,y,ox+14*dx/len,oy+14*dy/len,ex,ey);
                    if(gap<best){best=gap;hit=static_cast<int>(axis);hitDx=dx;hitDy=dy;}
                }
            }
            if(hit>=0)
            {
                m_gizmoInitial[0]=marker.x;m_gizmoInitial[1]=marker.y;m_gizmoInitial[2]=marker.z;
                if(m_gizmoMode)
                {
                    std::string json;JsonTree tree;
                    if(!m_document.visualActorInstance(marker.asset,owner,m_document.graphs[marker.graph].nodes[marker.node].values,json,m_status)||!tree.parse(json.data(),json.size()))return;
                    const auto value=tree.root()["entities"][0u][m_gizmoMode==1?"angles":"size"];
                    const float fallback=m_gizmoMode==2?1.f:0.f;
                    for(u32 i=0;i<3;++i)m_gizmoInitial[i]=value.isArray()?value[i].number(fallback):value.isNumber()?(m_gizmoMode==1?(i==1?value.number():0.f):value.number()):fallback;
                }
                m_gizmoAxis=hit;m_gizmoDx=hitDx;m_gizmoDy=hitDy;
                m_placementGraph=marker.graph;m_placementNode=marker.node;m_placementAsset=marker.asset;
                m_placementStartX=x;m_placementStartY=y;m_placementDragRevision=m_document.revision();m_placementDragging=true;
                beginSceneTransform(s.platform->seconds());m_status="Drag to transform live; Shift snaps, Escape cancels.";return;
            }
            break;
        }
        const bool extendScene=m_visualWorkspace&&(raw.keys[static_cast<size_t>(Key::Control)]||raw.keys[static_cast<size_t>(Key::Shift)]);
        const auto previousSelection=sceneSelection();
        if(!extendScene&&!m_visualWorkspace){m_placementSelectedId.clear();m_sceneMulti.clear();}
        const auto& markers=listed;
        std::string surface;
        if((m_placement3D||m_visualWorkspace)&&m_placementWorld&&m_placementReady)
        {
            auto& world=*m_placementWorld;auto& space=world.space();
            Vec3 eye=space.cameraPlace(),ray=space.rayThrough({x+modalX(),y+modalY()});
            if(!m_placement3D){float point[3]={};if(!sceneWorldPoint(x,y,200000.f,point))return;eye=Vec3(point[0],point[1],point[2]);ray=m_sceneView==2?Vec3(0,0,-1):m_sceneView==3?Vec3(-1,0,0):Vec3(0,-1,0);}
            float distance=m_placement3D?100000.f:400001.f;
            world.eachEntity([&](u32 id,const World::Entity& e)
            {
                if(!e.shown||e.dying)return;
                u32 root=id;
                for(unsigned depth=0;depth<64;++depth)
                {
                    const auto parent=world.parentOf(root);if(!parent)break;root=parent;
                }
                const auto entry=std::find_if(m_placementRoots.begin(),m_placementRoots.end(),[&](const auto& item){return item.first==root;});
                if(entry!=m_placementRoots.end()&&space.pickSurface(id,eye,ray,distance))surface=entry->second;
            });
        }
        for(auto it=markers.rbegin();it!=markers.rend();++it)
        {
            if(sceneHidden(it->id))continue;
            float mx=0,my=0;
            const bool markerHit=placementProject(it->x,it->y,it->z,mx,my)&&std::abs(x-mx)<=10&&std::abs(y-my)<=10;
            if(!surface.empty()?surface==it->id:markerHit)
            {
                if(m_visualWorkspace){if(!extendScene&&sceneHas(previousSelection,it->id)){m_sceneMulti=previousSelection;m_placementSelectedId=it->id;m_visualSelection=it->asset;}else selectSceneActor(it->id,it->asset,extendScene);if(extendScene||sceneLocked(it->id))return;}
                m_placementSelectedId=it->id;m_visualSelection=it->asset;m_placementSelectedOwner=owner;
                m_status="Actor selected. Use a gizmo handle to transform.";NX_INFO("Blueprint Studio: scene actor selected without transform");return;

            }
        }
        if(m_visualWorkspace&&!extendScene){m_placementSelectedId.clear();m_sceneMulti.clear();}
    }
    void BlueprintWorkspace::drawVisualPlacement(Canvas& c)
    {
        const auto layout=sceneLayout();
        const float planLeft=layout.left,planTop=layout.top,planRight=layout.right,planBottom=layout.bottom;
        const float planCenterX=(planLeft+planRight)*0.5f,planCenterY=(planTop+planBottom)*0.5f;
        if(!m_visualWorkspace){c.push();c.translate(layout.toolsDx,layout.toolsDy);
        c.roundRect(630,208,190,33,4,studioAction);
        c.text(*m_font,"Back",725,215,text,Align::Center);
        c.roundRect(825,208,175,33,4,studioAction);
        c.text(*m_font,m_placement3D?"Plan view":"3D viewport",912,215,text,Align::Center);
        c.pop();}
        c.rect(planLeft,planTop,planRight-planLeft,planBottom-planTop,{0.07f,0.10f,0.15f,1});
        if((m_placement3D||m_visualWorkspace)&&m_placementWorld)
        {
            auto& space=m_placementWorld->space();
            const float d=m_placementDistance;
            const Vec3 focus(m_sceneFocusX,m_sceneFocusY,m_sceneFocusZ);
            const float horizontal=d*std::cos(m_scenePitch);
            space.setCamera(focus+Vec3(std::sin(m_placementYaw)*horizontal,d*std::sin(m_scenePitch),std::cos(m_placementYaw)*horizontal),focus,m_sceneCameraFov);
            space.m_editorOrthoHalfHeight=0;
            if(!m_placement3D)
            {
                const float reach=200000.f;const Vec3 centre=m_sceneView==2?Vec3(m_sceneOrthoX,-m_sceneOrthoY,0):m_sceneView==3?Vec3(0,-m_sceneOrthoY,-m_sceneOrthoX):Vec3(m_sceneOrthoX,0,m_sceneOrthoY);
                const Vec3 normal=m_sceneView==2?Vec3(0,0,1):m_sceneView==3?Vec3(1,0,0):Vec3(0,1,0);
                space.setCamera(centre+normal*reach,centre,55);space.setEditorOrthographic((planBottom-planTop)/(2.f*m_sceneOrthoScale),m_sceneView==1?Vec3(0,0,-1):Vec3(0,1,0));
                space.setFar(reach*2.f);
            }
            else space.setFar(std::max(400.f,d*4.f));
            space.m_editorSky=m_sceneSky&&m_placement3D;
            space.m_editorGrid=m_sceneGrid&&m_placement3D;space.m_editorGridHeight=m_placementHeight;
            space.m_editorGridX=0;space.m_editorGridZ=0;
            const auto selectedRoot=std::find_if(m_placementRoots.begin(),m_placementRoots.end(),
                [&](const auto& entry){return entry.second==m_placementSelectedId;});
            space.m_editorColliderEntity=!m_sceneSelectedCollision||selectedRoot==m_placementRoots.end()?0:selectedRoot->first;
            space.m_editorColliderChildren=true;
            drawLitPreview(space,c,planLeft+modalX(),planTop+modalY(),planRight-planLeft,planBottom-planTop,m_placement3D);
            m_placementReady=true;
        }
        c.clip(planLeft,planTop,planRight-planLeft,planBottom-planTop);
        if(!m_placement3D&&m_sceneGrid)
        {
            const float grid=std::max(10.f,m_visualWorkspace?m_sceneOrthoScale:planScale);
            const float baseX=planCenterX-(m_visualWorkspace?std::fmod(m_sceneOrthoX* m_sceneOrthoScale,grid):0.f),baseY=planCenterY-(m_visualWorkspace?std::fmod(m_sceneOrthoY*m_sceneOrthoScale,grid):0.f);
            const int lines=static_cast<int>(std::ceil(std::max(planRight-planLeft,planBottom-planTop)/(2*grid)))+2;
            const Color gridInk{0.45f,0.52f,0.60f,0.16f};
            for(int i=-lines;i<=lines;++i){c.rect(baseX+static_cast<float>(i)*grid,planTop,1,planBottom-planTop,gridInk);c.rect(planLeft,baseY+static_cast<float>(i)*grid,planRight-planLeft,1,gridInk);}
        }
        const auto authoredMarkers=actorMarkers(m_document,assetScreen());
        if(m_visualWorkspace)
        {
            const Color scriptInk{0.78f,0.56f,1.f,1.f};
            for(const auto& site:studioScriptObjects(m_document,assetScreen()))if(site.marker)
            {
                float sx=0,sy=0;
                if(!placementProject(site.xyz[0],site.xyz[1],site.xyz[2],sx,sy)||!in(sx,sy,planLeft,planTop,planRight,planBottom))continue;
                c.roundLine(sx-7,sy-7,14,14,3,2,scriptInk);
                c.text(*m_font,"Script site",sx+10,sy-8,scriptInk);
            }
        }
        const auto& target=m_document.target();
        const auto sceneBudget=std::to_string(authoredMarkers.size())+" authored placements | "+(target.xbox()?std::to_string(target.ram)+" MiB unified RAM":"Target selected")+" | actual runtime fit unknown";
        if(!m_visualWorkspace)
        {
            c.rect(planLeft,planBottom-20,planRight-planLeft,20,{0.11f,0.15f,0.20f,0.92f});c.clip(planLeft+6,planBottom-20,std::max(1.f,planRight-planLeft-12),20);c.text(*m_font,sceneBudget.c_str(),planLeft+6,planBottom-19,muted);c.noClip();
        }
        if(m_placement3D){c.clip(planLeft+100,planTop,std::max(1.f,planRight-planLeft-100),20);c.text(*m_font,("Speed "+sceneNumber(m_sceneFlightSpeed)+" u/s").c_str(),planRight-8,planTop+1,accent,Align::Right);c.noClip();}
        for(const auto& marker:authoredMarkers)
        {
            if(sceneHidden(marker.id))continue;
            const bool moving=m_sceneDragPreview&&((m_visualWorkspace&&sceneHas(m_sceneMulti,marker.id))||(marker.graph==m_placementGraph&&marker.node==m_placementNode))&&(m_gizmoAxis<0||m_gizmoMode==0);
            Vec3 displayed(marker.x+(moving?m_sceneDragValues[0]-m_gizmoInitial[0]:0.f),marker.y+(moving?m_sceneDragValues[1]-m_gizmoInitial[1]:0.f),marker.z+(moving?m_sceneDragValues[2]-m_gizmoInitial[2]:0.f));
            if(m_sceneDragPreview&&sceneGroupTransform(m_gizmoMode)&&sceneHas(m_sceneMulti,marker.id))displayed=sceneGroupPosition(Vec3(marker.x,marker.y,marker.z),m_gizmoMode,m_sceneDragValues);
            const float wx=displayed.x,wy=displayed.y,wz=displayed.z;
            float x=0,y=0;if(!placementProject(wx,wy,wz,x,y)||!in(x,y,planLeft,planTop,planRight,planBottom))continue;
            const bool selected=(marker.id==m_placementSelectedId||sceneHas(m_sceneMulti,marker.id))&&m_placementSelectedOwner==assetScreen();
            if(selected&&m_placement3D)c.circle(x,y,4,{0.94f,0.94f,0.94f,1});
            else c.roundRect(x-8,y-8,16,16,3,selected?Color{0.95f,0.72f,0.24f,1}:Color{0.26f,0.56f,0.85f,1});
            c.text(*m_font,marker.label.c_str(),x+11,y-8,text);
            if(selected&&marker.id==m_placementSelectedId&&!sceneLocked(marker.id)&&(m_placement3D||m_visualWorkspace))
            {
                const Vec3 pivot=m_visualWorkspace&&m_sceneSharedPivot&&m_gizmoMode>0&&sceneSelection().size()>1?sceneGroupPivot():displayed;
                const Color colors[]={{0.95f,0.2f,0.2f,1},{0.2f,0.9f,0.35f,1},{0.25f,0.5f,1,1}};
                for(unsigned axis=0;axis<3;++axis)
                {
                    const Color ink=m_placementDragging&&m_gizmoAxis==static_cast<int>(axis)?Color{1,0.78f,0.18f,1}:colors[axis];
                    float ox=0,oy=0,dx=0,dy=0;
                    if(m_gizmoMode==1)
                    {
                        float ax=0,ay=0,bx=0,by=0;if(!sceneRingBasis(pivot.x,pivot.y,pivot.z,axis,ox,oy,ax,ay,bx,by))continue;
                        for(unsigned n=0;n<64;++n)
                        {
                            const float t=6.28318530718f*static_cast<float>(n)/64.f,u=6.28318530718f*static_cast<float>(n+1)/64.f;
                            c.line(ox+ax*std::cos(t)+bx*std::sin(t),oy+ay*std::cos(t)+by*std::sin(t),ox+ax*std::cos(u)+bx*std::sin(u),oy+ay*std::cos(u)+by*std::sin(u),3,ink);
                        }
                        continue;
                    }
                    if(!gizmoAxis(pivot.x,pivot.y,pivot.z,axis,ox,oy,dx,dy))continue;
                    const float len=std::hypot(dx,dy),ux=dx/len,uy=dy/len,ex=ox+56*ux,ey=oy+56*uy;
                    c.line(ox,oy,ex,ey,3,ink);
                    if(m_gizmoMode==2)c.roundRect(ex-5,ey-5,10,10,2,ink);
                    else c.triangle({ex,ey},{ex-13*ux+6*uy,ey-13*uy-6*ux},{ex-13*ux-6*uy,ey-13*uy+6*ux},ink,ink,ink);
                    c.text(*m_font,axis==0?"X":axis==1?"Y":"Z",ex+6,ey-6,text);
                }
            }
        }
        if(m_sceneDragPreview&&!m_sceneSnapTarget.empty())
        {
            for(const auto& other:authoredMarkers)if(other.id==m_sceneSnapTarget)
            {
                float ax=0,ay=0,bx=0,by=0;
                if(placementProject(m_sceneDragValues[0],m_sceneDragValues[1],m_sceneDragValues[2],ax,ay)&&placementProject(other.x,other.y,other.z,bx,by))
                {const Color guide{1,0.72f,0.2f,1};c.line(ax,ay,bx,by,2,guide);c.circle(bx,by,5,guide);c.text(*m_font,"Actor alignment",ax+8,ay+10,guide);}
                break;
            }
        }
        if(m_placementDragging&&m_placementGraph==static_cast<size_t>(-1)&&in(m_placementX,m_placementY,planLeft,planTop,planRight,planBottom))
        {
            const float height=m_placement3D||m_visualWorkspace?m_placementHeight:0;
            float point[3]={},x=0,y=0;
            const unsigned depthAxis=m_visualWorkspace&&!m_placement3D?(m_sceneView==2?2u:m_sceneView==3?0u:1u):1u;
            const bool surfaceHit=sceneSurfacePoint(m_placementX,m_placementY,point);
            if(surfaceHit||sceneWorldPoint(m_placementX,m_placementY,height,point))
            {
                for(unsigned i=0;!surfaceHit&&i<3;++i)if(i!=depthAxis)point[i]=sceneSnapValue(point[i],sceneSnapSteps[0][m_sceneSnap[0]]);
                if(placementProject(point[0],point[1],point[2],x,y))
                    c.roundRect(x-9,y-9,18,18,3,{0.35f,0.80f,0.56f,1});
            }
        }
        c.noClip();
        if(m_visualWorkspace)return;
        c.push();c.translate(layout.toolsDx,layout.bottomDy);
        if(m_placement3D)
        {
            const char* labels[]={"Orbit L","Orbit R","Zoom +","Zoom -","Focus Actor"};
            for(unsigned i=0;i<5;++i){const float x=630+74*static_cast<float>(i);c.rect(x,551,71,22,studioAction);c.text(*m_font,labels[i],x+35,552,text,Align::Center);}
            c.text(*m_font,"Height -",635,575,text);c.text(*m_font,"Height +",925,575,text);
            if(layout.wide){c.text(*m_font,("Plane Y: "+std::to_string(m_placementHeight)).c_str(),1010,551,muted);c.text(*m_font,"Right drag: orbit | Middle drag: pan | Wheel: zoom",1010,575,muted);
                const auto context=m_sceneNativeError.empty()?"Native scene context: "+std::to_string(m_sceneNativeShown)+" visible / "+std::to_string(m_sceneNativeOmitted)+" omitted (read-only)":m_sceneNativeError;
                c.clip(1010,526,std::max(1.f,layout.right-layout.toolsDx-1010),22);c.text(*m_font,context.c_str(),1010,528,muted);c.noClip();}
            c.text(*m_font,m_gizmoMode==0?"Move XYZ":m_gizmoMode==1?"Rotate XYZ":"Scale XYZ",815,575,accent,Align::Center);
        }
        else
        {
            c.text(*m_font,"X/Z plan | Drag actor from library",630,555,muted);
            c.text(*m_font,"Only constant linked placements are shown.",630,575,muted);
        }
        c.pop();
    }
    void BlueprintWorkspace::openTileEditor(Services& s)
    {
        const auto screen=assetScreen();
        if(!blueprintAssetRoot(m_document.assetRoot)||screen.empty()||(screen!="Screen"&&!blueprintAssetName(screen,true)))
        {m_status="Save a named project before editing native tiles.";return;}
        const auto path="own/"+m_document.assetRoot+"/"+screen+"/asset/scene.json";
        FileData data;
        if(!s.platform->fileTime(path.c_str())||!s.platform->readFile(path.c_str(),data,MemTag::General)||data.size>1024*1024||!data.size)
        {m_status="The active screen has no readable scene.json.";return;}
        const std::string bytes(reinterpret_cast<const char*>(data.data),data.size);
        std::vector<StudioTileLayer> layers;
        if(!studioTileLayers(bytes,layers,m_status))return;
        m_tilePath=path;m_tileBase=m_tileDraft=bytes;m_tileLayers=std::move(layers);m_tileUndo.clear();
        m_tileLayer=m_tileBrush=m_tileFirstBrush=0;m_tileActive=true;m_status="Choose a layer and brush. Click a cell to paint. Save applies changes to the native scene.";
    }
    void BlueprintWorkspace::updateTileEditor(Services& s,float x,float y,bool click,unsigned pressed)
    {
        const auto close=[&](){m_tileActive=false;m_tileUndo.clear();m_tileLayers.clear();m_placementReady=false;};
        if(click&&in(x,y,12,12,142,48))
        {
            if(m_tileDraft!=m_tileBase&&!s.platform->showMessage("Discard tile changes","Close without saving the native scene draft?",true))return;
            close();return;
        }
        if((pressed&1)||(click&&in(x,y,152,12,282,48)))
        {
            FileData current;
            if(!s.platform->readFile(m_tilePath.c_str(),current,MemTag::General)||current.size!=m_tileBase.size()||std::memcmp(current.data,m_tileBase.data(),current.size)!=0)
            {m_status="Native scene changed externally. Reopen the editor before saving.";return;}
            if(m_tileDraft==m_tileBase){m_status="No changes to save.";return;}
            if(writeVerified(s,m_tilePath,m_tileDraft)){m_tileBase=m_tileDraft;m_status="Native scene saved. Play or export to see the edited map.";}
            return;
        }
        if((pressed&2)||(click&&in(x,y,292,12,422,48)))
        {
            if(!m_tileUndo.empty())
            {
                auto previous=std::move(m_tileUndo.back());m_tileUndo.pop_back();
                if(studioTileLayers(previous,m_tileLayers,m_status)){m_tileDraft=std::move(previous);m_status="Undid tile paint.";}
            }
            return;
        }
        if(m_tileLayers.empty())return;
        if(click&&in(x,y,12,82,212,116))
        {m_tileLayer=(m_tileLayer+1)%m_tileLayers.size();m_tileBrush=m_tileFirstBrush=0;return;}
        const auto& layer=m_tileLayers[m_tileLayer];
        if(click&&in(x,y,12,122,212,156))
        {m_tileFirstBrush=(m_tileFirstBrush+8)%layer.brushes.size();return;}
        if(click&&in(x,y,12,164,212,452))
        {
            const auto row=static_cast<size_t>((y-164)/36),index=m_tileFirstBrush+row;
            if(index<layer.brushes.size())m_tileBrush=index;
            return;
        }
        if(click&&in(x,y,12,466,212,500))
        {
            const auto empty=layer.brushes.find('.');
            if(empty!=std::string::npos)m_tileBrush=empty;else m_status="No dot brush in this map's legend; choose a replacement tile.";
            return;
        }
        const float cell=std::min((kWidth-254)/static_cast<float>(layer.rows.front().size()),(kHeight-120)/static_cast<float>(layer.rows.size()));
        if(!click||!in(x,y,232,68,232+cell*static_cast<float>(layer.rows.front().size()),68+cell*static_cast<float>(layer.rows.size())))return;
        const auto column=static_cast<size_t>((x-232)/cell),row=static_cast<size_t>((y-68)/cell);
        std::string next;
        if(!studioPaintTile(m_tileDraft,layer.index,column,row,layer.brushes[m_tileBrush],next,m_status)||next==m_tileDraft)return;
        if(m_tileUndo.size()>=32)m_tileUndo.erase(m_tileUndo.begin());
        m_tileUndo.push_back(m_tileDraft);
        if(studioTileLayers(next,m_tileLayers,m_status)){m_tileDraft=std::move(next);m_status="Tile painted. Save to apply; Undo to revert.";}
    }
    void BlueprintWorkspace::drawTileEditor(Canvas& c)
    {
        c.rect(0,0,kWidth,kHeight,{0.08f,0.10f,0.12f,1});
        c.rect(0,0,kWidth,58,{0.15f,0.17f,0.20f,1});
        const auto button=[&](float x,float y,float w,const std::string& label,bool selected=false)
        {c.roundRect(x,y,w,32,4,selected?Color{0.24f,0.43f,0.62f,1}:Color{0.19f,0.23f,0.29f,1});c.clip(x+4,y,w-8,32);c.text(*m_font,label.c_str(),x+8,y+7,text);c.noClip();};
        button(12,12,130,"Back to Scene");button(152,12,130,m_tileDraft!=m_tileBase?"Save scene *":"Save scene");button(292,12,130,"Undo paint");
        c.text(*m_font,("NATIVE TILE MAP / "+assetScreen()).c_str(),448,20,accent);
        if(m_tileLayers.empty())return;
        const auto& layer=m_tileLayers[m_tileLayer];
        button(12,82,200,"Layer "+std::to_string(m_tileLayer+1)+" / "+std::to_string(m_tileLayers.size()));
        button(12,122,200,"Next brush page");
        const Color palette[]={{0.24f,0.29f,0.33f,1},{0.20f,0.53f,0.75f,1},{0.72f,0.57f,0.33f,1},{0.32f,0.60f,0.41f,1},{0.62f,0.38f,0.63f,1},{0.63f,0.41f,0.36f,1}};
        for(size_t i=0;i<8&&m_tileFirstBrush+i<layer.brushes.size();++i)
        {
            const auto index=m_tileFirstBrush+i;const float yy=164+36.f*static_cast<float>(i);
            button(12,yy,200,"Brush "+std::string(1,layer.brushes[index]),index==m_tileBrush);
            c.rect(180,yy+5,24,22,palette[index%6]);
        }
        button(12,466,200,"Erase / dot brush");
        c.paragraph(*m_font,"Click a cell to paint. Layer and brush colors are editor aids, not replacement textures.",12,514,200,muted);
        const float cell=std::min((kWidth-254)/static_cast<float>(layer.rows.front().size()),(kHeight-120)/static_cast<float>(layer.rows.size()));
        for(size_t y=0;y<layer.rows.size();++y)for(size_t x=0;x<layer.rows[y].size();++x)
        {
            const float xx=232+cell*static_cast<float>(x),yy=68+cell*static_cast<float>(y);
            const auto index=layer.brushes.find(layer.rows[y][x]);
            c.rect(xx,yy,std::max(1.f,cell-1),std::max(1.f,cell-1),palette[index%6]);
            if(cell>=22)c.text(*m_font,std::string(1,layer.rows[y][x]).c_str(),xx+cell*0.5f,yy+cell*0.5f-8,text,Align::Center);
        }
        c.clip(12,kHeight-36,kWidth-24,28);c.text(*m_font,m_status.c_str(),12,kHeight-32,muted);c.noClip();
    }
    void BlueprintWorkspace::updateSceneWorkspace(Services& s,float x,float y,bool left,bool click)
    {
        const auto layout=sceneLayout(true);const float ox=modalX(),oy=modalY(),gx=x+ox,gy=y+oy,right=kWidth-m_sceneRightWidth,contentTop=kBottom-30-m_sceneContentHeight,detailsTop=kBottom-m_sceneDetailsHeight;
        const float viewWidth=(layout.right+ox-(m_sceneLeftWidth+4))/7.f;
        if(m_sceneDeleteConfirm){if(click){if(in(gx,gy,kWidth*0.5f+10,kHeight*0.5f+30,kWidth*0.5f+150,kHeight*0.5f+64))editSceneSelection(false);m_scenePendingDelete.clear();m_sceneDeleteConfirm=false;}return;}
        if(m_sceneCollisionMenu)
        {
            if(click)
            {
                m_sceneCollisionMenu=false;
                const float menuTop=comboMenuTop(detailsTop+194,comboRowHeight,placedCollisionCount,kBottom);
                if(gx>=right+m_sceneRightWidth*0.36f&&gx<kWidth-6&&gy>=menuTop&&gy<menuTop+comboRowHeight*placedCollisionCount&&!sceneLocked(m_placementSelectedId))
                {
                    const auto& choice=placedCollisionChoices[static_cast<unsigned>((gy-menuTop)/comboRowHeight)];
                    if(m_document.editVisualActorPlacement(assetScreen(),m_placementSelectedId,"collisionOverride",choice.value,m_status))
                    {m_placementReady=false;m_status=std::string("Instance collision: ")+choice.label;}
                }
            }
            return;
        }
        if(m_sceneViewMenu&&click){m_sceneViewMenu=false;if(in(gx,gy,m_sceneLeftWidth+4,108,m_sceneLeftWidth+204,500)){const auto choice=std::min(13u,static_cast<unsigned>((gy-108)/28));if(choice==4){m_sceneFourViews=!m_sceneFourViews;m_placementReady=false;NX_INFO("Blueprint Studio: scene four viewports %s",m_sceneFourViews?"enabled":"disabled");}else if(choice==5)m_sceneLocalAxes=!m_sceneLocalAxes;else if(choice==6)m_sceneContinuousSnap=!m_sceneContinuousSnap;else if(choice==7){if(!m_sceneSurfaceSnap){m_sceneSurfaceSnap=true;m_sceneSnapGeometry=0;}else if(m_sceneSnapGeometry<3)++m_sceneSnapGeometry;else m_sceneSurfaceSnap=false;}else if(choice==8)m_sceneSharedPivot=!m_sceneSharedPivot;
            else if(choice==9){m_sceneRayPreview=!m_sceneRayPreview;m_sceneRayTraced=false;m_status=m_sceneRayPreview?(s.device&&s.device->rayTracing()?"Ray preview requested (perspective only).":"Ray preview requested: GPU unavailable; raster fallback."):"Raster preview restored.";NX_INFO("Blueprint Studio: scene ray preview %s",m_sceneRayPreview?"enabled":"disabled");}
            else if(choice==10){m_sceneRayReflections=!m_sceneRayReflections;NX_INFO("Blueprint Studio: scene ray reflections %s",m_sceneRayReflections?"enabled":"disabled");}
            else if(choice==11){m_sceneRaySamples=m_sceneRaySamples==1?4u:m_sceneRaySamples==4?8u:m_sceneRaySamples==8?16u:1u;NX_INFO("Blueprint Studio: scene ray samples %u",m_sceneRaySamples);}
            else if(choice==12){m_sceneRayOcclusion=!m_sceneRayOcclusion;NX_INFO("Blueprint Studio: scene ray occlusion %s",m_sceneRayOcclusion?"enabled":"disabled");}
            else if(choice==13){openFloatingPanel(s,static_cast<unsigned>(StudioPanel::Lighting));NX_INFO("Blueprint Studio: scene lighting inspector opened");}
            else{m_sceneFourViews=false;setSceneView(choice);}return;}}
        const bool spaceHeld=s.input->raw().keys[static_cast<size_t>(Key::Space)];
        if(spaceHeld&&!m_sceneSpaceHeld&&!m_placementDragging&&!m_placementSelectedId.empty()&&!s.input->typing()){frameScenePlacement();NX_INFO("Blueprint Studio: scene Space frame");}
        m_sceneSpaceHeld=spaceHeld;
        const auto& sceneKeys=s.input->raw().keys;const bool modeHeld=sceneKeys[static_cast<size_t>(Key::E)];
        if(modeHeld&&!m_sceneModeHeld&&!m_placementDragging&&!s.input->typing()&&!sceneKeys[static_cast<size_t>(Key::Control)]&&!sceneKeys[static_cast<size_t>(Key::Alt)]){m_gizmoMode=(m_gizmoMode+1)%3;NX_INFO("Blueprint Studio: scene gizmo mode %u",m_gizmoMode);}
        m_sceneModeHeld=modeHeld;
        if(m_placementDragging){updateVisualPlacement(s,x,y,left,click);return;}
        if(m_sceneFourViews&&!m_sceneOrbit&&!m_scenePan&&!m_sceneSplitter&&m_sceneFolderDrag.empty()&&(click||s.input->raw().mouseButtons[1]||s.input->wheel()!=0)&&in(x,y,layout.left,layout.top,layout.right,layout.bottom))
        {
            const unsigned pane=(x>(layout.left+layout.right)*0.5f?1u:0u)+(y>(layout.top+layout.bottom)*0.5f?2u:0u);
            if(pane!=m_sceneView){setSceneView(pane);if(click&&!s.input->raw().mouseButtons[1]&&s.input->wheel()==0)return;}
        }
        if(click&&!m_sceneOrbit&&!m_scenePan)
        {
            if(gy>=112&&gy<kBottom-30&&std::abs(gx-m_sceneLeftWidth)<=5)m_sceneSplitter=1;
            else if(gy>=112&&gy<kBottom-30&&std::abs(gx-(right-4))<=5)m_sceneSplitter=2;
            else if(gx>m_sceneLeftWidth+4&&gx<right-8&&std::abs(gy-(contentTop-6))<=5)m_sceneSplitter=3;
            else if(gx>=right&&std::abs(gy-(detailsTop-4))<=5)m_sceneSplitter=4;
        }
        if(m_sceneSplitter)
        {
            if(left)
            {
                if(m_sceneSplitter==1)m_sceneLeftWidth=std::clamp(gx,180.f,320.f);
                else if(m_sceneSplitter==2)m_sceneRightWidth=std::clamp(kWidth-gx-4,240.f,400.f);
                else if(m_sceneSplitter==3)m_sceneContentHeight=std::clamp(kBottom-36-gy,112.f,220.f);
                else m_sceneDetailsHeight=std::clamp(kBottom-gy-4,260.f,380.f);
                m_placementReady=false;
            }
            else {m_sceneSplitter=0;saveLayout(s);}
            return;
        }
        loadSceneOrganization(s);
        const auto owner=assetScreen();const auto markers=actorMarkers(m_document,owner);
        const auto rows=sceneOutlinerRows(markers,owner,m_sceneLayerView?m_sceneLayers:m_sceneFolders,m_sceneCollapsed,m_outlinerQuery,m_sceneLayerView?m_sceneLayerOrder:m_sceneFolderOrder,m_sceneLayerView);
        const auto palette=scenePalette(m_document,m_scenePaletteCategory,m_scenePaletteQuery);
        const auto selected=std::find_if(markers.begin(),markers.end(),[&](const ActorMarker& m){return m.id==m_placementSelectedId;});
        const auto& assets=m_document.visualAssets();
        const auto beginDrag=[&](const std::string& id,const std::string& primitive){cancelVisualPlacement();m_placementAsset=id;m_placementPrimitive=primitive;m_placementDragging=true;m_placementDragRevision=m_document.revision();m_status="Drag into the viewport and release to place.";NX_INFO("Blueprint Studio: scene palette drag started");};
        const auto& raw=s.input->raw();
        auto& assignments=m_sceneLayerView?m_sceneLayers:m_sceneFolders;
        if(click&&in(gx,gy,kWidth-82,77,kWidth-6,106))
        {
            if(m_sceneScriptView){m_sceneScriptView=false;m_sceneLayerView=false;}
            else if(m_sceneLayerView){m_sceneLayerView=false;m_sceneScriptView=true;m_sceneScriptFirst=0;}
            else m_sceneLayerView=true;
            m_placementFirst=0;
            NX_INFO("Blueprint Studio: Outliner %s",m_sceneScriptView?"Script objects":m_sceneLayerView?"Layers":"Folders");
            return;
        }
        if(click&&in(gx,gy,8,420,m_sceneLeftWidth-4,450))
        {
            m_sceneScriptView=!m_sceneScriptView;m_sceneScriptFirst=0;m_placementFirst=0;
            NX_INFO("Blueprint Studio: Outliner %s",m_sceneScriptView?"Script objects":m_sceneLayerView?"Layers":"Folders");
            return;
        }
        if(m_sceneScriptView&&gx>=right&&gy>=108&&gy<kBottom)
        {
            if(click&&gy<140){openScriptConstructionPreview(s);return;}
            const auto sites=studioScriptObjects(m_document,owner);
            const size_t capacity=static_cast<size_t>(std::max(1.f,(kBottom-210)/42));
            m_sceneScriptFirst=std::min(m_sceneScriptFirst,sites.size()>capacity?sites.size()-capacity:0);
            if(s.input->wheel()<0&&m_sceneScriptFirst+capacity<sites.size())++m_sceneScriptFirst;
            if(s.input->wheel()>0&&m_sceneScriptFirst)--m_sceneScriptFirst;
            if(click&&gy>=160&&gy<160+42.f*static_cast<float>(capacity))
            {
                const size_t index=m_sceneScriptFirst+static_cast<size_t>((gy-160)/42);
                if(index<sites.size())
                {
                    const auto site=sites[index];leaveVisualTab();selectGraph(site.graph);
                    m_selection=site.node;m_selectedNodes={site.node};
                    m_status="Script object: "+site.reason+". Edit original graph; runtime generation retained.";
                }
            }
            return;
        }
        if(!m_sceneFolderDrag.empty())
        {
            const auto capacity=static_cast<size_t>(std::max(1.f,(detailsTop-38-144)/28));
            m_placementFirst=std::min(m_placementFirst,rows.size()>capacity?rows.size()-capacity:0);
            if(left)
            {
                if(std::hypot(gx-m_sceneFolderDragX,gy-m_sceneFolderDragY)>6)m_sceneFolderDragging=true;
                if(m_sceneFolderDragging)
                {
                    if(in(gx,gy,right,144,kWidth,detailsTop-38))
                    {
                        if(s.input->wheel()<0&&m_placementFirst+capacity<rows.size())++m_placementFirst;
                        if(s.input->wheel()>0&&m_placementFirst)--m_placementFirst;
                    }
                    return;
                }
            }
            else
            {
                const auto ids=sceneSelection();
                const auto drop=sceneOutlinerDrop(rows,m_placementFirst,gx,gy,right,kWidth,detailsTop-38,ids);
                if(m_sceneFolderDragging&&drop.valid&&!ids.empty())
                {
                    auto& order=m_sceneLayerView?m_sceneLayerOrder:m_sceneFolderOrder;
                    const auto all=sceneOutlinerRows(markers,owner,assignments,{},"",order,m_sceneLayerView);
                    std::vector<std::string> moving,remaining;
                    for(const auto& row:all)
                    {
                        const auto key=sceneOrderKey(owner,row);
                        if(!row.group&&sceneHas(ids,row.id))moving.push_back(key);else remaining.push_back(key);
                    }
                    for(const auto& id:ids){const auto key=owner+"/"+id;std::erase_if(assignments,[&](const auto& item){return item.first==key;});if(!drop.path.empty())assignments.emplace_back(key,drop.path);}
                    auto insert=remaining.end();
                    if(!drop.anchor.empty())
                    {
                        const auto target=std::find_if(all.begin(),all.end(),[&](const SceneOutlinerRow& row){return row.id==drop.anchor;});
                        if(target!=all.end())
                        {
                            insert=std::find(remaining.begin(),remaining.end(),sceneOrderKey(owner,*target));
                            if(drop.after&&insert!=remaining.end())++insert;
                        }
                    }
                    remaining.insert(insert,moving.begin(),moving.end());
                    const std::string ownerPrefix=owner+"/";
                    std::erase_if(order,[&](const std::string& key){return key.starts_with(ownerPrefix);});
                    order.insert(order.end(),remaining.begin(),remaining.end());
                    saveSceneOrganization(s);m_placementRevision=static_cast<size_t>(-1);m_status=drop.label;
                    NX_INFO("Blueprint Studio: Outliner drop %s",drop.label.c_str());
                }
                m_sceneFolderDrag.clear();m_sceneFolderDragging=false;return;
            }
        }
        if(in(gx,gy,right,144,kWidth,detailsTop-38))
        {
            const auto count=static_cast<size_t>(std::max(1.f,(detailsTop-38-144)/28));
            m_placementFirst=std::min(m_placementFirst,rows.size()>count?rows.size()-count:0);
            if(s.input->wheel()<0&&m_placementFirst+count<rows.size())++m_placementFirst;
            if(s.input->wheel()>0&&m_placementFirst)--m_placementFirst;
            if(click)
            {
                const auto index=m_placementFirst+static_cast<size_t>((gy-144)/28);
                if(index<rows.size())
                {
                    const auto& row=rows[index];const auto key=owner+"/"+row.id;
                    if(row.group){if(m_sceneLayerView&&gx>=kWidth-28)sceneToggle(m_sceneLockedLayers,row.id);else if(m_sceneLayerView&&gx>=kWidth-54){sceneToggle(m_sceneHiddenLayers,row.id);m_placementRevision=static_cast<size_t>(-1);}else sceneToggle(m_sceneCollapsed,row.id);saveSceneOrganization(s);}
                    else if(gx>=kWidth-28){sceneToggle(m_sceneLocked,key);m_status=sceneLocked(row.id)?"Actor locked in editor.":"Actor unlocked.";saveSceneOrganization(s);}
                    else if(gx>=kWidth-54){sceneToggle(m_sceneHidden,key);m_placementRevision=static_cast<size_t>(-1);m_status=sceneHidden(row.id)?"Actor hidden in editor.":"Actor shown in editor.";saveSceneOrganization(s);}
                    else {const bool extend=raw.keys[static_cast<size_t>(Key::Control)]||raw.keys[static_cast<size_t>(Key::Shift)];if(extend||!sceneHas(sceneSelection(),row.id))selectSceneActor(row.id,row.asset,extend);else{m_placementSelectedId=row.id;m_visualSelection=row.asset;}if(!extend){m_sceneFolderDrag=row.id;m_sceneFolderDragX=gx;m_sceneFolderDragY=gy;m_sceneFolderDragging=false;}}
                }
            }
            return;
        }
        if(click&&in(gx,gy,right+6,detailsTop-36,kWidth-6,detailsTop-8))
        {
            const unsigned action=std::min(3u,static_cast<unsigned>((gx-right-6)/((m_sceneRightWidth-12)/4.f)));
            const auto ids=sceneSelection();
            if(action==0&&!ids.empty())
            {
                m_visualInput=25;m_visualProperty=m_sceneLayerView?"ACTOR LAYER":"ACTOR FOLDER (use / for nesting)";m_visualText.clear();m_sceneInlineReplace=false;s.input->setTyping(true);
                const auto found=std::find_if(assignments.begin(),assignments.end(),[&](const auto& item){return item.first==owner+"/"+ids.front();});if(found!=assignments.end())m_visualText=found->second;
                m_sceneInlineReplace=true;
            }
            else if(action==1){if(!m_sceneSolo.empty())m_sceneSolo.clear();else for(const auto& id:ids)m_sceneSolo.push_back(owner+"/"+id);m_placementRevision=static_cast<size_t>(-1);}
            else if(action==2)editSceneSelection(true);
            else if(action==3&&!ids.empty()){m_scenePendingDelete=ids;m_sceneDeleteConfirm=true;}
            return;
        }
        if(in(gx,gy,8,120,m_sceneLeftWidth-4,256))
        {
            const size_t count=4;m_scenePaletteFirst=std::min(m_scenePaletteFirst,palette.size()>count?palette.size()-count:0);
            if(s.input->wheel()<0&&m_scenePaletteFirst+count<palette.size())++m_scenePaletteFirst;
            if(s.input->wheel()>0&&m_scenePaletteFirst)--m_scenePaletteFirst;
            if(click){const auto n=m_scenePaletteFirst+static_cast<size_t>((gy-120)/34);if(n<palette.size())beginDrag(palette[n].id,palette[n].primitive);}
            return;
        }
        if(click&&in(gx,gy,8,98,m_sceneLeftWidth-4,119)){m_visualInput=23;m_visualText=m_scenePaletteQuery;m_visualProperty="SEARCH PLACE ACTORS";m_sceneInlineReplace=false;s.input->setTyping(true);return;}
        if(click&&in(gx,gy,8,258,m_sceneLeftWidth-4,278)){m_scenePaletteCategory=(m_scenePaletteCategory+1)%5;m_scenePaletteFirst=0;return;}
        if(click&&selected!=markers.end()&&in(gx,gy,kWidth-76,detailsTop+2,kWidth-6,detailsTop+29)){m_sceneClassDetails=!m_sceneClassDetails;m_sceneComponent=m_sceneDetailsFirst=0;return;}
        if(m_sceneClassDetails&&selected!=markers.end()&&in(gx,gy,right+6,detailsTop+32,kWidth-6,kBottom-8))
        {
            std::string json,error;JsonTree tree;
            if(!m_document.visualActorSource(selected->asset,json,error)||!tree.parse(json.data(),json.size()))return;
            const auto entities=tree.root()["entities"];if(!entities.count())return;
            m_sceneComponent=std::min(m_sceneComponent,static_cast<size_t>(entities.count()-1));
            if(click&&gy<detailsTop+62){m_sceneComponent=(m_sceneComponent+1)%entities.count();m_sceneDetailsFirst=0;return;}
            if(click&&gy<detailsTop+92){m_visualInput=24;m_visualText=m_sceneDetailsQuery;m_visualProperty="SEARCH CLASS PROPERTIES";m_sceneInlineReplace=false;s.input->setTyping(true);return;}
            if(click&&gy<detailsTop+118){m_sceneDetailsCategory=(m_sceneDetailsCategory+1)%4;m_sceneDetailsFirst=0;return;}
            const auto props=sceneClassRows(m_sceneDetailsCategory,m_sceneDetailsQuery,m_sceneDetailsCollapsed);
            const auto count=static_cast<size_t>(std::max(1.f,(kBottom-8-detailsTop-122)/28));
            m_sceneDetailsFirst=std::min(m_sceneDetailsFirst,props.size()>count?props.size()-count:0);
            if(s.input->wheel()<0&&m_sceneDetailsFirst+count<props.size())++m_sceneDetailsFirst;
            if(s.input->wheel()>0&&m_sceneDetailsFirst)--m_sceneDetailsFirst;
            if(click&&gy>=detailsTop+122)
            {
                const auto index=m_sceneDetailsFirst+static_cast<size_t>((gy-detailsTop-122)/28);
                if(index<props.size()&&!sceneLocked(selected->id))
                {
                    if(props[index]>=scenePropertyCount){m_sceneDetailsCollapsed^=1u<<static_cast<unsigned>(props[index]-scenePropertyCount);m_sceneDetailsFirst=0;return;}
                    const auto& property=sceneClassProperties[props[index]];
                    m_sceneClassEditAsset=selected->asset;m_visualProperty=property.key;m_visualText=sceneClassValue(entities[static_cast<u32>(m_sceneComponent)],property.key);
                    m_visualInput=22;m_sceneInlineReplace=true;s.input->setTyping(true);m_status="Class property: changes all instances of this class.";
                    if(m_visualProperty=="color")
                    {
                        const auto tint=entities[static_cast<u32>(m_sceneComponent)]["color"];const auto channel=[&](u32 k){return static_cast<unsigned>(std::round(std::clamp(tint[k].number(1),0.f,1.f)*255.f));};
                        char hex[7];std::snprintf(hex,sizeof(hex),"%02X%02X%02X",channel(0),channel(1),channel(2));startRGB(hex,true,tint[3].number(1));m_visualInput=26;NX_INFO("Blueprint Studio: scene tint picker opened");
                    }
                    else if(m_visualProperty=="skin")
                    {
                        m_sceneTextureFiles.clear();m_sceneTextureFirst=0;std::vector<std::string> available;std::string why;
                        if(blueprintListAssets(*s.platform,m_document.assetRoot,owner,available,why))for(const auto& file:available)
                        {
                            const auto dot=file.rfind('.');if(dot==std::string::npos)continue;
                            auto ext=file.substr(dot);for(auto& ch:ext)ch=static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                            if(ext==".png"||ext==".jpg"||ext==".jpeg"||ext==".dds"||ext==".tga"||ext==".bmp")m_sceneTextureFiles.push_back(file);
                        }
                        m_visualInput=27;s.input->setTyping(false);refreshSceneTexturePicker(s);NX_INFO("Blueprint Studio: scene texture picker opened");
                    }
                }
            }
            return;
        }
        if(in(gx,gy,(m_sceneLeftWidth+4),contentTop,right,kBottom-30))
        {
            if(s.input->wheel()<0&&m_sceneContentFirst+1<assets.size())++m_sceneContentFirst;
            if(s.input->wheel()>0&&m_sceneContentFirst)--m_sceneContentFirst;
            if(click&&gy>=contentTop+32)
            {
                const auto index=m_sceneContentFirst+static_cast<size_t>((gx-(m_sceneLeftWidth+8))/126);
                if(gx>=(m_sceneLeftWidth+8)&&index<assets.size()){const auto id=assets[index].id;if(assets[index].kind=="actor")beginDrag(id,"");else if(assets[index].kind=="widget"){VisualTab tab;tab.widget=tab.workspace=true;tab.id=tab.asset=id;tab.screen=owner;tab.graph=m_activeTab;openVisualTab(tab);}}
            }
            return;
        }
        if(click)
        {
            if(in(gx,gy,8,280,m_sceneLeftWidth-4,312)){std::string id;if(m_document.createVisualAsset("actor",id,m_status)){rememberVisualTab();leaveVisualTab();openActorViewport(id);}return;}
            if(in(gx,gy,8,314,m_sceneLeftWidth-4,344)){openWidgetWorkspace(s,true);return;}
            if(in(gx,gy,8,346,m_sceneLeftWidth-4,378)){std::string id;if(m_document.createLaunchpadActor(id,m_status)){m_sceneContentFirst=m_document.visualAssets().size()-1;m_status="Launch Pad added to Content. Drag into a player template; edit its Trigger event graph.";}return;}
            if(in(gx,gy,8,456,m_sceneLeftWidth-4,488)){launchSceneEditor(s);return;}
            if(in(gx,gy,8,490,m_sceneLeftWidth-4,518))
            {
                if(!m_sceneTerrainEditable){m_sceneTerrainBrush=0;m_status="Terrain brushes require one literal finite land generator with supported startup edits.";return;}
                m_sceneTerrainBrush=(m_sceneTerrainBrush+1)%5;
                if(m_sceneTerrainBrush){m_sceneFourViews=false;setSceneView(1);m_placementReady=false;m_status="Click terrain in Top view; each dab is an undoable graph edit.";}
                else m_status="Terrain brush disabled.";
                return;
            }
            if(in(gx,gy,8,520,m_sceneLeftWidth-4,546)){m_sceneTerrainRadius=(m_sceneTerrainRadius+1)%4;return;}
            if(in(gx,gy,8,548,m_sceneLeftWidth-4,580)){openTileEditor(s);return;}
            if(in(gx,gy,(m_sceneLeftWidth+4),76,layout.right+ox,108))
            {
                const float width=(layout.right+ox-(m_sceneLeftWidth+4)-viewWidth)/4.f;
                const auto index=gx<m_sceneLeftWidth+4+viewWidth?0u:1u+static_cast<unsigned>((gx-(m_sceneLeftWidth+4+viewWidth))/width);
                if(index==0){m_sceneViewMenu=!m_sceneViewMenu;if(m_sceneViewMenu)NX_INFO("Blueprint Studio: scene viewport menu opened");}else if(index==1)frameScenePlacement();else if(index==2)m_gizmoMode=(m_gizmoMode+1)%3;else if(index==3)m_sceneSnap[m_gizmoMode]=(m_sceneSnap[m_gizmoMode]+1)%4;
                else if(index==4)m_sceneActorSnap=!m_sceneActorSnap;
                m_placementReady=false;return;
            }
            if(in(gx,gy,right+6,108,kWidth-6,140)){m_visualText=m_outlinerQuery;m_visualProperty="FILTER WORLD OUTLINER";m_visualInput=11;s.input->setTyping(true);return;}
            const float top=detailsTop;
            if(selected!=markers.end()&&in(gx,gy,right+6,top+32,kWidth-6,top+252))
            {
                if(sceneLocked(selected->id)){m_status="Unlock actor before editing.";return;}
                const auto beginEdit=[&](unsigned row,int axis)
                {
                    if(sceneInstanceWired(m_document,*selected,row)){m_status="This value is wired. Edit its source graph.";return;}
                    m_sceneEditRow=static_cast<int>(row);m_sceneEditAxis=axis;m_sceneEditId=selected->id;m_sceneEditOwner=owner;
                    m_sceneEditValues=sceneInstanceValues(m_document,*selected,owner,row);
                    m_visualText=m_sceneEditValues[axis<0?0u:static_cast<unsigned>(axis)];
                    m_visualProperty=sceneInstanceProperties[row];m_sceneInlineReplace=true;m_visualInput=21;s.input->setTyping(true);
                    m_status="Type a value; Enter or click to apply, Escape cancels.";
                };
                if(in(gx,gy,right+6,top+32,kWidth-6,top+60)){beginEdit(3,-1);return;}
                if(in(gx,gy,right+6,top+61,kWidth-6,top+81)){m_sceneTransformCollapsed=!m_sceneTransformCollapsed;return;}
                for(unsigned row=0;!m_sceneTransformCollapsed&&row<3;++row)
                {
                    const float yy=top+82+36.f*row;
                    if(in(gx,gy,kWidth-52,yy,kWidth-6,yy+16))
                    {
                        if(!sceneInstanceWired(m_document,*selected,row))
                            applySceneProperty(owner,selected->id,row,-1,row==0?"0,0,0":"");
                        return;
                    }
                    if(in(gx,gy,right+6,yy+16,kWidth-6,yy+36))
                    {
                        const float cell=(m_sceneRightWidth-12)/3.f;
                        beginEdit(row,std::clamp(static_cast<int>((gx-right-6)/cell),0,2));return;
                    }
                }
                if(in(gx,gy,right+m_sceneRightWidth*0.36f,top+194,kWidth-6,top+194+comboRowHeight))
                {m_sceneCollisionMenu=true;return;}
                if(in(gx,gy,right+6,top+224,right+m_sceneRightWidth*0.5f-2,top+252)){const auto id=selected->asset;rememberVisualTab();leaveVisualTab();openActorViewport(id);return;}
                if(in(gx,gy,right+m_sceneRightWidth*0.5f,top+224,kWidth-6,top+252)){const auto graph=selected->graph,node=selected->node;leaveVisualTab();selectGraph(graph);m_selection=node;m_selectedNodes={node};m_status="Selected scene instance's spawn node.";return;}
                return;
            }
        }
        if(m_sceneTerrainBrush&&click&&!m_sceneOrbit&&!m_scenePan&&!raw.mouseButtons[1]&&
            in(x,y,layout.left,layout.top,layout.right,layout.bottom))
        {
            if(!m_sceneTerrainEditable||!m_placementWorld||m_placement3D||m_sceneView!=1||m_sceneFourViews)
            {m_status="Use a single Top view and eligible finite terrain for brushes.";return;}
            float point[3]={};if(!sceneWorldPoint(x,y,0,point))return;
            const auto sites=studioScriptObjects(m_document,owner);
            for(const auto& site:sites)if(site.terrain)
            {
                const float half=static_cast<float>(site.squares)*site.spacing*0.5f;
                if(std::abs(point[0])>half||std::abs(point[2])>half){m_status="Brush is outside the terrain.";return;}
                const float radii[]={4,8,16,32};
                const unsigned mode=m_sceneTerrainBrush<=2?1u:m_sceneTerrainBrush==3?2u:3u;
                const float amount=m_sceneTerrainBrush==1?1.f:m_sceneTerrainBrush==2?-1.f:0.5f;
                if(m_document.appendTerrainBrush(site.graph,site.node,mode,point[0],point[2],radii[m_sceneTerrainRadius],amount,"0.24,0.55,0.20,1",m_status))
                {m_placementReady=false;m_status="Terrain brush committed; Ctrl+Z to undo.";}
                return;
            }
            return;
        }
        if(in(x,y,layout.left,layout.top,layout.right,layout.bottom)||m_sceneOrbit||m_scenePan)updateVisualPlacement(s,x,y,left,click);
        else m_sceneCameraMoving=false;
    }
    void BlueprintWorkspace::drawSceneWorkspace(Canvas& c)
    {
        const float ox=modalX(),oy=modalY(),right=kWidth-m_sceneRightWidth,detailsTop=kBottom-m_sceneDetailsHeight,top=detailsTop,contentTop=kBottom-30-m_sceneContentHeight;
        const auto button=[&](float x,float y,float width,const std::string& label){const bool hover=!m_visualInput&&!m_sceneViewMenu&&in(m_studioPointerX,m_studioPointerY,x,y,x+width,y+30);studioButton(c,x,y,width,30,hover?studioShade(studioRaised,1.28f):studioRaised,hover?accent:studioBorder);c.clip(x+4,y,width-8,30);c.text(*m_font,label.c_str(),x+width*0.5f,y+6,text,Align::Center);c.noClip();};
        c.push();c.translate(-ox,-oy);
        c.rect(0,0,kWidth,kHeight,studioCanvas);c.rect(0,0,kWidth,76,studioChrome);
        c.text(*m_font,("SCENE / "+assetScreen()).c_str(),520,9,accent);
        c.rect(0,76,m_sceneLeftWidth,kBottom-76,studioPanel);studioSection(c,1,76,m_sceneLeftWidth-1,21);c.text(*m_font,"PLACE ACTORS",12,78,accent);
        drawInspectorField(c,8,98,m_sceneLeftWidth-16,21,m_scenePaletteQuery.empty()?"Search actors...":m_scenePaletteQuery,false);
        const auto palette=scenePalette(m_document,m_scenePaletteCategory,m_scenePaletteQuery);
        const auto first=std::min(m_scenePaletteFirst,palette.size()>4?palette.size()-4:0);
        for(size_t n=0;n<4&&first+n<palette.size();++n)
        {
            const auto& item=palette[first+n];const float yy=120+34.f*static_cast<float>(n);
            studioButton(c,8,yy,m_sceneLeftWidth-12,30,studioRaised,studioBorder);sceneActorIcon(c,item.primitive,15,yy+5,accent);
            c.clip(41,yy,m_sceneLeftWidth-49,30);c.text(*m_font,item.label.c_str(),44,yy+6,text);c.noClip();
        }
        if(palette.empty())c.text(*m_font,"No matching actors",12,136,muted);
        c.rect(8,258,m_sceneLeftWidth-12,20,studioAction);c.text(*m_font,(std::string(scenePaletteCategories[m_scenePaletteCategory])+"  v / "+std::to_string(palette.size())).c_str(),12,258,text);
        button(8,280,m_sceneLeftWidth-12,"New actor class");button(8,314,m_sceneLeftWidth-12,"New UI widget");button(8,346,m_sceneLeftWidth-12,"+ Launch pad example");
        c.paragraph(*m_font,"Drag actors into the viewport. Select an instance to edit its class or graph.",12,388,m_sceneLeftWidth-24,muted);
        button(8,420,m_sceneLeftWidth-12,m_sceneScriptView?"Show placed actors":"Script objects / audit");
        button(8,456,m_sceneLeftWidth-12,"Edit native scene file");
        const char* brushNames[]={"Terrain: Off","Terrain: Raise","Terrain: Lower","Terrain: Smooth","Terrain: Paint green"};
        const unsigned radii[]={4,8,16,32};
        button(8,490,m_sceneLeftWidth-12,m_sceneTerrainEditable?brushNames[m_sceneTerrainBrush]:"Terrain brush unavailable");
        button(8,520,m_sceneLeftWidth-12,"Brush radius: "+std::to_string(radii[m_sceneTerrainRadius])+" m");
        button(8,548,m_sceneLeftWidth-12,"Paint native tile map");
        c.rect(right,76,m_sceneRightWidth,kBottom-76,studioPanel);studioSection(c,right+1,76,m_sceneRightWidth-1,30);c.clip(right+8,76,m_sceneRightWidth-94,30);c.text(*m_font,m_sceneScriptView?"SCRIPT OBJECTS":m_sceneLayerView?"LAYERS":"WORLD OUTLINER",right+8,84,accent);c.noClip();button(kWidth-82,77,76,m_sceneScriptView?"Folders":m_sceneLayerView?"Script":"Layers");button(right+6,108,m_sceneRightWidth-12,m_outlinerQuery.empty()?"Search actors...":m_outlinerQuery);
        const auto allMarkers=actorMarkers(m_document,assetScreen());
        const auto rows=sceneOutlinerRows(allMarkers,assetScreen(),m_sceneLayerView?m_sceneLayers:m_sceneFolders,m_sceneCollapsed,m_outlinerQuery,m_sceneLayerView?m_sceneLayerOrder:m_sceneFolderOrder,m_sceneLayerView);
        const auto count=static_cast<size_t>(std::max(1.f,(detailsTop-38-144)/28)),rowFirst=std::min(m_placementFirst,rows.size()>count?rows.size()-count:0);
        const auto drop=sceneOutlinerDrop(rows,rowFirst,m_studioPointerX,m_studioPointerY,right,kWidth,detailsTop-38,sceneSelection());
        for(size_t i=0;i<count&&rowFirst+i<rows.size();++i)
        {
            const auto& m=rows[rowFirst+i];const float yy=144+28.f*static_cast<float>(i),indent=std::min(60.f,12.f*static_cast<float>(m.depth));
            const bool selectedRow=!m.group&&(m.id==m_placementSelectedId||sceneHas(m_sceneMulti,m.id));
            c.rect(right+6,yy,m_sceneRightWidth-12,26,selectedRow?studioSelected:i%2?studioRaised:studioPanel);
            if(m_sceneFolderDragging&&drop.valid&&drop.inside&&m.group&&m.folder==drop.path)c.roundLine(right+6,yy,m_sceneRightWidth-12,26,2,2,accent);
            c.clip(right+10,yy,m_sceneRightWidth-70,26);
            if(m.group){c.text(*m_font,sceneHas(m_sceneCollapsed,m.id)?">":"v",right+12+indent,yy+4,accent);c.roundLine(right+26+indent,yy+8,15,12,2,1.5f,accent);c.rect(right+27+indent,yy+5,7,4,accent);}
            else sceneActorIcon(c,"",right+13+indent,yy+3,sceneHidden(m.id)?muted:accent);
            c.text(*m_font,m.label.c_str(),right+(m.group?45.f:39.f)+indent,yy+4,!m.group&&sceneHidden(m.id)?muted:text);c.noClip();
            if(!m.group||m_sceneLayerView)
            {
                const bool hidden=m.group?sceneHas(m_sceneHiddenLayers,m.id):sceneHidden(m.id),locked=m.group?sceneHas(m_sceneLockedLayers,m.id):sceneLocked(m.id);
                const float xx=kWidth-42,cy=yy+13;const Color eye=hidden?muted:accent;
                c.roundLine(xx-7,cy-4,14,8,4,1.4f,eye);c.circle(xx,cy,2,eye);if(hidden)c.line(xx-8,cy+7,xx+8,cy-7,1.5f,muted);
                const float lx=kWidth-17;c.roundLine(lx-5,cy,10,8,1,1.5f,locked?accent:muted);c.roundLine(lx-3,cy-6,6,8,3,1.5f,locked?accent:muted);
            }
        }
        if(m_sceneFolderDragging&&drop.valid&&!drop.inside){const float startX=right+9+std::min(60.f,12.f*static_cast<float>(drop.depth));c.rect(startX,drop.lineY-1,kWidth-9-startX,2,accent);c.circle(startX,drop.lineY,3,accent);}
        if(rows.empty())c.text(*m_font,"No matching actors",right+12,150,muted);
        const char* actions[]={m_sceneLayerView?"Layer":"Folder",m_sceneSolo.empty()?"Isolate":"Show all","Copy","Delete"};
        const float actionWidth=(m_sceneRightWidth-12)/4.f;
        for(unsigned n=0;n<4;++n)button(right+6+actionWidth*n,detailsTop-36,actionWidth-2,actions[n]);
        c.rect(right,top,m_sceneRightWidth,m_sceneDetailsHeight,studioPanel);studioSection(c,right+1,top,m_sceneRightWidth-1,30);
        const auto selected=std::find_if(allMarkers.begin(),allMarkers.end(),[&](const ActorMarker& m){return m.id==m_placementSelectedId;});
        c.clip(right+8,top,m_sceneRightWidth-88,30);c.text(*m_font,selected==allMarkers.end()?"DETAILS / INSTANCE":(sceneSelection().size()>1?std::to_string(sceneSelection().size())+" selected":"DETAILS / "+selected->label).c_str(),right+8,top+7,accent);c.noClip();
        if(selected!=allMarkers.end())button(kWidth-76,top+1,70,m_sceneClassDetails?"Instance":"Class");
        std::string collision="Inherit class";
        if(selected==allMarkers.end())c.paragraph(*m_font,"Select an actor in the viewport or World Outliner to edit its instance.",right+12,top+42,m_sceneRightWidth-24,muted);
        else if(m_sceneClassDetails)
        {
            std::string json,error;JsonTree tree;
            if(m_document.visualActorSource(selected->asset,json,error)&&tree.parse(json.data(),json.size())&&tree.root()["entities"].count())
            {
                const auto entities=tree.root()["entities"];const auto component=std::min(m_sceneComponent,static_cast<size_t>(entities.count()-1));const auto item=entities[static_cast<u32>(component)];
                button(right+6,top+32,m_sceneRightWidth-12,"Component: "+std::string(item["name"].text("Root"))+"  v");
                drawInspectorField(c,right+6,top+64,m_sceneRightWidth-12,26,m_sceneDetailsQuery.empty()?"Search properties...":m_sceneDetailsQuery,false);
                const char* categories[]={"All class properties","Rendering / camera","Physics / collision","Lighting"};
                button(right+6,top+92,m_sceneRightWidth-12,std::string(categories[m_sceneDetailsCategory])+"  v");
                const auto props=sceneClassRows(m_sceneDetailsCategory,m_sceneDetailsQuery,m_sceneDetailsCollapsed);const auto countProps=static_cast<size_t>(std::max(1.f,(kBottom-8-top-122)/28));const auto firstProp=std::min(m_sceneDetailsFirst,props.size()>countProps?props.size()-countProps:0);
                for(size_t i=0;i<countProps&&firstProp+i<props.size();++i){const auto entry=props[firstProp+i];const float yy=top+122+28.f*static_cast<float>(i);if(entry>=scenePropertyCount){const auto group=static_cast<unsigned>(entry-scenePropertyCount);button(right+6,yy,m_sceneRightWidth-12,std::string((m_sceneDetailsCollapsed&(1u<<group))?"> ":"v ")+scenePropertyGroups[group]);continue;}const auto& p=sceneClassProperties[entry];const auto value=sceneClassValue(item,p.key);const float labelW=std::min(124.f,m_sceneRightWidth*0.43f);c.clip(right+8,yy,labelW-6,26);c.text(*m_font,p.label,right+8,yy+4,muted);c.noClip();drawInspectorField(c,right+labelW,yy,m_sceneRightWidth-labelW-6,26,value.empty()?"Default":value,false);if(std::string(p.key)=="skin")c.text(*m_font,"v",kWidth-25,yy+4,accent);}
            }
        }
        else
        {
            const auto owner=assetScreen();const auto* definition=m_document.visualAsset(selected->asset);
            const auto name=sceneInstanceValues(m_document,*selected,owner,3)[0];
            const bool nameActive=m_visualInput==21&&m_sceneEditRow==3;
            drawInspectorField(c,right+6,top+32,m_sceneRightWidth-12,26,nameActive?m_visualText:(name.empty()?selected->label:name),nameActive,"Name");
            c.clip(right+8,top+61,m_sceneRightWidth-16,19);c.text(*m_font,((m_sceneTransformCollapsed?"> Transform / ":"v Transform / ")+(definition?definition->title:selected->asset)).c_str(),right+8,top+62,muted);c.noClip();
            const char* transformLabels[]={"Location (units)","Rotation (degrees)","Scale (ratio)"};
            const char* axes[]={"X","Y","Z"};const float cell=(m_sceneRightWidth-12)/3.f;
            for(unsigned row=0;!m_sceneTransformCollapsed&&row<3;++row)
            {
                const float yy=top+82+36.f*row;const bool wired=sceneInstanceWired(m_document,*selected,row);
                auto values=sceneInstanceValues(m_document,*selected,owner,row);
                for(const auto& member:allMarkers)if(member.id!=selected->id&&sceneHas(m_sceneMulti,member.id)){const auto other=sceneInstanceValues(m_document,member,owner,row);for(unsigned k=0;k<3;++k)if(values[k]!=other[k])values[k]="Mixed";}
                const unsigned mode=m_gizmoAxis<0?0:m_gizmoMode;
                if(m_sceneDragPreview&&row==mode&&selected->graph==m_placementGraph&&selected->node==m_placementNode)
                    for(unsigned axis=0;axis<3;++axis)values[axis]=sceneNumber(m_sceneDragValues[axis]);
                c.text(*m_font,transformLabels[row],right+8,yy,muted);
                c.text(*m_font,wired?"Wired":"Reset",kWidth-9,yy,wired?muted:accent,Align::Right);
                for(unsigned axis=0;axis<3;++axis)
                {
                    const bool active=m_visualInput==21&&m_sceneEditRow==static_cast<int>(row)&&m_sceneEditAxis==static_cast<int>(axis);
                    drawInspectorField(c,right+6+cell*axis,yy+16,cell-2,20,active?m_visualText:values[axis],active,axes[axis]);
                }
            }
            const auto& values=m_document.graphs[selected->graph].nodes[selected->node].values;
            for(const auto& v:values)if(v.pin=="collisionOverride")
            {
                collision=v.value;
                for(const auto& choice:placedCollisionChoices)if(v.value==choice.value){collision=choice.label;break;}
            }
            const float half=m_sceneRightWidth*0.5f;
            c.text(*m_font,"Collision",right+8,top+197,muted);
            const float fieldX=right+m_sceneRightWidth*0.36f;
            studioCombo(c,*m_font,fieldX,top+194,kWidth-6-fieldX,collision);
            button(right+6,top+224,half-8,"Edit class");
            button(right+half,top+224,half-6,"Open spawn graph");
        }
        if(m_sceneScriptView)
        {
            const auto sites=studioScriptObjects(m_document,assetScreen());
            const size_t capacity=static_cast<size_t>(std::max(1.f,(kBottom-210)/42));
            const auto scriptFirst=std::min(m_sceneScriptFirst,sites.size()>capacity?sites.size()-capacity:0);
            c.rect(right,108,m_sceneRightWidth,kBottom-108,studioPanel);
            button(right+6,109,m_sceneRightWidth-12,"Preview generated scene");
            c.clip(right+9,141,m_sceneRightWidth-18,20);c.text(*m_font,"Source sites / click to edit graph",right+9,142,muted);c.noClip();
            for(size_t i=0;i<capacity&&scriptFirst+i<sites.size();++i)
            {
                const auto& site=sites[scriptFirst+i];const float yy=160+42.f*static_cast<float>(i);
                c.rect(right+6,yy,m_sceneRightWidth-12,40,studioRaised);
                c.clip(right+10,yy,m_sceneRightWidth-20,40);
                c.text(*m_font,(site.label+" / "+m_document.graphs[site.graph].name).c_str(),right+12,yy+2,text);
                c.text(*m_font,site.reason.c_str(),right+12,yy+21,site.marker||(site.terrain&&m_sceneScriptTerrain)?accent:Color{1.f,0.72f,0.32f,1.f});c.noClip();
            }
            if(sites.empty())c.paragraph(*m_font,"No recognized script object sites. Unsupported script may still draw or spawn objects.",right+12,166,m_sceneRightWidth-24,muted);
            c.paragraph(*m_font,"Preview only: no script execution, no baked actors. Unresolved sites retain runtime code.",right+9,kBottom-48,m_sceneRightWidth-18,muted);
        }
        const char* viewNames[]={"Perspective","Top","Front","Right"};
        const char* tools[]={m_sceneFourViews?"Four views":viewNames[m_placement3D?0u:std::max(1u,m_sceneView)],"Focus Actor",m_gizmoMode==0?"Move (E)":m_gizmoMode==1?"Rotate (E)":"Scale (E)",sceneSnapLabels[m_gizmoMode][m_sceneSnap[m_gizmoMode]],m_sceneActorSnap?"Actor snap on":"Actor snap off"};
        const float toolWidth=(sceneLayout(true).right+ox-(m_sceneLeftWidth+4))/7.f;
        studioCombo(c,*m_font,m_sceneLeftWidth+4,76,toolWidth-4,tools[0],32);
        const float otherWidth=toolWidth*1.5f;for(unsigned n=1;n<5;++n)button(m_sceneLeftWidth+4+toolWidth+otherWidth*(n-1),76,otherWidth-4,tools[n]);
        c.rect((m_sceneLeftWidth+4),contentTop,right-(m_sceneLeftWidth+4),m_sceneContentHeight,{0.16f,0.17f,0.19f,1});c.text(*m_font,"CONTENT BROWSER / drag reusable actors",(m_sceneLeftWidth+12),contentTop+3,accent);
        const auto& assets=m_document.visualAssets();const size_t countAssets=static_cast<size_t>(std::max(0.f,(right-(m_sceneLeftWidth+8))/126));
        for(size_t n=0;n<countAssets&&m_sceneContentFirst+n<assets.size();++n)
        {
            const auto& asset=assets[m_sceneContentFirst+n];const float xx=(m_sceneLeftWidth+8)+126.f*static_cast<float>(n);
            const float thumbTop=contentTop+36,thumbHeight=std::max(42.f,m_sceneContentHeight-70);
            c.roundRect(xx,contentTop+32,120,thumbHeight+31,4,studioRaised);c.rect(xx+4,thumbTop,112,thumbHeight,studioCanvas);
            const auto preview=std::find_if(m_contentPreviews.begin(),m_contentPreviews.end(),[&](const ContentPreview& p){return p.id==asset.id&&(p.world||p.ui);});
            if(preview!=m_contentPreviews.end()&&preview->world)preview->world->space().draw(c,xx+4,thumbTop,112,thumbHeight);
            else if(preview!=m_contentPreviews.end()&&preview->ui)
            {
                const auto& target=m_document.target();
                const float designWidth=static_cast<float>(target.width()),designHeight=static_cast<float>(target.height()),aspect=target.pixelAspect();
                const float scale=std::min(112.f/(designWidth*aspect),thumbHeight/designHeight);
                const float imageWidth=designWidth*aspect*scale,imageHeight=designHeight*scale,px=xx+60-imageWidth*0.5f,py=thumbTop+(thumbHeight-imageHeight)*0.5f;
                c.push();c.clip(px,py,imageWidth,imageHeight);c.translate(px,py);c.scale(scale*aspect,scale);preview->ui->drawDesign(c,0,0,designWidth,designHeight);c.pop();
            }
            else {sceneActorIcon(c,"",xx+50,thumbTop+thumbHeight*0.5f-10,muted);}
            c.clip(xx+4,thumbTop+thumbHeight,112,24);c.text(*m_font,asset.title.c_str(),xx+7,thumbTop+thumbHeight+3,text);c.noClip();
        }
        c.clip(8,kBottom+4,kWidth-16,24);c.text(*m_font,m_status.c_str(),12,kBottom+5,muted);c.noClip();
        const Color divider={0.36f,0.39f,0.43f,1};
        c.rect(m_sceneLeftWidth,112,4,kBottom-142,divider);
        c.rect(right-6,112,4,kBottom-142,divider);
        c.rect(m_sceneLeftWidth+4,contentTop-8,right-m_sceneLeftWidth-12,4,divider);
        c.rect(right,detailsTop-6,m_sceneRightWidth,4,divider);
        c.pop();
        if(m_sceneFourViews)
        {
            const unsigned active=m_sceneView;storeSceneCamera();
            for(unsigned n=0;n<4;++n)if(n!=active){restoreSceneCamera(active);restoreSceneCamera(n);drawVisualPlacement(c);const auto pane=sceneLayout();c.rect(pane.left,pane.top,100,20,studioChrome);c.text(*m_font,viewNames[n],pane.left+5,pane.top+1,muted);}
            restoreSceneCamera(active);drawVisualPlacement(c);const auto pane=sceneLayout();c.rect(pane.left,pane.top,100,20,studioSelected);c.text(*m_font,viewNames[active],pane.left+5,pane.top+1,text);
        }
        else drawVisualPlacement(c);
        {
            const auto viewport=sceneLayout(true);const auto& target=m_document.target();
            const auto sites=studioScriptObjects(m_document,assetScreen());
            const auto budget=std::to_string(allMarkers.size())+" placed | "+std::to_string(sites.size())+" script sites"+(m_sceneScriptTerrain?" | terrain preview":"")+
                (sites.empty()?"":" | inspect Script objects")+(target.xbox()?" | "+std::to_string(target.ram)+" MiB":"")+
                " | "+previewLightingStatus(m_placement3D||m_sceneFourViews);
            c.rect(viewport.left,viewport.bottom-22,viewport.right-viewport.left,22,{0.11f,0.15f,0.20f,0.92f});
            c.clip(viewport.left+6,viewport.bottom-22,std::max(1.f,viewport.right-viewport.left-12),22);c.text(*m_font,budget.c_str(),viewport.left+6,viewport.bottom-20,muted);c.noClip();
        }
        if(m_sceneFolderDragging)
        {
            c.push();c.translate(-ox,-oy);
            const auto dragged=std::find_if(allMarkers.begin(),allMarkers.end(),[&](const ActorMarker& marker){return marker.id==m_sceneFolderDrag;});
            const auto ids=sceneSelection();const bool valid=drop.valid;
            const auto label=ids.size()>1?std::to_string(ids.size())+" actors":dragged!=allMarkers.end()?dragged->label:std::string("Actor");
            const float ghostWidth=220.f,gx=std::clamp(m_studioPointerX-ghostWidth-12.f,0.f,std::max(0.f,kWidth-ghostWidth)),gy=std::clamp(m_studioPointerY+12.f,0.f,std::max(0.f,kHeight-48.f));
            c.roundRect(gx,gy,ghostWidth,48,4,studioChrome);c.roundLine(gx,gy,ghostWidth,48,4,1.5f,valid?accent:muted);
            c.clip(gx+8,gy,ghostWidth-16,48);c.text(*m_font,label.c_str(),gx+8,gy+4,text);c.text(*m_font,valid?drop.label.c_str():drop.label.empty()?"Outside Outliner":drop.label.c_str(),gx+8,gy+25,muted);c.noClip();c.pop();
        }
        if(m_sceneDeleteConfirm){c.push();c.translate(-ox,-oy);c.rect(0,0,kWidth,kHeight,{0,0,0,0.55f});c.roundRect(kWidth*0.5f-200,kHeight*0.5f-80,400,155,6,studioChrome);c.text(*m_font,"Delete selected actors?",kWidth*0.5f,kHeight*0.5f-56,text,Align::Center);c.text(*m_font,"Execution links are preserved. Ctrl+Z restores.",kWidth*0.5f,kHeight*0.5f-22,muted,Align::Center);button(kWidth*0.5f-150,kHeight*0.5f+30,140,"Cancel");button(kWidth*0.5f+10,kHeight*0.5f+30,140,"Delete");c.pop();}
        if(m_sceneCollisionMenu)
        {
            c.push();c.translate(-ox,-oy);
            const float menuTop=comboMenuTop(detailsTop+194,comboRowHeight,placedCollisionCount,kBottom);
            const float fieldX=right+m_sceneRightWidth*0.36f;
            for(unsigned i=0;i<placedCollisionCount;++i)
            {
                const float yy=menuTop+comboRowHeight*i;
                studioComboOption(c,*m_font,fieldX,yy,kWidth-6-fieldX,placedCollisionChoices[i].label,
                    collision==placedCollisionChoices[i].label,in(m_studioPointerX,m_studioPointerY,fieldX,yy,kWidth-6,yy+comboRowHeight));
            }
            c.pop();
        }
        if(m_sceneViewMenu){c.push();c.translate(-ox,-oy);const std::string menuNames[]={viewNames[0],viewNames[1],viewNames[2],viewNames[3],"Four viewports",m_sceneLocalAxes?"Axes: Local":"Axes: World",m_sceneContinuousSnap?"Grid: Always snap":"Grid: Shift snap",m_sceneSurfaceSnap?(m_sceneSnapGeometry==0?"Snap: Surface":m_sceneSnapGeometry==1?"Snap: Vertex":m_sceneSnapGeometry==2?"Snap: Edge":"Snap: Bounds"):"Surface snap off",m_sceneSharedPivot?"Pivot: Selection":"Pivot: Individual",m_sceneRayPreview?"Ray preview: On":"Ray preview: Off",m_sceneRayReflections?"Reflections: On":"Reflections: Off","Ray samples: "+std::to_string(m_sceneRaySamples),m_sceneRayOcclusion?"Ray occlusion: On":"Ray occlusion: Off","Lighting inspector..."};c.rect(m_sceneLeftWidth+4,108,200,392,studioChrome);for(unsigned i=0;i<14;++i){const bool enabled=i<4?!m_sceneFourViews&&m_sceneView==i:i==4?m_sceneFourViews:i==5?m_sceneLocalAxes:i==6?m_sceneContinuousSnap:i==7?m_sceneSurfaceSnap:i==8?m_sceneSharedPivot:i==9?m_sceneRayPreview:i==10?m_sceneRayReflections:i==11?m_sceneRayPreview:i==12?m_sceneRayOcclusion:false;const float yy=108+28.f*i;studioComboOption(c,*m_font,m_sceneLeftWidth+4,yy,200,menuNames[i],enabled,in(m_studioPointerX,m_studioPointerY,m_sceneLeftWidth+4,yy,m_sceneLeftWidth+204,yy+28),28);}c.pop();}
        if(m_visualInput==26){drawRGB(c);return;}
        if(m_visualInput==27)
        {
            c.roundRect(370,125,540,460,6,studioChrome);c.text(*m_font,"TEXTURE / SKIN PICKER",390,140,accent);
            for(size_t i=0;i<6&&m_sceneTextureFirst+i<m_sceneTextureFiles.size();++i)
            {
                const float tx=390+170.f*static_cast<float>(i%3),ty=176+155.f*static_cast<float>(i/3);
                const auto& file=m_sceneTextureFiles[m_sceneTextureFirst+i];c.rect(tx,ty,160,145,m_visualText=="asset:"+file?studioSelected:studioRaised);
                if(i<m_sceneTexturePreviews.size()&&m_sceneTexturePreviews[i]&&m_sceneTexturePreviews[i]->ready){const auto* image=m_sceneTexturePreviews[i];const float scale=std::min(150.f/std::max(1.f,static_cast<float>(image->width)),105.f/std::max(1.f,static_cast<float>(image->height)));const float iw=static_cast<float>(image->width)*scale,ih=static_cast<float>(image->height)*scale;c.image(*image,tx+80-iw*0.5f,ty+58-ih*0.5f,iw,ih,{1,1,1,1});}
                c.clip(tx+4,ty+113,152,30);c.text(*m_font,file.c_str(),tx+6,ty+116,text);c.noClip();
            }
            if(m_sceneTextureFiles.empty())c.text(*m_font,"No imported textures in this screen.",390,200,muted);
            c.roundRect(390,504,110,32,4,studioRaised);c.text(*m_font,"Default",445,510,text,Align::Center);
            c.roundRect(510,504,110,32,4,studioRaised);c.text(*m_font,"Path...",565,510,text,Align::Center);
            c.roundRect(650,504,110,32,4,studioAction);c.text(*m_font,"Apply",705,510,text,Align::Center);
            c.roundRect(770,504,110,32,4,studioRaised);c.text(*m_font,"Cancel",825,510,text,Align::Center);
            c.clip(390,548,490,25);c.text(*m_font,m_visualText.empty()?"Default skin":m_visualText.c_str(),390,550,muted);c.noClip();return;
        }
        if(m_visualInput&&m_visualInput!=21)
        {
            c.roundRect(420,286,440,130,6,{0.08f,0.12f,0.18f,1});
            c.text(*m_font,m_visualProperty.c_str(),440,300,accent);
            c.clip(440,330,400,34);drawEntryText(c,m_visualText.c_str(),440,336,text,true,nullptr,Align::Left,400);c.noClip();
            c.text(*m_font,"Enter = Apply",440,377,muted);c.text(*m_font,"Escape = Cancel",440,393,muted);
            c.roundRect(650,379,95,32,4,{0.19f,0.4f,0.3f,1});c.text(*m_font,"Apply",697.5f,384,text,Align::Center);
            c.roundRect(750,379,90,32,4,{0.22f,0.31f,0.43f,1});c.text(*m_font,"Cancel",795,384,text,Align::Center);
        }
    }
    namespace
    {
        constexpr const char* themeStates[]={"normal","hovered","checked","focused","pressed","disabled"};
        constexpr const char* themeProps[]={"back","text","line","track","radius","lineWidth","scale","shadow","size","padding","gap","seconds","minWidth","minHeight","slice","align"};
        constexpr size_t themeLookCount=8;
        constexpr const char* themeMediaProps[]={"font","image","soundMove","soundAccept","soundBack","soundChange"};
        bool themeColorProperty(const std::string& key){return key=="back"||key=="text"||key=="line"||key=="track";}
        bool themeMediaProperty(const std::string& key){for(const auto* p:themeMediaProps)if(key==p)return true;return false;}
        bool themeMediaMatch(const std::string& key,const std::string& path)
        {
            const auto dot=path.rfind('.');if(dot==std::string::npos)return false;
            auto ext=path.substr(dot);for(char& ch:ext)ch=static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if(key=="font")return ext==".sfn"||ext==".fnt"||ext==".ttf"||ext==".otf";
            if(key=="image")return ext==".png"||ext==".jpg"||ext==".jpeg"||ext==".dds"||ext==".bmp"||ext==".tga";
            return ext==".wav"||ext==".ogg"||ext==".adpcm"||ext==".nxa";
        }
        Color themePickerColor(const std::string& value)
        {
            const auto start=!value.empty()&&value.front()=='#'?1u:0u;
            if((value.size()!=start+6&&value.size()!=start+8)||value.find_first_not_of("0123456789abcdefABCDEF",start)!=std::string::npos)return {1,1,1,1};
            const auto byte=[&](size_t at){return static_cast<float>(std::strtoul(value.substr(at,2).c_str(),nullptr,16))/255.f;};
            return {byte(start),byte(start+2),byte(start+4),value.size()==start+8?byte(start+6):1.f};
        }
        std::string themePickerHex(Color color)
        {
            char value[10];const auto byte=[](float n){return static_cast<unsigned>(std::round(std::clamp(n,0.f,1.f)*255.f));};
            snprintf(value,sizeof(value),"%02X%02X%02X%02X",byte(color.r),byte(color.g),byte(color.b),byte(color.a));return value;
        }
        constexpr const char* timelineTracks[]={"x","y","scale","opacity","rotation"};
        JsonTree::Value designItem(JsonTree::Value node,const std::string& id)
        {
            if(node.isObject()&&node["id"].isString()&&id==node["id"].text())return node;
            if(node.isObject()||node.isArray())for(auto child=node.first();child.exists();child=child.next())
            {auto found=designItem(child,id);if(found.exists())return found;}
            return {};
        }
        struct DesignRow {std::string id,kind,label;unsigned depth;bool hasChildren=false;};
        constexpr const char* designPalette[]={"column","sizeBox","scaleBox","row","grid","stack","scroll","label","button","toggle","slider","progress","field","space","component","paragraph","image","line"};
        constexpr const char* paletteCategories[]={"All","Layout","Controls","Visual","Reusable"};
        std::vector<size_t> widgetPaletteIndices(unsigned category)
        {
            constexpr unsigned categories[]={1,1,1,1,1,1,1,3,2,2,2,2,2,1,4,3,3,3};
            std::vector<size_t> result;
            for(size_t i=0;i<sizeof(designPalette)/sizeof(designPalette[0]);++i)if(!category||categories[i]==category)result.push_back(i);
            return result;
        }
        constexpr const char* paletteLabels[]={"Vertical Box","Size Box","Scale Box","Horizontal","Grid","Canvas","Scroll Box","Text","Button","Check Box","Slider","Progress","Text Field","Spacer","User Widget","Paragraph","Image","Divider"};
        bool widgetSearchMatch(std::string haystack,std::string needle)
        {
            const auto fold=[](unsigned char ch){return static_cast<char>(std::tolower(ch));};
            std::transform(haystack.begin(),haystack.end(),haystack.begin(),fold);
            std::transform(needle.begin(),needle.end(),needle.begin(),fold);
            return haystack.find(needle)!=std::string::npos;
        }
        std::vector<size_t> filteredWidgetPalette(unsigned category,const std::string& query)
        {
            auto indices=widgetPaletteIndices(query.empty()?category:0);
            indices.erase(std::remove_if(indices.begin(),indices.end(),[&](size_t i){return !widgetSearchMatch(std::string(paletteLabels[i])+" "+designPalette[i],query);}),indices.end());
            return indices;
        }
        void filterWidgetRows(std::vector<DesignRow>& rows,const std::string& query)
        {
            if(query.empty())return;
            rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const DesignRow& row){return !widgetSearchMatch(row.id+" "+row.kind+" "+row.label,query);}),rows.end());
        }
        // Native canvas iconography; no font glyph or external image dependency.
        void editorWidgetIcon(Canvas& c,const std::string& kind,float x,float y,Color ink)
        {
            if(kind=="label"||kind=="paragraph"){c.line(x,y+2,x+12,y+2,1.5f,ink);c.line(x+6,y+2,x+6,y+13,1.5f,ink);c.line(x+3,y+13,x+9,y+13,1.5f,ink);}
            else if(kind=="column"||kind=="row"||kind=="grid"){for(unsigned i=0;i<3;++i){if(kind=="row")c.rect(x+4.f*i,y+2,3,11,ink);else if(kind=="column")c.rect(x,y+4.f*i+1,12,3,ink);else {c.rect(x+4.f*i,y+1,3,5,ink);c.rect(x+4.f*i,y+8,3,5,ink);}}}
            else if(kind=="toggle"){c.roundLine(x,y+1,12,12,2,1,ink);c.line(x+2,y+7,x+5,y+10,1.5f,ink);c.line(x+5,y+10,x+10,y+3,1.5f,ink);}
            else if(kind=="slider"||kind=="progress"){c.roundLine(x,y+5,13,5,1,1,ink);c.rect(x+2,y+6,kind=="slider"?3.f:7.f,3,ink);}
            else if(kind=="image"){c.roundLine(x,y+1,13,12,1,1,ink);c.line(x+1,y+11,x+5,y+6,1,ink);c.line(x+5,y+6,x+8,y+10,1,ink);c.line(x+8,y+10,x+12,y+4,1,ink);}
            else if(kind=="space"||kind=="line"){c.line(x,y+7,x+13,y+7,1.5f,ink);if(kind=="space"){c.line(x,y+3,x,y+11,1,ink);c.line(x+13,y+3,x+13,y+11,1,ink);}}
            else {c.roundLine(x,y+1,13,12,2,1,ink);if(kind=="button"||kind=="field")c.line(x+3,y+7,x+10,y+7,1.5f,ink);else{c.rect(x+3,y+4,7,6,ink);}}
        }
        constexpr const char* designEvents[]={"click","change","focus","done","draw","makeRow","construct","destruct"};
        constexpr const char* navigationDesignProps[]={"navUp","navDown","navLeft","navRight"};
        constexpr const char* designProps[]={"text","width","height","visible","enabled","translateX","translateY","gap","padding","grow","align","justify","self","style","value","scaleMode"};
        bool widgetInlineProperty(const std::string& p)
        {
            return p!="anchor"&&p!="style"&&p!="gridSlot"&&p!="padding"&&p!="offset";
        }
        bool widgetBoolProperty(const std::string& p){return p=="visible"||p=="enabled"||p=="checked"||p=="wrap";}
        bool widgetBoolValue(JsonTree::Value item,const std::string& p){const auto f=item[p.c_str()];return f.exists()?f.flag():p=="visible"||p=="enabled"||(p=="wrap"&&item["paragraph"].exists());}
        std::vector<const char*> widgetChoiceOptions(const std::string& p)
        {
            if(p=="align"||p=="justify"||p=="self")return {"","start","center","end","stretch","spread"};
            if(p=="scaleMode")return {"","fit","down-only"};
            if(p=="anchor")return {"","top-left","top-center","top-right","middle-left","center","middle-right","bottom-left","bottom-center","bottom-right","stretch-x","stretch-y","stretch-both"};
            return {};
        }
        constexpr const char* advancedDesignProps[]={"minWidth","maxWidth","columns","columnWidth","rowHeight","low","high","step","checked","wrap","count","minHeight","maxHeight","gridSlot"};
        void designRows(JsonTree::Value value,std::vector<DesignRow>& rows,unsigned depth)
        {
            if(depth>12||rows.size()>=256)return;
            if(value.isArray())
            {
                for(auto child=value.first();child.exists();child=child.next())designRows(child,rows,depth);
                return;
            }
            if(!value.isObject())return;
            const char* kind=nullptr;
            for(const char* candidate:{"component","column","sizeBox","scaleBox","row","grid","stack","scroll","label","paragraph","image","button","toggle","slider","progress","choice","field","list","tabs","space","line","custom"})
                if(value[candidate].exists()){kind=candidate;break;}
            if(!kind)return;
            const auto main=value[kind];
            rows.push_back({value["id"].text(),kind,value["text"].text(main.text()),depth});
            const size_t index=rows.size()-1;
            if(main.isArray())
            {
                if(std::string(kind)=="tabs")
                    for(auto tab=main.first();tab.exists();tab=tab.next())designRows(tab["page"],rows,depth+1);
                else if(std::string(kind)!="choice")designRows(main,rows,depth+1);
            }
            rows[index].hasChildren=rows.size()>index+1;
        }
        void filterCollapsedWidgets(std::vector<DesignRow>& rows,const std::vector<std::string>& collapsed,const std::string& page)
        {
            std::vector<DesignRow> visible;int hiddenDepth=-1;
            for(const auto& row:rows)
            {
                if(hiddenDepth>=0&&static_cast<int>(row.depth)>hiddenDepth)continue;
                hiddenDepth=-1;visible.push_back(row);
                if(row.hasChildren&&std::find(collapsed.begin(),collapsed.end(),page+"/"+row.id)!=collapsed.end())hiddenDepth=static_cast<int>(row.depth);
            }
            rows.swap(visible);
        }
        std::vector<const char*> widgetDetailsFor(JsonTree::Value root,const std::string& id,bool advanced)
        {
            std::vector<const char*> out;
            const auto item=designItem(root,id);
            if(id.empty()||!item.exists())return out;
            std::vector<DesignRow> rows;designRows(root,rows,0);
            bool stack=false,grid=false;
            for(size_t i=0;i<rows.size();++i)if(rows[i].id==id&&rows[i].depth)
            {
                for(size_t j=i;j>0;--j)if(rows[j-1].depth<rows[i].depth){stack=rows[j-1].kind=="stack";grid=rows[j-1].kind=="grid";break;}
                break;
            }
            const bool container=item["column"].exists()||item["row"].exists()||item["stack"].exists()||item["grid"].exists()||item["scroll"].exists()||item["sizeBox"].exists()||item["scaleBox"].exists();
            const bool hasText=item["label"].exists()||item["paragraph"].exists()||item["button"].exists()||item["toggle"].exists()||item["field"].exists();
            const bool range=item["slider"].exists()||item["progress"].exists();
            const auto applicable=[&](const char* key)
            {
                const std::string p=key;
                if(p=="text")return hasText;
                if(p=="gap"||p=="align"||p=="justify")return container;
                if(p=="scaleMode")return item["scaleBox"].exists();
                if(p=="value"||p=="low"||p=="high"||p=="step")return range;
                if(p=="columns"||p=="columnWidth")return item["grid"].exists();
                if(p=="rowHeight")return item["grid"].exists()||item["list"].exists();
                if(p=="count")return item["list"].exists();
                if(p=="checked")return item["toggle"].exists();
                if(p=="wrap")return item["paragraph"].exists()||item["label"].exists();
                if(p=="gridSlot")return grid;
                return true;
            };
            if(advanced){for(const auto* p:advancedDesignProps)if(applicable(p))out.push_back(p);}
            else{for(const auto* p:designProps)if(applicable(p))out.push_back(p);if(stack){out.push_back("anchor");if(item["anchor"].exists())out.push_back("offset");}}
            return out;
        }
    }
    std::string BlueprintWorkspace::widgetThemeId() const
    {
        const auto* page=m_document.visualAsset(m_visualSelection);
        if(page)for(const auto& dependency:page->dependencies)
            if(const auto* asset=m_document.visualAsset(dependency);asset&&asset->kind=="theme")return dependency;
        return {};
    }
    std::string BlueprintWorkspace::widgetStyleName() const
    {
        if(m_designUi&&!m_widgetSelection.empty())
            if(const auto* item=m_designUi->find(m_widgetSelection.c_str()))return item->styleName;
        return {};
    }
    bool BlueprintWorkspace::widgetGroupActive() const
    {
        return !m_widgetSelection.empty()&&m_widgetMulti.size()>1&&std::find(m_widgetMulti.begin(),m_widgetMulti.end(),m_widgetSelection)!=m_widgetMulti.end();
    }
    bool BlueprintWorkspace::widgetSelected(const std::string& id) const
    {
        return id==m_widgetSelection||(widgetGroupActive()&&std::find(m_widgetMulti.begin(),m_widgetMulti.end(),id)!=m_widgetMulti.end());
    }
    void BlueprintWorkspace::selectWidget(const std::string& id,bool toggle,bool keepGroup)
    {
        if(toggle&&!id.empty())
        {
            if(!widgetGroupActive()){m_widgetMulti.clear();if(!m_widgetSelection.empty())m_widgetMulti.push_back(m_widgetSelection);}
            const auto it=std::find(m_widgetMulti.begin(),m_widgetMulti.end(),id);
            if(it==m_widgetMulti.end()){m_widgetMulti.push_back(id);m_widgetSelection=id;}
            else{m_widgetMulti.erase(it);m_widgetSelection=m_widgetMulti.empty()?"":m_widgetMulti.back();}
        }
        else if(keepGroup&&widgetGroupActive()&&widgetSelected(id))m_widgetSelection=id;
        else {m_widgetMulti.clear();m_widgetSelection=id;}
        m_widgetPropertyFirst=0;
    }
    bool BlueprintWorkspace::moveWidgetSelection(float dx,float dy)
    {
        if(!m_designUi||m_widgetSelection.empty())return false;
        const auto ids=widgetGroupActive()?m_widgetMulti:std::vector<std::string>{m_widgetSelection};
        std::vector<BlueprintDocument::WidgetPosition> positions;
        for(const auto& id:ids)
        {
            auto* item=m_designUi->find(id.c_str());if(!item||widgetLocked(id))continue;
            bool parentSelected=false;
            for(auto* parent=item->parent;parent;parent=parent->parent)
                if(!parent->id.empty()&&!widgetLocked(parent->id)&&std::find(ids.begin(),ids.end(),parent->id)!=ids.end()){parentSelected=true;break;}
            if(parentSelected)continue;
            const float scale=std::max(item->visualScale(),0.000001f);
            positions.push_back({id,item->translateX+dx/scale,item->translateY+dy/scale});
        }
        if(positions.empty())return false;
        return m_document.translateVisualWidgets(m_visualSelection,positions,m_status);
    }
    bool BlueprintWorkspace::alignWidgetSelection(unsigned mode)
    {
        if(!m_designUi||!widgetGroupActive()||mode>7)return false;
        struct Bounds {Widget* item;float x,y,w,h,scale;};
        std::vector<Bounds> bounds;
        for(const auto& id:m_widgetMulti)
        {
            auto* item=m_designUi->find(id.c_str());if(!item||widgetLocked(id)||!item->paints())continue;
            bool ancestorSelected=false;
            for(auto* parent=item->parent;parent;parent=parent->parent)
                if(!parent->id.empty()&&!widgetLocked(parent->id)&&widgetSelected(parent->id)){ancestorSelected=true;break;}
            const float factor=item->visualScale();if(ancestorSelected||factor<=0)continue;
            float sx=0,sy=0;m_designUi->place(*item,sx,sy);bounds.push_back({item,sx,sy,item->w*factor,item->h*factor,factor});
        }
        if(bounds.size()<(mode>=6?3u:2u)){m_status=mode>=6?"Select at least three unlocked widgets to distribute.":"Select at least two unlocked widgets to align.";return false;}
        float left=bounds.front().x,top=bounds.front().y,right=left+bounds.front().w,bottom=top+bounds.front().h;
        for(const auto& box:bounds){left=std::min(left,box.x);top=std::min(top,box.y);right=std::max(right,box.x+box.w);bottom=std::max(bottom,box.y+box.h);}
        float cursor=0,gap=0;
        if(mode>=6)
        {
            const bool horizontal=mode==6;
            std::stable_sort(bounds.begin(),bounds.end(),[horizontal](const Bounds& a,const Bounds& b){return horizontal?a.x<b.x:a.y<b.y;});
            float total=0;for(const auto& box:bounds)total+=horizontal?box.w:box.h;
            cursor=horizontal?left:top;gap=((horizontal?right-left:bottom-top)-total)/static_cast<float>(bounds.size()-1);
        }
        std::vector<BlueprintDocument::WidgetPosition> positions;
        for(const auto& box:bounds)
        {
            float dx=0,dy=0;
            switch(mode)
            {
                case 0:dx=left-box.x;break;
                case 1:dx=(left+right-box.w)*0.5f-box.x;break;
                case 2:dx=right-box.w-box.x;break;
                case 3:dy=top-box.y;break;
                case 4:dy=(top+bottom-box.h)*0.5f-box.y;break;
                case 5:dy=bottom-box.h-box.y;break;
                case 6:dx=cursor-box.x;cursor+=box.w+gap;break;
                case 7:dy=cursor-box.y;cursor+=box.h+gap;break;
            }
            positions.push_back({box.item->id,box.item->translateX+dx/box.scale,box.item->translateY+dy/box.scale});
        }
        if(!m_document.translateVisualWidgets(m_visualSelection,positions,m_status))return false;
        m_status=mode>=6?"Selection distributed. Ctrl+Z restores positions.":"Selection aligned. Ctrl+Z restores positions.";return true;
    }
    std::vector<BlueprintWorkspace::WidgetResizePart> BlueprintWorkspace::widgetResizeParts() const
    {
        std::vector<WidgetResizePart> parts;
        if(!m_designUi||m_widgetSelection.empty())return parts;
        const auto ids=widgetGroupActive()?m_widgetMulti:std::vector<std::string>{m_widgetSelection};
        for(const auto& id:ids)
        {
            auto* item=m_designUi->find(id.c_str());if(!item||widgetLocked(id)||!item->paints())continue;
            bool skip=false;
            for(auto* parent=item->parent;parent;parent=parent->parent)
                if(!parent->paints()||(!parent->id.empty()&&!widgetLocked(parent->id)&&std::find(ids.begin(),ids.end(),parent->id)!=ids.end())){skip=true;break;}
            const float factor=item->visualScale();if(skip||factor<=0||item->w<=0||item->h<=0)continue;
            float sx=0,sy=0;m_designUi->place(*item,sx,sy);
            parts.push_back({id,{sx,sy,item->w*factor,item->h*factor},item->translateX,item->translateY,factor});
        }
        return parts;
    }
    BlueprintWorkspace::WidgetBounds BlueprintWorkspace::widgetBounds(const std::vector<WidgetResizePart>& parts)
    {
        if(parts.empty())return {};
        float x=parts.front().bounds.x,y=parts.front().bounds.y,r=x+parts.front().bounds.w,b=y+parts.front().bounds.h;
        for(const auto& part:parts){const auto& box=part.bounds;x=std::min(x,box.x);y=std::min(y,box.y);r=std::max(r,box.x+box.w);b=std::max(b,box.y+box.h);}
        return {x,y,r-x,b-y};
    }
    BlueprintWorkspace::WidgetBounds BlueprintWorkspace::widgetResizedBounds() const
    {
        const auto& old=m_widgetResizeBounds;
        float minW=1,minH=1;
        for(const auto& part:m_widgetResizeParts)
        {minW=std::max(minW,old.w*part.scale/part.bounds.w);minH=std::max(minH,old.h*part.scale/part.bounds.h);}
        const float w=std::max(minW,old.w+static_cast<float>(m_widgetResizeX)*m_widgetPreviewDx),h=std::max(minH,old.h+static_cast<float>(m_widgetResizeY)*m_widgetPreviewDy);
        return {old.x+(m_widgetResizeX<0?old.w-w:0.f),old.y+(m_widgetResizeY<0?old.h-h:0.f),w,h};
    }
    void BlueprintWorkspace::snapWidgetMove(float toleranceX,float toleranceY)
    {
        m_widgetGuideX=m_widgetGuideY=false;
        if(!m_widgetSmartGuides||!m_designUi||m_widgetResizeX||m_widgetResizeY)return;
        const auto parts=widgetResizeParts();if(parts.empty())return;
        const auto box=widgetBounds(parts);
        const float movingX[]={box.x+m_widgetPreviewDx,box.x+box.w*0.5f+m_widgetPreviewDx,box.x+box.w+m_widgetPreviewDx};
        const float movingY[]={box.y+m_widgetPreviewDy,box.y+box.h*0.5f+m_widgetPreviewDy,box.y+box.h+m_widgetPreviewDy};
        float bestX=toleranceX,bestY=toleranceY,deltaX=0,deltaY=0;
        const auto candidate=[&](float x,float y,float w,float h)
        {
            const float xs[]={x,x+w*0.5f,x+w},ys[]={y,y+h*0.5f,y+h};
            for(float dest:xs)for(float from:movingX)if(std::abs(dest-from)<bestX)
            {bestX=std::abs(dest-from);deltaX=dest-from;m_widgetGuideAtX=dest;m_widgetGuideX=true;}
            for(float dest:ys)for(float from:movingY)if(std::abs(dest-from)<bestY)
            {bestY=std::abs(dest-from);deltaY=dest-from;m_widgetGuideAtY=dest;m_widgetGuideY=true;}
        };
        const auto& target=m_document.target();candidate(0,0,static_cast<float>(target.width()),static_cast<float>(target.height()));
        const auto visit=[&](auto&& self,Widget& item)->void
        {
            if(!item.paints()||(!item.id.empty()&&widgetSelected(item.id)))return;
            bool containsSelection=false;
            for(const auto& part:parts)if(auto* selected=m_designUi->find(part.id.c_str()))
                for(auto* parent=selected->parent;parent;parent=parent->parent)if(parent==&item){containsSelection=true;break;}
            if(!containsSelection&&!item.id.empty()&&item.id.find('/')==std::string::npos)
            {float sx=0,sy=0;m_designUi->place(item,sx,sy);const float factor=item.visualScale();if(factor>0)candidate(sx,sy,item.w*factor,item.h*factor);}
            for(auto* child:item.children)self(self,*child);
        };
        visit(visit,m_designUi->root());
        m_widgetPreviewDx+=deltaX;m_widgetPreviewDy+=deltaY;
    }
    bool BlueprintWorkspace::widgetLocked(const std::string& id) const
    {
        return std::find(m_widgetLocks.begin(),m_widgetLocks.end(),m_visualSelection+"/"+id)!=m_widgetLocks.end();
    }
    void BlueprintWorkspace::releaseWidgetPreview()
    {
        if(m_designUi){destroy(m_designUi);m_designUi=nullptr;}
        m_designPreviewAsset.clear();m_designPreviewError.clear();m_designRevision=static_cast<size_t>(-1);
    }
    void BlueprintWorkspace::refreshWidgetPreview(Services& s)
    {
        if(!m_assetBrowser||!m_assetLibrary||!m_widgetDesigner){m_widgetPreviewDrag=false;if(m_designUi)releaseWidgetPreview();return;}
        if(m_visualInput)return;
        if(m_designPreviewAsset==m_visualSelection&&m_designRevision==m_document.revision())return;
        releaseWidgetPreview();
        m_designPreviewAsset=m_visualSelection;m_designRevision=m_document.revision();
        const auto* page=m_document.visualAsset(m_visualSelection);
        if(!page||page->kind!="widget")return;
        const auto folder="own/"+m_document.assetRoot+"/"+assetScreen();
        m_designUi=create<Ui>(MemTag::UI,*s.canvas,*s.assets,*s.audio,*s.input,*s.host,*s.platform,folder.c_str());
        if(!m_designUi){m_designPreviewError="Cannot allocate widget preview.";return;}
        std::string theme;
        if(!m_document.visualWidgetTheme(m_visualSelection,theme,m_designPreviewError))return;
        if(!theme.empty()&&!m_designUi->loadThemeSource(theme.data(),theme.size()))
        {m_designPreviewError=m_designUi->error();return;}
        std::string resolved;if(!m_document.visualWidgetPage(m_visualSelection,resolved,m_designPreviewError))return;
        if(!m_designUi->loadPage(resolved.data(),resolved.size(),m_designUi->root(),nullptr,"designer",true))
            m_designPreviewError=m_designUi->error();
    }
    BlueprintWorkspace::WidgetLayout BlueprintWorkspace::widgetLayout() const
    {
        WidgetLayout layout;
        const auto& target=m_document.target();
        const auto apply=[&](const UiDesignRect& fit)
        {
            layout.previewScale=fit.scaleY;layout.previewScaleX=fit.scaleX;
            layout.previewWidth=fit.w;layout.previewHeight=fit.h;layout.previewX=fit.x;layout.previewY=fit.y;
        };
        apply(fitUiDesign(630,207,370,208,uiDesignSize(target.resolution)));
        if(kWidth<1280||kHeight<720)return layout;
        layout.wide=true;
        layout.paletteDetached=(m_floatPanels&(1u<<static_cast<unsigned>(StudioPanel::WidgetPalette)))!=0;
        layout.hierarchyDetached=(m_floatPanels&(1u<<static_cast<unsigned>(StudioPanel::WidgetHierarchy)))!=0;
        const float ox=modalX(),oy=modalY();
        const float leftWidth=std::clamp(m_widgetLeftWidth,220.f,kWidth-560.f),rightWidth=std::clamp(m_widgetRightWidth,260.f,kWidth-leftWidth-290.f);
        layout.leftScale=leftWidth/330.f;layout.rightScale=rightWidth/370.f;
        layout.leftDx=12-ox-280;layout.leftDy=96-oy-156;
        layout.rightDx=kWidth-12-rightWidth-ox-630;layout.rightDy=96-oy-156;
        layout.propsDy=layout.rightDy-161;
        const float maxPaletteRows=std::max(3.f,std::floor((kBottom-340.f)/24.f));
        const float requestedRows=std::floor((kBottom-200.f)*m_widgetPaletteFraction/24.f);
        layout.paletteRows=static_cast<unsigned>(std::clamp(m_widgetPaletteFraction==0.38f?std::clamp(requestedRows,8.f,14.f):requestedRows,3.f,maxPaletteRows));
        layout.paletteStart=216;
        if(layout.paletteDetached)layout.paletteRows=0;
        else if(layout.hierarchyDetached)layout.paletteRows=static_cast<unsigned>(std::max(3.f,std::floor((kBottom-270.f)/24.f)));
        layout.paletteEnd=layout.paletteStart+24.f*layout.paletteRows;layout.hierarchyStart=layout.paletteEnd+44;
        layout.hierarchyRows=static_cast<unsigned>(std::max(3.f,std::floor((kBottom-48-(layout.hierarchyStart+layout.leftDy+oy)-70)/30.f)));
        if(layout.hierarchyDetached)layout.hierarchyRows=0;
        layout.hierarchyEnd=layout.hierarchyStart+30.f*layout.hierarchyRows;
        layout.propertyEnd=kBottom-48-oy-layout.propsDy;
        layout.headerDx=kWidth-12-ox-1000;layout.headerDy=12-oy-116;
        const float l=24+leftWidth-ox,r=kWidth-24-rightWidth-ox,t=112-oy;
        layout.centerLeft=l;layout.centerRight=r;
        const float timelineHeight=std::clamp(m_widgetTimelineHeight,150.f,std::max(150.f,(kBottom-160)*0.6f));
        layout.timelineScale=timelineHeight/194.f;
        layout.timelineX=l;layout.timelineY=kBottom-48-timelineHeight-oy;layout.timelineWidth=r-l;
        const float bottom=m_widgetTimeline?layout.timelineY-8:kBottom-48-oy;
        layout.viewportX=l;layout.viewportY=t;layout.viewportWidth=r-l;layout.viewportHeight=std::max(20.f,bottom-t);
        apply(fitUiDesign(l+10,t+10,r-l-20,std::max(20.f,bottom-t-20),uiDesignSize(target.resolution)));
        if(m_widgetDesigner)
        {
            layout.previewX+=(1-m_widgetZoom)*layout.previewWidth*0.5f+m_widgetPanX;
            layout.previewY+=(1-m_widgetZoom)*layout.previewHeight*0.5f+m_widgetPanY;
            layout.previewWidth*=m_widgetZoom;layout.previewHeight*=m_widgetZoom;
            layout.previewScale*=m_widgetZoom;layout.previewScaleX*=m_widgetZoom;
        }
        return layout;
    }
    void BlueprintWorkspace::deleteSelectedWidget()
    {
        if(m_widgetSelection.empty()){m_status="Select a widget to delete (Page Root is protected).";return;}
        if(m_document.deleteVisualWidget(m_visualSelection,m_widgetSelection,m_status))
        {
            m_widgetMulti.clear();m_widgetSelection.clear();m_widgetDragging=m_widgetPreviewDrag=m_widgetTimelinePlay=false;
            m_widgetTimelineTime=0;m_status="Widget deleted. Ctrl+Z restores the entire subtree.";
        }
    }
    void BlueprintWorkspace::updateWidgetDesigner(Services& s,float x,float y,bool left,bool click)
    {
        const auto* page=m_document.visualAsset(m_visualSelection);
        if(!page||page->kind!="widget"){m_widgetDesigner=false;return;}
        JsonTree tree;if(!tree.parse(page->source.data(),page->source.size()))return;
        const auto layout=widgetLayout();
        const float pointerX=x,pointerY=y;
        if(!m_widgetChoiceProperty.empty())
        {
            if(click)
            {
                const auto options=widgetChoiceOptions(m_widgetChoiceProperty);
                const float top=comboMenuTop(m_widgetChoiceY,m_widgetChoiceHeight,static_cast<unsigned>(options.size()),kBottom-modalY());
                if(in(x,y,m_widgetChoiceX,top,m_widgetChoiceX+m_widgetChoiceWidth,top+comboRowHeight*static_cast<float>(options.size())))
                {
                    const auto index=static_cast<size_t>((y-top)/comboRowHeight);
                    if(index<options.size()&&!widgetLocked(m_widgetSelection))
                        m_document.setVisualWidgetProperty(m_visualSelection,m_widgetSelection,m_widgetChoiceProperty,options[index],m_status);
                }
                m_widgetChoiceProperty.clear();
            }
            return;
        }
        const bool overViewport=in(pointerX,pointerY,layout.viewportX,layout.viewportY,layout.viewportX+layout.viewportWidth,layout.viewportY+layout.viewportHeight);
        if(layout.wide&&!m_targetResolutionMenu&&!m_widgetPreviewDrag&&!m_widgetDragging&&m_widgetPaletteDrag.empty()&&!m_widgetMarquee)
        {
            const bool middle=s.input->raw().mouseButtons[2];
            if(m_widgetPanning|| (middle&&overViewport))
            {
                if(middle)
                {
                    if(m_widgetPanning){m_widgetPanX+=pointerX-m_widgetPanLastX;m_widgetPanY+=pointerY-m_widgetPanLastY;}
                    m_widgetPanLastX=pointerX;m_widgetPanLastY=pointerY;m_widgetPanning=true;
                }
                else m_widgetPanning=false;
                return;
            }
            if(overViewport&&s.input->wheel()!=0)
            {
                const float next=std::clamp(m_widgetZoom*std::pow(1.2f,s.input->wheel()>0?1.f:-1.f),0.25f,5.f);
                const float ratio=next/m_widgetZoom;
                m_widgetPanX+=(1-ratio)*(pointerX-layout.previewX-layout.previewWidth*0.5f);
                m_widgetPanY+=(1-ratio)*(pointerY-layout.previewY-layout.previewHeight*0.5f);
                m_widgetZoom=next;return;
            }
        }
        if(layout.wide&&!m_targetResolutionMenu)
        {
            if(click&&!m_widgetPreviewDrag&&!m_widgetDragging&&!m_widgetMarquee)
            {
                if(y>=112-modalY()&&y<kBottom-48-modalY()&&std::abs(x-(layout.centerLeft-6))<=5)m_widgetSplitter=1;
                else if(y>=112-modalY()&&y<kBottom-48-modalY()&&std::abs(x-(layout.centerRight+6))<=5)m_widgetSplitter=2;
                else if(m_widgetTimeline&&x>=layout.centerLeft&&x<=layout.centerRight&&std::abs(y-(layout.timelineY-4))<=5)m_widgetSplitter=3;
                else if(!layout.paletteDetached&&!layout.hierarchyDetached&&x>=280+layout.leftDx&&x<=280+layout.leftDx+330*layout.leftScale&&std::abs(y-(layout.paletteEnd+layout.leftDy-3))<=2)m_widgetSplitter=4;
            }
            if(m_widgetSplitter)
            {
                if(left)
                {
                    if(m_widgetSplitter==1)m_widgetLeftWidth=std::clamp(x+modalX()-18.f,220.f,std::max(220.f,kWidth-(layout.rightScale*370.f)-290.f));
                    else if(m_widgetSplitter==2)m_widgetRightWidth=std::clamp(kWidth-(x+modalX())-18.f,260.f,std::max(260.f,kWidth-(layout.leftScale*330.f)-290.f));
                    else if(m_widgetSplitter==3)m_widgetTimelineHeight=std::clamp(kBottom-52.f-(y+modalY()),150.f,std::max(150.f,(kBottom-160)*0.6f));
                    else m_widgetPaletteFraction=std::clamp((y-layout.leftDy-layout.paletteStart)/std::max(1.f,kBottom-200.f),0.10f,0.75f);
                }
                else {m_widgetSplitter=0;saveLayout(s);}
                return;
            }
        }
        if(m_targetResolutionMenu)
        {
            if(!click)return;
            m_targetResolutionMenu=false;
            const float menuX=630+layout.rightDx+190*layout.rightScale,menuY=156+comboRowHeight+layout.rightDy;
            const unsigned choices=BlueprintTarget::resolutionCount;
            const unsigned guideCount=m_document.target().resolution==3?3u:0u;
            if(in(x,y,menuX,menuY,menuX+180*layout.rightScale,menuY+(choices+guideCount)*comboRowHeight))
            {
                const auto index=static_cast<unsigned>((y-menuY)/comboRowHeight);
                if(index<choices)
                {
                    auto target=m_document.target();target.resolution=index;
                    if(m_document.setTarget(target))m_status=target.warning();
                }
                else if(index<choices+guideCount)
                {
                    m_widgetGuideMask^=1u<<(index-choices);
                    m_targetResolutionMenu=true;
                    m_status="Centered display-size guides only; project target unchanged.";
                }
            }
            return;
        }
        if(click&&!m_widgetDragging&&m_widgetPaletteDrag.empty()&&!m_widgetPreviewDrag)
        {
            const float ax=630+(pointerX-630-layout.rightDx)/layout.rightScale;
            const float ay=pointerY-layout.rightDy;
            const float top=layout.wide?194.f:620.f;
            if(in(ax,ay,630,top,1000,top+33))
            {
                m_widgetChoiceProperty.clear();
                if(ax<730){m_widgetAnchors=!m_widgetAnchors;m_widgetAppearance=m_widgetEvents=m_widgetTimeline=m_widgetTimelinePlay=false;}
                else if(ax<820){m_widgetAppearance=false;m_widgetTimeline=!m_widgetTimeline;m_widgetTimelinePlay=m_widgetTimelineScrub=false;m_widgetTimelineTime=0;m_widgetAnchors=m_widgetEvents=false;}
                else if(ax<910)deleteSelectedWidget();
                else
                {
                    if(!m_designUi||!m_designPreviewError.empty()){m_status="Widget preview unavailable.";return;}
                    const auto countWidgets=[&](auto&& self,const Widget& widget)->size_t{size_t total=1;for(const auto* child:widget.children)total+=self(self,*child);return total;};
                    m_status=std::to_string(countWidgets(countWidgets,m_designUi->root())-1)+" expanded preview widgets / "+std::to_string(memStats(MemTag::UI).bytes/1024)+" KiB tracked UI heap / "+std::to_string(m_document.target().surfaceBytes()/1024)+" KiB target surfaces.";
                }
                return;
            }
        }
        if(layout.wide)
        {
            if(in(x,y,280+layout.leftDx,156+layout.leftDy,280+layout.leftDx+330*layout.leftScale,layout.hierarchyEnd+75+layout.leftDy))
            {x=280+(x-280-layout.leftDx)/layout.leftScale;y-=layout.leftDy;}
            else if(in(x,y,630+layout.rightDx,156+layout.rightDy,630+layout.rightDx+370*layout.rightScale,189+layout.rightDy))
            {x=630+(x-630-layout.rightDx)/layout.rightScale;y-=layout.rightDy;}
            else if(in(x,y,630+layout.rightDx,396+layout.propsDy,630+layout.rightDx+370*layout.rightScale,
                layout.propertyEnd+layout.propsDy))
            {x=630+(x-630-layout.rightDx)/layout.rightScale;y-=layout.propsDy;}
            else {x=-10000;y=-10000;}
        }
        if(layout.wide&&click&&!m_widgetDragging&&m_widgetPaletteDrag.empty()&&!m_widgetPreviewDrag)
        {
            if(!layout.paletteDetached&&in(x,y,280,192,610,215)){m_visualInput=18;s.input->setTyping(true);return;}
            if(!layout.hierarchyDetached&&in(x,y,280,layout.paletteEnd+20,610,layout.hierarchyStart)){m_visualInput=19;s.input->setTyping(true);return;}
            if(in(x,y,630,396,1000,420)){m_visualInput=20;s.input->setTyping(true);return;}
        }
        std::vector<DesignRow> rows;designRows(tree.root(),rows,0);
        if(m_widgetHierarchyQuery.empty())filterCollapsedWidgets(rows,m_widgetCollapsed,m_visualSelection);
        else filterWidgetRows(rows,m_widgetHierarchyQuery);
        const size_t count=rows.size()+1;
        if(m_widgetFirst>=count)m_widgetFirst=0;
        const auto paletteIndices=filteredWidgetPalette(m_widgetPaletteCategory,m_widgetPaletteQuery);
        const size_t paletteCount=paletteIndices.size();
        if(m_widgetPaletteFirst>=paletteCount)m_widgetPaletteFirst=0;
        if(click&&in(x,y,280,layout.paletteEnd,610,layout.paletteEnd+20)&&m_widgetPaletteDrag.empty()&&!m_widgetDragging)
        {
            if(x>=460)
            {
                const auto panel=x>=535?StudioPanel::WidgetHierarchy:StudioPanel::WidgetPalette;
                const auto index=static_cast<unsigned>(panel);
                if(m_floatPanels&(1u<<index)){s.platform->closeStudioPanel(panel);m_floatPanels&=~(1u<<index);saveLayout(s);}
                else openFloatingPanel(s,index);
            }
            else if(x>=390){m_widgetPaletteCategory=(m_widgetPaletteCategory+1)%5;m_widgetPaletteFirst=0;}
            else
            {
                const auto prefix=m_visualSelection+"/";std::vector<DesignRow> allRows;designRows(tree.root(),allRows,0);
                const bool anyCollapsed=std::any_of(m_widgetCollapsed.begin(),m_widgetCollapsed.end(),[&](const std::string& key){return key.rfind(prefix,0)==0;});
                m_widgetCollapsed.erase(std::remove_if(m_widgetCollapsed.begin(),m_widgetCollapsed.end(),[&](const std::string& key){return key.rfind(prefix,0)==0;}),m_widgetCollapsed.end());
                if(!anyCollapsed)for(const auto& entry:allRows)if(entry.hasChildren)m_widgetCollapsed.push_back(prefix+entry.id);
                m_widgetFirst=0;
            }
            return;
        }
        if(in(x,y,280,layout.paletteStart,610,layout.paletteEnd)&&!m_widgetDragging&&m_widgetPaletteDrag.empty())
        {
            if(s.input->wheel()<0&&m_widgetPaletteFirst+layout.paletteRows<paletteCount)++m_widgetPaletteFirst;
            if(s.input->wheel()>0&&m_widgetPaletteFirst>0)--m_widgetPaletteFirst;
        }
        if(!m_widgetPaletteDrag.empty())
        {
            if(left)return;
            const auto kind=m_widgetPaletteDrag;m_widgetPaletteDrag.clear();
            std::string parent=m_widgetSelection;
            if(in(x,y,280,layout.hierarchyStart,610,layout.hierarchyEnd))
            {
                const auto at=m_widgetFirst+static_cast<size_t>((y-layout.hierarchyStart)/30);
                if(at>=count)return;
                parent=at?rows[at-1].id:"";
            }
            else if(!in(x,y,280,layout.paletteStart,610,layout.paletteEnd)&&!in(pointerX,pointerY,layout.previewX,layout.previewY,layout.previewX+layout.previewWidth,layout.previewY+layout.previewHeight))return;
            if(kind=="image"||kind=="component")
            {
                m_widgetPaletteParent=parent;m_visualText.clear();m_visualProperty=kind=="image"?"Image asset path":"Reusable widget ID";m_visualInput=kind=="image"?12:8;s.input->setTyping(true);return;
            }
            std::string addedId;
            NX_INFO("Blueprint Studio: palette request %s, parent %s",kind.c_str(),parent.empty()?"<root>":parent.c_str());
            if(m_document.appendVisualWidget(m_visualSelection,kind,"",m_status,parent,&addedId))
            {
                m_widgetMulti.clear();m_widgetSelection=addedId;m_widgetTimelinePlay=false;m_widgetTimelineTime=0;
                m_status="Added widget. Select a container or Page Root to add more.";
                NX_INFO("Blueprint Studio: added widget %s (%s)",addedId.c_str(),kind.c_str());
            }
            else NX_WARN("Blueprint Studio: widget add rejected: %s",m_status.c_str());
            return;
        }
        if(m_widgetFirst>=count)m_widgetFirst=0;
        if(in(x,y,280,layout.hierarchyStart,610,layout.hierarchyEnd))
        {
            if(s.input->wheel()<0&&m_widgetFirst+layout.hierarchyRows<count)++m_widgetFirst;
            if(s.input->wheel()>0&&m_widgetFirst)--m_widgetFirst;
            if(m_widgetDragging&&left&&s.platform->seconds()>=m_widgetScrollAt)
            {
                if(y<layout.hierarchyStart+16&&m_widgetFirst)--m_widgetFirst;
                else if(y>layout.hierarchyEnd-16&&m_widgetFirst+layout.hierarchyRows<count)++m_widgetFirst;
                m_widgetScrollAt=s.platform->seconds()+0.16;
            }
        }
        const auto animation=designItem(tree.root(),m_widgetSelection)["animation"];
        const float duration=animation["duration"].exists()?std::clamp(animation["duration"].number(),0.01f,60.f):2.f;
        const double now=s.platform->seconds();
        if(m_widgetTimeline&&m_widgetTimelinePlay)
        {
            m_widgetTimelineTime+=static_cast<float>(std::clamp(now-m_widgetTimelineLast,0.0,0.1));
            if(m_widgetTimelineTime>=duration)
            {if(animation["loop"].flag())m_widgetTimelineTime=std::fmod(m_widgetTimelineTime,duration);else{m_widgetTimelineTime=duration;m_widgetTimelinePlay=false;}}
        }
        m_widgetTimelineLast=now;
        m_widgetTimelineTime=std::clamp(m_widgetTimelineTime,0.f,duration);
        if(layout.wide&&m_widgetTimeline)
        {
            const float tx=pointerX-layout.timelineX,ty=(pointerY-layout.timelineY)/layout.timelineScale,tw=layout.timelineWidth;
            const float trackLeft=100.f,trackWidth=tw-trackLeft-12.f;
            const auto seek=[&](){m_widgetTimelineTime=std::min(duration,std::round(duration*std::clamp((tx-trackLeft)/trackWidth,0.f,1.f)*100.f)/100.f);m_widgetTimelinePlay=false;};
            if(m_widgetTimelineScrub)
            {
                if(left)seek();else m_widgetTimelineScrub=false;
                return;
            }
            if(click&&in(tx,ty,0,0,tw,194))
            {
                if(m_widgetSelection.empty()){m_status="Select a widget in the hierarchy first.";return;}
                if(ty<32)
                {
                    const int action=std::clamp(static_cast<int>(tx/(tw/5.f)),0,4);
                    if(action==0){if(m_widgetTimelineTime>=duration)m_widgetTimelineTime=0;m_widgetTimelineLast=now;m_widgetTimelinePlay=!m_widgetTimelinePlay;}
                    else if(action==1){m_widgetTimelineTime=0;m_widgetTimelinePlay=false;}
                    else if(action==2){m_visualProperty="duration";m_visualText=std::to_string(duration);m_visualInput=9;m_widgetTimelinePlay=false;s.input->setTyping(true);}
                    else if(action==3)m_document.setWidgetKey(m_visualSelection,m_widgetSelection,"loop",animation["loop"].flag()?"false":"true",0,m_status);
                    else {const auto autoPlay=animation["autoPlay"];m_document.setWidgetKey(m_visualSelection,m_widgetSelection,"autoPlay",!autoPlay.exists()||autoPlay.flag()?"false":"true",0,m_status);}
                    return;
                }
                if(ty>=48&&ty<158)
                {
                    m_widgetTimelineTrack=static_cast<unsigned>((ty-48)/22);
                    if(tx>=trackLeft)
                    {
                        seek();float distance=7.f;
                        for(auto key=animation[timelineTracks[m_widgetTimelineTrack]].first();key.exists();key=key.next())
                        {
                            const float keyTime=key[0u].number(),delta=std::abs(tx-(trackLeft+trackWidth*keyTime/duration));
                            if(keyTime>=0&&keyTime<=duration&&delta<distance){distance=delta;m_widgetTimelineTime=keyTime;}
                        }
                        m_widgetTimelineScrub=distance>=7.f;
                    }
                    return;
                }
                if(ty>=32&&ty<48&&tx>=trackLeft){seek();m_widgetTimelineScrub=true;return;}
                if(ty>=164)
                {
                    if(tx<tw/2.f)
                    {
                        m_visualProperty=timelineTracks[m_widgetTimelineTrack];m_visualText=m_widgetTimelineTrack==2||m_widgetTimelineTrack==3?"1":"0";
                        for(auto key=animation[m_visualProperty.c_str()].first();key.exists();key=key.next())
                            if(std::abs(key[0u].number()-m_widgetTimelineTime)<0.00001f)m_visualText=std::to_string(key[1u].number());
                        m_visualInput=9;m_widgetTimelinePlay=false;s.input->setTyping(true);m_status="Enter value at selected time.";
                    }
                    else{m_widgetTimelinePlay=false;m_document.setWidgetKey(m_visualSelection,m_widgetSelection,timelineTracks[m_widgetTimelineTrack],"",m_widgetTimelineTime,m_status);}
                    return;
                }
                return;
            }
        }
        else m_widgetTimelineScrub=false;
        const float previewScale=layout.previewScale,previewWidth=layout.previewWidth,previewHeight=layout.previewHeight;
        const float previewX=layout.previewX,previewY=layout.previewY;
        if(layout.wide&&click&&!m_widgetPreviewDrag&&!m_widgetDragging&&m_widgetPaletteDrag.empty())
        {
            const float barX=layout.centerRight-236,barY=92-modalY();
            if(in(pointerX,pointerY,barX,barY,layout.centerRight,barY+20))
            {
                if(pointerX<barX+60)m_widgetGrid=!m_widgetGrid;
                else if(pointerX<barX+120){if(m_widgetSnap){m_widgetSnap=false;m_widgetSmartGuides=false;}else if(m_widgetSmartGuides){m_widgetSmartGuides=false;m_widgetSnap=true;}else m_widgetSmartGuides=true;}
                else if(pointerX<barX+180)m_widgetSafeZones=!m_widgetSafeZones;
                else{m_widgetZoom=1;m_widgetPanX=m_widgetPanY=0;}
                return;
            }
        }
        if(m_widgetPreviewDrag)
        {
            m_widgetPreviewDx=(pointerX-m_widgetDragX)/layout.previewScaleX;
            m_widgetPreviewDy=(pointerY-m_widgetDragY)/previewScale;
            const bool gridSnap=m_widgetSnap||s.input->raw().keys[static_cast<size_t>(Key::Shift)];
            m_widgetGuideX=m_widgetGuideY=false;
            if(gridSnap)
            {const float step=8.f*m_widgetDragScale;m_widgetPreviewDx=std::round(m_widgetPreviewDx/step)*step;m_widgetPreviewDy=std::round(m_widgetPreviewDy/step)*step;}
            else snapWidgetMove(6.f/layout.previewScaleX,6.f/previewScale);
            if(left)return;
            m_widgetPreviewDrag=false;
            if(m_widgetDragRevision==m_document.revision()&&
                (std::abs(pointerX-m_widgetDragX)>2||std::abs(pointerY-m_widgetDragY)>2))
            {
                if(m_widgetResizeX||m_widgetResizeY)
                {
                    const auto next=widgetResizedBounds();const auto& old=m_widgetResizeBounds;
                    std::vector<BlueprintDocument::WidgetDimensions> dimensions;
                    if(old.w>0&&old.h>0)
                    {
                        const float rx=next.w/old.w,ry=next.h/old.h;
                        for(const auto& part:m_widgetResizeParts)
                        {
                            const auto& box=part.bounds;
                            const float nextPartX=next.x+(box.x-old.x)*rx,nextPartY=next.y+(box.y-old.y)*ry;
                            dimensions.push_back({part.id,part.tx+(nextPartX-box.x)/part.scale,part.ty+(nextPartY-box.y)/part.scale,std::max(1.f,box.w*rx/part.scale),std::max(1.f,box.h*ry/part.scale)});
                        }
                    }
                    if(m_document.resizeVisualWidgets(m_visualSelection,dimensions,m_status))m_status="Widget size updated. Ctrl+Z restores the entire resize.";
                }
                else if(moveWidgetSelection(m_widgetPreviewDx,m_widgetPreviewDy))
                    m_status="Widget position updated. Ctrl+Z undoes the entire drag.";
            }
            else m_status="Widget drag cancelled or unchanged.";
            m_widgetResizeX=m_widgetResizeY=0;m_widgetResizeParts.clear();m_widgetGuideX=m_widgetGuideY=false;return;
        }
        if(m_widgetDragging)
        {
            if(left)return;
            m_widgetDragging=false;
            if((std::abs(x-m_widgetDragX)>6||std::abs(y-m_widgetDragY)>6)&&in(x,y,280,layout.hierarchyStart,610,layout.hierarchyEnd))
            {
                const size_t target=m_widgetFirst+static_cast<size_t>((y-layout.hierarchyStart)/30);
                if(target<=rows.size()&&(!target||!rows[target-1].id.empty()))
                {
                    const float atY=std::fmod(y-layout.hierarchyStart,30.f);
                    const int drop=target?(atY<8?-1:atY>22?1:0):0;
                    if(m_document.reparentVisualWidget(m_visualSelection,m_widgetDragId,target?rows[target-1].id:"",m_status,drop,true))
                        m_status="Widget hierarchy updated.";
                }
            }
            m_widgetDragId.clear();return;
        }
        if(m_widgetMarquee)
        {
            m_widgetMarqueeEndX=std::clamp(pointerX,layout.viewportX,layout.viewportX+layout.viewportWidth);
            m_widgetMarqueeEndY=std::clamp(pointerY,layout.viewportY,layout.viewportY+layout.viewportHeight);
            if(left)return;
            m_widgetMarquee=false;
            const float x1=(std::min(m_widgetMarqueeX,m_widgetMarqueeEndX)-previewX)/layout.previewScaleX,x2=(std::max(m_widgetMarqueeX,m_widgetMarqueeEndX)-previewX)/layout.previewScaleX;
            const float y1=(std::min(m_widgetMarqueeY,m_widgetMarqueeEndY)-previewY)/previewScale,y2=(std::max(m_widgetMarqueeY,m_widgetMarqueeEndY)-previewY)/previewScale;
            if(m_designUi&&x2-x1>2&&y2-y1>2)
            {
                std::vector<DesignRow> allRows;designRows(tree.root(),allRows,0);
                m_widgetMulti.clear();
                for(const auto& row:allRows)if(!row.id.empty())
                {
                    auto* item=m_designUi->find(row.id.c_str());if(!item||!item->paints())continue;
                    bool visible=true;for(auto* parent=item->parent;parent;parent=parent->parent)if(!parent->paints()){visible=false;break;}
                    if(!visible)continue;
                    float sx=0,sy=0;m_designUi->place(*item,sx,sy);const float factor=item->visualScale();
                    if(factor>0&&sx>=x1&&sy>=y1&&sx+item->w*factor<=x2&&sy+item->h*factor<=y2)m_widgetMulti.push_back(row.id);
                }
                m_widgetSelection=m_widgetMulti.empty()?"":m_widgetMulti.back();m_widgetPropertyFirst=0;
                m_status=std::to_string(m_widgetMulti.size())+" widgets selected.";
            }
            return;
        }
        if(!click)
        {
            if(m_widgetAppearance&&in(x,y,630,475,1000,layout.propertyEnd))
            {const size_t rowsVisible=static_cast<size_t>(std::max(1.f,std::floor((layout.propertyEnd-475)/28.f)));const size_t rowsTotal=m_themeState?4u:9u;if(s.input->wheel()<0&&m_widgetPropertyFirst+rowsVisible<rowsTotal)++m_widgetPropertyFirst;if(s.input->wheel()>0&&m_widgetPropertyFirst)--m_widgetPropertyFirst;}
            if(layout.wide&&!m_widgetAppearance&&!m_widgetEvents&&!m_widgetAnchors&&m_widgetChoiceProperty.empty()&&in(x,y,630,439,1000,layout.propertyEnd))
            {
                auto props=widgetDetailsFor(tree.root(),m_widgetSelection,m_widgetAdvanced);
                if(!m_widgetPropertyQuery.empty()){auto extra=widgetDetailsFor(tree.root(),m_widgetSelection,!m_widgetAdvanced);props.insert(props.end(),extra.begin(),extra.end());props.erase(std::remove_if(props.begin(),props.end(),[&](const char* q){const std::string key=q;const std::string pair=key=="minWidth"?" maxWidth max width":key=="minHeight"?" maxHeight max height":key=="translateX"?" translateY render position":"";return !widgetSearchMatch(key+" "+studioPropertyLabel(q)+pair,m_widgetPropertyQuery);}),props.end());}
                for(const std::string key:{"maxWidth","maxHeight","translateY"})props.erase(std::remove_if(props.begin(),props.end(),[&](const char* q){return key==q;}),props.end());
                const size_t capacity=static_cast<size_t>(std::max(1.f,std::floor((layout.propertyEnd-439)/26.f)));
                if(s.input->wheel()<0&&m_widgetPropertyFirst+capacity<props.size())++m_widgetPropertyFirst;
                if(s.input->wheel()>0&&m_widgetPropertyFirst)--m_widgetPropertyFirst;
            }
            return;
        }
        if(m_designUi&&m_designPreviewError.empty()&&overViewport&&
            in(pointerX,pointerY,previewX,previewY,previewX+previewWidth,previewY+previewHeight))
        {
            const float localX=(pointerX-previewX)/layout.previewScaleX,localY=(pointerY-previewY)/previewScale;
            const bool control=s.input->raw().keys[static_cast<size_t>(Key::Control)],alt=s.input->raw().keys[static_cast<size_t>(Key::Alt)];
            if(alt)
            {
                m_widgetMarquee=true;m_widgetMarqueeX=m_widgetMarqueeEndX=pointerX;m_widgetMarqueeY=m_widgetMarqueeEndY=pointerY;return;
            }
            if(!control&&!m_widgetSelection.empty()&&!m_widgetTimeline)
            {
                const auto parts=widgetResizeParts();const auto bounds=widgetBounds(parts);
                if(!parts.empty())for(int iy=-1;iy<=1;++iy)for(int ix=-1;ix<=1;++ix)if(ix||iy)
                {
                    const float hx=bounds.x+bounds.w*(static_cast<float>(ix)+1.f)*0.5f,hy=bounds.y+bounds.h*(static_cast<float>(iy)+1.f)*0.5f;
                    if(std::abs(localX-hx)*layout.previewScaleX<=7.f&&std::abs(localY-hy)*previewScale<=7.f)
                    {
                        m_widgetResizeX=ix;m_widgetResizeY=iy;m_widgetResizeParts=parts;m_widgetResizeBounds=bounds;
                        m_widgetDragX=pointerX;m_widgetDragY=pointerY;m_widgetPreviewDx=m_widgetPreviewDy=0;
                        m_widgetDragRevision=m_document.revision();m_widgetDragScale=1;m_widgetPreviewDrag=true;
                        m_status="Resize selection. Shift snaps to the 8-pixel grid.";return;
                    }
                }
            }
            // Walk in reverse painting order, taking the deepest visible widget
            // with a stable ID. Bounds use native layout, not a second renderer.
            const auto hit=[&](auto&& self,Widget& item)->Widget*
            {
                if(!item.paints())return nullptr;
                float sx=0,sy=0;m_designUi->place(item,sx,sy);
                const float factor=item.visualScale();
                if(factor<=0)return nullptr;
                const bool within=in(localX,localY,sx,sy,sx+item.w*factor,sy+item.h*factor);
                if(!within&&(item.kind==WidgetKind::Scroll||item.kind==WidgetKind::List||item.scaleMode!=UiScaleMode::None))return nullptr;
                for(u32 j=item.children.count();j>0;--j)
                    if(auto* found=self(self,*item.children[j-1]))return found;
                return within&&!item.id.empty()?&item:nullptr;
            };
            if(auto* item=hit(hit,m_designUi->root()))
            {
                const auto slash=item->id.find('/');
                if(slash!=std::string::npos)if(auto* outer=m_designUi->find(item->id.substr(0,slash).c_str()))item=outer;
                selectWidget(item->id,control,true);
                if(control){m_status=widgetGroupActive()?std::to_string(m_widgetMulti.size())+" widgets selected.":"Widget selection updated.";return;}
                if(m_widgetTimeline){m_widgetTimelinePlay=false;m_widgetTimelineTime=0;return;}
                if(widgetLocked(item->id)){m_status="Widget is locked. Unlock it in the hierarchy to move it.";return;}
                m_widgetResizeX=m_widgetResizeY=0;
                m_widgetDragX=pointerX;m_widgetDragY=pointerY;m_widgetPreviewDx=m_widgetPreviewDy=0;
                m_widgetDragRevision=m_document.revision();m_widgetDragScale=std::max(item->visualScale(),0.000001f);m_widgetPreviewDrag=true;
                m_status="Drag or use arrow keys to move. Render position preserves the parent layout.";
            }
            else {selectWidget("");m_widgetMarquee=true;m_widgetMarqueeX=m_widgetMarqueeEndX=pointerX;m_widgetMarqueeY=m_widgetMarqueeEndY=pointerY;}
            return;
        }
        if(in(x,y,510,156,610,189)){m_widgetPreviewState=m_widgetPreviewState>=5?-1:m_widgetPreviewState+1;return;}
        if(in(x,y,752,156,818,189)){const auto panel=StudioPanel::WidgetDetails;const auto bit=1u<<static_cast<unsigned>(panel);if(m_floatPanels&bit){s.platform->closeStudioPanel(panel);m_floatPanels&=~bit;saveLayout(s);}else openFloatingPanel(s,static_cast<unsigned>(panel));return;}
        if(in(x,y,630,156,752,189)){if(m_visualWorkspace){rememberVisualTab();m_visualWorkspace=false;}m_widgetDesigner=false;releaseWidgetPreview();return;}
        if(in(x,y,820,156,1000,156+comboRowHeight)){m_targetResolutionMenu=true;return;}
        if(in(x,y,280,156,500,189))
        {
            if(m_widgetSelection.empty()){m_status="Select a widget first.";return;}
            m_visualProperty=x<390?"Wrap with container":"Replace container";m_visualText="column";m_visualInput=x<390?13:14;s.input->setTyping(true);return;
        }
        if(in(x,y,280,layout.paletteStart,610,layout.paletteEnd))
        {
            for(size_t i=0;i<layout.paletteRows&&m_widgetPaletteFirst+i<paletteCount;++i)
            {
                const float xx=280,yy=layout.paletteStart+24.f*static_cast<float>(i);
                if(in(x,y,xx,yy,xx+330,yy+23)){m_widgetPaletteDrag=designPalette[paletteIndices[m_widgetPaletteFirst+i]];m_status="Click to add or drag to hierarchy / preview.";break;}
            }
            return;
        }
        if(in(x,y,280,layout.hierarchyStart,610,layout.hierarchyEnd))
        {
            const auto row=m_widgetFirst+static_cast<size_t>((y-layout.hierarchyStart)/30);
            if(row>=count)return;
            const std::string selectedId=row?rows[row-1].id:"";
            if(x<550&&s.input->raw().keys[static_cast<size_t>(Key::Control)]){selectWidget(selectedId,true);return;}
            selectWidget(selectedId);
            if(row)
            {
                const auto& entry=rows[row-1];
                const float indent=std::min(100.f,12.f*entry.depth);
                if(x>=280+indent&&x<304+indent&&entry.hasChildren)
                {
                    const auto key=m_visualSelection+"/"+entry.id;
                    const auto it=std::find(m_widgetCollapsed.begin(),m_widgetCollapsed.end(),key);
                    if(it==m_widgetCollapsed.end())m_widgetCollapsed.push_back(key);else m_widgetCollapsed.erase(it);
                    return;
                }
                if(x>=580)
                {
                    const auto lockKey=m_visualSelection+"/"+entry.id;
                    const auto it=std::find(m_widgetLocks.begin(),m_widgetLocks.end(),lockKey);
                    if(it==m_widgetLocks.end())m_widgetLocks.push_back(lockKey);else m_widgetLocks.erase(it);
                    m_status=widgetLocked(entry.id)?"Widget locked against movement and resizing.":"Widget unlocked.";return;
                }
                if(x>=550)
                {
                    const auto visible=designItem(tree.root(),entry.id)["visible"];
                    if(m_document.setVisualWidgetProperty(m_visualSelection,entry.id,"visible",!visible.exists()||visible.flag()?"false":"true",m_status))
                        m_status="Visibility changed without moving other widgets. Ctrl+Z to undo.";
                    return;
                }
            }
            NX_INFO("Blueprint Studio: widget hierarchy selected %s",m_widgetSelection.empty()?"<root>":m_widgetSelection.c_str());
            if(!m_widgetSelection.empty()&&!widgetLocked(m_widgetSelection)){m_widgetDragging=true;m_widgetDragId=m_widgetSelection;m_widgetDragX=x;m_widgetDragY=y;}
            m_widgetTimelinePlay=false;m_widgetTimelineTime=0;
            return;
        }
        if(layout.hierarchyDetached&&in(x,y,280,layout.hierarchyStart,610,layout.hierarchyEnd+75))return;
        if(widgetGroupActive()&&in(x,y,280,layout.hierarchyEnd,610,layout.hierarchyEnd+60))
        {
            const unsigned column=std::min(3u,static_cast<unsigned>((x-280)/82.5f)),row=y<layout.hierarchyEnd+30?0u:1u;
            const unsigned modes[]={0,1,2,6,3,4,5,7};alignWidgetSelection(modes[row*4+column]);return;
        }
        const float moveY=layout.hierarchyEnd+26;
        if(!m_widgetSelection.empty()&&in(x,y,280,moveY,440,moveY+33))
        {if(m_document.moveVisualWidget(m_visualSelection,m_widgetSelection,-1,m_status))m_status="Moved widget up.";return;}
        if(!m_widgetSelection.empty()&&in(x,y,450,moveY,610,moveY+33))
        {if(m_document.moveVisualWidget(m_visualSelection,m_widgetSelection,1,m_status))m_status="Moved widget down.";return;}
        if(!m_widgetSelection.empty()&&in(x,y,280,layout.hierarchyEnd,610,layout.hierarchyEnd+25))
        {
            std::string created;
            if(m_document.duplicateVisualWidget(m_visualSelection,m_widgetSelection,created,m_status))
            {m_widgetMulti.clear();m_widgetSelection=created;m_widgetTimelinePlay=false;m_widgetTimelineTime=0;m_status="Duplicated widget subtree.";}
            return;
        }
        if(in(x,y,630,420,1000,438)){if((m_widgetTimeline&&!layout.wide)||m_widgetAnchors){m_widgetTimeline=m_widgetTimelinePlay=m_widgetAnchors=false;return;}m_widgetPropertyFirst=0;m_widgetEvents=x>=907.5f;m_widgetAppearance=x>=815.f&&x<907.5f;m_widgetAdvanced=x>=722.5f&&x<815.f;m_widgetUnbind=m_widgetNavigation=false;return;}
        if(m_widgetAppearance)
        {
            if(m_widgetSelection.empty())return;
            const auto themeId=widgetThemeId(),styleName=widgetStyleName();
            if(in(x,y,630,439,1000,472))
            {
                if(themeId.empty())
                {
                    std::string created;
                    if(m_document.createVisualAsset("theme",created,m_status)&&m_document.setVisualTheme(m_visualSelection,created,m_status))m_status="Created a theme for this widget page. Styles may be shared by multiple widgets.";
                }
                else {m_themeState=(m_themeState+1)%6;m_widgetPropertyFirst=0;m_widgetPreviewState=static_cast<int>(m_themeState);}
                return;
            }
            if(themeId.empty()||styleName.empty())return;
            const unsigned appearancePropertyCount=m_themeState?8u:18u;
            if(!in(x,y,630,475,1000,layout.propertyEnd))return;
            const auto index=(m_widgetPropertyFirst+static_cast<size_t>((y-475)/28))*2+static_cast<unsigned>(x>=815);
            if(index>=appearancePropertyCount)return;
            const char* prop=index<16?themeProps[index]:index==16?"font":"image";
            m_visualProperty=prop;m_themeStyle=styleName;m_widgetThemeEditId=themeId;
            const auto* asset=m_document.visualAsset(themeId);JsonTree themeTree;
            if(!asset||!themeTree.parse(asset->source.data(),asset->source.size()))return;
            const auto base=themeTree.root()["styles"][styleName.c_str()];
            const auto state=m_themeState?base[themeStates[m_themeState]]:base;
            const auto field=state[prop];m_visualText=field.isNumber()?std::to_string(field.exact()):field.text();
            if(themeColorProperty(prop)&&!m_visualText.empty()&&m_visualText.front()=='#')m_visualText.erase(0,1);
            if(themeMediaProperty(prop))
            {
                m_themeMediaFiles.clear();m_themeMediaFirst=0;std::vector<std::string> available;std::string error;
                if(blueprintListAssets(*s.platform,m_document.assetRoot,assetScreen(),available,error))
                    for(const auto& file:available)if(themeMediaMatch(prop,file))m_themeMediaFiles.push_back(file);
            }
            m_visualInput=7;s.input->setTyping(true);m_status="Edit shared style "+styleName+"; blank restores the default.";return;
        }
        if(m_widgetTimeline&&!layout.wide)
        {
            if(m_widgetSelection.empty())return;
            if(in(x,y,630,439,810,472)){m_widgetTimelineTrack=(m_widgetTimelineTrack+1)%5;return;}
            if(in(x,y,820,439,1000,472))
            {m_visualProperty="duration";m_visualText=std::to_string(duration);m_visualInput=9;m_widgetTimelinePlay=false;s.input->setTyping(true);return;}
            if(in(x,y,630,475,1000,510))
            {
                m_widgetTimelineTime=std::min(duration,std::round(duration*std::clamp((x-640)/350.f,0.f,1.f)*100)/100);
                float distance=7.f;
                for(auto key=animation[timelineTracks[m_widgetTimelineTrack]].first();key.exists();key=key.next())
                {
                    const float time=key[0u].number(),delta=std::abs(x-(640+350*time/duration));
                    if(time>=0&&time<=duration&&delta<distance){distance=delta;m_widgetTimelineTime=time;}
                }
                m_widgetTimelinePlay=false;return;
            }
            if(in(x,y,630,512,745,545))
            {m_document.setWidgetKey(m_visualSelection,m_widgetSelection,"loop",animation["loop"].flag()?"false":"true",0,m_status);return;}
            if(in(x,y,752,512,870,545))
            {if(m_widgetTimelineTime>=duration)m_widgetTimelineTime=0;m_widgetTimelineLast=now;m_widgetTimelinePlay=!m_widgetTimelinePlay;return;}
            if(in(x,y,877,512,1000,545))
            {
                m_visualProperty=timelineTracks[m_widgetTimelineTrack];m_visualText=m_widgetTimelineTrack==2||m_widgetTimelineTrack==3?"1":"0";
                for(auto key=animation[m_visualProperty.c_str()].first();key.exists();key=key.next())
                    if(std::abs(key[0u].number()-m_widgetTimelineTime)<0.00001f)m_visualText=std::to_string(key[1u].number());
                m_visualInput=9;m_widgetTimelinePlay=false;s.input->setTyping(true);m_status="Enter value at the selected time.";return;
            }
            if(in(x,y,630,548,810,581))
            {m_widgetTimelinePlay=false;m_document.setWidgetKey(m_visualSelection,m_widgetSelection,timelineTracks[m_widgetTimelineTrack],"",m_widgetTimelineTime,m_status);return;}
            if(in(x,y,820,548,1000,581)){m_widgetTimelineTime=0;m_widgetTimelinePlay=false;return;}
            if(in(x,y,630,584,1000,617)){const auto autoPlay=animation["autoPlay"];m_document.setWidgetKey(m_visualSelection,m_widgetSelection,"autoPlay",!autoPlay.exists()||autoPlay.flag()?"false":"true",0,m_status);return;}
            return;
        }
        if(m_widgetAnchors)
        {
            if(m_widgetSelection.empty())return;
            const char* const anchors[]={"top-left","top-center","top-right","middle-left","center","middle-right","bottom-left","bottom-center","bottom-right"};
            if(in(x,y,630,439,1000,547))
            {
                const auto index=static_cast<size_t>((y-439)/36)*3+static_cast<size_t>((x-630)/123.34f);
                if(index<9&&m_document.setVisualWidgetProperty(m_visualSelection,m_widgetSelection,"anchor",anchors[index],m_status))m_status="Anchor updated.";
                return;
            }
            if(in(x,y,630,548,810,581))
            {
                if(m_document.setVisualWidgetProperty(m_visualSelection,m_widgetSelection,"anchor","",m_status))m_status="Anchor cleared.";
                return;
            }
            if(in(x,y,820,548,1000,581))
            {
                const unsigned axis=x<910?0u:1u;
                m_visualProperty=axis==0?"offsetX":"offsetY";m_visualText="0";
                const auto offset=designItem(tree.root(),m_widgetSelection)["offset"];
                if(offset.isArray())m_visualText=std::to_string(offset[axis].exact());
                m_visualInput=4;s.input->setTyping(true);
                m_status="Edit offset axis; stretch axes use symmetric insets.";return;
            }
            if(in(x,y,630,584,1000,617))
            {
                const size_t at=std::min<size_t>(2,static_cast<size_t>((x-630)/123.34f));const char* modes[]={"stretch-x","stretch-y","stretch-both"};
                m_document.setVisualWidgetProperty(m_visualSelection,m_widgetSelection,"anchor",modes[at],m_status);
            }
            return;
        }
        if(m_widgetEvents)
        {
            if(in(x,y,630,584,1000,617)){m_widgetNavigation=!m_widgetNavigation;return;}
            if(m_widgetNavigation)
            {
                if(m_widgetSelection.empty()||!in(x,y,630,439,1000,511))return;
                const size_t at=static_cast<size_t>((y-439)/36)*2+static_cast<size_t>((x-630)/185);
                if(at>=4)return;
                m_visualProperty=navigationDesignProps[at];
                m_visualText=designItem(tree.root(),m_widgetSelection)[m_visualProperty.c_str()].text();
                m_visualInput=4;s.input->setTyping(true);m_status="Enter target widget ID, @stop, or blank for automatic.";return;
            }
            if(in(x,y,630,548,1000,581)){m_widgetUnbind=!m_widgetUnbind;return;}
            if(m_widgetSelection.empty()||!in(x,y,630,439,1000,547))return;
            const size_t index=static_cast<size_t>((y-439)/36)*3+static_cast<size_t>((x-630)/123.34f);
            if(index>=sizeof(designEvents)/sizeof(designEvents[0]))return;
            if(m_widgetUnbind)
            {
                if(m_document.clearVisualWidgetEvent(m_visualSelection,m_widgetSelection,designEvents[index],m_status))m_status="Event unbound; function graph preserved.";
            }
            else
            {
                size_t target=0;
                if(m_document.openVisualWidgetEvent(assetScreen(),m_visualSelection,m_widgetSelection,designEvents[index],target,m_status))
                {
                    rememberVisualTab();leaveVisualTab();selectGraph(target);
                    m_status="Widget callback graph opened. Connect actions to its entry.";
                }
            }
            return;
        }
        auto properties=widgetDetailsFor(tree.root(),m_widgetSelection,m_widgetAdvanced);
        if(!m_widgetPropertyQuery.empty()){auto extra=widgetDetailsFor(tree.root(),m_widgetSelection,!m_widgetAdvanced);properties.insert(properties.end(),extra.begin(),extra.end());properties.erase(std::remove_if(properties.begin(),properties.end(),[&](const char* q){const std::string key=q;const std::string pair=key=="minWidth"?" maxWidth max width":key=="minHeight"?" maxHeight max height":key=="translateX"?" translateY render position":"";return !widgetSearchMatch(key+" "+studioPropertyLabel(q)+pair,m_widgetPropertyQuery);}),properties.end());}
        if(layout.wide){for(const std::string key:{"maxWidth","maxHeight","translateY"})properties.erase(std::remove_if(properties.begin(),properties.end(),[&](const char* q){return key==q;}),properties.end());}
        const unsigned propertyColumns=studioPropertyColumns(layout.wide,kHeight);
        const float propertyWidth=370.f/static_cast<float>(propertyColumns),propertyStep=layout.wide?26.f:36.f;
        const size_t visibleRows=static_cast<size_t>(std::max(1.f,std::floor((layout.propertyEnd-439)/propertyStep)));
        const size_t visibleProps=visibleRows*propertyColumns;
        if(m_widgetPropertyFirst>=properties.size())m_widgetPropertyFirst=0;
        if(layout.wide&&in(x,y,630,439,1000,layout.propertyEnd))
        {
            if(s.input->wheel()<0&&m_widgetPropertyFirst+visibleProps<properties.size())++m_widgetPropertyFirst;
            if(s.input->wheel()>0&&m_widgetPropertyFirst)--m_widgetPropertyFirst;
        }
        if(!m_widgetSelection.empty()&&in(x,y,630,439,1000,layout.propertyEnd))
        {
            const size_t column=static_cast<size_t>((x-630)/propertyWidth),row=static_cast<size_t>((y-439)/propertyStep);
            const size_t prop=m_widgetPropertyFirst+row*propertyColumns+column;if(prop>=properties.size())return;
            m_visualProperty=properties[prop];
            if(layout.wide&&x>=890){if(m_visualProperty=="minWidth")m_visualProperty="maxWidth";else if(m_visualProperty=="minHeight")m_visualProperty="maxHeight";else if(m_visualProperty=="translateX")m_visualProperty="translateY";}
            JsonTree::Value selected;
            const auto find=[&](auto&& self,JsonTree::Value node)->void
            {
                if(node.isObject()&&node["id"].isString()&&m_widgetSelection==node["id"].text())selected=node;
                if(node.isArray()||node.isObject())for(auto child=node.first();child.exists();child=child.next())self(self,child);
            };
            find(find,tree.root());if(!selected.exists())return;
            if(widgetBoolProperty(m_visualProperty)){m_document.setVisualWidgetProperty(m_visualSelection,m_widgetSelection,m_visualProperty,widgetBoolValue(selected,m_visualProperty)?"false":"true",m_status);return;}
            if(!widgetChoiceOptions(m_visualProperty).empty()&&(layout.wide||m_visualProperty!="anchor"))
            {
                m_widgetChoiceProperty=m_visualProperty;
                const float fieldX=630+propertyWidth*static_cast<float>(column)+(layout.wide?150.f:2.f);
                m_widgetChoiceX=630+layout.rightDx+(fieldX-630)*layout.rightScale;
                m_widgetChoiceY=439+propertyStep*static_cast<float>(row)+(layout.wide?1.f:15.f)+layout.propsDy;
                m_widgetChoiceWidth=(layout.wide?216.f:propertyWidth-4)*layout.rightScale;
                m_widgetChoiceHeight=layout.wide?comboRowHeight:18.f;
                return;
            }
            if(m_visualProperty=="offset"&&layout.wide){const unsigned axis=x<890?0u:1u;m_visualProperty=axis==0?"offsetX":"offsetY";m_visualText=std::to_string(selected["offset"][axis].exact());m_visualInput=17;m_widgetInlineReplace=true;s.input->setTyping(true);return;}
            if(layout.wide&&m_visualProperty=="grow"&&x<890){m_document.setVisualWidgetProperty(m_visualSelection,m_widgetSelection,"grow",selected["grow"].number()>0?"0":"1",m_status);return;}
            const auto field=selected[m_visualProperty.c_str()];
            m_visualText=field.isString()?field.text():field.isNumber()?std::to_string(field.exact()):
                field.type()==JsonTree::Type::Bool?(field.flag()?"true":"false"):"";
            if((m_visualProperty=="padding"||m_visualProperty=="gridSlot"||m_visualProperty=="offset")&&field.isArray())
                for(auto part=field.first();part.exists();part=part.next())
                {if(!m_visualText.empty())m_visualText+=",";m_visualText+=std::to_string(part.exact());}
            if(m_visualProperty=="text"&&!field.exists())
                for(const char* key:{"label","paragraph","button","toggle","field"})if(selected[key].isString()){m_visualText=selected[key].text();break;}
            m_visualInput=layout.wide&&widgetInlineProperty(m_visualProperty)?17:4;m_widgetInlineReplace=true;s.input->setTyping(true);m_status=m_visualProperty=="padding"?"Padding: one number, X,Y, or left,top,right,bottom.":m_visualProperty=="grow"?"Slot size: 0 = Auto; positive = relative Fill weight.":m_visualProperty=="gridSlot"?"Grid: row,column,rowSpan,columnSpan (zero-based; blank = Auto).":m_visualProperty=="scaleMode"?"Scale Box: fit or down-only (blank = fit).":"Edit property; blank uses default (except text).";
        }
    }
    void BlueprintWorkspace::drawInspectorField(Canvas& c,float x,float y,float w,float h,const std::string& value,bool active,const char* prefix,bool hover,float horizontalScale)
    {
        const Color ink{0.88f,0.92f,0.97f,1},mutedInk{0.65f,0.72f,0.80f,1},highlight{0.38f,0.72f,1,1};
        studioButton(c,x,y,w,h,active||hover?studioSelected:studioField,active?highlight:studioBorder);
        c.push();c.translate(x,y);c.scale(1.f/horizontalScale,1);x=0;y=0;w*=horizontalScale;
        float offset=5;
        if(prefix&&*prefix)
        {
            const Color axisInk=prefix[0]=='X'?Color{0.95f,0.42f,0.40f,1}:prefix[0]=='Y'?Color{0.45f,0.85f,0.55f,1}:prefix[0]=='Z'?Color{0.48f,0.70f,1,1}:mutedInk;
            // Measure the rendered prefix, rather than assuming every font
            // fits a fixed label width. Keep label and value clips disjoint.
            const float labelWidth=c.measure(*m_font,prefix).x;
            offset=std::min(std::max(5.f,w-5.f),std::max(prefix[1]?36.f:17.f,labelWidth+11.f));
            if(offset>8.f)
            {
                c.push();c.clip(x+5,y,offset-8,h);
                c.text(*m_font,prefix,x+5,y+3,axisInk);c.pop();
            }
        }
        if(w-offset>5.f)
        {
            c.push();c.clip(x+offset,y,w-offset-3,h);
            drawEntryText(c,value.c_str(),x+offset,y+3,ink,active,nullptr,Align::Left,w-offset-5);c.pop();
        }
        c.pop();
    }
    void BlueprintWorkspace::drawWidgetDesigner(Canvas& c)
    {
        // Panel widths change the available geometry, not the glyph or icon aspect ratio.
        float panelScaleX=1,panelScaleY=1;
        const auto panelText=[&](const char* label,float x,float y,Color ink,Align align=Align::Left)
        {
            c.push();c.translate(x,y);c.scale(1.f/panelScaleX,1.f/panelScaleY);c.text(*m_font,label,0,0,ink,align);c.pop();
        };
        const auto panelIcon=[&](const std::string& kind,float x,float y,Color ink)
        {
            c.push();c.translate(x,y);c.scale(1.f/panelScaleX,1.f/panelScaleY);editorWidgetIcon(c,kind,0,0,ink);c.pop();
        };
        const auto button=[&](float x,float y,float width,const char* label)
        {studioButton(c,x,y,width,33,studioAction);c.clip(x,y,width,33);panelText(label,x+width*0.5f,y+7,text,Align::Center);c.noClip();};
        const auto layout=widgetLayout();
        const auto searchField=[&](float sx,float sy,float sw,const std::string& query,const char* placeholder,int mode)
        {
            studioButton(c,sx,sy,sw,23,studioField,m_visualInput==mode?accent:studioBorder);
            c.push();c.clip(sx+5,sy,sw-10,23);c.translate(sx+5,sy+2);c.scale(1.f/panelScaleX,1);drawEntryText(c,query.c_str(),0,0,text,m_visualInput==mode,placeholder,Align::Left,(sw-12)*panelScaleX);c.pop();
        };
        if(layout.wide)
        {
            c.rect(280+layout.leftDx-6,156+layout.leftDy-6,330*layout.leftScale+12,kBottom-112,studioPanel);
            c.rect(630+layout.rightDx-6,156+layout.rightDy-6,370*layout.rightScale+12,kBottom-112,studioPanel);
            c.rect(layout.centerLeft-8,112-modalY(),4,kBottom-160,studioBorder);
            c.rect(layout.centerRight+4,112-modalY(),4,kBottom-160,studioBorder);
        }
        c.push();c.translate(layout.leftDx+280,layout.leftDy);c.scale(layout.leftScale,1);c.translate(-280,0);panelScaleX=layout.leftScale;
        button(280,156,106,"Wrap with");button(390,156,110,"Replace");
        button(510,156,100,m_widgetPreviewState<0?"Live style":themeStates[m_widgetPreviewState]);
        const auto* page=m_document.visualAsset(m_visualSelection);
        JsonTree tree;std::vector<DesignRow> rows;
        if(page&&tree.parse(page->source.data(),page->source.size()))designRows(tree.root(),rows,0);
        if(m_widgetHierarchyQuery.empty())filterCollapsedWidgets(rows,m_widgetCollapsed,m_visualSelection);
        else filterWidgetRows(rows,m_widgetHierarchyQuery);
        const auto paletteIndices=filteredWidgetPalette(m_widgetPaletteCategory,m_widgetPaletteQuery);
        if(layout.paletteDetached)panelText("Palette detached",285,194,muted);
        else if(layout.wide)searchField(280,192,330,m_widgetPaletteQuery,"Search palette...",18);
        for(size_t i=0;i<layout.paletteRows&&m_widgetPaletteFirst+i<paletteIndices.size();++i)
        {
            const auto at=paletteIndices[m_widgetPaletteFirst+i];
            const float xx=280,yy=layout.paletteStart+24.f*static_cast<float>(i);
            studioButton(c,xx,yy,330,23,m_widgetPaletteDrag==designPalette[at]?studioSelected:studioRaised);
            panelIcon(designPalette[at],xx+5,yy+5,accent);
            c.clip(xx+23,yy,302,23);panelText(paletteLabels[at],xx+23,yy+2,text);c.noClip();
        }
        if(layout.wide&&!layout.paletteDetached&&!layout.hierarchyDetached)c.rect(280,layout.paletteEnd-4,330,3,studioBorder);
        studioSection(c,280,layout.paletteEnd,330,19);
        c.push();c.clip(280,layout.paletteEnd,110,19);panelText("HIERARCHY v",284,layout.paletteEnd+2,accent);c.pop();
        studioButton(c,390,layout.paletteEnd,68,19,studioRaised);c.push();c.clip(390,layout.paletteEnd,68,19);panelText(paletteCategories[m_widgetPaletteCategory],424,layout.paletteEnd+2,text,Align::Center);c.pop();
        studioButton(c,460,layout.paletteEnd,73,19,studioRaised);c.push();c.clip(460,layout.paletteEnd,73,19);panelText(layout.paletteDetached?"P Dock":"P Float",496,layout.paletteEnd+2,text,Align::Center);c.pop();
        studioButton(c,535,layout.paletteEnd,75,19,studioRaised);c.push();c.clip(535,layout.paletteEnd,75,19);panelText(layout.hierarchyDetached?"H Dock":"H Float",572,layout.paletteEnd+2,text,Align::Center);c.pop();
        if(layout.hierarchyDetached)panelText("Hierarchy detached",285,layout.paletteEnd+22,muted);
        else if(layout.wide)searchField(280,layout.paletteEnd+20,330,m_widgetHierarchyQuery,"Search hierarchy...",19);
        for(size_t i=0;i<layout.hierarchyRows&&i+m_widgetFirst<rows.size()+1;++i)
        {
            const size_t at=i+m_widgetFirst;const float y=layout.hierarchyStart+30*static_cast<float>(i);
            const auto id=!at?"":rows[at-1].id;
            const auto label=!at?"Page Root":rows[at-1].kind+" / "+(rows[at-1].label.empty()?id:rows[at-1].label);
            c.roundRect(280,y,330,27,4,widgetSelected(id)?studioSelected:studioChrome);if(widgetSelected(id))c.rect(280,y+3,3,21,accent);
            const float indent=at?std::min(100.f,12.f*rows[at-1].depth):0.f;
            if(at&&rows[at-1].hasChildren)
            {
                const auto key=m_visualSelection+"/"+id;
                const bool closed=std::find(m_widgetCollapsed.begin(),m_widgetCollapsed.end(),key)!=m_widgetCollapsed.end();
                if(closed){c.line(289+indent,y+8,295+indent,y+13,1.5f,muted);c.line(295+indent,y+13,289+indent,y+18,1.5f,muted);}
                else{c.line(287+indent,y+10,292+indent,y+16,1.5f,muted);c.line(292+indent,y+16,297+indent,y+10,1.5f,muted);}
            }
            panelIcon(at?rows[at-1].kind:"stack",307+indent,y+6,accent);
            c.clip(326+indent,y,220-indent,27);panelText(label.c_str(),326+indent,y+4,text);c.noClip();
            if(at)
            {
                const auto flag=designItem(tree.root(),id)["visible"];
                const bool shown=!flag.exists()||flag.flag();
                const Color eye=shown?text:muted;
                c.push();c.translate(563,y+13);c.scale(1.f/panelScaleX,1);c.translate(-563,-(y+13));
                c.line(554,y+13,562,y+8,1,eye);c.line(562,y+8,574,y+13,1,eye);
                c.line(554,y+13,562,y+18,1,eye);c.line(562,y+18,574,y+13,1,eye);
                if(shown)c.circle(563,y+13,3,eye);else c.line(555,y+5,573,y+21,1.5f,eye);
                c.pop();
                const auto enabledFlag=designItem(tree.root(),id)["enabled"];
                if(enabledFlag.exists()&&!enabledFlag.flag())panelText("OFF",520,y+4,muted);
                const bool locked=widgetLocked(id);const Color lockInk=locked?accent:muted;
                c.push();c.translate(593,y+13);c.scale(1.f/panelScaleX,1);c.translate(-593,-(y+13));c.roundLine(587,y+11,12,10,2,1,lockInk);c.roundLine(locked?590.f:594.f,y+4,6,8,3,1,lockInk);c.pop();
            }
        }
        if(m_widgetDragging||!m_widgetPaletteDrag.empty())
        {
            const float mx=280+(m_studioPointerX-modalX()-280-layout.leftDx)/layout.leftScale,my=m_studioPointerY-modalY()-layout.leftDy;
            if(in(mx,my,280,layout.hierarchyStart,610,layout.hierarchyEnd))
            {
                const float rowY=layout.hierarchyStart+30.f*std::floor((my-layout.hierarchyStart)/30.f),part=my-rowY;
                if(part<8||part>22)c.rect(282,rowY+(part>22?27.f:0.f),326,2,accent);
                else c.roundLine(281,rowY,328,27,3,2,accent);
            }
        }
        if(!layout.hierarchyDetached&&widgetGroupActive())
        {
            const char* labels[]={"Left","Center X","Right","Space X","Top","Center Y","Bottom","Space Y"};
            for(unsigned i=0;i<8;++i){const float xx=280+82.5f*(i%4),yy=layout.hierarchyEnd+30.f*(i/4);studioButton(c,xx,yy,80,28,studioRaised);panelText(labels[i],xx+40,yy+5,text,Align::Center);}
        }
        else if(!layout.hierarchyDetached&&!m_widgetSelection.empty())
        {
            studioButton(c,280,layout.hierarchyEnd,330,25,studioRaised);panelText("Duplicate",445,layout.hierarchyEnd+3,text,Align::Center);
            button(280,layout.hierarchyEnd+26,160,"Move up");button(450,layout.hierarchyEnd+26,160,"Move down");
        }
        c.pop();
        c.push();c.translate(layout.rightDx+630,layout.rightDy);c.scale(layout.rightScale,1);c.translate(-630,0);panelScaleX=layout.rightScale;
        button(630,156,120,"Back to content");button(752,156,66,(m_floatPanels&(1u<<static_cast<unsigned>(StudioPanel::WidgetDetails)))?"Dock":"Float");studioCombo(c,*m_font,820,156,180,m_document.target().resolutionName());
        const float actionsY=layout.wide?194.f:620.f;
        button(630,actionsY,98,"Anchors");button(730,actionsY,88,"Timeline");button(820,actionsY,88,"Delete");button(910,actionsY,90,"UI report");
        c.pop();panelScaleX=1;
        const auto& target=m_document.target();
        const float width=static_cast<float>(target.width()),height=static_cast<float>(target.height()),scale=layout.previewScale,screenWidth=layout.previewWidth;
        const auto resolutionMenu=[&](){
            if(!m_targetResolutionMenu)return;
            c.push();c.translate(layout.rightDx+630,layout.rightDy);c.scale(layout.rightScale,1);c.translate(-630,0);panelScaleX=layout.rightScale;
            const float mx=630+(m_studioPointerX-modalX()-630-layout.rightDx)/layout.rightScale;
            const float my=m_studioPointerY-modalY()-layout.rightDy;
            const auto optionRow=[&](unsigned index,const std::string& label,bool selected){
                const float yy=156+comboRowHeight*(1+index);
                studioComboOption(c,*m_font,820,yy,180,label,selected,in(mx,my,820,yy,1000,yy+comboRowHeight));
            };
            for(unsigned i=0;i<BlueprintTarget::resolutionCount;++i)
            {
                auto option=target;option.resolution=i;
                optionRow(i,std::string(option.resolutionName())+(option.highResolutionWarning()?" (!)":""),target.resolution==i);
            }
            if(target.resolution==3)
                for(unsigned i=0;i<3;++i)
                {
                    auto option=target;option.resolution=i;
                    const std::string label=std::string(m_widgetGuideMask&(1u<<i)?"[x] Guide: ":"[ ] Guide: ")+option.resolutionName();
                    optionRow(BlueprintTarget::resolutionCount+i,label,(m_widgetGuideMask&(1u<<i))!=0);
                }
            c.pop();panelScaleX=1;
        };
        const float px=layout.previewX,py=layout.previewY;
        if(layout.wide)
        {
            c.rect(layout.centerLeft,112-modalY(),layout.centerRight-layout.centerLeft,m_widgetTimeline?layout.timelineY+modalY()-120:kBottom-160,{0.065f,0.065f,0.07f,1});
            c.clip(layout.centerLeft+6,92-modalY(),std::max(0.f,layout.centerRight-layout.centerLeft-246),20);panelText((std::string("DESIGN PREVIEW / ")+target.resolutionName()).c_str(),layout.centerLeft+12,92-modalY(),muted);c.noClip();
            const std::string fitLabel=m_widgetZoom==1&&m_widgetPanX==0&&m_widgetPanY==0?"Fit":std::to_string(static_cast<int>(m_widgetZoom*100))+"%";
            const char* tools[]={"Grid",m_widgetSnap?"Snap 8":m_widgetSmartGuides?"Smart":"Snap off","Safe",fitLabel.c_str()};const bool states[]={m_widgetGrid,m_widgetSnap||m_widgetSmartGuides,m_widgetSafeZones,false};
            for(unsigned i=0;i<4;++i){const float tx=layout.centerRight-236+60.f*i;studioButton(c,tx,92-modalY(),i==3?54.f:58.f,19,states[i]?studioSelected:studioRaised);panelText(tools[i],tx+27,93-modalY(),text,Align::Center);}
        }
        c.push();
        if(layout.wide)
        {
            c.clip(layout.viewportX,layout.viewportY,layout.viewportWidth,layout.viewportHeight);
            c.rect(px-1,py-1,screenWidth+2,layout.previewHeight+2,{0.34f,0.36f,0.39f,1});
        }
        c.rect(layout.wide?px:630,layout.wide?py:202,layout.wide?screenWidth:370,layout.wide?layout.previewHeight:219,{0.055f,0.075f,0.105f,1});
        if(m_designUi&&m_designPreviewError.empty())
        {
            c.push();c.clip(px,py,screenWidth,layout.previewHeight);c.translate(px,py);c.scale(layout.previewScaleX,scale);
            m_designUi->drawDesign(c,0,0,width,height,m_widgetSelection.c_str(),m_widgetPreviewState,m_widgetTimeline?m_widgetTimelineTime:0);
            if(m_widgetGrid){const Color gridInk{0.45f,0.62f,0.82f,0.22f};for(float gx=0;gx<width;gx+=16)c.line(gx,0,gx,height,0.7f,gridInk);for(float gy=0;gy<height;gy+=16)c.line(0,gy,width,gy,0.7f,gridInk);}
            if(m_widgetSafeZones){c.roundLine(width*0.05f,height*0.05f,width*0.9f,height*0.9f,0,1,{1,0.7f,0.2f,0.8f});c.roundLine(width*0.1f,height*0.1f,width*0.8f,height*0.8f,0,1,{1,0.7f,0.2f,0.6f});}
            if(!m_widgetSelection.empty())if(auto* selected=m_designUi->find(m_widgetSelection.c_str()))
            {
                float sx=0,sy=0;m_designUi->place(*selected,sx,sy);
                const float selectedWidth=selected->w*selected->visualScale(),selectedHeight=selected->h*selected->visualScale();
                c.roundLine(sx,sy,selectedWidth,selectedHeight,0,2,widgetLocked(m_widgetSelection)?muted:accent);
                if(m_widgetNavigation)
                {
                    const auto source=designItem(tree.root(),m_widgetSelection);
                    const Color ink[]={ {0.3f,0.9f,0.5f,1},{1.f,0.72f,0.2f,1},{0.35f,0.75f,1.f,1},{0.9f,0.5f,0.9f,1} };
                    for(unsigned i=0;i<4;++i)
                    {
                        const auto rule=source[navigationDesignProps[i]];
                        if(!rule.isString())continue;
                        const std::string name=rule.text();
                        if(name.empty()||name=="@auto"||name=="@stop")continue;
                        const auto* dest=m_designUi->find(name.c_str());if(!dest)continue;
                        float dx=0,dy=0;m_designUi->place(*dest,dx,dy);
                        dx+=dest->w*dest->visualScale()*0.5f;dy+=dest->h*dest->visualScale()*0.5f;
                        const float ax=sx+selectedWidth*0.5f,ay=sy+selectedHeight*0.5f;
                        c.line(ax,ay,dx,dy,3,ink[i]);c.circle(dx,dy,6,ink[i]);
                    }
                }
            }
            if(widgetGroupActive())for(const auto& id:m_widgetMulti)if(id!=m_widgetSelection)
            {
                auto* item=m_designUi->find(id.c_str());if(!item)continue;
                float sx=0,sy=0;m_designUi->place(*item,sx,sy);const float factor=item->visualScale();
                c.roundLine(sx,sy,item->w*factor,item->h*factor,0,2,widgetLocked(id)?muted:accent);
            }
            if(!m_widgetTimeline)
            {
                const bool resizing=m_widgetPreviewDrag&&(m_widgetResizeX||m_widgetResizeY);
                const auto parts=resizing?m_widgetResizeParts:widgetResizeParts();
                const auto bounds=widgetBounds(parts);
                if(!parts.empty())
                {
                    const auto next=resizing?widgetResizedBounds():bounds;
                    if(widgetGroupActive())c.roundLine(bounds.x,bounds.y,bounds.w,bounds.h,0,1,accent);
                    if(m_widgetPreviewDrag)
                    {
                        for(const auto& part:parts)
                        {
                            const auto& box=part.bounds;
                            const float rx=resizing?next.w/bounds.w:1.f,ry=resizing?next.h/bounds.h:1.f;
                            const float gx=resizing?next.x+(box.x-bounds.x)*rx:box.x+m_widgetPreviewDx,gy=resizing?next.y+(box.y-bounds.y)*ry:box.y+m_widgetPreviewDy;
                            c.rect(gx,gy,box.w*rx,box.h*ry,{0.25f,0.85f,0.55f,0.12f});c.roundLine(gx,gy,box.w*rx,box.h*ry,0,2,accent);
                        }
                        if(m_widgetGuideX)c.line(m_widgetGuideAtX,0,m_widgetGuideAtX,height,1.f/scale,{1,0.65f,0.2f,1});
                        if(m_widgetGuideY)c.line(0,m_widgetGuideAtY,width,m_widgetGuideAtY,1.f/scale,{1,0.65f,0.2f,1});
                    }
                    const float hw=4.f/layout.previewScaleX,hh=4.f/scale;
                    for(int iy=-1;iy<=1;++iy)for(int ix=-1;ix<=1;++ix)if(ix||iy)
                    {const float hx=next.x+next.w*(static_cast<float>(ix)+1.f)*0.5f,hy=next.y+next.h*(static_cast<float>(iy)+1.f)*0.5f;c.rect(hx-hw,hy-hh,hw*2,hh*2,accent);}
                }
            }
            c.pop();
        }
        else
        {
            c.clip(px+6,py,screenWidth-12,layout.previewHeight);panelText(m_designPreviewError.empty()?"Native preview":m_designPreviewError.c_str(),px+10,py+18,muted);c.noClip();
        }
        if(target.resolution==3)
        {
            const Color colors[]={{0.3f,0.9f,0.5f,1},{1.f,0.72f,0.2f,1},{0.35f,0.75f,1.f,1}};
            const char* labels[]={"640x480","720x480 wide","1280x720"};
            c.push();c.clip(px,py,screenWidth,layout.previewHeight);
            for(unsigned i=0;i<3;++i)if(m_widgetGuideMask&(1u<<i))
            {
                const auto g=uiDesignGuide(px+screenWidth*0.5f,py+layout.previewHeight*0.5f,scale,i);
                c.rect(g.x,g.y,g.w,1,colors[i]);c.rect(g.x,g.y+g.h-1,g.w,1,colors[i]);
                c.rect(g.x,g.y,1,g.h,colors[i]);c.rect(g.x+g.w-1,g.y,1,g.h,colors[i]);
                panelText(labels[i],g.x+3,i==1?g.y+g.h-18:g.y+2,colors[i]);
            }
            c.pop();
        }
        if(m_widgetMarquee)
        {
            const float sx=std::min(m_widgetMarqueeX,m_widgetMarqueeEndX),sy=std::min(m_widgetMarqueeY,m_widgetMarqueeEndY),sw=std::abs(m_widgetMarqueeEndX-m_widgetMarqueeX),sh=std::abs(m_widgetMarqueeEndY-m_widgetMarqueeY);
            c.rect(sx,sy,sw,sh,{0.25f,0.55f,0.9f,0.14f});c.roundLine(sx,sy,sw,sh,0,1,accent);
        }
        c.pop();
        if(layout.wide&&m_widgetTimeline)
        {
            const auto animation=designItem(tree.root(),m_widgetSelection)["animation"];
            const float duration=animation["duration"].exists()?std::clamp(animation["duration"].number(),0.01f,60.f):2.f;
            const float tw=layout.timelineWidth,trackLeft=100.f,trackWidth=tw-trackLeft-12.f;
            c.rect(layout.timelineX,layout.timelineY-6,layout.timelineWidth,4,studioBorder);
            c.push();c.translate(layout.timelineX,layout.timelineY);c.scale(1,layout.timelineScale);panelScaleY=layout.timelineScale;
            c.rect(0,0,tw,194,{0.13f,0.16f,0.20f,1});
            const auto compactButton=[&](float xx,float yy,float ww,const char* label,bool selected)
            {
                c.roundRect(xx+2,yy+2,ww-4,26,3,selected?Color{0.22f,0.38f,0.50f,1}:Color{0.20f,0.25f,0.31f,1});
                c.clip(xx+4,yy+2,ww-8,26);panelText(label,xx+ww/2,yy+5,text,Align::Center);c.noClip();
            };
            char durationLabel[40];std::snprintf(durationLabel,sizeof(durationLabel),"%.2f s",duration);
            compactButton(0,0,tw/5,m_widgetTimelinePlay?"Pause":"Play",m_widgetTimelinePlay);
            compactButton(tw/5,0,tw/5,"Rewind",false);
            compactButton(2*tw/5,0,tw/5,durationLabel,false);
            compactButton(3*tw/5,0,tw/5,animation["loop"].flag()?"Loop on":"Loop off",animation["loop"].flag());
            compactButton(4*tw/5,0,tw/5,"Autoplay",!animation["autoPlay"].exists()||animation["autoPlay"].flag());
            const char* trackLabels[]={"Position X","Position Y","Scale","Opacity","Rotation"};
            for(unsigned i=0;i<5;++i)
            {
                const float yy=48+22.f*static_cast<float>(i);
                c.rect(0,yy,tw,21,i==m_widgetTimelineTrack?Color{0.19f,0.31f,0.41f,1}:Color{0.18f,0.21f,0.26f,1});
                panelText(trackLabels[i],6,yy+2,text);
            }
            for(unsigned i=0;i<=5;++i)
            {
                const float xx=trackLeft+trackWidth*static_cast<float>(i)/5.f;
                char tick[24];std::snprintf(tick,sizeof(tick),"%.1f",duration*static_cast<float>(i)/5.f);
                c.line(xx,47,xx,158,1,{0.33f,0.37f,0.42f,1});
                panelText(tick,xx,30,muted,Align::Center);
            }
            for(unsigned i=0;i<5;++i)
            {
                const float yy=58+22.f*static_cast<float>(i);
                bool havePrevious=false;float previousX=0;
                for(auto key=animation[timelineTracks[i]].first();key.exists();key=key.next())
                {
                    const float time=key[0u].number(),xx=trackLeft+trackWidth*std::clamp(time/duration,0.f,1.f);
                    if(havePrevious)c.line(previousX,yy,xx,yy,2,{0.35f,0.55f,0.69f,1});
                    c.circle(xx,yy,i==m_widgetTimelineTrack&&std::abs(time-m_widgetTimelineTime)<0.001f?6.f:4.f,i==m_widgetTimelineTrack?Color{1.f,0.75f,0.25f,1}:accent);
                    havePrevious=true;previousX=xx;
                }
            }
            const float playhead=trackLeft+trackWidth*std::clamp(m_widgetTimelineTime/duration,0.f,1.f);
            c.line(playhead,46,playhead,158,2,{1.f,0.48f,0.24f,1});
            char keyLabel[48];std::snprintf(keyLabel,sizeof(keyLabel),"Set key at %.2fs",m_widgetTimelineTime);
            compactButton(0,164,tw/2,keyLabel,false);compactButton(tw/2,164,tw/2,"Delete selected key",false);
            c.pop();panelScaleY=1;
        }
        c.push();c.translate(layout.rightDx+630,layout.propsDy);c.scale(layout.rightScale,1);c.translate(-630,0);panelScaleX=layout.rightScale;
        if(layout.wide)searchField(630,396,370,m_widgetPropertyQuery,"Search properties...",20);
        if((m_widgetTimeline&&!layout.wide)||m_widgetAnchors)
        {
            c.rect(630,420,370,18,studioAction);
            panelText(m_widgetTimeline&&!layout.wide?"TIMELINE / click to exit":"ANCHORS / Stack children / click to exit",630,420,text);
        }
        else
        {
            const char* names[]={"Details","Advanced","Appearance","Events"};
            for(unsigned i=0;i<4;++i)
            {
                const bool selected=i==0?!m_widgetAdvanced&&!m_widgetEvents&&!m_widgetAppearance:i==1?m_widgetAdvanced:i==2?m_widgetAppearance:m_widgetEvents;
                const float x=630+92.5f*i;
                studioButton(c,x,420,90,18,selected?studioAction:studioRaised,selected?accent:studioBorder);
                c.clip(x,420,90,18);panelText(names[i],x+45,420,text,Align::Center);c.noClip();
            }
        }
        if(m_widgetAppearance&&!m_widgetAnchors&&!(m_widgetTimeline&&!layout.wide))
        {
            const auto themeId=widgetThemeId(),styleName=widgetStyleName();
            if(m_widgetSelection.empty())panelText("Select a widget to edit its style.",635,450,muted);
            else if(themeId.empty())button(630,439,370,"Create page theme");
            else
            {
                button(630,439,370,("Style: "+styleName+" / "+themeStates[m_themeState]+" >").c_str());
                const auto* asset=m_document.visualAsset(themeId);JsonTree themeTree;
                if(asset&&themeTree.parse(asset->source.data(),asset->source.size()))
                {
                    const auto base=themeTree.root()["styles"][styleName.c_str()],state=m_themeState?base[themeStates[m_themeState]]:base;
                    const unsigned count=m_themeState?8u:18u;
                    for(size_t i=m_widgetPropertyFirst*2;i<count;++i)
                    {
                        const float xx=630+185.f*static_cast<float>(i%2),yy=475+28.f*static_cast<float>(i/2-m_widgetPropertyFirst);if(yy+27>layout.propertyEnd)break;
                        const char* prop=i<16?themeProps[i]:i==16?"font":"image";const auto field=state[prop];
                        const std::string value=field.isNumber()?shorten(std::to_string(field.exact()),7):field.isString()?shorten(field.text(),12):"Default";
                        studioButton(c,xx,yy,182,26,studioField);c.push();c.clip(xx+4,yy,174,26);panelText(prop,xx+4,yy+4,muted);
                        if(themeColorProperty(prop)&&field.isString()){c.rect(xx+100,yy+5,20,16,themePickerColor(field.text()));panelText(value.c_str(),xx+123,yy+4,text);}
                        else panelText(value.c_str(),xx+178,yy+4,text,Align::Right);
                        c.pop();
                    }
                    if(475+28.f*static_cast<float>((count+1)/2)+18<layout.propertyEnd)panelText("Shared style: changes affect matching widgets.",635,475+28.f*static_cast<float>((count+1)/2),muted);
                }
            }
        }
        else if(m_widgetTimeline&&!layout.wide)
        {
            const auto a=designItem(tree.root(),m_widgetSelection)["animation"];
            const float duration=a["duration"].exists()?std::clamp(a["duration"].number(),0.01f,60.f):2.f;
            char label[64];snprintf(label,sizeof(label),"Duration %.2fs",duration);
            button(630,439,180,timelineTracks[m_widgetTimelineTrack]);button(820,439,180,label);
            c.rect(640,486,350,4,{0.35f,0.43f,0.55f,1});
            for(auto k=a[timelineTracks[m_widgetTimelineTrack]].first();k.exists();k=k.next())
                c.rect(638+350*std::clamp(k[0u].number()/duration,0.f,1.f),480,5,15,{0.95f,0.7f,0.2f,1});
            const float cursor=640+350*std::clamp(m_widgetTimelineTime/duration,0.f,1.f);
            c.rect(cursor-1,476,2,24,{0.4f,0.9f,0.7f,1});
            snprintf(label,sizeof(label),"%.2fs / %.2fs",m_widgetTimelineTime,duration);panelText(label,815,493,text,Align::Center);
            button(630,512,115,a["loop"].flag()?"Loop on":"Loop off");button(752,512,118,m_widgetTimelinePlay?"Pause":"Play");button(877,512,123,"Set key");
            button(630,548,180,"Delete selected key");button(820,548,180,"Rewind");
            button(630,584,370,!a["autoPlay"].exists()||a["autoPlay"].flag()?"Runtime autoplay: on":"Runtime autoplay: off");
            c.pop();resolutionMenu();return;
        }
        if(m_widgetAnchors)
        {
            const char* const labels[]={"Top left","Top center","Top right","Middle left","Center","Middle right","Bottom left","Bottom center","Bottom right"};
            for(size_t i=0;i<9;++i)button(630+123.34f*static_cast<float>(i%3),439+36*static_cast<float>(i/3),119,labels[i]);
            button(630,548,180,"Clear anchor");button(820,548,88,"Offset X");button(910,548,90,"Offset Y");
            button(630,584,120,"Fill X");button(753,584,120,"Fill Y");button(877,584,123,"Fill both");
        }
        else if(m_widgetEvents)
        {
            if(m_widgetNavigation)
            {
                const auto selected=designItem(tree.root(),m_widgetSelection);
                const char* labels[]={"Up","Down","Left","Right"};
                for(size_t i=0;i<4;++i)
                {
                    const auto rule=selected[navigationDesignProps[i]];
                    const auto label=std::string(labels[i])+": "+(rule.exists()?rule.text():"Auto");
                    button(630+185.f*static_cast<float>(i%2),439+36*static_cast<float>(i/2),180,label.c_str());
                }
                panelText("Target ID / @stop / automatic",630,525,muted);
            }
            else
            {
                for(size_t i=0;i<sizeof(designEvents)/sizeof(designEvents[0]);++i)
                    button(630+123.34f*static_cast<float>(i%3),439+36*static_cast<float>(i/3),119,designEvents[i]);
                button(630,548,370,m_widgetUnbind?"Mode: unbind event":"Mode: open event graph");
            }
            button(630,584,370,m_widgetNavigation?"Back to widget events":"Controller navigation");
        }
        else
        {
            const auto selected=designItem(tree.root(),m_widgetSelection);
            auto properties=widgetDetailsFor(tree.root(),m_widgetSelection,m_widgetAdvanced);
        if(!m_widgetPropertyQuery.empty()){auto extra=widgetDetailsFor(tree.root(),m_widgetSelection,!m_widgetAdvanced);properties.insert(properties.end(),extra.begin(),extra.end());properties.erase(std::remove_if(properties.begin(),properties.end(),[&](const char* q){const std::string key=q;const std::string pair=key=="minWidth"?" maxWidth max width":key=="minHeight"?" maxHeight max height":key=="translateX"?" translateY render position":"";return !widgetSearchMatch(key+" "+studioPropertyLabel(q)+pair,m_widgetPropertyQuery);}),properties.end());}
            if(layout.wide){for(const std::string key:{"maxWidth","maxHeight","translateY"})properties.erase(std::remove_if(properties.begin(),properties.end(),[&](const char* q){return key==q;}),properties.end());}
            if(properties.empty())panelText("Select a widget to edit its details.",638,452,muted);
            for(size_t i=m_widgetPropertyFirst;i<properties.size();++i)
            {
                const size_t visualRow=i-m_widgetPropertyFirst;
                const char* prop=properties[i];
                const auto field=selected[prop];
                std::string value=field.isString()?field.text():field.isNumber()?shorten(std::to_string(field.exact()),12):field.type()==JsonTree::Type::Bool?(field.flag()?"True":"False"):field.isArray()?"Custom":"Default";
                if(widgetBoolProperty(prop))value=widgetBoolValue(selected,prop)?"True":"False";
                if(std::string(prop)=="text"&&!field.exists())
                    for(const char* key:{"label","paragraph","button","toggle","field"})if(selected[key].isString()){value=selected[key].text();break;}
                if(std::string(prop)=="offset"&&field.isArray())value=shorten(std::to_string(field[0u].exact()),7)+", "+shorten(std::to_string(field[1u].exact()),7);
                const unsigned propertyCols=studioPropertyColumns(layout.wide,kHeight);
                const float cell=370.f/static_cast<float>(propertyCols);
                const float xx=630+cell*static_cast<float>(visualRow%propertyCols),yy=439+(layout.wide?26.f:36.f)*static_cast<float>(visualRow/propertyCols);
                if(yy+(layout.wide?25.f:33.f)>layout.propertyEnd)break;
                const float hoverX=m_studioPointerX-modalX(),hoverY=m_studioPointerY-modalY();
                const bool hover=!m_visualInput&&in(hoverX,hoverY,630+layout.rightDx+(xx-630)*layout.rightScale,yy+layout.propsDy,
                    630+layout.rightDx+(xx-630+cell-4)*layout.rightScale,yy+layout.propsDy+33);
                if(layout.wide)
                {
                    c.rect(xx,yy,cell,25,studioChrome);c.clip(xx+4,yy,145,25);panelText(std::string(prop)=="minWidth"?"Width":std::string(prop)=="minHeight"?"Height":std::string(prop)=="translateX"?"Render position":studioPropertyLabel(prop),xx+5,yy+3,muted);c.noClip();
                    if(widgetBoolProperty(prop))
                    {
                        studioButton(c,xx+157,yy+3,19,19,studioField);if(widgetBoolValue(selected,prop)){c.line(xx+161,yy+12,xx+166,yy+17,2,accent);c.line(xx+166,yy+17,xx+173,yy+7,2,accent);}
                    }
                    else if(std::string(prop)=="grow")
                    {
                        const bool fill=field.number()>0,active=m_visualInput==17&&m_visualProperty=="grow";
                        studioButton(c,xx+150,yy+1,106,23,fill?studioSelected:studioField);panelText(fill?"Fill v":"Auto v",xx+203,yy+3,text,Align::Center);
                        studioButton(c,xx+260,yy+1,106,23,active?studioSelected:studioField);panelText(active?(m_visualText+(m_caretVisible?"|":"")).c_str():value.c_str(),xx+265,yy+3,text);
                    }
                    else if(std::string(prop)=="offset"||std::string(prop)=="translateX"||std::string(prop)=="minWidth"||std::string(prop)=="minHeight")
                    {
                        const std::string key=prop;
                        for(unsigned axis=0;axis<2;++axis)
                        {
                            const float fx=xx+150+110.f*axis;
                            const char* partName=key=="offset"?(axis?"offsetY":"offsetX"):key=="translateX"?(axis?"translateY":"translateX"):key=="minWidth"?(axis?"maxWidth":"minWidth"):(axis?"maxHeight":"minHeight");
                            const auto part=key=="offset"?field[axis]:selected[partName];
                            const bool active=m_visualInput==17&&m_visualProperty==partName;
                            const std::string partText=active?m_visualText:part.exists()?shorten(std::to_string(part.exact()),8):"Auto";
                            const char* prefix=key=="offset"||key=="translateX"?(axis?"Y":"X"):(axis?"Max":"Min");
                            drawInspectorField(c,fx,yy+1,106,23,partText,active,prefix,false,panelScaleX);
                        }
                    }
                    else
                    {
                        const bool active=m_visualInput==17&&m_visualProperty==prop;
                        if(!widgetChoiceOptions(prop).empty())
                        {
                            c.push();c.translate(xx+150,yy+1);c.scale(1.f/panelScaleX,1);
                            studioCombo(c,*m_font,0,0,216*panelScaleX,value);c.pop();
                        }
                        else drawInspectorField(c,xx+150,yy+1,216,23,active?m_visualText:value,active,nullptr,hover,panelScaleX);
                    }
                    continue;
                }
                if(!widgetChoiceOptions(prop).empty()&&std::string(prop)!="anchor")
                {
                    panelText(studioPropertyLabel(prop),xx+6,yy,muted);
                    studioCombo(c,*m_font,xx+2,yy+15,cell-4,value,18);
                    continue;
                }
                studioButton(c,xx,yy,cell-4,33,hover?studioSelected:studioField,hover?accent:studioBorder);
                c.clip(xx+5,yy,cell-14,33);panelText(studioPropertyLabel(prop),xx+6,yy+1,muted);
                panelText(value.c_str(),xx+6,yy+16,value=="Default"?muted:text);c.noClip();
            }
        }
        c.pop();panelScaleX=1;
        if(!m_widgetPaletteDrag.empty()||m_widgetDragging)
        {
            const float mx=m_studioPointerX-modalX(),my=m_studioPointerY-modalY();
            std::string kind=m_widgetPaletteDrag,label=m_widgetPaletteDrag;
            if(m_widgetDragging)
            {
                label=m_widgetDragId;kind="stack";
                for(const auto& row:rows)if(row.id==m_widgetDragId){kind=row.kind;label=row.label.empty()?row.id:row.label;break;}
            }
            else for(size_t i=0;i<sizeof(designPalette)/sizeof(designPalette[0]);++i)if(kind==designPalette[i]){label=paletteLabels[i];break;}
            const float lx=layout.leftDx+280,ly=layout.leftDy+342;
            if(in(mx,my,lx,ly,lx+330,ly+180))
            {
                const float rowY=ly+30.f*static_cast<int>((my-ly)/30.f);
                c.rect(lx,rowY,330,27,{0.18f,0.65f,0.90f,0.18f});c.roundLine(lx,rowY,330,27,3,1.5f,accent);
            }
            c.roundRect(mx+12,my+12,174,30,4,{0.12f,0.30f,0.44f,0.87f});
            c.roundLine(mx+12,my+12,174,30,4,1,accent);
            panelIcon(kind,mx+19,my+20,accent);
            c.clip(mx+37,my+12,145,30);panelText(label.c_str(),mx+38,my+17,text);c.noClip();
        }
        resolutionMenu();
        if(!m_widgetChoiceProperty.empty())
        {
            const auto options=widgetChoiceOptions(m_widgetChoiceProperty);
            const auto current=designItem(tree.root(),m_widgetSelection)[m_widgetChoiceProperty.c_str()];
            const float top=comboMenuTop(m_widgetChoiceY,m_widgetChoiceHeight,static_cast<unsigned>(options.size()),kBottom-modalY());
            const float mx=m_studioPointerX-modalX(),my=m_studioPointerY-modalY();
            for(size_t i=0;i<options.size();++i)
            {
                const float yy=top+comboRowHeight*static_cast<float>(i);
                studioComboOption(c,*m_font,m_widgetChoiceX,yy,m_widgetChoiceWidth,*options[i]?options[i]:"Default / automatic",
                    std::string(options[i])==current.text(),in(mx,my,m_widgetChoiceX,yy,m_widgetChoiceX+m_widgetChoiceWidth,yy+comboRowHeight));
            }
        }
    }
    void BlueprintWorkspace::releaseSceneTexturePicker(Services& s)
    {
        if(s.assets)for(auto* image:m_sceneTexturePreviews)if(image)s.assets->release(image);
        m_sceneTexturePreviews.clear();
    }
    void BlueprintWorkspace::refreshSceneTexturePicker(Services& s)
    {
        releaseSceneTexturePicker(s);if(!s.assets)return;
        for(size_t i=0;i<6&&m_sceneTextureFirst+i<m_sceneTextureFiles.size();++i)
        {
            const auto path="own/"+m_document.assetRoot+"/"+assetScreen()+"/asset/"+m_sceneTextureFiles[m_sceneTextureFirst+i];
            m_sceneTexturePreviews.push_back(s.assets->texture(path.c_str()));
        }
    }
    void BlueprintWorkspace::updateVisualLibrary(Services& s,float x,float y,bool left,bool click,unsigned pressed)
    {
        auto& input=*s.input;
        if(m_visualInput==26)
        {
            unsigned colour=0;updateRGB(input,x,y,left,click,colour);
            if(!m_rgbOpen)
            {
                if(m_rgbApplied){const auto tint=rgbColour(colour,{1,1,1,1});const auto value=colour?sceneNumber(tint.r)+","+sceneNumber(tint.g)+","+sceneNumber(tint.b)+","+sceneNumber(m_rgbAlpha):std::string();if(!m_document.setVisualActorProperty(m_sceneClassEditAsset,m_sceneComponent,"color",value,m_status)){m_rgbOpen=true;return;}}
                m_visualInput=0;input.setTyping(false);
            }
            return;
        }
        if(m_visualInput==27)
        {
            const auto before=m_sceneTextureFirst;
            if(input.wheel()<0&&m_sceneTextureFirst+6<m_sceneTextureFiles.size())m_sceneTextureFirst=std::min(m_sceneTextureFirst+3,m_sceneTextureFiles.size()-1);
            if(input.wheel()>0)m_sceneTextureFirst=m_sceneTextureFirst>3?m_sceneTextureFirst-3:0;
            if(before!=m_sceneTextureFirst)refreshSceneTexturePicker(s);
            if(!click)return;
            if(in(x,y,390,176,890,476))
            {
                const auto col=static_cast<size_t>((x-390)/170),row=static_cast<size_t>((y-176)/155),at=m_sceneTextureFirst+row*3+col;
                if(col<3&&row<2&&at<m_sceneTextureFiles.size())m_visualText="asset:"+m_sceneTextureFiles[at];
            }
            else if(in(x,y,390,504,500,536))m_visualText.clear();
            else if(in(x,y,510,504,620,536)){releaseSceneTexturePicker(s);m_visualInput=22;m_sceneInlineReplace=true;input.setTyping(true);}
            else if(in(x,y,650,504,760,536)){if(m_document.setVisualActorProperty(m_sceneClassEditAsset,m_sceneComponent,"skin",m_visualText,m_status)){releaseSceneTexturePicker(s);m_visualInput=0;}}
            else if(in(x,y,770,504,880,536)){releaseSceneTexturePicker(s);m_visualInput=0;}
            return;
        }
        if(m_visualInput>=22&&m_visualInput<=25)
        {
            bool apply=click&&in(x,y,650,379,745,411);
            if(click&&in(x,y,750,379,840,411)){m_visualInput=0;input.setTyping(false);return;}
            for(u32 i=0;i<input.typedCount();++i){const auto ch=input.typed(i);if(ch==13){apply=true;break;}if(ch==8){if(m_sceneInlineReplace)m_visualText.clear();else if(!m_visualText.empty())m_visualText.pop_back();m_sceneInlineReplace=false;}else if(ch>=32){if(m_sceneInlineReplace)m_visualText.clear();m_sceneInlineReplace=false;appendCharacter(m_visualText,ch,96);}}
            if(apply)
            {
                if(m_visualInput==22){if(!m_document.setVisualActorProperty(m_sceneClassEditAsset,m_sceneComponent,m_visualProperty,m_visualText,m_status))return;m_status="Class property updated for every instance.";}
                else if(m_visualInput==23){m_scenePaletteQuery=m_visualText;m_scenePaletteFirst=0;}
                else if(m_visualInput==24){m_sceneDetailsQuery=m_visualText;m_sceneDetailsFirst=0;}
                else
                {
                    const auto path=m_visualText;
                    if(!path.empty()&&(path.front()=='/'||path.back()=='/'||path.find("//")!=std::string::npos||std::count(path.begin(),path.end(),'/')>7)){m_status="Use a folder path such as Environment/Props, or blank for root.";return;}
                    auto& assignments=m_sceneLayerView?m_sceneLayers:m_sceneFolders;
                    for(const auto& id:sceneSelection()){const auto key=assetScreen()+"/"+id;std::erase_if(assignments,[&](const auto& item){return item.first==key;});if(!path.empty())assignments.emplace_back(key,path);}
                    m_placementFirst=0;saveSceneOrganization(s);m_placementRevision=static_cast<size_t>(-1);
                }
                m_visualInput=0;input.setTyping(false);
            }
            return;
        }
        if(m_visualInput==21)
        {
            bool apply=click;
            for(u32 i=0;i<input.typedCount();++i)
            {
                const auto ch=input.typed(i);
                if(ch==13){apply=true;break;}
                if(ch==8){if(m_sceneInlineReplace)m_visualText.clear();else if(!m_visualText.empty())m_visualText.pop_back();m_sceneInlineReplace=false;}
                else if(ch>=32){if(m_sceneInlineReplace)m_visualText.clear();m_sceneInlineReplace=false;appendCharacter(m_visualText,ch,128);}
            }
            if(apply)
            {
                if(!applySceneProperty(m_sceneEditOwner,m_sceneEditId,static_cast<unsigned>(m_sceneEditRow),m_sceneEditAxis,m_visualText))return;
                m_visualInput=0;input.setTyping(false);m_status="Instance property updated.";
                if(click&&m_visualPlacement&&m_visualWorkspace)updateSceneWorkspace(s,x,y,left,click);
            }
            return;
        }
        if(m_visualInput>=18&&m_visualInput<=20)
        {
            auto& query=m_visualInput==18?m_widgetPaletteQuery:m_visualInput==19?m_widgetHierarchyQuery:m_widgetPropertyQuery;
            bool finish=click;
            for(u32 i=0;i<input.typedCount();++i){const auto ch=input.typed(i);if(ch==13){finish=true;break;}if(ch==8&&!query.empty())query.pop_back();else if(ch>=32)appendCharacter(query,ch,96);}
            m_widgetPaletteFirst=m_widgetFirst=m_widgetPropertyFirst=0;
            if(finish){m_visualInput=0;input.setTyping(false);if(click&&m_widgetDesigner)updateWidgetDesigner(s,x,y,left,click);}
            return;
        }
        if(m_visualInput==17)
        {
            bool apply=click;
            for(u32 i=0;i<input.typedCount();++i)
            {
                const auto ch=input.typed(i);
                if(ch==13){apply=true;break;}
                if(ch==8){if(m_widgetInlineReplace)m_visualText.clear();else if(!m_visualText.empty())m_visualText.pop_back();m_widgetInlineReplace=false;}
                else if(ch>=32){if(m_widgetInlineReplace)m_visualText.clear();m_widgetInlineReplace=false;appendCharacter(m_visualText,ch,128);}
            }
            if(apply&&m_document.setVisualWidgetProperty(m_visualSelection,m_widgetSelection,m_visualProperty,m_visualText,m_status))
            {m_visualInput=0;input.setTyping(false);m_status="Property updated.";}
            return;
        }
        if(m_visualInput==16)
        {
            if(!click)return;
            if(in(x,y,680,302,856,566))
            {
                const unsigned index=static_cast<unsigned>((y-302)/22)*8+static_cast<unsigned>((x-680)/22);
                if(index>0&&index<95)m_glyphIndex=index;
                return;
            }
            if(in(x,y,440,330,648,538))
            {
                const auto row=static_cast<unsigned>((y-330)/26),col=static_cast<unsigned>((x-440)/26);
                auto& bits=m_glyphRows[m_glyphIndex*8+row];
                bits=static_cast<u8>(bits^(1u<<col));return;
            }
            if(in(x,y,440,545,540,573))
            {for(unsigned i=0;i<8;++i)m_glyphRows[m_glyphIndex*8+i]=0;return;}
            if(in(x,y,546,545,648,573))
            {const auto original=blueprintGlyphStarter();for(unsigned i=0;i<8;++i)m_glyphRows[m_glyphIndex*8+i]=original[m_glyphIndex*8+i];return;}
            if(in(x,y,650,580,750,612))
            {
                if(!ensureDraftAssets(s))return;
                std::string relative;
                if(!blueprintSaveGlyphFont(*s.platform,m_document.assetRoot,m_glyphRows,relative,m_status))return;
                m_visualText="shared:"+relative;m_visualInput=7;input.setTyping(true);
                m_status="Pixel font saved. Apply to the selected theme style.";return;
            }
            if(in(x,y,756,580,856,612))
            {m_visualInput=7;input.setTyping(true);return;}
            return;
        }
        if(m_visualInput)
        {
            const bool colorPicker=m_visualInput==7&&themeColorProperty(m_visualProperty),mediaPicker=m_visualInput==7&&themeMediaProperty(m_visualProperty);
            if(colorPicker){unsigned colour=0;if(!m_rgbOpen){const auto old=themePickerColor(m_visualText);startRGB(themePickerHex(old).substr(0,6),true,old.a);}updateRGB(input,x,y,left,click,colour);if(!m_rgbOpen){if(m_rgbApplied){const auto value=colour?"#"+themePickerHex(rgbColour(colour,{1,1,1,1})).substr(0,6)+themePickerHex({0,0,0,m_rgbAlpha}).substr(6):std::string{};if(!m_document.setVisualThemeProperty(m_widgetDesigner&&!m_widgetThemeEditId.empty()?m_widgetThemeEditId:m_visualSelection,m_themeStyle,themeStates[m_themeState],m_visualProperty,value,m_status)){m_rgbOpen=true;return;}}m_visualInput=0;input.setTyping(false);}return;}
            const float dialogTop=colorPicker?250.f:mediaPicker?265.f:286.f,footer=colorPicker?445.f:mediaPicker?505.f:379.f;
            if(mediaPicker&&m_visualProperty=="font"&&click&&in(x,y,650,270,840,298))
            {
                m_glyphRows=blueprintGlyphStarter();m_glyphIndex=33;m_visualInput=16;
                input.setTyping(false);m_status="Select an ASCII glyph, then click its pixels.";return;
            }
            const bool applyClick=click&&in(x,y,650,footer,745,footer+32);
            if(click&&(!in(x,y,420,dialogTop,860,footer+37)||in(x,y,750,footer,840,footer+32)))
            {m_visualInput=0;m_visualText.clear();input.setTyping(false);return;}
            if(m_visualInput==7&&themeColorProperty(m_visualProperty)&&click&&in(x,y,500,320,820,432))
            {
                Color color=themePickerColor(m_visualText);const int channel=static_cast<int>((y-320)/28);
                const float value=std::clamp((x-500)/320.f,0.f,1.f);
                if(channel==0)color.r=value;else if(channel==1)color.g=value;else if(channel==2)color.b=value;else if(channel==3)color.a=value;
                m_visualText=themePickerHex(color);return;
            }
            if(m_visualInput==7&&themeMediaProperty(m_visualProperty))
            {
                if(input.wheel()<0&&m_themeMediaFirst+5<m_themeMediaFiles.size())++m_themeMediaFirst;
                if(input.wheel()>0&&m_themeMediaFirst)--m_themeMediaFirst;
                if(click&&in(x,y,440,345,840,495))
                {
                    const size_t at=m_themeMediaFirst+static_cast<size_t>((y-345)/30);
                    if(at<m_themeMediaFiles.size())m_visualText="asset:"+m_themeMediaFiles[at];
                    return;
                }
            }
            for(u32 i=0;i<input.typedCount()+(applyClick?1u:0u);++i)
            {
                const auto ch=i<input.typedCount()?input.typed(i):13u;
                if(ch==8&&!m_visualText.empty())
                {
                    size_t end=m_visualText.size()-1;
                    while(end&&(static_cast<unsigned char>(m_visualText[end])&0xc0)==0x80)--end;
                    m_visualText.resize(end);
                }
                else if(ch==13)
                {
                    if(m_visualInput==1&&!m_document.renameVisualAsset(m_visualSelection,m_visualText,m_status))break;
                    if(m_visualInput==3&&!m_document.setVisualActorProperty(m_visualSelection,m_visualComponent,m_visualProperty,m_visualText,m_status))break;
                    if(m_visualInput==4&&!m_document.setVisualWidgetProperty(m_visualSelection,m_widgetSelection,m_visualProperty,m_visualText,m_status))break;
                    if(m_visualInput==5&&!m_document.setVisualTheme(m_visualSelection,m_visualText,m_status))break;
                    if(m_visualInput==6)
                    {
                        if(m_visualText.empty()||m_visualText.size()>31||m_visualText.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")!=std::string::npos||
                            (m_visualText.front()>='0'&&m_visualText.front()<='9')){m_status="Enter a valid style identifier.";break;}
                        m_themeStyle=m_visualText;
                    }
                    if(m_visualInput==7){const auto nativeValue=themeColorProperty(m_visualProperty)&&!m_visualText.empty()&&m_visualText.front()!='#'?"#"+m_visualText:m_visualText;if(!m_document.setVisualThemeProperty(m_widgetDesigner&&!m_widgetThemeEditId.empty()?m_widgetThemeEditId:m_visualSelection,m_themeStyle,themeStates[m_themeState],m_visualProperty,nativeValue,m_status))break;}
                    if(m_visualInput==10&&!m_document.editVisualActorPlacement(m_placementSelectedOwner,m_placementSelectedId,m_visualProperty,m_visualText,m_status))break;
                    if(m_visualInput==11){m_outlinerQuery=m_visualText;m_placementFirst=0;}
                    if(m_visualInput==9&&!m_document.setWidgetKey(m_visualSelection,m_widgetSelection,m_visualProperty,m_visualText,m_widgetTimelineTime,m_status))break;
                    if(m_visualInput==12){std::string added;if(!m_document.appendVisualWidget(m_visualSelection,"image",m_visualText,m_status,m_widgetPaletteParent,&added))break;m_widgetSelection=added;}
                    if(m_visualInput==13&&!m_document.wrapVisualWidget(m_visualSelection,m_widgetSelection,m_visualText,m_status))break;
                    if(m_visualInput==14&&!m_document.replaceVisualWidgetContainer(m_visualSelection,m_widgetSelection,m_visualText,m_status))break;
                    if(m_visualInput==8)
                    {
                        std::string added;if(!m_document.appendVisualWidget(m_visualSelection,"component",m_visualText,m_status,m_widgetPaletteParent,&added))break;m_widgetSelection=added;
                        m_widgetPalette=false;m_widgetFirst=0;
                    }
                    m_visualInput=0;input.setTyping(false);m_status="Text applied.";break;
                }
                else if(ch>=32)appendCharacter(m_visualText,ch,128);
            }
            return;
        }
        if(m_placementDragging){updateVisualPlacement(s,x,y,left,click);return;}
        if(m_widgetPreviewDrag||m_widgetMarquee||m_widgetPanning){updateWidgetDesigner(s,x,y,left,click);return;}
        if(pressed&1u){saveCurrent(s,true);return;}
        if(pressed&2u){if(m_document.undo()){selectGraph(std::min(m_graph,m_document.graphs.size()-1));m_status="Library edit undone.";}return;}
        if(pressed&4u){if(m_document.redo()){selectGraph(std::min(m_graph,m_document.graphs.size()-1));m_status="Library edit redone.";}return;}
        if(m_widgetDesigner)
        {
            if(!m_widgetChoiceProperty.empty()||m_targetResolutionMenu){updateWidgetDesigner(s,x,y,left,click);return;}
            if(pressed&16u){m_visualInput=19;input.setTyping(true);return;}
            const bool focusKey=input.raw().keys[static_cast<size_t>(Key::F)]&&!input.raw().keys[static_cast<size_t>(Key::Control)];
            if(focusKey&&!m_widgetFocusKey&&m_designUi&&!m_widgetSelection.empty())
            {
                if(auto* item=m_designUi->find(m_widgetSelection.c_str()))
                {
                    const auto view=widgetLayout();float sx=0,sy=0;m_designUi->place(*item,sx,sy);const float factor=item->visualScale();
                    if(view.wide){m_widgetPanX+=view.viewportX+view.viewportWidth*0.5f-view.previewX-(sx+item->w*factor*0.5f)*view.previewScaleX;m_widgetPanY+=view.viewportY+view.viewportHeight*0.5f-view.previewY-(sy+item->h*factor*0.5f)*view.previewScale;}
                    m_widgetFocusKey=focusKey;return;
                }
            }
            m_widgetFocusKey=focusKey;
            if((pressed&64u)&&!m_widgetDragging&&m_widgetPaletteDrag.empty()){deleteSelectedWidget();return;}
            if(!m_widgetSelection.empty()&&!widgetLocked(m_widgetSelection)&&!m_widgetDragging&&m_widgetPaletteDrag.empty()&&m_widgetChoiceProperty.empty())
            {
                const float dx=(input.repeated(Action::Right)?1.f:0.f)-(input.repeated(Action::Left)?1.f:0.f);
                const float dy=(input.repeated(Action::Down)?1.f:0.f)-(input.repeated(Action::Up)?1.f:0.f);
                if(dx||dy)
                {
                    const float step=input.raw().keys[static_cast<size_t>(Key::Shift)]?8.f:1.f;
                    if(moveWidgetSelection(dx*step,dy*step))m_status="Widget selection nudged.";
                    return;
                }
            }
            const auto layout=widgetLayout();
            const float hx=x-layout.headerDx,hy=y-layout.headerDy;
            if(m_widgetDragging||!m_widgetPaletteDrag.empty()||!(click&&(in(hx,hy,860,116,1000,150)||in(hx,hy,704,116,850,150))))
            {updateWidgetDesigner(s,x,y,left,click);return;}
            x=hx;y=hy;
        }
        if(m_visualPlacement&&m_visualWorkspace)
        {
            if((pressed&64u)&&!input.typing()&&!m_sceneDeleteConfirm&&!m_sceneCollisionMenu&&!m_sceneViewMenu&&!m_placementDragging&&!m_sceneSplitter&&m_sceneFolderDrag.empty()&&!m_sceneOrbit&&!m_scenePan)
            {
                m_scenePendingDelete=sceneSelection();
                if(!m_scenePendingDelete.empty())
                {
                    if(m_confirmDelete)m_sceneDeleteConfirm=true;
                    else {editSceneSelection(false);m_scenePendingDelete.clear();}
                }
                return;
            }
            updateSceneWorkspace(s,x,y,left,click);return;
        }
        if(m_visualPlacement)
        {
            const auto scene=sceneLayout();const auto layout=widgetLayout();
            const float hx=x-(scene.wide?layout.headerDx:0),hy=y-(scene.wide?layout.headerDy:0);
            if(click&&(scene.wide?in(x,y,420-modalX(),12-modalY(),630-modalX(),45-modalY()):in(x,y,630,156,1000,189)))
            {launchSceneEditor(s);return;}
            if(!(click&&(in(hx,hy,860,116,1000,150)||in(hx,hy,704,116,850,150))))
            {updateVisualPlacement(s,x,y,left,click);return;}
            x=hx;y=hy;
        }
        const auto& assets=m_document.visualAssets();
        if(m_visualFirst>=assets.size())m_visualFirst=assets.empty()?0:assets.size()-1;
        if(!m_visualPlacement&&in(x,y,280,198,610,535))
        {
            if(input.wheel()<0&&m_visualFirst+9<assets.size())++m_visualFirst;
            if(input.wheel()>0&&m_visualFirst)--m_visualFirst;
        }
        if(m_visualPlacement&&!(click&&(in(x,y,860,116,1000,150)||in(x,y,704,116,850,150)))){updateVisualPlacement(s,x,y,left,click);return;}
        if(const auto* selected=m_document.visualAsset(m_visualSelection);selected&&selected->kind=="actor")
        {
            JsonTree tree;std::string resolved,why;
            if(m_document.visualActorSource(selected->id,resolved,why)&&tree.parse(resolved.data(),resolved.size()))
            {
                const auto count=tree.root()["entities"].count();
                if(m_visualComponent>=count)m_visualComponent=0;
                if(m_visualComponentFirst>=count)m_visualComponentFirst=0;
                if(in(x,y,630,366,1000,498))
                {
                    if(input.wheel()<0&&m_visualComponentFirst+4<count)++m_visualComponentFirst;
                    if(input.wheel()>0&&m_visualComponentFirst)--m_visualComponentFirst;
                }
            }
        }
        if(!click)return;
        if(in(x,y,860,116,1000,150)){m_visualWorkspace=false;m_assetBrowser=false;m_widgetDesigner=false;releaseWidgetPreview();m_visualPlacement=false;cancelVisualPlacement();return;}
        if(in(x,y,704,116,850,150)){m_visualWorkspace=false;m_assetLibrary=false;m_widgetDesigner=false;releaseWidgetPreview();m_visualPlacement=false;cancelVisualPlacement();return;}
        if(in(x,y,280,156,439,189)||in(x,y,449,156,610,189)||in(x,y,566,116,695,150))
        {
            std::string id;
            if(m_document.createVisualAsset(y<150?"theme":x<440?"actor":"widget",id,m_status))
            {
                m_visualSelection=id;m_visualComponent=m_visualComponentFirst=0;m_visualInspector=false;m_visualPhysics=false;m_visualText.clear();m_visualFirst=m_document.visualAssets().size()>9?m_document.visualAssets().size()-9:0;
                m_status="Created reusable definition. Ctrl+S saves the project.";
            }
            return;
        }
        if(in(x,y,280,198,610,522))
        {
            const size_t row=m_visualFirst+static_cast<size_t>((y-198)/36);
            if(row<assets.size()){m_visualSelection=assets[row].id;m_visualComponent=m_visualComponentFirst=0;m_visualInspector=false;m_visualPhysics=false;m_visualText.clear();m_status="Selected "+assets[row].title;}
            return;
        }
        const auto* selected=m_document.visualAsset(m_visualSelection);
        if(!selected)return;
        if(in(x,y,630,156,805,189))
        {m_visualText=selected->title;m_visualInput=1;input.setTyping(true);m_status="Edit name, then Enter.";return;}
        if(in(x,y,815,156,1000,189))
        {
            if(m_document.removeVisualAsset(m_visualSelection,m_status))
            {m_visualSelection.clear();m_visualText.clear();m_status="Removed definition. Ctrl+Z restores it.";}
            return;
        }
        if(selected->kind=="sequence"){if(in(x,y,630,232,1000,266)){const auto id=selected->id;m_assetBrowser=false;beginSequenceAsset(id,input);}return;}
        if(selected->kind=="theme")
        {
            m_widgetThemeEditId.clear();
            if(in(x,y,630,232,810,266))
            {m_visualInput=6;m_visualText=m_themeStyle;input.setTyping(true);m_status="Enter style name (e.g. button or custom).";return;}
            if(in(x,y,820,232,1000,266)){m_themeState=(m_themeState+1)%6;m_themeMedia=false;return;}
            if(in(x,y,630,548,1000,581)){m_themeMedia=!m_themeMedia;m_themeState=0;return;}
            if(in(x,y,630,277,1000,493))
            {
                const size_t index=static_cast<size_t>((y-277)/36)*3+static_cast<size_t>((x-630)/123.34f);
                const size_t count=m_themeMedia?sizeof(themeMediaProps)/sizeof(themeMediaProps[0]):m_themeState?themeLookCount:sizeof(themeProps)/sizeof(themeProps[0]);
                if(index>=count)return;
                m_visualProperty=m_themeMedia?themeMediaProps[index]:themeProps[index];
                JsonTree tree;if(!tree.parse(selected->source.data(),selected->source.size()))return;
                const auto style=tree.root()["styles"][m_themeStyle.c_str()];
                const auto state=m_themeState?style[themeStates[m_themeState]]:style;
                const auto property=m_visualProperty.rfind("sound",0)==0?
                    tree.root()["sounds"][m_visualProperty=="soundMove"?"move":m_visualProperty=="soundAccept"?"accept":m_visualProperty=="soundBack"?"back":"change"]:state[m_visualProperty.c_str()];
                m_visualText=property.isNumber()?std::to_string(property.exact()):property.text();
                if(themeColorProperty(m_visualProperty)&&!m_visualText.empty()&&m_visualText.front()=='#')m_visualText.erase(0,1);
                if(themeMediaProperty(m_visualProperty))
                {
                    m_themeMediaFiles.clear();m_themeMediaFirst=0;std::vector<std::string> available;std::string error;
                    if(blueprintListAssets(*s.platform,m_document.assetRoot,assetScreen(),available,error))
                        for(const auto& file:available)if(themeMediaMatch(m_visualProperty,file))m_themeMediaFiles.push_back(file);
                }
                m_visualInput=7;input.setTyping(true);m_status=m_visualProperty=="align"?"Enter left, center or right; blank restores default.":"Edit style value; blank restores default.";return;
            }
            return;
        }
        if(selected->kind=="actor")
        {
            if(in(x,y,815,193,1000,226))
            {
                std::string child;
                if(m_document.createVisualActorChild(m_visualSelection,child,m_status))
                {m_visualSelection=child;m_visualComponent=m_visualComponentFirst=0;m_visualInspector=false;m_visualPhysics=false;m_visualFirst=m_document.visualAssets().size()>9?m_document.visualAssets().size()-9:0;m_status="Created linked child class.";}
                return;
            }
            if(!selected->dependencies.empty()&&m_visualInspector&&!m_visualPhysics&&in(x,y,630,400,1000,430))
            {if(m_document.resetVisualActorOverrides(m_visualSelection,m_status,m_visualComponent))m_status="Selected component overrides cleared.";return;}
            if(in(x,y,280,584,610,617)){openActorViewport(m_visualSelection);return;}
            if(in(x,y,280,548,610,581)){m_visualPlacement=true;m_placementOutliner=false;m_placementSelectedId.clear();m_placementSelectedOwner=assetScreen();m_placementFirst=0;cancelVisualPlacement();m_status="Drag actors into placement or open the World outliner.";return;}
            if(in(x,y,630,232,1000,266)){m_visualInspector=!m_visualInspector;m_visualPhysics=false;return;}
            if(!m_visualInspector&&in(x,y,630,548,810,581))
            {
                std::string owner;
                if(m_document.ensureActorBehaviour(m_visualSelection,owner,m_status))
                {
                    for(size_t i=0;i<m_document.graphs.size();++i)if(m_document.graphs[i].owner==owner&&m_document.graphs[i].name=="start")
                    {m_assetBrowser=false;selectGraph(i);m_status="Class graphs: declare variables, add Construction or override inherited functions by name.";break;}
                }
                return;
            }
            if(m_visualInspector)
            {
                if(in(x,y,630,m_visualPhysics?548.f:558.f,1000,m_visualPhysics?581.f:591.f)){m_visualPhysics=!m_visualPhysics;return;}
                const char* prop=nullptr;
                if(m_visualPhysics)
                {
                    if(in(x,y,630,277,810,310))prop="collision";
                    else if(in(x,y,820,277,1000,310))prop="mass";
                    else if(in(x,y,630,318,810,351))prop="friction";
                    else if(in(x,y,820,318,1000,351))prop="bounce";
                    else if(in(x,y,630,359,810,392))prop="gravity";
                    else if(in(x,y,820,359,1000,392))prop="animate";
                }
                else if(in(x,y,630,277,810,310))prop="name";
                else if(in(x,y,820,277,1000,310))prop="place";
                else if(in(x,y,630,318,810,351))prop="angles";
                else if(in(x,y,820,318,1000,351))prop="size";
                else if(in(x,y,630,359,810,392))prop="model";
                else if(in(x,y,820,359,1000,392))prop="behaviour";
                else if(in(x,y,630,520,1000,553))prop="camera";
                if(!prop)return;
                JsonTree tree;std::string resolved;if(!m_document.visualActorSource(selected->id,resolved,m_status)||!tree.parse(resolved.data(),resolved.size()))return;
                const auto item=tree.root()["entities"][static_cast<u32>(m_visualComponent)];
                if(!item.exists()){m_status="Select a component.";return;}
                const auto v=item[prop];m_visualProperty=prop;
                if(m_visualProperty=="place"||m_visualProperty=="angles"||m_visualProperty=="size"||m_visualProperty=="colliderAt")
                {
                    const float fallback=m_visualProperty=="size"?1.f:0.f;
                    m_visualText="";
                    for(u32 axis=0;axis<3;++axis)
                    {
                        const float n=v.isArray()?v[axis].number(fallback):v.isNumber()?(m_visualProperty=="angles"?(axis==1?v.number():0.f):v.number()):fallback;
                        if(axis)m_visualText+=",";
                        m_visualText+=std::to_string(n);
                    }
                }
                else
                {
                    if(m_visualProperty=="collision")
                    {
                        m_visualText=sceneClassValue(item,"collision");
                    }
                    else m_visualText=v.isNumber()?std::to_string(v.exact()):v.type()==JsonTree::Type::Bool?(v.flag()?"true":"false"):v.text();
                    if(m_visualProperty=="behaviour"&&m_visualText.rfind("BP_Behaviour_",0)==0)m_visualText.erase(0,13);
                }
                m_visualInput=3;input.setTyping(true);m_status="Edit property; Enter = Apply, Escape = Cancel.";return;
            }
            const char* shape=nullptr;
            if(in(x,y,630,277,810,310))shape="box";
            else if(in(x,y,820,277,1000,310))shape="sphere";
            else if(in(x,y,630,318,810,351))shape="capsule";
            else if(in(x,y,820,318,1000,351))shape="plane";
            if(shape)
            {
                if(m_document.setVisualActorShape(m_visualSelection,shape,m_status,m_visualComponent))m_status="Actor shape updated; all linked spawn nodes use the definition.";
            }
            else if(in(x,y,630,366,1000,498))
            {
                JsonTree tree;std::string resolved;
                if(m_document.visualActorSource(selected->id,resolved,m_status)&&tree.parse(resolved.data(),resolved.size()))
                {
                    const auto index=m_visualComponentFirst+static_cast<size_t>((y-366)/33);
                    if(index<tree.root()["entities"].count())m_visualComponent=index;
                }
            }
            else if(in(x,y,630,505,1000,538))
            {
                const bool camera=x>=820;
                if(m_document.appendVisualActorComponent(m_visualSelection,m_visualComponent,camera?"camera":"box",camera?"0,2,-5":"0,1.5,0",m_status))
                    m_status=camera?"Added camera child; it follows its parent when spawned.":"Added box child under selected component.";
            }
            else if(in(x,y,630,548,1000,581))
            {
                if(m_document.placeVisualActor(assetScreen(),m_visualSelection,"0,0,0",m_status))
                {
                    rebuildPins();filterCatalogue();m_diagnostic={};
                    m_status="Linked actor added to On Enter. Set its position there; ensure Draw renders Space.";
                }
            }
            return;
        }
        if(selected->kind!="widget")return;
        if(in(x,y,630,510,1000,543)){m_visualInput=5;m_visualText.clear();for(const auto& dependency:selected->dependencies)if(const auto* a=m_document.visualAsset(dependency);a&&a->kind=="theme")m_visualText=dependency;input.setTyping(true);m_status="Enter theme asset ID or blank for native defaults.";return;}
        if(in(x,y,280,548,610,581)){m_widgetDesigner=true;m_widgetPalette=false;m_widgetEvents=m_widgetNavigation=m_widgetUnbind=m_widgetDragging=m_widgetAnchors=m_widgetPreviewDrag=m_widgetTimeline=m_widgetTimelinePlay=false;m_widgetTimelineTime=0;m_widgetSelection.clear();m_widgetFirst=0;return;}
        if(in(x,y,630,232,1000,266))
        {m_visualInput=2;input.setTyping(true);m_status="Enter the next widget label, then press Enter.";return;}
        const char* kind=nullptr;
        if(in(x,y,630,277,810,310))kind="label";
        else if(in(x,y,820,277,1000,310))kind="button";
        else if(in(x,y,630,318,810,351))kind="progress";
        else if(in(x,y,820,318,1000,351))kind="toggle";
        if(kind)
        {
            if(m_document.appendVisualWidget(m_visualSelection,kind,m_visualText,m_status))
            {m_visualText.clear();m_status="Added native widget. Ctrl+Z restores the previous page.";}
        }
        else if(in(x,y,630,548,810,581))publishVisualWidget(s);
        else if(in(x,y,820,548,1000,581))
        {
            if(m_document.connectVisualWidget(assetScreen(),m_visualSelection,m_status))
            {
                rebuildPins();filterCatalogue();m_diagnostic={};
                m_status="Linked page to On Enter and Draw. Close Content and Play test.";
            }
        }
    }
    namespace
    {
        constexpr const char* actorColliderLabels[]={"None","Box","Sphere","Capsule","Convex hull"};
        constexpr const char* actorColliderValues[]={"none","box:1,1,1","sphere:0.5","capsule:0.5,2","convex:24,8"};
        constexpr unsigned actorColliderCount=nativeConvexAvailable?5u:4u;
        unsigned actorColliderIndex(const std::string& value)
        {
            const auto shape=value.substr(0,value.find(':'));
            for(unsigned i=0;i<actorColliderCount;++i)
                if(std::string(actorColliderValues[i]).substr(0,std::string(actorColliderValues[i]).find(':'))==shape)return i;
            return actorColliderCount;
        }
        constexpr const char* actorProperties[]={"name","place","angles","size","model","behaviour","camera","collision","mass","friction","bounce","gravity","animate","colliderAt","wall","group","hits","light","lightIntensity","range","lightShadows","spotAngle","spotSoftness","bakeSourceRadius","probeRadius","probeAmbient","probeRefresh","probeBox"};
        constexpr const char* actorPropertyLabels[]={"Name","Location","Rotation","Scale","Model","Behaviour","Camera FOV","Collision","Mass","Friction","Bounce","Gravity","Animation","Collider offset XYZ","Solid wall","Collision group","Overlap group","Light RGBA","Light intensity","Light radius","Cast light shadows","Spot cone degrees","Spot edge softness","Baked source radius (0 = hard)","Probe influence radius","Probe ambient contribution","Probe refresh seconds (0 = static)","Probe box half extents XYZ"};
        std::string actorVector(JsonTree::Value v,const std::string& property)
        {
            std::string result;const float fallback=property=="size"?1.f:0.f;
            for(u32 i=0;i<3;++i)
            {
                if(i)result+=",";
                result+=std::to_string(v.isArray()?v[i].number(fallback):v.isNumber()?(property=="angles"?(i==1?v.number():0.f):v.number()):fallback);
            }
            return result;
        }
    }
    bool BlueprintWorkspace::editActorProperty(Services& s,const char* property)
    {
        std::string resolved;JsonTree tree;
        if(!m_document.visualActorSource(m_visualSelection,resolved,m_status)||!tree.parse(resolved.data(),resolved.size()))return false;
        const auto item=tree.root()["entities"][static_cast<u32>(m_visualComponent)];
        if(!item.exists()){m_status="Select a component.";return false;}
        m_visualProperty=property;const auto v=item[property];m_visualText.clear();m_actorAxis=-1;m_actorAxisValues.clear();
        if(m_visualProperty=="place"||m_visualProperty=="angles"||m_visualProperty=="size")m_visualText=actorVector(v,m_visualProperty);
        else if(m_visualProperty=="collision")
        {
            m_visualText=sceneClassValue(item,"collision");
        }
        else
        {
            m_visualText=sceneClassValue(item,m_visualProperty);
            if(m_visualProperty=="behaviour"&&m_visualText.rfind("BP_Behaviour_",0)==0)m_visualText.erase(0,13);
        }
        m_actorReplace=true;m_visualInput=3;s.input->setTyping(true);m_status=m_visualProperty=="collision"&&nativeConvexAvailable?"Convex: use convex:corners,pieces (4-64, 1-32). Enter = Apply.":"Edit property; Enter = Apply, Escape = Cancel.";return true;
    }
    unsigned BlueprintWorkspace::actorPreviewEntity() const
    {
        if(!m_placementWorld||!m_actorPreviewRoot)return 0;
        unsigned found=0;size_t index=0;
        m_placementWorld->eachEntity([&](u32 id,const World::Entity&){if(index++==m_visualComponent)found=id;});
        return found;
    }
    bool BlueprintWorkspace::actorHandle(unsigned axis,float& x,float& y,float& dx,float& dy) const
    {
        const auto id=actorPreviewEntity();if(!id||!m_placementReady||axis>=3)return false;
        auto& space=m_placementWorld->space();
        const auto p=space.worldPlace(id);Vec3 unit(axis==0?1.f:0.f,axis==1?1.f:0.f,axis==2?1.f:0.f);
        // Translation is authored in the parent's coordinate frame, including
        // its scale. Project the actual change from one local unit.
        if(const auto parent=m_placementWorld->parentOf(id);parent)
            if(const auto* spatial=space.getSpatial(parent))unit=spatial->world.transformDirection(unit);
        Vec2 a,b;if(!space.toScreen(p,a)||!space.toScreen(p+unit,b))return false;
        x=a.x;y=a.y;dx=b.x-a.x;dy=b.y-a.y;
        return std::isfinite(dx)&&std::isfinite(dy)&&dx*dx+dy*dy>0.25f;
    }
    void BlueprintWorkspace::cancelActorDrag()
    {
        if(m_actorDragAxis>=0){m_actorDragAxis=-1;releasePlacementPreview();}
    }
    void BlueprintWorkspace::saveActorTab()
    {
        if(!m_actorEditor)return;
        for(auto& tab:m_actorTabs)if(tab.id==m_actorTabId)
        {
            tab.component=m_visualComponent;tab.first=m_visualComponentFirst;tab.yaw=m_placementYaw;
            tab.pitch=m_actorPitch;tab.distance=m_placementDistance;tab.detailsScroll=m_actorDetailsScroll;tab.mode=m_actorMode;
            for(unsigned i=0;i<3;++i)tab.focus[i]=m_actorFocus[i];
            break;
        }
    }
    void BlueprintWorkspace::leaveActorViewport(bool library)
    {
        saveActorTab();cancelActorDrag();m_actorOrbit=false;m_actorCollisionMenu=false;m_actorEditor=false;m_assetBrowser=library;releasePlacementPreview();
        for(const auto& tab:m_actorTabs)if(tab.id==m_actorTabId)
        {
            const auto found=std::find_if(m_document.graphs.begin(),m_document.graphs.end(),[&](const BlueprintDocument::Graph& g){return g.owner==tab.returnGraph.first&&g.name==tab.returnGraph.second;});
            if(found!=m_document.graphs.end())selectGraph(static_cast<size_t>(found-m_document.graphs.begin()));
            return;
        }
    }
    void BlueprintWorkspace::openActorViewport(const std::string& id)
    {
        const auto* asset=m_document.visualAsset(id);
        if(!asset||asset->kind!="actor")return;
        const auto selected=id; // id can alias m_visualSelection.
        saveActorTab();cancelActorDrag();m_actorOrbit=false;pruneGraphTabs();
        auto found=std::find_if(m_actorTabs.begin(),m_actorTabs.end(),[&](const ActorTab& tab){return tab.id==selected;});
        if(found==m_actorTabs.end())
        {
            if(m_actorTabs.size()>=16)m_actorTabs.erase(m_actorTabs.begin());
            ActorTab tab;tab.id=selected;tab.returnGraph=m_activeTab;tab.screen=assetScreen();
            if(tab.screen.empty())tab.screen=m_document.moduleForOwner(m_document.actorBehaviour(selected));
            const auto screens=m_document.screens();
            if(std::find(screens.begin(),screens.end(),tab.screen)==screens.end())
                tab.screen=std::find(screens.begin(),screens.end(),m_actorTabScreen)!=screens.end()?m_actorTabScreen:(screens.empty()?std::string():screens.front());
            m_actorTabs.push_back(std::move(tab));found=m_actorTabs.end()-1;
        }
        m_actorCollisionMenu=false;m_actorEditor=true;m_assetBrowser=true;m_assetLibrary=true;m_visualSelection=selected;
        m_actorTabId=selected;m_actorTabScreen=found->screen;
        m_visualInspector=m_visualPhysics=m_visualPlacement=m_widgetDesigner=false;
        m_visualComponent=found->component;m_visualComponentFirst=found->first;m_visualInput=0;m_actorDetailsScroll=found->detailsScroll;
        m_placementYaw=found->yaw;m_actorPitch=found->pitch;m_placementDistance=found->distance;m_actorMode=found->mode;
        for(unsigned i=0;i<3;++i)m_actorFocus[i]=found->focus[i];
        clearWire();cancelDrag();releasePlacementPreview();revealTab(m_graphTabs.size()+static_cast<size_t>(found-m_actorTabs.begin()));
        m_status="Actor class viewport: select a component to edit its properties.";
    }
    std::vector<BlueprintWorkspace::DetailRow> BlueprintWorkspace::actorDetailRows() const
    {
        // Negative property IDs denote category headings.
        static constexpr int members[][10]={{0,-1,-1,-1,-1,-1,-1,-1,-1,-1},{1,2,3,-1,-1,-1,-1,-1,-1,-1},{4,12,-1,-1,-1,-1,-1,-1,-1,-1},{5,6,-1,-1,-1,-1,-1,-1,-1,-1},{7,13,14,15,16,8,9,10,11,-1},{17,18,19,20,21,22,23,24,-1,-1}};
        std::vector<DetailRow> result;float y=112-m_actorDetailsScroll;
        for(unsigned group=0;group<6;++group)
        {
            result.push_back({-1-static_cast<int>(group),y});y+=24;
            if(m_actorCollapsed&(1u<<group))continue;
            for(const int property:members[group])if(property>=0){result.push_back({property,y});y+=36;}
        }
        return result;
    }
    bool BlueprintWorkspace::actorRing(unsigned axis,float angle,float& x,float& y,float& dx,float& dy) const
    {
        float ox=0,oy=0,ax=0,ay=0,bx=0,by=0,unusedX=0,unusedY=0;
        if(!actorHandle((axis+1)%3,ox,oy,ax,ay)||!actorHandle((axis+2)%3,unusedX,unusedY,bx,by))return false;
        const float extent=std::max(std::hypot(ax,ay),std::hypot(bx,by));
        if(extent<0.5f)return false;
        const float scale=64.f/extent,c=std::cos(angle),s=std::sin(angle);
        x=ox+scale*(ax*c+bx*s);y=oy+scale*(ay*c+by*s);
        // The tangent is in pixels per degree, so dragging the ring edits
        // the authored Euler angle directly instead of using a translation rate.
        dx=scale*(-ax*s+bx*c)*0.01745329252f;dy=scale*(-ay*s+by*c)*0.01745329252f;
        return std::isfinite(x)&&std::isfinite(y);
    }
    std::string BlueprintWorkspace::classPanelActor() const
    {
        if(m_actorEditor)
        {
            const auto* asset=m_document.visualAsset(m_visualSelection);
            return asset&&asset->kind=="actor"?asset->id:std::string{};
        }
        if(visualTabOpen()||m_graph>=m_document.graphs.size())return {};
        const auto& owner=m_document.graphs[m_graph].owner;
        if(owner.rfind("behaviour:",0)!=0)return {};
        if(!m_actorTabId.empty()&&m_document.actorBehaviour(m_actorTabId)==owner)return m_actorTabId;
        std::string result;
        for(const auto& asset:m_document.visualAssets())if(asset.kind=="actor"&&m_document.actorBehaviour(asset.id)==owner)
        {if(!result.empty())return {};result=asset.id;}
        return result;
    }
    std::string BlueprintWorkspace::classPanelOwner() const
    {
        const auto actor=classPanelActor();
        if(!actor.empty())return m_document.actorBehaviour(actor);
        return !visualTabOpen()&&!m_actorEditor&&m_graph<m_document.graphs.size()?m_document.graphs[m_graph].owner:std::string{};
    }
    void BlueprintWorkspace::openClassGraph(const std::string& graphName,bool construction,bool functionOverride)
    {
        const auto actor=classPanelActor();auto owner=classPanelOwner();
        if(!functionOverride&&!actor.empty()&&!m_document.ensureActorBehaviour(actor,owner,m_status))return;
        size_t at=static_cast<size_t>(-1);
        if(functionOverride)
        {if(!m_document.createFunctionOverride(owner,actor,graphName,at,m_status))return;}
        else if(construction)
        {
            if(owner.rfind("behaviour:",0)!=0){m_status="Select an actor or Behaviour class for Construction.";return;}
            for(size_t i=0;i<m_document.graphs.size();++i)if(m_document.graphs[i].owner==owner&&m_document.graphs[i].name=="Construction"){at=i;break;}
            if(at>=m_document.graphs.size())
            {if(!m_document.addFunction("Construction",m_status,owner))return;at=m_document.graphs.size()-1;}
        }
        else if(!m_document.openOwnerEvent(owner,graphName,at,m_status))return;
        if(m_actorEditor)leaveActorViewport(false);
        if(!actor.empty()){m_actorTabId=actor;if(m_document.visualAsset(actor)&&std::none_of(m_actorTabs.begin(),m_actorTabs.end(),[&](const ActorTab& tab){return tab.id==actor;})){openActorViewport(actor);leaveActorViewport(false);}}
        selectGraph(at);m_status=functionOverride?"Created override with parent call: "+graphName:construction?"Construction runs before Start at actor spawn.":"Opened native event: "+graphName;
    }
    void BlueprintWorkspace::openActorGraph(bool construction)
    {
        std::string owner;
        if(!(construction?m_document.ensureActorBehaviour(m_visualSelection,owner,m_status):m_document.ensureActorComponentBehaviour(m_visualSelection,m_visualComponent,owner,m_status)))return;
        const std::string graphName=construction?"Construction":"start";
        if(construction&&!m_document.function(owner,graphName)&&!m_document.addFunction(graphName,m_status,owner))return;
        for(size_t i=0;i<m_document.graphs.size();++i)if(m_document.graphs[i].owner==owner&&m_document.graphs[i].name==graphName)
        {saveActorTab();m_actorEditor=false;m_assetBrowser=false;releasePlacementPreview();selectGraph(i);m_status=construction?"Construction runs at actor spawn, before Start.":"Actor event graph. Return to viewport with the Actor viewport tab.";return;}
        m_status="Class graph not found.";
    }
    void BlueprintWorkspace::updateActorEditor(Services& s,float x,float y,bool left,bool click,unsigned pressed)
    {
        auto& input=*s.input;
        if(m_actorDragAxis>=0)
        {
            if(m_document.revision()!=m_actorDragRevision){cancelActorDrag();m_status="Component drag cancelled: document changed.";return;}
            const auto axis=static_cast<unsigned>(m_actorDragAxis);
            const float delta=((x-m_actorDragX)*m_actorDragDx+(y-m_actorDragY)*m_actorDragDy)/(m_actorDragDx*m_actorDragDx+m_actorDragDy*m_actorDragDy);
            const float initial=m_actorDragStart[axis];
            const float v=m_actorMode==0?initial+std::round(delta*10.f)/10.f:m_actorMode==1?initial+std::round(delta):std::max(0.01f,initial+delta*0.25f);
            m_actorDragValues[axis]=std::clamp(v,m_actorMode==2?0.01f:-1000000.f,1000000.f);
            const Vec3 value(m_actorDragValues[0],m_actorDragValues[1],m_actorDragValues[2]);
            if(left)
            {
                // Mutate only the private preview. The document receives one
                // undoable edit on release, not one edit per mouse move.
                if(const auto id=actorPreviewEntity();id)
                {
                    auto& space=m_placementWorld->space();
                    if(auto* p=space.getSpatial(id))
                    {
                        if(m_actorMode==0)p->place=value;
                        else if(m_actorMode==1)p->turn=Quat::fromAngles(value);
                        else p->size=value;
                        m_placementWorld->eachEntity([&](u32 entity,const World::Entity&){space.transform(entity&0xffffu);});
                    }
                }
                return;
            }
            const char* prop=m_actorMode==0?"place":m_actorMode==1?"angles":"size";
            const bool moved=std::abs(m_actorDragValues[axis]-initial)>0.0001f;
            if(moved&&m_document.setVisualActorProperty(m_visualSelection,m_visualComponent,prop,std::to_string(value.x)+","+std::to_string(value.y)+","+std::to_string(value.z),m_status))
            {m_status="Component transform applied. Ctrl+Z undoes it.";NX_INFO("Blueprint Studio: component gizmo committed");}
            cancelActorDrag();return;
        }
        if(m_visualInput)
        {
            const float dialogX=(kWidth-560)*0.5f,dialogY=(kHeight-160)*0.5f;
            const bool applyClick=click&&in(x,y,dialogX+324,dialogY+104,dialogX+424,dialogY+140);
            if(click&&(!in(x,y,dialogX,dialogY,dialogX+560,dialogY+160)||in(x,y,dialogX+434,dialogY+104,dialogX+544,dialogY+140)))
            {m_visualInput=0;m_actorAxis=-1;input.setTyping(false);return;}
            for(u32 i=0;i<input.typedCount()+(applyClick?1u:0u);++i)
            {
                const auto ch=i<input.typedCount()?input.typed(i):13u;
                if(ch==13)
                {
                    std::string value=m_visualText;
                    if(m_actorAxis>=0&&m_actorAxisValues.size()==3)
                    {
                        auto parts=m_actorAxisValues;parts[static_cast<size_t>(m_actorAxis)]=value;
                        value=parts[0]+","+parts[1]+","+parts[2];
                    }
                    if(m_document.setVisualActorProperty(m_visualSelection,m_visualComponent,m_visualProperty,value,m_status))
                    {m_visualInput=0;m_actorAxis=-1;input.setTyping(false);m_status="Component property updated.";break;}
                }
                else if(ch==8)
                {
                    m_actorReplace=false;
                    if(!m_visualText.empty()){size_t end=m_visualText.size()-1;while(end&&(static_cast<unsigned char>(m_visualText[end])&0xc0)==0x80)--end;m_visualText.resize(end);}
                }
                else if(ch>=32)
                {
                    if(m_actorReplace){m_visualText.clear();m_actorReplace=false;}
                    appendCharacter(m_visualText,ch,128);
                }
            }
            return;
        }
        const auto* selected=m_document.visualAsset(m_visualSelection);
        if(!selected||selected->kind!="actor"){m_actorEditor=false;releasePlacementPreview();return;}
        if(pressed&1u){saveCurrent(s,true);return;}
        if(pressed&2u){if(m_document.undo())m_status="Undid actor edit.";return;}
        if(pressed&4u){if(m_document.redo())m_status="Redid actor edit.";return;}
        std::string resolved,why;JsonTree tree;
        if(!m_document.visualActorSource(m_visualSelection,resolved,why)||!tree.parse(resolved.data(),resolved.size()))return;
        const auto entries=tree.root()["entities"];const size_t count=entries.count();
        if(m_visualComponent>=count)m_visualComponent=0;
        const auto rows=static_cast<size_t>(std::max(1.f,(kBottom-218)/30.f));
        if(m_visualComponentFirst>=count)m_visualComponentFirst=0;
        if(m_actorCollisionMenu)
        {
            if(click)
            {
                m_actorCollisionMenu=false;
                const float menuX=kWidth-m_actorRightPanel+8;
                const float top=comboMenuTop(m_actorCollisionMenuY,18,actorColliderCount+1,kBottom);
                if(in(x,y,menuX,top,kWidth-8,top+comboRowHeight*(actorColliderCount+1)))
                {
                    const auto index=static_cast<unsigned>((y-top)/comboRowHeight);
                    if(index==actorColliderCount)
                    {
                        if(sceneClassValue(entries[static_cast<u32>(m_visualComponent)],"collision")=="exact")m_status="Exact shell uses mesh geometry; choose another shape to edit dimensions.";
                        else editActorProperty(s,"collision");
                    }
                    else if(index!=actorColliderIndex(sceneClassValue(entries[static_cast<u32>(m_visualComponent)],"collision")))
                    {
                        if(m_document.setVisualActorProperty(m_visualSelection,m_visualComponent,"collision",actorColliderValues[index],m_status))
                        {m_actorCollision=true;m_status="Component collision shape updated.";}
                    }
                }
            }
            return;
        }
        if(resizePanels(x,y,left,click,true)||updateGraphTabs(s,x,y,click))return;
        if(in(x,y,0,120,kLeft,kBottom-64))
        {
            if(input.wheel()<0&&m_visualComponentFirst+rows<count)++m_visualComponentFirst;
            if(input.wheel()>0&&m_visualComponentFirst)--m_visualComponentFirst;
            if(click){const auto i=m_visualComponentFirst+static_cast<size_t>((y-120)/30);if(i<count)m_visualComponent=i;}
            return;
        }
        const float right=kWidth-m_actorRightPanel;
        const float fieldWidth=(m_actorRightPanel-16.f)/3.f;
        const bool orbit=input.raw().mouseButtons[1]||input.raw().mouseButtons[2];
        if(m_actorOrbit&&orbit)
        {
            m_placementYaw-=(x-m_actorOrbitX)*0.008f;
            m_actorPitch=std::clamp(m_actorPitch+(y-m_actorOrbitY)*0.008f,-1.4f,1.4f);
            m_actorOrbitX=x;m_actorOrbitY=y;return;
        }
        m_actorOrbit=false;
        if(orbit&&in(x,y,kLeft,kTop+44,right,kBottom)){m_actorOrbit=true;m_actorOrbitX=x;m_actorOrbitY=y;return;}
        if(in(x,y,kLeft,kTop,right,kBottom))
        {
            const float wheel=input.wheel();
            if(wheel!=0)m_placementDistance=std::clamp(m_placementDistance*std::pow(0.88f,std::clamp(wheel,-8.f,8.f)),2.f,100.f);
        }
        if(in(x,y,right+5,112,kWidth-5,kBottom-88)&&input.wheel()!=0)
        {
            const auto rowsHere=actorDetailRows();
            const float full=rowsHere.empty()?112.f:rowsHere.back().y+m_actorDetailsScroll+36;
            m_actorDetailsScroll=std::clamp(m_actorDetailsScroll-input.wheel()*40.f,0.f,std::max(0.f,full-(kBottom-88)));return;
        }
        if(!click)return;
        if(in(x,y,kWidth-244,5,kWidth-8,34))
        {
            m_actorConstructionPreview=!m_actorConstructionPreview;
            releasePlacementPreview();
            m_status=m_actorConstructionPreview?"Rebuilding isolated Construction preview.":"Showing authored actor defaults.";
            return;
        }
        if(in(x,y,kLeft,kTop+44,right,kBottom))
        {
            int picked=-1;float best=10.f,pickedDx=0,pickedDy=0;
            for(unsigned axis=0;axis<3;++axis)
            {
                if(m_actorMode==1)
                {
                    for(unsigned step=0;step<96;++step)
                    {
                        float px=0,py=0,dx=0,dy=0;
                        if(!actorRing(axis,6.2831853f*static_cast<float>(step)/96.f,px,py,dx,dy)||dx*dx+dy*dy<0.01f)continue;
                        const float distance=std::hypot(x-px,y-py);
                        if(distance<best){best=distance;picked=static_cast<int>(axis);pickedDx=dx;pickedDy=dy;}
                    }
                }
                else
                {
                    float ox=0,oy=0,dx=0,dy=0;if(!actorHandle(axis,ox,oy,dx,dy))continue;
                    const float len=std::hypot(dx,dy),ex=ox+52*dx/len,ey=oy+52*dy/len;
                    const float distance=std::hypot(x-ex,y-ey);
                    if(distance<best){best=distance;picked=static_cast<int>(axis);pickedDx=dx;pickedDy=dy;}
                }
            }
            if(picked>=0)
            {
                if(m_actorConstructionApplied){m_status="Turn off Construction preview before dragging authored transforms.";return;}
                const auto item=entries[static_cast<u32>(m_visualComponent)];
                const char* prop=m_actorMode==0?"place":m_actorMode==1?"angles":"size";
                std::vector<std::string> values;
                if(!blueprintInputComponents("Vec3",actorVector(item[prop],prop),values))return;
                for(size_t i=0;i<3;++i)m_actorDragStart[i]=m_actorDragValues[i]=std::strtof(values[i].c_str(),nullptr);
                m_actorDragAxis=picked;m_actorDragRevision=m_document.revision();m_actorDragX=x;m_actorDragY=y;m_actorDragDx=pickedDx;m_actorDragDy=pickedDy;
                m_status="Drag axis; release to apply one undoable change.";return;
            }
            if(m_placementWorld&&m_placementReady)
            {
                size_t component=0,nearest=count,marker=count;
                float distance=100000.f,markerDistance=18.f;auto& space=m_placementWorld->space();
                const auto from=space.cameraPlace(),ray=space.rayThrough({x,y});
                m_placementWorld->eachEntity([&](u32 id,const World::Entity& entity)
                {
                    if(entity.shown&&!entity.dying)
                    {
                        if(space.pickSurface(id,from,ray,distance))nearest=component;
                        const auto* appearance=space.getAppearance(id);
                        // Only non-mesh helpers use origin proximity; never select a missed mesh.
                        if(!appearance||(!appearance->model&&!appearance->custom&&appearance->solid==Solid::None))
                        {
                            Vec2 projected;
                            if(space.toScreen(space.worldPlace(id),projected))
                            {
                                const float delta=std::hypot(projected.x-x,projected.y-y);
                                if(delta<markerDistance){markerDistance=delta;marker=component;}
                            }
                        }
                    }
                    ++component;
                });
                if(nearest==count)nearest=marker;
                if(nearest<count)
                {
                    m_visualComponent=nearest;
                    if(nearest<m_visualComponentFirst)m_visualComponentFirst=nearest;
                    else if(nearest>=m_visualComponentFirst+rows)m_visualComponentFirst=nearest-rows+1;
                    m_status="Selected component in viewport.";return;
                }
            }
        }
        if(in(x,y,12,39,150,69)){leaveActorViewport(true);return;}
        if(in(x,y,158,39,308,69)){openActorGraph(false);return;}
        if(in(x,y,900,39,1058,69)){openActorGraph(true);return;}
        if(in(x,y,1066,39,1208,69)){m_uiScale=(m_uiScale+1)%4;return;}
        if(in(x,y,316,39,466,69))
        {if(m_document.placeVisualActor(m_actorTabScreen.empty()?assetScreen():m_actorTabScreen,m_visualSelection,"0,0,0",m_status)){rebuildPins();filterCatalogue();m_status="Linked actor added to screen.";}return;}

        if(in(x,y,kLeft+12,kTop+8,kLeft+102,kTop+36)){m_placementYaw-=0.35f;return;}
        if(in(x,y,kLeft+108,kTop+8,kLeft+198,kTop+36)){m_placementYaw+=0.35f;return;}
        if(in(x,y,kLeft+204,kTop+8,kLeft+294,kTop+36)){m_placementYaw=0.65f;m_actorPitch=0.576375f;m_placementDistance=8;m_actorFocus[0]=m_actorFocus[1]=m_actorFocus[2]=0;return;}
        if(in(x,y,kLeft+300,kTop+8,kLeft+390,kTop+36))
        {
            if(const auto id=actorPreviewEntity();id){const auto p=m_placementWorld->space().worldPlace(id);m_actorFocus[0]=p.x;m_actorFocus[1]=p.y;m_actorFocus[2]=p.z;m_placementDistance=4;m_status="Focused selected component.";}
            return;
        }
        if(right-kLeft>=510&&in(x,y,kLeft+396,kTop+8,kLeft+498,kTop+36)){openFloatingPanel(s,static_cast<unsigned>(StudioPanel::Lighting));return;}
        if(in(x,y,618,39,738,69)){m_actorMode=std::min(2u,static_cast<unsigned>((x-618)/40));m_status=m_actorMode==0?"Translate component":m_actorMode==1?"Rotate component":"Scale component";return;}
        if(in(x,y,746,39,892,69)){m_actorCollision=!m_actorCollision;return;}
        if(in(x,y,8,kBottom-90,kLeft-8,kBottom-62))
        {if(m_document.appendVisualActorComponent(m_visualSelection,m_visualComponent,"trigger","0,1,0",m_status)){m_visualComponent=count;m_visualComponentFirst=count>=rows?count-rows+1:0;m_status="Added box overlap trigger. Select Event Graph to author its callbacks.";}return;}
        if(in(x,y,8,kBottom-60,kLeft-8,kBottom-32)||in(x,y,8,kBottom-30,kLeft-8,kBottom-2))
        {
            const bool camera=y>=kBottom-30;
            if(m_document.appendVisualActorComponent(m_visualSelection,m_visualComponent,camera?"camera":"box",camera?"0,2,-5":"0,1.5,0",m_status))
            {m_visualComponent=count;m_visualComponentFirst=count>=rows?count-rows+1:0;m_status="Added child component.";}
            return;
        }
        if(in(x,y,right+8,112,kWidth-8,kBottom-88))
        {
            for(const auto& item:actorDetailRows())
            {
                if(item.y<112||item.y+(item.property<0?24.f:36.f)>kBottom-88||y<item.y||y>=item.y+(item.property<0?24.f:36.f))continue;
                if(item.property<0)
                {
                    m_actorCollapsed^=1u<<static_cast<unsigned>(-1-item.property);
                    const auto rowsHere=actorDetailRows();
                    m_actorDetailsScroll=std::min(m_actorDetailsScroll,std::max(0.f,rowsHere.back().y+m_actorDetailsScroll+36-(kBottom-88)));
                    return;
                }
                const auto row=static_cast<size_t>(item.property);
                if(row==7&&x>=kWidth-(nativeConvexAvailable?164.f:114.f)&&y<item.y+17)
                {
                    const auto id=actorPreviewEntity();const auto* look=id&&m_placementWorld?m_placementWorld->space().getAppearance(id):nullptr;
                    if(!look){m_status="Select a visible mesh component first.";return;}
                    if(nativeConvexAvailable&&x>=kWidth-106)
                    {
                        if(look->model&&!look->model->model){m_status="Model is still loading; generate collision once it is ready.";return;}
                        if(!look->model&&!look->custom&&look->solid==Solid::None){m_status="Select a model, mesh or primitive for convex collision.";return;}
                        if(m_document.setVisualActorProperty(m_visualSelection,m_visualComponent,"convexCollision","convex:24,8",m_status))
                        {m_actorCollision=true;m_status="Generated native convex collision. Edit corners,pieces below; Undo restores prior collision.";}
                        return;
                    }
                    Vec3 low(-0.5f,-0.5f,-0.5f),high(0.5f,0.5f,0.5f);
                    if(look->model){if(!look->model->model){m_status="Model is still loading; generate collision once it is ready.";return;}low=look->model->model->low;high=look->model->model->high;}
                    else if(look->solid==Solid::None||look->custom){m_status="Simple collision requires a loaded model or native primitive.";return;}
                    const auto extent=high-low,center=(high+low)*0.5f;
                    const auto str=[](const Vec3& v){return std::to_string(v.x)+","+std::to_string(v.y)+","+std::to_string(v.z);};
                    if(m_document.setVisualActorProperty(m_visualSelection,m_visualComponent,"simpleCollision",str(Vec3(std::max(0.02f,extent.x),std::max(0.02f,extent.y),std::max(0.02f,extent.z)))+";"+str(center),m_status)){m_actorCollision=true;m_status="Generated solid box from local mesh bounds. Undo restores prior collision.";}
                    return;
                }
                if(row==7){m_actorCollisionMenu=true;m_actorCollisionMenuY=item.y+16;return;}
                if(editActorProperty(s,actorProperties[row])&&row>=1&&row<=3&&y>=item.y+15&&blueprintInputComponents("Vec3",m_visualText,m_actorAxisValues))
                {m_actorAxis=std::clamp(static_cast<int>((x-right-8)/fieldWidth),0,2);m_visualText=m_actorAxisValues[static_cast<size_t>(m_actorAxis)];}
                return;
            }
            return;
        }
        if(in(x,y,right+8,kBottom-82,kWidth-8,kBottom-50))
        {
            const auto item=entries[static_cast<u32>(m_visualComponent)];
            const std::string shape=item["shape"].text();
            const char* next=shape=="box"?"sphere":shape=="sphere"?"capsule":shape=="capsule"?"plane":"box";
            m_document.setVisualActorShape(m_visualSelection,next,m_status,m_visualComponent);return;
        }
        if(in(x,y,right+8,kBottom-40,kWidth-8,kBottom-8)&&!selected->dependencies.empty())
            m_document.resetVisualActorOverrides(m_visualSelection,m_status,m_visualComponent);
    }
    void BlueprintWorkspace::drawActorEditor(Canvas& c)
    {
        c.rect(0,0,kWidth,kHeight,studioCanvas);
        c.rect(0,0,kWidth,kTop,studioChrome);
        const auto* selected=m_document.visualAsset(m_visualSelection);
        if(!selected)return;
        const auto button=[&](float x,float y,float w,const char* label)
        {c.rect(x,y,w,30,{0.24f,0.24f,0.26f,1});c.text(*m_font,label,x+w*0.5f,y+6,text,Align::Center);};
        c.clip(520,0,std::max(1.f,kWidth-774.f),38);
        c.text(*m_font,("CLASS / "+selected->title+(m_document.dirty()?" *":"")).c_str(),520,10,text);c.noClip();
        button(kWidth-244,5,236,m_actorConstructionPreview?"Construction preview: ON":"Construction preview: OFF");
        if(m_actorConstructionPreview&&!m_actorConstructionStatus.empty())
        {
            c.clip(12,24,kWidth-270,15);c.text(*m_font,m_actorConstructionStatus.c_str(),12,24,muted);c.noClip();
        }
        button(12,39,138,"Content");button(158,39,150,"Event graph");button(316,39,150,"Add to screen");
        const float right=kWidth-m_actorRightPanel;
        const float fieldWidth=(m_actorRightPanel-16.f)/3.f;
        // Compact independent transform tools, with selected state and glyphs.
        for(unsigned mode=0;mode<3;++mode)
        {
            const float xx=618+40.f*static_cast<float>(mode),cx=xx+19,cy=54;
            c.rect(xx,39,38,30,m_actorMode==mode?Color{0.52f,0.42f,0.19f,1}:Color{0.24f,0.24f,0.26f,1});
            if(mode==0)
            {
                c.line(cx-10,cy,cx+10,cy,2,text);c.line(cx,cy-10,cx,cy+10,2,text);
                c.line(cx+10,cy,cx+6,cy-4,2,text);c.line(cx+10,cy,cx+6,cy+4,2,text);
                c.line(cx,cy-10,cx-4,cy-6,2,text);c.line(cx,cy-10,cx+4,cy-6,2,text);
            }
            else if(mode==1)
            {
                for(unsigned i=0;i<24;++i){const float p=5.2f*static_cast<float>(i)/24.f,q=5.2f*static_cast<float>(i+1)/24.f;c.line(cx+9*std::cos(p),cy+9*std::sin(p),cx+9*std::cos(q),cy+9*std::sin(q),2,text);}
                c.line(cx+4,cy-8,cx+4,cy-2,2,text);c.line(cx+4,cy-8,cx-2,cy-9,2,text);
            }
            else
            {
                c.line(cx-8,cy+8,cx+8,cy-8,2,text);c.rect(cx-11,cy+5,6,6,text);c.rect(cx+4,cy-12,8,8,text);
            }
        }
        button(746,39,146,m_actorCollision?"Collision on":"Collision off");button(900,39,158,"Construction");
        button(1066,39,142,m_uiScale==0?"UI: Auto":m_uiScale==1?"UI: 100%":m_uiScale==2?"UI: 125%":"UI: 150%");
        c.rect(0,kTop,kLeft,kBottom-kTop,studioChrome);
        c.rect(right,kTop,kWidth-right,kBottom-kTop,studioChrome);
        c.rect(kLeft,kTop,right-kLeft,kBottom-kTop,studioCanvas);
        c.text(*m_font,"COMPONENTS",12,kTop+12,text);
        c.text(*m_font,"DETAILS / COMPONENT",right+12,kTop+12,text);
        unsigned selectedEntity=0;std::string resolved,why;JsonTree tree;
        if(m_document.visualActorSource(m_visualSelection,resolved,why)&&tree.parse(resolved.data(),resolved.size()))
        {
            const auto entries=tree.root()["entities"],parents=tree.root()["parents"];
            const auto rows=static_cast<size_t>(std::max(1.f,(kBottom-218)/30.f));
            for(size_t i=0;i<rows&&m_visualComponentFirst+i<entries.count();++i)
            {
                const auto index=static_cast<u32>(m_visualComponentFirst+i);const auto item=entries[index];
                unsigned depth=0;int parent=static_cast<int>(parents[index].number(-1));
                for(unsigned n=0;parent>=0&&static_cast<u32>(parent)<index&&n<12;++n){++depth;parent=static_cast<int>(parents[static_cast<u32>(parent)].number(-1));}
                const float y=120+30.f*static_cast<float>(i);
                c.rect(5,y,kLeft-10,28,index==m_visualComponent?Color{0.39f,0.34f,0.18f,1}:Color{0.20f,0.20f,0.21f,1});
                c.clip(8,y,kLeft-16,28);c.text(*m_font,(std::string(item["name"].text("Component"))+" / "+item["shape"].text(item["camera"].exists()?"camera":"model")).c_str(),12+10.f*static_cast<float>(depth),y+5,text);c.noClip();
            }
            const auto item=entries[static_cast<u32>(m_visualComponent)];
            selectedEntity=actorPreviewEntity();
            const char* categories[]={"Identity","Transform","Rendering / animation","Class / camera","Collision / physics","Lighting"};
            for(const auto& row:actorDetailRows())
            {
                const float y=row.y;
                if(y<112||y+(row.property<0?24.f:36.f)>kBottom-88)continue;
                if(row.property<0)
                {
                    const unsigned group=static_cast<unsigned>(-1-row.property);
                    c.rect(right+8,y,m_actorRightPanel-16,22,{0.27f,0.27f,0.29f,1});
                    c.text(*m_font,(std::string(m_actorCollapsed&(1u<<group)?"+  ":"-  ")+categories[group]).c_str(),right+14,y+2,text);
                    continue;
                }
                const auto i=static_cast<size_t>(row.property);const auto v=item[actorProperties[i]];
                c.rect(right+8,y,m_actorRightPanel-16,34,{0.20f,0.20f,0.21f,1});
                c.text(*m_font,actorPropertyLabels[i],right+12,y+1,muted);
                if(i==7)
                {
                    if(nativeConvexAvailable)
                    {
                        c.roundRect(kWidth-164,y,54,16,3,studioAction);c.text(*m_font,"Box",kWidth-137,y,text,Align::Center);
                        c.roundRect(kWidth-106,y,96,16,3,studioAction);c.text(*m_font,"Convex hull",kWidth-58,y,text,Align::Center);
                    }
                    else {c.roundRect(kWidth-114,y,104,16,3,studioAction);c.text(*m_font,"Generate box",kWidth-62,y,text,Align::Center);}
                }
                if(i>=1&&i<=3)
                {
                    const float fallback=i==3?1.f:0.f;
                    for(u32 axis=0;axis<3;++axis)
                    {
                        const float xx=right+8+fieldWidth*static_cast<float>(axis);
                        char number[32];snprintf(number,sizeof(number),"%.2f",static_cast<double>(v.isArray()?v[axis].number(fallback):v.isNumber()?(i==2?(axis==1?v.number():0.f):v.number()):fallback));
                        drawInspectorField(c,xx,y+16,fieldWidth-2,18,number,false,axis==0?"X":axis==1?"Y":"Z");
                    }
                }
                else
                {
                    std::string value=v.isNumber()?std::to_string(v.exact()):v.type()==JsonTree::Type::Bool?(v.flag()?"true":"false"):v.text();
                    if(i==13)value=actorVector(v,"place");
                    if(i>=17)value=sceneClassValue(item,actorProperties[i]);
                    if(i==7)
                    {
                        value=sceneClassValue(item,"collision");
                        studioCombo(c,*m_font,right+8,y+16,m_actorRightPanel-16,value,18);
                        continue;
                    }
                    c.clip(right+12,y+16,m_actorRightPanel-24,18);c.text(*m_font,value.empty()?"Default":value.c_str(),right+12,y+16,text);c.noClip();
                }
            }
            button(right+8,kBottom-82,m_actorRightPanel-16,"Cycle component shape");
            if(!selected->dependencies.empty())button(right+8,kBottom-40,m_actorRightPanel-16,"Reset inherited overrides");
        }
        button(8,kBottom-90,kLeft-16,"+ Add box trigger");button(8,kBottom-60,kLeft-16,"+ Add box child");button(8,kBottom-30,kLeft-16,"+ Add camera child");
        const float top=kTop+44;
        if(m_placementWorld)
        {
            auto& space=m_placementWorld->space();const float d=m_placementDistance;
            const float horizontal=d*std::cos(m_actorPitch);
            const Vec3 focus(m_actorFocus[0],m_actorFocus[1],m_actorFocus[2]);
            space.setCamera(focus+Vec3(std::sin(m_placementYaw)*horizontal,d*std::sin(m_actorPitch),std::cos(m_placementYaw)*horizontal),focus,55);
            space.m_editorColliderEntity=m_actorCollision?selectedEntity:0;space.m_editorColliderChildren=false;space.m_editorGrid=true;space.m_editorGridHeight=0;
            drawLitPreview(space,c,kLeft,top,right-kLeft,kBottom-top,true);m_placementReady=true;
            c.clip(kLeft,top,right-kLeft,kBottom-top);
            if(selectedEntity)
            {
                const auto place=space.worldPlace(selectedEntity);Vec2 origin;
                if(space.toScreen(place,origin))
                {
                    c.circle(origin.x,origin.y,5,{0.95f,0.74f,0.22f,1});
                    const Color axes[]={{0.95f,0.2f,0.2f,1},{0.2f,0.9f,0.35f,1},{0.25f,0.5f,1,1}};
                    for(unsigned i=0;i<3;++i)
                    {
                        const Color ink=m_actorDragAxis==static_cast<int>(i)?Color{1.f,0.8f,0.2f,1}:axes[i];
                        if(m_actorMode==1)
                        {
                            float lastX=0,lastY=0;bool have=false;
                            for(unsigned step=0;step<=96;++step)
                            {
                                float px=0,py=0,dx=0,dy=0;
                                if(!actorRing(i,6.2831853f*static_cast<float>(step)/96.f,px,py,dx,dy)){have=false;continue;}
                                if(have)c.line(lastX,lastY,px,py,2,ink);
                                lastX=px;lastY=py;have=true;
                            }
                            continue;
                        }
                        float ox=0,oy=0,dx=0,dy=0;if(!actorHandle(i,ox,oy,dx,dy))continue;
                        const float len=std::hypot(dx,dy),xx=ox+52*dx/len,yy=oy+52*dy/len;
                        c.line(ox,oy,xx,yy,2,ink);if(m_actorMode==2)c.rect(xx-5,yy-5,10,10,ink);else c.circle(xx,yy,5,ink);c.text(*m_font,i==0?"X":i==1?"Y":"Z",xx+6,yy-6,text);
                    }
                }
            }
            c.noClip();
        }
        else c.text(*m_font,"Preparing isolated native preview",kLeft+16,top+14,muted);
        button(kLeft+12,kTop+8,90,"Orbit L");button(kLeft+108,kTop+8,90,"Orbit R");button(kLeft+204,kTop+8,90,"Reset");button(kLeft+300,kTop+8,90,"Focus");
        if(right-kLeft>=510)button(kLeft+396,kTop+8,102,"Lighting...");
        if(right-kLeft>640)c.text(*m_font,"Perspective",right-12,kTop+14,muted,Align::Right);
        c.rect(kLeft-2,kTop,4,kBottom-kTop,studioBorder);c.rect(right-2,kTop,4,kBottom-kTop,studioBorder);
        c.rect(0,kBottom,kWidth,kHeight-kBottom,studioChrome);
        c.clip(10,kBottom+4,kWidth-20,34);c.text(*m_font,(previewLightingStatus(true)+" | "+(m_placementOmitted?"Preview unavailable for this definition; "+m_status:m_status)).c_str(),12,kBottom+10,text);c.noClip();
        drawGraphTabs(c);
        if(m_actorCollisionMenu)
        {
            const float menuX=right+8,topMenu=comboMenuTop(m_actorCollisionMenuY,18,actorColliderCount+1,kBottom);
            unsigned current=actorColliderCount;
            if(!resolved.empty()&&tree.root()["entities"].exists())current=actorColliderIndex(sceneClassValue(tree.root()["entities"][static_cast<u32>(m_visualComponent)],"collision"));
            for(unsigned i=0;i<=actorColliderCount;++i)
            {
                const float yy=topMenu+comboRowHeight*i;
                studioComboOption(c,*m_font,menuX,yy,m_actorRightPanel-16,i==actorColliderCount?"Edit dimensions...":actorColliderLabels[i],i<actorColliderCount&&i==current,
                    in(m_studioPointerX,m_studioPointerY,menuX,yy,kWidth-8,yy+comboRowHeight));
            }
        }
        if(m_visualInput)
        {
            c.rect(0,0,kWidth,kHeight,{0,0,0,0.65f});const float x=(kWidth-560)*0.5f,y=(kHeight-160)*0.5f;
            const auto label=m_visualProperty+(m_actorAxis>=0?std::string(" / ")+"XYZ"[m_actorAxis]:"");
            c.roundRect(x,y,560,160,5,{0.18f,0.18f,0.19f,1});c.text(*m_font,label.c_str(),x+16,y+16,accent);
            c.rect(x+16,y+50,528,38,{0.28f,0.28f,0.30f,1});c.clip(x+20,y+50,520,38);drawEntryText(c,m_visualText.c_str(),x+24,y+60,text,true);c.noClip();
            c.text(*m_font,"Enter = Apply | Escape = Cancel",x+16,y+112,muted);
            c.roundRect(x+324,y+104,100,36,4,{0.19f,0.4f,0.3f,1});c.text(*m_font,"Apply",x+374,y+111,text,Align::Center);
            c.roundRect(x+434,y+104,110,36,4,{0.22f,0.31f,0.43f,1});c.text(*m_font,"Cancel",x+489,y+111,text,Align::Center);
        }
    }
    BlueprintWorkspace::ContentBounds BlueprintWorkspace::contentBounds() const
    {
        const float height=std::min(m_contentPanelHeight,std::max(174.f,kBottom-kTop-160));
        if(!m_contentFloating)
        {
            if(m_contentDockSide)
            {
                const float left=graphBaseLeft(),right=graphBaseRight();
                const float width=std::min(m_contentSideWidth,std::max(156.f,right-left-200));
                return m_contentDockSide==1?ContentBounds{left,kTop,left+width,kBottom}:ContentBounds{right-width,kTop,right,kBottom};
            }
            return m_contentDockTop?ContentBounds{graphBaseLeft(),kTop,graphBaseRight(),kTop+height}:ContentBounds{graphBaseLeft(),kBottom-height,graphBaseRight(),kBottom};
        }
        const float width=std::min(m_contentPanelWidth,kWidth-24);
        const float x=12+m_contentPanelX*std::max(0.f,kWidth-width-24);
        const float y=kTop+m_contentPanelY*std::max(0.f,kBottom-kTop-height);
        return {x,y,x+width,y+height};
    }
    size_t BlueprintWorkspace::contentColumns(const ContentBounds& bounds) const
    {return static_cast<size_t>(std::max(1.f,std::floor((bounds.right-bounds.left-16)/148.f)));}
    size_t BlueprintWorkspace::contentRows(const ContentBounds& bounds) const
    {return static_cast<size_t>(std::max(1.f,std::floor((bounds.bottom-bounds.top-58)/112.f)));}
    void BlueprintWorkspace::releaseContentPreviews()
    {
        for(auto& preview:m_contentPreviews){if(preview.world)destroy(preview.world);if(preview.ui)destroy(preview.ui);}
        m_contentPreviews.clear();m_contentPreviewRevision=static_cast<size_t>(-1);m_contentPreviewScreen.clear();
    }
    void BlueprintWorkspace::refreshContentPreviews(Services& s)
    {
        const bool sceneContent=m_visualWorkspace&&m_visualPlacement&&m_assetBrowser&&m_assetLibrary&&!m_actorEditor;
        if((!sceneContent&&(!m_contentDrawer||m_actorEditor||modalOpen()))||!s.assets||!s.host||!s.solids)
        {if(!m_contentPreviews.empty())releaseContentPreviews();return;}
        auto screen=assetScreen();
        if(screen.empty())screen=m_document.moduleForOwner(m_document.graphs[m_graph].owner);
        if(screen.empty())
        {
            const auto screens=m_document.screens();if(!screens.empty())screen=screens.front();
        }
        const auto bounds=contentBounds();const auto& assets=m_document.visualAssets();
        const size_t capacity=sceneContent?static_cast<size_t>(std::max(0.f,(kWidth-m_sceneRightWidth-m_sceneLeftWidth-8)/126)):contentColumns(bounds)*contentRows(bounds);
        const size_t first=sceneContent?m_sceneContentFirst:m_contentFirst;
        std::vector<std::string> visible;
        for(size_t i=0;i<capacity&&first+i<assets.size()&&visible.size()<(sceneContent?6u:4u);++i)
            if(assets[first+i].kind=="actor"||assets[first+i].kind=="widget")visible.push_back(assets[first+i].id);
        if(m_contentPreviewRevision==m_document.revision()&&m_contentPreviewScreen==screen&&visible.size()==m_contentPreviews.size()&&
            std::equal(visible.begin(),visible.end(),m_contentPreviews.begin(),[](const std::string& id,const ContentPreview& p){return id==p.id;}))return;
        releaseContentPreviews();m_contentPreviewRevision=m_document.revision();m_contentPreviewScreen=screen;
        const auto folder="own/"+m_document.assetRoot+"/"+screen;
        for(const auto& id:visible)
        {
            ContentPreview item;item.id=id;std::string json,why;JsonValue root;
            const auto* asset=m_document.visualAsset(id);
            if(asset&&asset->kind=="widget")
            {
                std::string theme;
                if(s.canvas&&s.audio&&s.input&&s.platform&&m_document.visualWidgetTheme(id,theme,why)&&m_document.visualWidgetPage(id,json,why))
                {
                    item.ui=create<Ui>(MemTag::UI,*s.canvas,*s.assets,*s.audio,*s.input,*s.host,*s.platform,folder.c_str());
                    if(item.ui)
                    {
                        if((!theme.empty()&&!item.ui->loadThemeSource(theme.data(),theme.size()))||
                           !item.ui->loadPage(json.data(),json.size(),item.ui->root(),nullptr,"thumbnail",true))
                        {destroy(item.ui);item.ui=nullptr;}
                        else NX_INFO("Blueprint Studio: native widget thumbnail ready: %s",id.c_str());
                    }
                }
                m_contentPreviews.push_back(std::move(item));continue;
            }
            if(m_document.visualActorSource(id,json,why)&&root.parse(json.data(),json.size(),why))
            {
                auto* entities=root.find("entities");
                if(entities&&entities->count()<=128)
                {
                    for(u32 i=0;i<entities->count();++i)
                        for(const char* field:{"behaviour","sound","camera","group","hits","onLand","cube","sphere","capsule","collider","mass","friction","bounce","gravity","drag","walker","animate"})
                            entities->at(i)->remove(field);
                    json=root.write(true);JsonTree tree;
                    if(tree.parse(json.data(),json.size()))
                    {
                        item.world=create<World>(MemTag::Scene,*s.assets,*s.host,"blueprint-thumbnail",128,0);
                        if(item.world)
                        {
                            auto& space=item.world->space();space.init(s.solids);
                            if(space.makeActor(tree.root(),folder.c_str(),{0,0,0}))
                            {
                                Vec3 lo(0,0,0),hi(0,0,0);
                                item.world->eachEntity([&](u32 entity,const World::Entity&)
                                {
                                    const auto p=space.worldPlace(entity);float radius=1;
                                    if(const auto* spatial=space.getSpatial(entity))
                                    {
                                        const auto& w=spatial->world;
                                        radius=std::max({0.25f,Vec3(w.m[0],w.m[1],w.m[2]).length(),Vec3(w.m[4],w.m[5],w.m[6]).length(),Vec3(w.m[8],w.m[9],w.m[10]).length()});
                                    }
                                    lo=Vec3(std::min(lo.x,p.x-radius),std::min(lo.y,p.y-radius),std::min(lo.z,p.z-radius));
                                    hi=Vec3(std::max(hi.x,p.x+radius),std::max(hi.y,p.y+radius),std::max(hi.z,p.z+radius));
                                });
                                const Vec3 center=(lo+hi)*0.5f;
                                const float d=std::clamp((hi-lo).length()*1.35f,2.f,10000.f);
                                space.setCamera(center+Vec3(d*0.65f,d*0.45f,d*0.65f),center,45);
                                NX_INFO("Blueprint Studio: native content preview ready: %s",id.c_str());
                            }
                            else {destroy(item.world);item.world=nullptr;}
                        }
                    }
                }
            }
            m_contentPreviews.push_back(std::move(item));
        }
    }
    bool BlueprintWorkspace::updateContentDrawer(Services& s,float x,float y,bool left,bool click)
    {
        auto bounds=contentBounds();
        if(m_contentResize)
        {
            if(left)
            {
                if(!m_contentFloating&&m_contentDockSide)
                    m_contentSideWidth=std::clamp(m_contentStartWidth+(x-m_contentResizeX)*(m_contentDockSide==1?1.f:-1.f),260.f,480.f);
                else
                {
                    if(m_contentFloating)m_contentPanelWidth=std::clamp(m_contentStartWidth+x-m_contentResizeX,460.f,1000.f);
                    const float delta=y-m_contentResizeY;
                    m_contentPanelHeight=std::clamp(m_contentStartHeight+(!m_contentFloating&&!m_contentDockTop?-delta:delta),174.f,510.f);
                }
            }
            else {m_contentResize=false;if(contentSideActive())fitGraph();}
            return true;
        }
        if(m_contentPanelDrag)
        {
            if(left)
            {
                m_contentFloating=true;
                const float width=std::min(m_contentPanelWidth,kWidth-24);
                m_contentPanelX=std::clamp((x-m_contentGrabX-12)/std::max(1.f,kWidth-width-24),0.f,1.f);
                m_contentPanelY=std::clamp((y-m_contentGrabY-kTop)/std::max(1.f,kBottom-kTop-(bounds.bottom-bounds.top)),0.f,1.f);
            }
            else
            {
                m_contentPanelDrag=false;
                if(x>=graphBaseLeft()&&x<=graphBaseRight())
                {
                    if(y>kBottom-38){m_contentFloating=false;m_contentDockTop=false;m_contentDockSide=0;}
                    else if(y<kTop+38){m_contentFloating=false;m_contentDockTop=true;m_contentDockSide=0;}
                    else if(x<graphBaseLeft()+44){m_contentFloating=false;m_contentDockSide=1;}
                    else if(x>graphBaseRight()-44){m_contentFloating=false;m_contentDockSide=2;}
                }
                if(contentSideActive())fitGraph();
                m_status=m_contentFloating?"Content panel floating. Drag its title to a graph edge to dock.":m_contentDockSide==1?"Content panel docked at left.":m_contentDockSide==2?"Content panel docked at right.":m_contentDockTop?"Content panel docked at top.":"Content panel docked at bottom.";
                NX_INFO("Blueprint Studio: %s",m_status.c_str());
            }
            return true;
        }
        if(m_contentDrag.size())
        {
            if(left)return true;
            const auto id=m_contentDrag;m_contentDrag.clear();
            if(m_contentDragRevision!=m_document.revision()||!m_document.visualAsset(id))return true;
            if(!in(x,y,bounds.left,bounds.top,bounds.right,bounds.bottom)&&in(x,y,graphAreaLeft(),graphAreaTop(),graphAreaRight(),tabTop())&&std::hypot(x-m_contentDragX,y-m_contentDragY)>8)
            {
                const auto screen=assetScreen();
                if(screen.empty())m_status="Open a screen graph before placing an actor instance.";
                else if(m_document.placeVisualActor(screen,id,"0,0,0",m_status)){rebuildPins();filterCatalogue();m_status="Linked actor added to screen. Use the placement viewport to position it.";}
            }
            else if(in(x,y,bounds.left,bounds.top,bounds.right,bounds.bottom)&&std::hypot(x-m_contentDragX,y-m_contentDragY)<8)openActorViewport(id);
            return true;
        }
        if(click&&in(x,y,kWidth-150,kBottom+2,kWidth-8,kBottom+24))
        {m_contentDrawer=!m_contentDrawer;return true;}
        if(!m_contentDrawer||!in(x,y,bounds.left,bounds.top,bounds.right,bounds.bottom))return false;
        const auto& assets=m_document.visualAssets();const size_t columns=contentColumns(bounds),rows=contentRows(bounds),capacity=columns*rows;
        if(m_contentFirst>=assets.size())m_contentFirst=0;
        if(s.input->wheel()<0&&m_contentFirst+capacity<assets.size())m_contentFirst+=columns;
        if(s.input->wheel()>0)m_contentFirst=m_contentFirst>=columns?m_contentFirst-columns:0;
        if(click)
        {
            const bool resize=m_contentFloating?in(x,y,bounds.right-14,bounds.bottom-14,bounds.right,bounds.bottom):
                m_contentDockSide==1?x>=bounds.right-5:m_contentDockSide==2?x<bounds.left+5:
                m_contentDockTop?y>=bounds.bottom-5:y<bounds.top+4;
            if(resize)
            {
                m_contentResize=true;m_contentResizeX=x;m_contentResizeY=y;
                m_contentStartWidth=bounds.right-bounds.left;m_contentStartHeight=bounds.bottom-bounds.top;return true;
            }
            const bool narrow=bounds.right-bounds.left<360;
            if(in(x,y,bounds.right-(narrow?72:110),bounds.top+3,bounds.right-8,bounds.top+28)){browseAssets(s);return true;}
            if(in(x,y,bounds.right-(narrow?142:208),bounds.top+3,bounds.right-(narrow?78:116),bounds.top+28))
            {
                m_contentFloating=!m_contentFloating;return true;
            }
            if(y<bounds.top+30)
            {
                m_contentPanelDrag=true;m_contentGrabX=std::clamp(x-bounds.left,0.f,300.f);m_contentGrabY=y-bounds.top;
                return true;
            }
            if(y>=bounds.top+37&&y<bounds.top+37+112.f*rows)
            {
                if(x<bounds.left+8)return true;
                const auto column=static_cast<size_t>((x-bounds.left-8)/148.f),row=static_cast<size_t>((y-bounds.top-37)/112.f);
                if(column>=columns||row>=rows)return true;
                const auto index=m_contentFirst+row*columns+column;
                if(index<assets.size()&&index<m_contentFirst+capacity)
                {
                    const auto& asset=assets[index];
                    if(asset.kind=="actor")
                    {m_contentDrag=asset.id;m_contentDragX=x;m_contentDragY=y;m_contentDragRevision=m_document.revision();}
                    else
                    {
                        const auto id=asset.id;const bool widget=asset.kind=="widget";
                        browseAssets(s);
                        if(m_assetBrowser)
                        {
                            m_assetLibrary=true;m_visualSelection=id;
                            if(widget)
                            {
                                m_widgetDesigner=true;m_widgetPalette=false;
                                m_widgetEvents=m_widgetNavigation=m_widgetUnbind=m_widgetDragging=m_widgetAnchors=m_widgetPreviewDrag=m_widgetTimeline=m_widgetTimelinePlay=false;
                                m_widgetTimelineTime=0;m_widgetSelection.clear();m_widgetFirst=0;
                            }
                        }
                    }
                }
            }
        }
        return true;
    }
    void BlueprintWorkspace::drawContentDrawer(Canvas& c)
    {
        c.rect(kWidth-150,kBottom+2,142,22,{0.26f,0.26f,0.28f,1});
        c.text(*m_font,m_contentDrawer?"Hide content":"Content drawer",kWidth-79,kBottom+4,text,Align::Center);
        if(!m_contentDrawer)return;
        const auto bounds=contentBounds();const float top=bounds.top,left=bounds.left,right=bounds.right;
        const float height=bounds.bottom-top;
        if(m_contentFloating)c.rect(left+5,top+5,right-left,height,{0,0,0,0.6f});
        c.rect(left,top,right-left,height,studioChrome);
        c.rect(left,top,right-left,30,{0.24f,0.24f,0.26f,1});
        const bool narrow=right-left<360;
        c.clip(left+8,top,std::max(1.f,right-left-(narrow?150:216)),30);c.text(*m_font,narrow?"CONTENT":"CONTENT / PROJECT ASSETS",left+10,top+6,text);c.noClip();
        c.rect(right-(narrow?72:110),top+3,narrow?64.f:102.f,25,{0.30f,0.30f,0.32f,1});c.text(*m_font,narrow?"Edit":"Manage",right-(narrow?40:59),top+5,text,Align::Center);
        c.rect(right-(narrow?142:208),top+3,narrow?64.f:92.f,25,{0.30f,0.30f,0.32f,1});c.text(*m_font,m_contentFloating?"Dock":"Float",right-(narrow?110:162),top+5,text,Align::Center);
        const auto& assets=m_document.visualAssets();const size_t columns=contentColumns(bounds),capacity=columns*contentRows(bounds);
        for(size_t i=0;i<capacity&&m_contentFirst+i<assets.size();++i)
        {
            const auto& asset=assets[m_contentFirst+i];const float x=left+8+148.f*static_cast<float>(i%columns),y=top+37+112.f*static_cast<float>(i/columns);
            c.rect(x,y,140,108,asset.id==m_contentDrag?Color{0.34f,0.31f,0.20f,1}:studioRaised);
            c.rect(x+5,y+5,130,62,{0.12f,0.12f,0.14f,1});
            const float cx=x+70,cy=y+35;const Color ink={0.66f,0.70f,0.76f,1};
            const auto preview=std::find_if(m_contentPreviews.begin(),m_contentPreviews.end(),[&](const ContentPreview& p){return p.id==asset.id&&(p.world||p.ui);});
            if(preview!=m_contentPreviews.end()&&preview->world)preview->world->space().draw(c,x+5,y+5,130,62);
            else if(preview!=m_contentPreviews.end()&&preview->ui)
            {
                const auto& target=m_document.target();
                const float w=static_cast<float>(target.width()),h=static_cast<float>(target.height()),aspect=target.pixelAspect();
                const float scale=std::min(130.f/(w*aspect),62.f/h);
                const float thumbWidth=w*aspect*scale,thumbHeight=h*scale,px=x+70-thumbWidth*0.5f,py=y+5+(62-thumbHeight)*0.5f;
                c.push();c.clip(px,py,thumbWidth,thumbHeight);c.translate(px,py);c.scale(scale*aspect,scale);
                preview->ui->drawDesign(c,0,0,w,h);
                c.pop();
            }
            else if(asset.kind=="actor")
            {
                c.line(cx,cy-22,cx+21,cy-11,2,ink);c.line(cx+21,cy-11,cx+21,cy+13,2,ink);c.line(cx+21,cy+13,cx,cy+24,2,ink);
                c.line(cx,cy+24,cx-21,cy+13,2,ink);c.line(cx-21,cy+13,cx-21,cy-11,2,ink);c.line(cx-21,cy-11,cx,cy-22,2,ink);
                c.line(cx-21,cy-11,cx,cy,2,ink);c.line(cx,cy,cx+21,cy-11,2,ink);c.line(cx,cy,cx,cy+24,2,ink);
            }
            else {c.rect(cx-23,cy-17,46,34,ink);c.rect(cx-20,cy-14,40,28,{0.12f,0.12f,0.14f,1});c.line(cx-15,cy-5,cx+15,cy-5,2,ink);c.line(cx-15,cy+5,cx+8,cy+5,2,ink);}
            c.clip(x+5,y+68,130,36);c.text(*m_font,asset.title.c_str(),x+8,y+69,text);c.text(*m_font,asset.kind.c_str(),x+8,y+86,muted);c.noClip();
        }
        c.clip(left+8,bounds.bottom-26,right-left-24,26);c.text(*m_font,assets.empty()?"Create a reusable asset using Manage.":"Click to edit; drag actor to graph. Scroll for more.",left+10,bounds.bottom-23,muted);c.noClip();
        if(m_contentFloating)
        {
            c.line(right-12,bounds.bottom-3,right-3,bounds.bottom-12,1,muted);
            c.line(right-7,bounds.bottom-3,right-3,bounds.bottom-7,1,muted);
            if(m_contentPanelDrag)
            {
                c.roundLine(graphBaseLeft(),kTop,graphBaseRight()-graphBaseLeft(),32,0,2,accent);
                c.roundLine(graphBaseLeft(),kBottom-32,graphBaseRight()-graphBaseLeft(),32,0,2,accent);
                c.roundLine(graphBaseLeft(),kTop+38,38,kBottom-kTop-76,0,2,accent);
                c.roundLine(graphBaseRight()-38,kTop+38,38,kBottom-kTop-76,0,2,accent);
            }
        }
        else if(m_contentDockSide)c.rect(m_contentDockSide==1?right-3:left,top,3,height,{0.36f,0.36f,0.39f,1});
        else c.rect(left,m_contentDockTop?bounds.bottom-3:top,right-left,3,{0.36f,0.36f,0.39f,1});
    }
    void BlueprintWorkspace::drawVisualLibrary(Canvas& c)
    {
        if(m_visualPlacement&&m_visualWorkspace){drawSceneWorkspace(c);return;}
        const auto* current=m_document.visualAsset(m_visualSelection);
        const bool actorClass=current&&current->kind=="actor"&&!m_visualPlacement&&!m_widgetDesigner;
        const auto layout=widgetLayout();const auto scene=sceneLayout();
        const bool wide=(m_widgetDesigner&&layout.wide)||(m_visualPlacement&&scene.wide);
        if(wide)
        {
            c.rect(-modalX(),-modalY(),kWidth,kHeight,studioCanvas);
            c.rect(-modalX(),-modalY(),kWidth,kTop,studioChrome);
        }
        else c.roundRect(260,100,760,actorClass?565.f:525.f,9,studioChrome);
        const auto button=[&](float x,float y,float w,const char* label)
        {c.roundRect(x,y,w,33,4,studioAction);c.text(*m_font,label,x+w*0.5f,y+7,text,Align::Center);};
        if(wide)
        {
            const auto title=m_visualPlacement?"SCENE PLACEMENT / "+assetScreen():"WIDGET DESIGNER / "+(current?current->title:std::string());
            c.clip(12-modalX(),5-modalY(),std::max(0.f,kWidth-350.f),30);
            c.text(*m_font,title.c_str(),12-modalX(),12-modalY(),text);c.noClip();
        }
        else c.text(*m_font,"CONTENT / PROJECT LIBRARY",280,122,accent);
        if(!wide&&(m_widgetDesigner||m_visualPlacement)){const auto info=m_document.target().label();c.clip(280,142,720,16);c.text(*m_font,info.c_str(),280,142,muted);c.noClip();}
        if(!m_widgetDesigner&&!m_visualPlacement)button(566,116,129,"New theme");
        c.push();if(wide)c.translate(layout.headerDx,layout.headerDy);
        button(704,116,146,"Media");button(860,116,140,"Close");c.pop();
        if(m_visualPlacement)
        {
            if(wide)button(420-modalX(),12-modalY(),210,"Native scene editor");
            else button(630,156,370,"Native scene editor");
        }
        if(m_widgetDesigner)drawWidgetDesigner(c);
        else
        {
        c.push();
        if(m_visualPlacement&&scene.wide)
        {
            c.translate(scene.sideDx,scene.sideDy);
            c.rect(274,150,342,kBottom-112,studioPanel);
        }
        button(280,156,159,m_visualPlacement?"Content library":"New actor");button(449,156,161,m_visualPlacement?"World outliner":"New widget");
        if(m_visualPlacement&&m_placementOutliner)
        {
            auto markers=actorMarkers(m_document,assetScreen());const auto total=markers.size();
            std::erase_if(markers,[&](const ActorMarker& item){return !outlinerMatch(item.label,item.id,item.asset,m_outlinerQuery);});
            c.roundRect(280,198,265,33,4,{0.12f,0.17f,0.22f,1});c.clip(287,198,251,33);
            c.text(*m_font,m_outlinerQuery.empty()?"Search placed actors...":m_outlinerQuery.c_str(),290,205,text);c.noClip();button(550,198,60,"Clear");
            for(size_t i=0;i<7&&m_placementFirst+i<markers.size();++i)
            {
                const auto& marker=markers[m_placementFirst+i];const float y=234+36*static_cast<float>(i);
                c.rect(280,y,330,33,marker.id==m_placementSelectedId?Color{0.28f,0.40f,0.52f,1}:studioRaised);
                c.clip(287,y,316,33);c.text(*m_font,(marker.label+" / "+marker.id).c_str(),290,y+8,text);c.noClip();
            }
            if(markers.empty())c.text(*m_font,total?"No matching actors.":"No constant linked actors.",290,246,muted);
            button(280,490,159,"Position XYZ");button(449,490,161,"Rotation XYZ");
            button(280,526,159,"Scale XYZ");button(449,526,161,"Instance name");
            c.text(*m_font,(std::to_string(markers.size())+" / "+std::to_string(total)+" placed actors").c_str(),290,568,muted);
        }
        else
        {
        const auto& assets=m_document.visualAssets();
        for(size_t i=0;i<9&&m_visualFirst+i<assets.size();++i)
        {
            const auto& a=assets[m_visualFirst+i];const float y=198+36*static_cast<float>(i);
            c.rect(280,y,330,33,a.id==m_visualSelection?studioAction:studioRaised);
            c.clip(287,y,316,33);c.text(*m_font,((a.kind=="actor"?"ACTOR  ":a.kind=="theme"?"THEME  ":a.kind=="sequence"?"SEQUENCE  ":"UI  ")+a.title).c_str(),290,y+8,text);c.noClip();
        }
        if(assets.empty())c.text(*m_font,"Create a reusable asset.",290,210,muted);
        }
        const auto* selected=m_document.visualAsset(m_visualSelection);
        if(selected&&selected->kind=="actor"&&!m_visualPlacement){button(280,548,330,"Open placement plan");button(280,584,330,"Open actor editor / viewport");}
        if(selected&&selected->kind=="widget"&&!m_visualPlacement)button(280,548,330,"Open UI Designer");
        c.pop();
        if(m_visualPlacement)drawVisualPlacement(c);
        else if(selected)
        {
            button(630,156,175,"Rename");button(815,156,185,"Remove");
            c.clip(630,195,selected->kind=="actor"?180.f:370.f,32);c.text(*m_font,(selected->id+" / "+selected->title).c_str(),630,201,accent);c.noClip();
            if(selected->kind=="actor")button(815,193,185,"Create child class");
            if(selected->kind=="sequence"){button(630,232,370,"Open Sequencer");c.text(*m_font,"Place this asset from Scenes.",630,280,muted);}
            else if(selected->kind=="theme")
            {
                button(630,232,180,m_themeStyle.c_str());button(820,232,180,themeStates[m_themeState]);
                const size_t count=m_themeMedia?sizeof(themeMediaProps)/sizeof(themeMediaProps[0]):m_themeState?themeLookCount:sizeof(themeProps)/sizeof(themeProps[0]);
                for(size_t i=0;i<count;++i)
                    button(630+123.34f*static_cast<float>(i%3),277+36*static_cast<float>(i/3),119,m_themeMedia?themeMediaProps[i]:themeProps[i]);
                c.text(*m_font,"Colours: #RRGGBB or #RRGGBBAA",630,505,muted);
                c.text(*m_font,m_themeState?"State overrides appearance only.":"Normal also controls size and layout.",630,530,muted);
                button(630,548,370,m_themeMedia?"Back to style properties":"Fonts, images and sounds");
            }
            else if(selected->kind=="widget")
            {
                c.rect(630,232,370,34,{0.07f,0.10f,0.15f,1});
                c.clip(636,232,358,34);c.text(*m_font,m_visualText.empty()?"Next widget text (optional)":m_visualText.c_str(),638,239,muted);c.noClip();
                button(630,277,180,"Add text");button(820,277,180,"Add button");
                button(630,318,180,"Add progress");button(820,318,180,"Add toggle");
                c.text(*m_font,"Page structure (not live preview)",630,363,muted);
                JsonTree tree;
                if(tree.parse(selected->source.data(),selected->source.size()))
                {
                    size_t index=0;
                    for(auto item=tree.root().first();item.exists()&&index<5;item=item.next(),++index)
                    {
                        const float row=387+28*static_cast<float>(index);
                        const char* kind=item["label"].exists()?"label":item["button"].exists()?"button":item["progress"].exists()?"progress":item["toggle"].exists()?"toggle":"widget";
                        const std::string label=std::string(kind)+"  "+item[kind].text()+"  "+item["id"].text();
                        c.rect(630,row,370,25,studioRaised);
                        c.clip(635,row,360,25);c.text(*m_font,label.c_str(),638,row+4,text);c.noClip();
                    }
                    if(tree.root().count()>5)c.text(*m_font,("+"+std::to_string(tree.root().count()-5)+" more widgets").c_str(),630,528,muted);
                }
                button(630,510,370,selected->dependencies.empty()?"Assign theme (default)":selected->dependencies.front().c_str());
                button(630,548,180,"Copy JSON");button(820,548,180,"Link to screen");
            }
            else
            {
                button(630,232,370,m_visualInspector?"Back to component hierarchy":"Edit selected component properties");
                if(m_visualInspector)
                {
                    if(m_visualPhysics)
                    {
                        button(630,277,180,"Collider");button(820,277,180,"Mass");
                        button(630,318,180,"Friction");button(820,318,180,"Bounce");
                        button(630,359,180,"Gravity");button(820,359,180,"Animation");
                        c.text(*m_font,"box:X,Y,Z or sphere:radius",630,407,muted);
                        c.text(*m_font,"capsule:radius,height or none",630,432,muted);
                        c.text(*m_font,"Blank physics values use native defaults.",630,467,muted);
                        c.text(*m_font,"Animation: model clip name (looped).",630,492,muted);
                        button(630,548,370,"Transform and model properties");
                    }
                    else
                    {
                    button(630,277,180,"Name");button(820,277,180,"Position XYZ");
                    button(630,318,180,"Rotation XYZ");button(820,318,180,"Size XYZ");
                    button(630,359,180,"Model");button(820,359,180,"Behaviour");
                    JsonTree tree;std::string resolved,why;
                    if(m_document.visualActorSource(selected->id,resolved,why)&&tree.parse(resolved.data(),resolved.size()))
                    {
                        const auto item=tree.root()["entities"][static_cast<u32>(m_visualComponent)];
                        if(!selected->dependencies.empty())button(630,400,370,"Reset selected component overrides");
                        else {c.clip(630,401,370,28);c.text(*m_font,(std::string("Component: ")+item["name"].text()).c_str(),630,404,accent);c.noClip();}
                        const auto vec=[&](const char* prop,float fallback)
                        {
                            const auto v=item[prop];std::string value;
                            for(u32 i=0;i<3;++i){if(i)value+=", ";value+=std::to_string(v.isArray()?v[i].number(fallback):v.isNumber()?(std::string(prop)=="angles"?(i==1?v.number():0.f):v.number()):fallback);}
                            return std::string(prop)+": "+value;
                        };
                        for(u32 i=0;i<3;++i)
                        {
                            const auto value=vec(i==0?"place":i==1?"angles":"size",i==2?1.f:0.f);
                            c.clip(630,435+25*static_cast<float>(i),370,25);c.text(*m_font,value.c_str(),630,437+25*static_cast<float>(i),muted);c.noClip();
                        }
                        const auto model=std::string("Model: ")+item["model"].text("(none)");
                        const auto behaviour=std::string("Behaviour: ")+item["behaviour"].text("(none)");
                        c.clip(630,490,370,20);c.text(*m_font,model.c_str(),630,490,muted);c.noClip();
                        c.clip(630,510,370,20);c.text(*m_font,behaviour.c_str(),630,510,muted);c.noClip();
                        button(630,525,370,item["camera"].exists()?(std::string("Camera FOV: ")+std::to_string(item["camera"].number())).c_str():"Camera FOV (blank = off)");
                    }
                    button(630,558,370,"Physics and animation");
                    }
                }
                else
                {
                button(630,277,180,"Box");button(820,277,180,"Sphere");
                button(630,318,180,"Capsule");button(820,318,180,"Plane");
                JsonTree tree;std::string resolved,why;
                if(m_document.visualActorSource(selected->id,resolved,why)&&tree.parse(resolved.data(),resolved.size()))
                {
                    const auto entries=tree.root()["entities"],parents=tree.root()["parents"];
                    for(size_t i=0;i<4&&i+m_visualComponentFirst<entries.count();++i)
                    {
                        const auto index=static_cast<u32>(i+m_visualComponentFirst);
                        const auto item=entries[index];const float yy=366+33*static_cast<float>(i);
                        const auto label=std::to_string(index)+"  "+item["name"].text("Component")+" / "+item["shape"].text(item["camera"].exists()?"camera":"custom")+
                            (index?"  (parent "+std::to_string(static_cast<int>(parents[index].number()))+")":"  (root)");
                        c.rect(630,yy,370,31,index==m_visualComponent?studioAction:studioRaised);
                        c.clip(635,yy,360,31);c.text(*m_font,label.c_str(),638,yy+6,text);c.noClip();
                    }
                }
                button(630,505,185,"Add child");button(820,505,180,"Add camera");
                button(630,548,180,"Class graphs");button(820,548,180,"Add to screen");
                }
            }
        }
        else c.text(*m_font,"Select a definition to edit.",630,210,muted);
        }
        const float statusY=wide?kBottom+5-modalY():actorClass?630.f:591.f;
        const float statusX=wide?12-modalX():280;
        c.clip(statusX,statusY,wide?kWidth-24:720,26);c.text(*m_font,m_status.c_str(),statusX,statusY+4,text);c.noClip();
        if(m_visualInput==16)
        {
            c.roundRect(410,257,462,365,6,{0.08f,0.12f,0.18f,1});
            c.text(*m_font,"PIXEL FONT / ASCII",440,270,accent);
            const auto glyph=std::string(1,static_cast<char>(m_glyphIndex+32));
            c.text(*m_font,("Editing '"+glyph+"'  /  "+std::to_string(m_glyphIndex+32)).c_str(),440,301,text);
            for(unsigned row=0;row<8;++row)for(unsigned col=0;col<8;++col)
            {
                const bool ink=(m_glyphRows[m_glyphIndex*8+row]&(1u<<col))!=0;
                c.rect(440+26.f*col,330+26.f*row,24,24,ink?Color{1,1,1,1}:Color{0.20f,0.24f,0.30f,1});
            }
            for(unsigned i=0;i<95;++i)
            {
                const float xx=680+22.f*(i%8),yy=302+22.f*(i/8);
                c.rect(xx,yy,20,20,i==m_glyphIndex?Color{0.26f,0.48f,0.65f,1}:Color{0.16f,0.20f,0.26f,1});
                const auto label=std::string(1,static_cast<char>(i+32));
                c.text(*m_font,label.c_str(),xx+10,yy+1,text,Align::Center);
            }
            const auto glyphButton=[&](float xx,float yy,float ww,const char* label)
            {c.roundRect(xx,yy,ww,28,4,studioAction);c.text(*m_font,label,xx+ww*0.5f,yy+4,text,Align::Center);};
            glyphButton(440,545,100,"Clear");glyphButton(546,545,102,"Reset glyph");
            glyphButton(650,580,100,"Save font");glyphButton(756,580,100,"Back");
            c.clip(440,580,204,30);c.text(*m_font,"8 x 8 | Shared asset",440,584,muted);c.noClip();
        }
        else if(m_visualInput==7&&themeColorProperty(m_visualProperty))
        {
            if(!m_rgbOpen){const auto old=themePickerColor(m_visualText);startRGB(themePickerHex(old).substr(0,6),true,old.a);}
            drawRGB(c);
        }
        else if(m_visualInput==7&&themeMediaProperty(m_visualProperty))
        {
            c.roundRect(420,265,440,277,6,{0.08f,0.12f,0.18f,1});
            c.text(*m_font,m_visualProperty.c_str(),440,275,accent);
            if(m_visualProperty=="font"){c.roundRect(650,270,190,28,4,studioAction);c.text(*m_font,"New pixel font",745,274,text,Align::Center);}
            c.clip(440,305,400,30);drawEntryText(c,m_visualText.c_str(),440,305,text,true,"Default / enter asset:, shared: or engine: path");c.noClip();
            for(size_t i=0;i<5&&m_themeMediaFirst+i<m_themeMediaFiles.size();++i)
            {
                const float y=345+30.f*static_cast<float>(i);c.rect(440,y,400,28,studioRaised);
                c.clip(446,y,388,28);c.text(*m_font,m_themeMediaFiles[m_themeMediaFirst+i].c_str(),446,y+4,text);c.noClip();
            }
            if(m_themeMediaFiles.empty())c.text(*m_font,"No matching imported media on this screen.",440,365,muted);
            c.text(*m_font,"Enter = Apply",440,503,muted);c.text(*m_font,"Escape = Cancel",440,519,muted);c.roundRect(650,505,95,32,4,{0.19f,0.4f,0.3f,1});c.text(*m_font,"Apply",697.5f,510,text,Align::Center);c.roundRect(750,505,90,32,4,{0.22f,0.31f,0.43f,1});c.text(*m_font,"Cancel",795,510,text,Align::Center);
        }
        else if(m_visualInput&&m_visualInput<17)
        {
            c.roundRect(420,286,440,130,6,{0.08f,0.12f,0.18f,1});
            c.text(*m_font,m_visualInput==1?"RENAME ASSET":m_visualInput==5?"THEME ASSET ID":m_visualInput==6?"STYLE NAME":m_visualInput>=3?m_visualProperty.c_str():"NEXT WIDGET TEXT",440,300,accent);
            c.clip(440,330,400,34);drawEntryText(c,m_visualText.c_str(),440,336,text,true,nullptr,Align::Left,396);c.noClip();
            c.text(*m_font,"Enter = Apply",440,377,muted);c.text(*m_font,"Escape = Cancel",440,393,muted);c.roundRect(650,379,95,32,4,{0.19f,0.4f,0.3f,1});c.text(*m_font,"Apply",697.5f,384,text,Align::Center);c.roundRect(750,379,90,32,4,{0.22f,0.31f,0.43f,1});c.text(*m_font,"Cancel",795,384,text,Align::Center);
        }
    }
    void BlueprintWorkspace::launchSceneEditor(Services& s)
    {
        const auto screen=assetScreen();
        if(screen.empty()||!ensureDraftAssets(s))
        {m_status="Save a named project and select its screen first.";return;}
        checkpoint(s,true);
        if(!blueprintPrepareSceneEditor(*s.platform,m_document.assetRoot,screen,m_status))return;
        s.platform->setEditorChrome(false);
        if(!s.screens->startSceneEditor(m_document.assetRoot,screen,m_status))
        {
            s.platform->setEditorChrome(true);
            s.input->setWantsPointer(true);s.input->setTyping(false);s.platform->lockMouse(false);
            return;
        }
        m_sceneReturnToPlacement=m_visualPlacement;
        m_sceneEditor=true;m_sceneExit=false;m_playing=true;
        m_sceneEscapeKey=s.input->raw().keys[static_cast<size_t>(Key::Escape)];
        m_sceneEnterKey=s.input->raw().keys[static_cast<size_t>(Key::Enter)];
        m_left=s.input->raw().mouseButtons[0];
        m_status="Scene editor: Save your scene, then Escape to return.";
        NX_INFO("Blueprint Studio: native scene editor opened: %s",screen.c_str());
    }
    void BlueprintWorkspace::stopTone(Services& s)
    {
        if(s.audio&&m_toneVoice)s.audio->stop(m_toneVoice,0.02f);
        m_toneVoice={};
    }
    void BlueprintWorkspace::refreshTone()
    {
        const bool ok=m_clipSource.empty()?blueprintToneWave(m_tone,m_toneWav,m_status):
            blueprintEditAudioClip(m_audioClip,m_clipEdit,m_tone,m_toneWav,m_status);
        if(!ok)m_toneWav.clear();
    }
    void BlueprintWorkspace::updateTone(Services& s,float x,float y,bool click)
    {
        m_toneVoices=s.audio?s.audio->voicesInUse():0;
        if(!click)return;
        if(in(x,y,860,116,1000,150)){stopTone(s);m_audioEditor=false;m_status="Audio editor closed.";return;}
        if(m_clipSource.empty()&&in(x,y,280,570,1000,598))
        {
            const auto index=static_cast<unsigned>((x-280)/90);
            if(blueprintSfxPreset(index,m_tone))
            {
                stopTone(s);m_toneRight=false;m_toneEffects=false;refreshTone();
                if(!m_toneWav.empty())m_status=std::string("SFX: ")+blueprintSfxNames[index]+" / edit, preview or save.";
            }
            return;
        }
        if(in(x,y,550,116,650,150)){m_toneEffects=false;return;}
        if(in(x,y,650,116,750,150)){m_toneEffects=true;return;}
        if(in(x,y,750,116,850,150))
        {
            std::string relative;
            const bool saved=m_clipSource.empty()?blueprintSaveTonePreset(*s.platform,m_document.assetRoot,assetScreen(),m_tone,relative,m_status):
                blueprintSaveClipPreset(*s.platform,m_document.assetRoot,assetScreen(),m_clipSource,m_audioClip,m_clipEdit,m_tone,relative,m_status);
            if(saved&&
                blueprintListAssets(*s.platform,m_document.assetRoot,assetScreen(),m_assetFiles,m_status))
                m_status="Saved editable preset:"+relative;
            return;
        }
        bool changed=false;
        if(m_clipSource.empty()&&!m_toneEffects&&in(x,y,635,388,1000,410))
        {
            BlueprintDocument graph;const bool stream=x>=815;
            if(!blueprintAudioGraph(m_tone,stream,graph,m_status))return;
            std::string bytes;if(!graph.serialize(bytes,m_status))return;
            for(unsigned i=1;i<=10000;++i)
            {
                const auto file=std::string(stream?"audio-stream-":"audio-synthesis-")+std::to_string(i)+".bp.json";
                if(s.platform->fileTime(("own/"+file).c_str()))continue;
                if(writeVerified(s,"own/"+file,bytes))m_status="Saved "+file+"; open it via Open. Effects are separate graph nodes.";
                return;
            }
            m_status="No unused audio graph filename.";return;
        }
        if(m_clipSource.empty()&&!m_toneEffects&&in(x,y,280,388,445,410))
        {m_tone.independentStereo=!m_tone.independentStereo;m_tone.channels=2;m_toneRight=false;changed=true;}
        if(m_clipSource.empty()&&!m_toneEffects&&m_tone.independentStereo&&in(x,y,455,388,625,410))
        {m_toneRight=!m_toneRight;return;}
        if(in(x,y,830,497,1000,525)){m_tone.channels=m_tone.channels==1?2:1;changed=true;}
        if(m_toneEffects)
        {
            unsigned i=0;
            for(const auto& f:blueprintEffectControls)
            {
                const float xx=280.f+360.f*(i%2),yy=157.f+25.f*(i/2);
                if(in(x,y,xx+150,yy,xx+344,yy+24))
                {
                    m_tone.effects.*f.field=f.lo+(f.hi-f.lo)*std::clamp((x-xx-150)/194.f,0.f,1.f);
                    changed=true;
                }
                ++i;
            }
            if(in(x,y,430,382,624,407)){m_tone.tail=2*std::clamp((x-430)/194.f,0.f,1.f);changed=true;}
            if(in(x,y,640,382,1000,407)){m_tone.effects=BusEffectSettings{};changed=true;}
        }
        else
        {
        if(!m_clipSource.empty())
        {
            if(in(x,y,280,158,455,190)){m_clipEdit.reverse=!m_clipEdit.reverse;changed=true;}
            if(in(x,y,460,158,635,190)){m_clipEdit.normalize=!m_clipEdit.normalize;changed=true;}
            if(in(x,y,640,158,1000,190)){m_clipEdit=BlueprintClipEdit{};changed=true;}
            struct ClipControl{float* value;float lo,hi;};
            const ClipControl controls[]={{&m_clipEdit.start,0,0.99f},{&m_clipEdit.end,0.01f,1},
                {&m_clipEdit.gain,0,2},{&m_clipEdit.fadeIn,0,1},{&m_clipEdit.fadeOut,0,1}};
            for(unsigned i=0;i<5;++i)
            {
                const float xx=280.f+360.f*(i%2),yy=240.f+36.f*(i/2);
                if(in(x,y,xx+150,yy,xx+344,yy+30))
                {
                    *controls[i].value=controls[i].lo+(controls[i].hi-controls[i].lo)*std::clamp((x-xx-150)/194.f,0.f,1.f);
                    if(i==0)m_clipEdit.start=std::min(m_clipEdit.start,m_clipEdit.end-0.01f);
                    if(i==1)m_clipEdit.end=std::max(m_clipEdit.end,m_clipEdit.start+0.01f);
                    changed=true;
                }
            }
        }
        else if(in(x,y,280,158,1000,190))
        {
            const auto index=static_cast<unsigned>((x-280)/144);
            if(index<5){(m_toneRight&&m_tone.independentStereo?m_tone.rightWave:m_tone.wave)=index;changed=true;}
        }
        if(in(x,y,280,197,1000,229))
        {
            constexpr unsigned rates[]={11025,22050,44100,48000};
            const auto index=static_cast<unsigned>((x-280)/180);
            if(index<4){m_tone.rate=rates[index];changed=true;}
        }
        struct Control {float* value;float lo,hi;};
        const bool right=m_toneRight&&m_tone.independentStereo;
        const Control controls[]={{right?&m_tone.rightFrequency:&m_tone.frequency,20,4000},{right?&m_tone.rightEndFrequency:&m_tone.endFrequency,20,4000},
            {&m_tone.seconds,0.05f,4},{right?&m_tone.rightAmplitude:&m_tone.amplitude,0,1},{right?&m_tone.rightAttack:&m_tone.attack,0,0.33f},
            {right?&m_tone.rightDecay:&m_tone.decay,0,0.33f},{right?&m_tone.rightSustain:&m_tone.sustain,0,1},{right?&m_tone.rightRelease:&m_tone.release,0,0.33f}};
        if(m_clipSource.empty())for(unsigned i=0;i<8;++i)
        {
            const float xx=280.f+360.f*(i%2),yy=240.f+36.f*(i/2);
            if(in(x,y,xx+150,yy,xx+344,yy+30))
            {
                const float fraction=std::clamp((x-xx-150)/194.f,0.f,1.f);
                *controls[i].value=controls[i].lo+(controls[i].hi-controls[i].lo)*fraction;
                changed=true;
            }
        }
        }
        if(changed){stopTone(s);refreshTone();if(!m_toneWav.empty())m_status="Tone updated. Preview or save to the project.";return;}
        if(in(x,y,280,530,445,565))
        {
            stopTone(s);
            if(!s.audio||m_toneWav.empty()){m_status="Audio preview unavailable.";return;}
            if(s.audio->voicesInUse()>=Audio::kVoices){m_status="All Redux voices are in use.";return;}
            auto* sound=loadSound(reinterpret_cast<const u8*>(m_toneWav.data()),m_toneWav.size());
            if(!sound){m_status="Redux could not decode the generated WAV.";return;}
            PlayOptions options;options.volume=0.6f;options.priority=0;
            m_toneVoice=s.audio->playOwn(*sound,sound,[](void* owner){freeSound(static_cast<SoundData*>(owner));},options);
            if(!m_toneVoice){freeSound(sound);m_status="No preview voice available.";}
            else m_status="Previewing through Redux audio.";
        }
        else if(in(x,y,455,530,600,565)){stopTone(s);m_status="Preview stopped.";}
        else if(in(x,y,610,530,825,565))
        {
            std::string relative;
            const bool saved=m_clipSource.empty()?blueprintSaveTone(*s.platform,m_document.assetRoot,assetScreen(),m_tone,relative,m_status):
                blueprintSaveEditedAudio(*s.platform,m_document.assetRoot,assetScreen(),m_audioClip,m_clipEdit,m_tone,relative,m_status);
            if(saved&&blueprintListAssets(*s.platform,m_document.assetRoot,assetScreen(),m_assetFiles,m_status))
                m_status="Saved asset:"+relative;
        }
        else if(in(x,y,835,530,1000,565))
        {stopTone(s);m_tone=BlueprintTone{};m_clipEdit=BlueprintClipEdit{};if(!m_clipSource.empty())m_tone.channels=m_audioClip.channels;refreshTone();m_status="Audio settings reset.";}
    }
    void BlueprintWorkspace::drawTone(Canvas& c)
    {
        const Color selected=studioAction,normal=studioRaised;
        const auto button=[&](float x,float y,float width,float height,const char* name,bool active)
        {
            c.roundRect(x,y,width,height,4,active?selected:normal);
            c.text(*m_font,name,x+width/2,y+6,text,Align::Center);
        };
        c.roundRect(260,100,760,525,9,studioChrome);
        c.text(*m_font,m_clipSource.empty()?"AUDIO SYNTHESIS":"AUDIO CLIP EDITOR",280,122,accent);
        button(550,116,96,34,m_clipSource.empty()?"Synth":"Clip",!m_toneEffects);button(650,116,96,34,"Effects",m_toneEffects);
        button(750,116,100,34,"Preset +",false);
        button(860,116,140,34,"Back",false);
        if(m_toneEffects)
        {
            unsigned i=0;
            for(const auto& f:blueprintEffectControls)
            {
                const float value=m_tone.effects.*f.field,x=280.f+360.f*(i%2),y=157.f+25.f*(i/2);
                char label[64];std::snprintf(label,sizeof(label),"%s %.2f",f.name,static_cast<double>(value));
                c.clip(x,y,148,24);c.text(*m_font,label,x,y+2,text);c.noClip();
                c.rect(x+150,y+8,194,7,normal);
                c.rect(x+150,y+8,194*(value-f.lo)/(f.hi-f.lo),7,accent);++i;
            }
            char tail[64];std::snprintf(tail,sizeof(tail),"Tail %.2f s",static_cast<double>(m_tone.tail));
            c.text(*m_font,tail,280,385,text);c.rect(430,390,194,7,normal);
            c.rect(430,390,97*m_tone.tail,7,accent);button(640,382,360,25,"Clear effects",false);
        }
        else
        {
        if(m_clipSource.empty())
        {
            const char* waves[]={"Sine","Triangle","Saw","Square","Noise"};
            for(unsigned i=0;i<5;++i)button(280.f+i*144,158,138,32,waves[i],(m_toneRight&&m_tone.independentStereo?m_tone.rightWave:m_tone.wave)==i);
        }
        else
        {
            button(280,158,175,32,"Reverse",m_clipEdit.reverse);
            button(460,158,175,32,"Normalize",m_clipEdit.normalize);
            button(640,158,360,32,"Reset clip edits",false);
        }
        const unsigned rates[]={11025,22050,44100,48000};
        for(unsigned i=0;i<4;++i)
            button(280.f+i*180,197,174,32,(std::to_string(rates[i])+" Hz").c_str(),m_tone.rate==rates[i]);
        struct Item{const char* name;float value,lo,hi;};
        const bool right=m_toneRight&&m_tone.independentStereo;
        const Item items[]={{"Start Hz",right?m_tone.rightFrequency:m_tone.frequency,20,4000},{"End Hz",right?m_tone.rightEndFrequency:m_tone.endFrequency,20,4000},
            {"Seconds",m_tone.seconds,0.05f,4},{"Gain",right?m_tone.rightAmplitude:m_tone.amplitude,0,1},
            {"Attack",right?m_tone.rightAttack:m_tone.attack,0,0.33f},{"Decay",right?m_tone.rightDecay:m_tone.decay,0,0.33f},
            {"Sustain",right?m_tone.rightSustain:m_tone.sustain,0,1},{"Release",right?m_tone.rightRelease:m_tone.release,0,0.33f}};
        if(m_clipSource.empty())for(unsigned i=0;i<8;++i)
        {
            const auto& item=items[i];const float x=280.f+360.f*(i%2),y=240.f+36.f*(i/2);
            char label[64];std::snprintf(label,sizeof(label),"%s %.2f",item.name,static_cast<double>(item.value));
            c.text(*m_font,label,x,y+6,text);
            c.rect(x+150,y+10,194,8,normal);
            c.rect(x+150,y+10,194*(item.value-item.lo)/(item.hi-item.lo),8,accent);
        }
        if(!m_clipSource.empty())
        {
            const Item edits[]={{"Start",m_clipEdit.start,0,0.99f},{"End",m_clipEdit.end,0.01f,1},
                {"Gain",m_clipEdit.gain,0,2},{"Fade in",m_clipEdit.fadeIn,0,1},{"Fade out",m_clipEdit.fadeOut,0,1}};
            for(unsigned i=0;i<5;++i)
            {
                const auto& item=edits[i];const float x=280.f+360.f*(i%2),y=240.f+36.f*(i/2);
                char label[64];std::snprintf(label,sizeof(label),"%s %.2f",item.name,static_cast<double>(item.value));
                c.text(*m_font,label,x,y+6,text);c.rect(x+150,y+10,194,8,normal);
                c.rect(x+150,y+10,194*(item.value-item.lo)/(item.hi-item.lo),8,accent);
            }
            c.clip(280,350,720,32);c.text(*m_font,("Source: "+m_clipSource).c_str(),280,356,muted);c.noClip();
        }
        }
        if(m_clipSource.empty()&&!m_toneEffects)
        {
            button(280,388,165,22,m_tone.independentStereo?"Dual oscillator":"Linked stereo",m_tone.independentStereo);
            if(m_tone.independentStereo)button(455,388,170,22,m_toneRight?"Editing right":"Editing left",true);
            button(635,388,175,22,"Sample graph",false);button(815,388,185,22,"Stream graph",false);
        }
        const float waveTop=m_toneEffects||m_clipSource.empty()?414.f:388.f;
        const float middle=(waveTop+492)*0.5f,half=(492-waveTop)*0.5f-4;
        studioButton(c,280,waveTop,720,492-waveTop,studioCanvas);
        c.line(280,middle,1000,middle,1,muted);
        const size_t frames=m_toneWav.size()>44?(m_toneWav.size()-44)/(2*m_tone.channels):0;
        const auto sample=[&](size_t i)
        {
            const unsigned v=static_cast<unsigned char>(m_toneWav[44+2*i])|
                (static_cast<unsigned>(static_cast<unsigned char>(m_toneWav[45+2*i]))<<8);
            return static_cast<float>(v>=32768?static_cast<int>(v)-65536:static_cast<int>(v))/32768.f;
        };
        if(frames)for(size_t i=0;i<360;++i)
        {
            const size_t begin=i*frames/360,end=std::min(frames,std::max(begin+1,(i+1)*frames/360));
            float lo=1,hi=-1;
            for(size_t j=begin;j<end;++j)for(unsigned ch=0;ch<m_tone.channels;++ch)
            {const float v=sample(j*m_tone.channels+ch);lo=std::min(lo,v);hi=std::max(hi,v);}
            const float x=281.f+2.f*static_cast<float>(i);
            c.line(x,middle-hi*half,x,middle-lo*half,1,accent);
        }
        const auto budget="Xbox: "+std::to_string((frames*2*m_tone.channels+1023)/1024)+" KiB / 6144 KiB cache | "+
            std::to_string(m_toneVoices)+"/32 desktop voices";
        c.clip(280,497,545,28);c.text(*m_font,budget.c_str(),280,501,muted);c.noClip();
        button(830,497,170,28,m_tone.channels==1?"Mono / toggle":"Stereo / toggle",true);
        button(280,530,165,35,"Preview",true);button(455,530,145,35,"Stop",false);
        button(610,530,215,35,"Save WAV asset",true);button(835,530,165,35,"Reset",false);
        if(m_clipSource.empty())
        {
            for(unsigned i=0;i<sizeof(blueprintSfxNames)/sizeof(blueprintSfxNames[0]);++i)
                button(280+90.f*i,570,86,27,blueprintSfxNames[i],false);
            c.clip(280,600,720,22);c.text(*m_font,m_status.c_str(),280,602,text);c.noClip();
        }
        else {c.clip(280,575,720,42);c.text(*m_font,m_status.c_str(),280,580,text);c.noClip();}
    }
    void BlueprintWorkspace::importAsset(Services& s,const std::string& file)
    {
        const auto screen=assetScreen();
        if(screen.empty()||!ensureDraftAssets(s))
        {m_status="Save as a named project and select a screen before importing assets.";return;}
        if(!blueprintImportAsset(*s.platform,m_document.assetRoot,screen,file,m_status,m_sharedMedia))return;
        const bool listed=m_sharedMedia?blueprintListSharedAssets(*s.platform,m_document.assetRoot,m_assetFiles,m_status):
            blueprintListAssets(*s.platform,m_document.assetRoot,screen,m_assetFiles,m_status);
        if(!listed)return;
        m_status=std::string("Imported ")+(m_sharedMedia?"shared:":"asset:")+blueprintAssetImportPath(file);
    }
    bool BlueprintWorkspace::ensureDraftAssets(Services& s)
    {
        if(!m_document.assetRoot.empty())return true;
        std::string root;if(!blueprintCreateAssetRoot(*s.platform,root,m_status))return false;
        m_document.assetRoot=root;m_document.markRecovered();checkpoint(s,true);return true;
    }
    bool BlueprintWorkspace::preserveBeforeSwitch(Services& s)
    {
        if(!m_document.dirty())return true;
        if(!m_filePath.empty()&&saveCurrent(s))return true;
        // Never discard an unnamed or externally changed project when switching.
        std::string bytes;if(!m_document.serialize(bytes,m_status))return false;
        static unsigned sequence=0;for(unsigned i=0;i<100;++i)
        {
            const auto file="own/blueprint-recovery-conflict-"+std::to_string(static_cast<long long>(std::time(nullptr)))+"-"+std::to_string(++sequence)+".bak";
            if(!s.platform->fileTime(file.c_str()))
            {
                if(!writeVerified(s,file,bytes)){m_notice=m_status;return false;}
                m_notice="Previous unsaved work was preserved. Reopen the recovery archive from Projects: "+file.substr(4);return true;
            }
        }
        m_status="Could not preserve current draft. Project remains open.";m_notice=m_status;return false;
    }
    bool BlueprintWorkspace::saveNamed(Services& s,const std::string& name)
    {
        std::string file;
        if(!blueprintManagedName(name,file))
        {m_status="Use 1-64 letters, numbers, spaces, underscores or hyphens.";return false;}
        const std::string path="own/"+file;
        if(path==m_filePath)return saveCurrent(s,true);
        if(s.platform->fileTime(path.c_str()))
        {m_status="Name already exists. Choose a different name.";return false;}
        // Title is file metadata, not a graph edit. Restore it if writing fails.
        const std::string old=m_document.name,oldRoot=m_document.assetRoot;
        std::string newRoot;
        if(!blueprintCreateAssetRoot(*s.platform,newRoot,m_status))return false;
        for(const auto& screen:m_document.screens())
            if(!blueprintCopyAssets(*s.platform,oldRoot,newRoot,screen,m_status))return false;
        if(!blueprintCopySharedAssets(*s.platform,oldRoot,newRoot,m_status))return false;
        m_document.name=name;m_document.assetRoot=newRoot;
        std::string bytes;
        if(!m_document.serialize(bytes,m_status)||!writeVerified(s,path,bytes))
        {m_document.name=old;m_document.assetRoot=oldRoot;return false;}
        m_filePath=path;m_fileBaseline=std::move(bytes);
        m_document.markSaved();checkpoint(s,true);
        m_bookmarkBaseline.clear();m_bookmarkProtected=false;
        m_status="Saved "+file;
        if(!saveGraphBookmarks(s))m_status+=" | Bookmarks not written; existing file protected or write failed.";
        return true;
    }
    void BlueprintWorkspace::beginSaveDialog(Services& s,bool copy)
    {
        m_saveVisualReturn=false;
        if(visualTabOpen())
        {
            rememberVisualTab();const auto found=std::find_if(m_visualTabs.begin(),m_visualTabs.end(),[&](const VisualTab& tab){return tab.widget==m_activeVisualTab.first&&tab.id==m_activeVisualTab.second;});
            if(found!=m_visualTabs.end()){m_saveReturnTab=*found;m_saveVisualReturn=true;}
            leaveVisualTab();
        }
        if(m_actorEditor)leaveActorViewport(false);
        m_edit=copy||m_document.name=="Untitled"?"":m_document.name;m_focus=5;s.input->setTyping(true);m_status=copy?"Type a new project name to save a copy.":"Type a new Blueprint name and press Enter.";
    }
    void BlueprintWorkspace::restoreSaveOrigin()
    {
        if(m_saveVisualReturn){m_saveVisualReturn=false;openVisualTab(m_saveReturnTab);}
    }
    bool BlueprintWorkspace::saveCurrent(Services& s,bool force)
    {
        if(m_filePath.empty())
        {
            beginSaveDialog(s,false);return false;
        }
        FileData current;
        if(!s.platform->readFile(m_filePath.c_str(),current,MemTag::General)||
            current.size!=m_fileBaseline.size()||std::memcmp(current.data,m_fileBaseline.data(),current.size)!=0)
        {
            m_status="File changed outside Studio. Use Projects > Save copy to preserve both versions.";m_notice=m_status;
            NX_WARN("Blueprint Studio: %s",m_status.c_str());return false;
        }
        if(!force&&!m_document.dirty()){m_status="Already saved.";if(!saveGraphBookmarks(s))m_status+=" | Bookmark file not saved.";return true;}
        std::string bytes;
        if(!m_document.serialize(bytes,m_status)||!writeVerified(s,m_filePath,bytes)){m_notice=m_status;return false;}
        m_fileBaseline=std::move(bytes);m_document.markSaved();checkpoint(s,true);
        m_status="Saved "+m_document.name;
        if(!saveGraphBookmarks(s))m_status+=" | Bookmark file not saved.";
        return true;
    }

    void BlueprintWorkspace::focusDiagnostic(BlueprintLocation location)
    {
        m_diagnostic={};
        if(location.graph>=m_document.graphs.size()||location.node>=m_document.graphs[location.graph].nodes.size())return;
        selectGraph(location.graph);m_selection=location.node;m_diagnostic=location;
        const auto& n=m_document.graphs[m_graph].nodes[m_selection];
        m_zoom=1;m_x=(kRight-kLeft-m_rows[m_selection].width)*0.5f-n.x;
        m_y=(kBottom-kTop-m_rows[m_selection].height)*0.5f-n.y;
    }

    void BlueprintWorkspace::focusPreviewError(const std::string& error)
    {
        BlueprintLocation location;
        for(const auto& screen:m_previewOutputs)
        {
            const size_t line=blueprintErrorLine(error,screen.id+"/main.as");
            if(line){location=blueprintSourceLocation(screen.map,line);focusDiagnostic(location);break;}
        }
        appendOutput("Preview",error,true,location);
    }

    void BlueprintWorkspace::appendOutput(const std::string& source,const std::string& message,bool error,BlueprintLocation location)
    {
        if(message.empty())return;
        if(m_outputEntries.size()>=256)m_outputEntries.erase(m_outputEntries.begin());
        m_outputEntries.push_back({source,message.substr(0,16384),error,m_document.revision(),location});
        m_outputSelected=m_outputEntries.size()-1;
    }
    std::vector<size_t> BlueprintWorkspace::outputRows() const
    {
        const auto lower=[](std::string value){for(char& ch:value)ch=static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));return value;};
        const auto query=lower(m_outputQuery);
        std::vector<size_t> rows;
        const auto& entries=m_outputDiff?m_diffEntries:m_outputEntries;
        for(size_t i=entries.size();i>0;--i)
        {
            const auto& entry=entries[i-1];
            if(m_outputErrors&&!entry.error)continue;
            if(query.empty()||lower(entry.source+" "+entry.message).find(query)!=std::string::npos)rows.push_back(i-1);
        }
        return rows;
    }
    void BlueprintWorkspace::openOutput(Services& s)
    {
        m_outputDiff=false;m_outputOpen=true;m_outputFirst=0;m_outputQuery.clear();m_outputErrors=false;
        s.input->setTyping(true);
    }
    void BlueprintWorkspace::openDiff(Services& s)
    {
        if(m_fileBaseline.empty()){m_status="Save the project before comparing changes.";return;}
        BlueprintDocument saved;std::string before,after,error;StudioDiff diff;
        if(!saved.load(m_fileBaseline.data(),m_fileBaseline.size(),error)||!saved.serialize(before,error)||
            !m_document.serialize(after,error)||!compareStudioSnapshots(before,after,diff))
        {m_status="Could not compare project snapshots: "+error;return;}
        m_diffEntries.clear();m_diffOmitted=diff.omitted;
        for(const auto& row:diff.rows)
        {
            BlueprintLocation location;location.graph=row.graph;location.node=row.node;
            if(location.graph<m_document.graphs.size()&&location.node>=m_document.graphs[location.graph].nodes.size()&&!m_document.graphs[location.graph].nodes.empty())location.node=0;
            m_diffEntries.push_back({row.path,"Saved: "+row.before+"\nCurrent: "+row.after,!row.layout,m_document.revision(),location});
        }
        m_outputDiff=true;m_outputOpen=true;m_outputFirst=0;m_outputQuery.clear();m_outputErrors=false;m_outputSelected=static_cast<size_t>(-1);
        s.input->setTyping(true);
    }
    void BlueprintWorkspace::closeOutput(Input& input)
    {m_outputOpen=false;m_outputDiff=false;m_diffEntries.clear();input.setTyping(false);}
    bool BlueprintWorkspace::updateOutput(Services& s,float x,float y,bool click)
    {
        if(!m_outputOpen)return false;
        auto& input=*s.input;
        const float left=(kWidth-960)*.5f,top=(kHeight-500)*.5f;
        if(click&&in(x,y,left+900,top+8,left+950,top+38)){closeOutput(input);return true;}
        if(click&&in(x,y,left+720,top+46,left+832,top+76)){m_outputErrors=!m_outputErrors;m_outputFirst=0;m_outputSelected=static_cast<size_t>(-1);return true;}
        if(click&&in(x,y,left+838,top+46,left+950,top+76)){if(m_outputDiff)openDiff(s);else{m_outputEntries.clear();m_outputFirst=0;m_outputSelected=static_cast<size_t>(-1);}return true;}
        for(u32 i=0;i<input.typedCount();++i)
        {
            const auto ch=input.typed(i);
            if(ch==8&&!m_outputQuery.empty()){size_t at=m_outputQuery.size()-1;while(at&&(static_cast<unsigned char>(m_outputQuery[at])&0xc0)==0x80)--at;m_outputQuery.resize(at);}
            else if(ch>=32)appendCharacter(m_outputQuery,ch,128);
            else continue;
            m_outputFirst=0;m_outputSelected=static_cast<size_t>(-1);
        }
        const auto rows=outputRows();
        const size_t maxFirst=rows.size()>7?rows.size()-7:0;
        m_outputFirst=std::min(m_outputFirst,maxFirst);
        if(input.wheel()<0&&m_outputFirst<maxFirst)++m_outputFirst;
        else if(input.wheel()>0&&m_outputFirst)--m_outputFirst;
        if(click&&in(x,y,left+10,top+86,left+950,top+324))
        {
            const auto at=m_outputFirst+static_cast<size_t>((y-top-86)/34.f);
            if(at<rows.size())m_outputSelected=rows[at];
        }
        const auto& entries=m_outputDiff?m_diffEntries:m_outputEntries;
        if(click&&in(x,y,left+786,top+454,left+950,top+488)&&m_outputSelected<entries.size())
        {
            const auto entry=entries[m_outputSelected];
            if(entry.revision==m_document.revision()&&entry.location.graph<m_document.graphs.size()&&entry.location.node<m_document.graphs[entry.location.graph].nodes.size())
            {const bool diff=m_outputDiff;closeOutput(input);focusDiagnostic(entry.location);if(diff)m_diagnostic={};m_status=diff?"Opened changed graph.":"Opened diagnostic source.";}
        }
        return true;
    }
    void BlueprintWorkspace::drawOutput(Canvas& c)
    {
        if(!m_outputOpen)return;
        const float x=(kWidth-960)*.5f,y=(kHeight-500)*.5f;
        c.rect(0,0,kWidth,kHeight,{0,0,0,0.60f});c.roundRect(x,y,960,500,7,studioChrome);
        c.text(*m_font,m_outputDiff?"BLUEPRINT DIFF / LAST SAVED VS CURRENT":"OUTPUT LOG / COMPILER DIAGNOSTICS",x+14,y+12,accent);
        studioButton(c,x+900,y+8,50,30,studioRaised);c.text(*m_font,"X",x+925,y+13,text,Align::Center);
        studioButton(c,x+10,y+46,704,30,studioField,accent);
        c.clip(x+14,y+46,696,30);drawEntryText(c,m_outputQuery.c_str(),x+18,y+51,text,true,m_outputDiff?"Filter graph, node, connection or property...":"Filter compiler, validation, preview and export...",Align::Left,684);c.noClip();
        studioButton(c,x+720,y+46,112,30,m_outputErrors?studioSelected:studioRaised);c.text(*m_font,m_outputDiff?(m_outputErrors?"No layout":"All changes"):(m_outputErrors?"Errors only":"All messages"),x+776,y+51,text,Align::Center);
        studioButton(c,x+838,y+46,112,30,studioRaised);c.text(*m_font,m_outputDiff?"Refresh":"Clear log",x+894,y+51,text,Align::Center);
        const auto rows=outputRows();
        const auto& entries=m_outputDiff?m_diffEntries:m_outputEntries;
        for(size_t i=0;i<7&&m_outputFirst+i<rows.size();++i)
        {
            const auto at=rows[m_outputFirst+i];const auto& entry=entries[at];const float yy=y+86+34.f*static_cast<float>(i);
            c.rect(x+10,yy,940,32,at==m_outputSelected?studioSelected:studioPanel);
            const std::string label=m_outputDiff?std::string(entry.error?"CHANGE  ":"LAYOUT  ")+entry.source:std::string(entry.error?"ERROR  ":"INFO  ")+entry.source+" / "+entry.message;
            c.clip(x+16,yy,928,32);c.text(*m_font,label.c_str(),x+18,yy+7,entry.error&&!m_outputDiff?Color{0.95f,0.45f,0.48f,1}:text);c.noClip();
        }
        if(rows.empty())c.text(*m_font,m_outputDiff?"No matching saved-project changes.":"No matching log entries.",x+18,y+100,muted);
        bool navigable=false;
        if(m_outputSelected<entries.size())
        {
            const auto& entry=entries[m_outputSelected];
            navigable=entry.revision==m_document.revision()&&entry.location.graph<m_document.graphs.size()&&entry.location.node<m_document.graphs[entry.location.graph].nodes.size();
            c.rect(x+10,y+332,940,112,studioPanel);
            c.clip(x+18,y+338,924,102);c.paragraph(*m_font,entry.message.c_str(),x+18,y+338,924,text);c.noClip();
        }
        c.text(*m_font,(std::to_string(rows.size())+(m_outputDiff?" changes | omitted: "+std::to_string(m_diffOmitted):" messages | Source links require unchanged document revision")).c_str(),x+16,y+461,muted);
        studioButton(c,x+786,y+454,164,34,studioRaised,navigable?accent:studioBorder);c.text(*m_font,m_outputDiff?"Open graph":"Go to source",x+868,y+461,navigable?text:muted,Align::Center);
    }
    bool BlueprintWorkspace::compileOnly(Services& s)
    {
        BlueprintLocation location;m_diagnostic={};
        std::vector<BlueprintScreenOutput> outputs;
        m_compileRevision=m_document.revision();m_compileSucceeded=false;
        if(!compileBlueprintProject(m_document,outputs,m_status,&location))
        {focusDiagnostic(location);appendOutput("Compile",m_status,true,location);openOutput(s);return false;}
        if(!validateProject(s,outputs)){openOutput(s);return false;}
        m_compileSucceeded=true;m_status="Compiled and validated. No export or playtest started.";
        appendOutput("Compile",m_status,false);return true;
    }
    bool BlueprintWorkspace::validateProject(Services& s,const std::vector<BlueprintScreenOutput>& screens)
    {
        for(const auto& screen:screens)
        {
            std::string error;
            const bool valid=s.screens->validateBlueprintSource(screen.source,error);
            if(!valid)
            {
                m_status=screen.id+": "+error;
                const auto location=blueprintSourceLocation(screen.map,blueprintErrorLine(m_status,"blueprint.as"));
                focusDiagnostic(location);appendOutput("Validation",m_status,true,location);
            }
            if(!valid)return false;
        }
        return true;
    }

    // Explicit integrity pass: source media readability and direct known local
    // asset references, not a residency estimate or a promise of Xbox fit.
    bool BlueprintWorkspace::auditTargetAssets(Services& s,std::string& summary)
    {
        auto& platform=*s.platform;
        u64 bytes=0;size_t count=0,missing=0,dynamic=0;
        std::string firstMissing,error;
        const auto& root=m_document.assetRoot;
        const auto readAssets=[&](const std::string& base,const std::vector<std::string>& files)->bool
        {
            for(const auto& file:files)
            {
                FileData data;
                if(!platform.readFile((base+file).c_str(),data,MemTag::General))
                {summary="Unreadable project asset: "+file;return false;}
                bytes+=data.size;++count;
            }
            return true;
        };
        for(const auto& screen:m_document.screens())
        {
            std::vector<std::string> files;
            if(!blueprintListAssets(platform,root,screen,files,error)){summary=error;return false;}
            const auto base="own/"+root+"/"+screen+"/asset/";
            if(!readAssets(base,files))return false;
        }
        if(!root.empty())
        {
            std::vector<std::string> shared;
            if(!blueprintListSharedAssets(platform,root,shared,error)){summary=error;return false;}
            if(!readAssets("own/"+root+"/_global/",shared))return false;
        }
        for(const auto& graph:m_document.graphs)
        {
            // Behaviour graphs can run in multiple screens. Their scope and
            // dynamically computed paths need runtime dependency analysis.
            if(graph.owner.rfind("behaviour:",0)==0)continue;
            for(size_t n=0;n<graph.nodes.size();++n)
            {
                const auto& node=graph.nodes[n];
                const auto& kind=node.kind;
                const bool known=kind=="api:Assets:Assets::texture:string"||kind=="api:Assets:Assets::model:string"||
                    kind=="api:Assets:Assets::sound:string"||kind=="api:Assets:Assets::video:string"||
                    kind=="api:Assets:Assets::font:string,uint"||kind=="api:Assets:Assets::imageFont:string,string,uint,uint"||
                    kind=="api:Assets:Assets::effect:string"||kind=="api:Ui:Ui::load:string,Widget@"||
                    kind=="api:Space:Space::load:string,Vec3,bool";
                if(!known)continue;
                std::string name;
                const auto wire=std::find_if(graph.links.begin(),graph.links.end(),[&](const BlueprintDocument::Link& link){return link.to==n&&link.input=="name";});
                if(wire!=graph.links.end())
                {
                    if(wire->from>=graph.nodes.size()||graph.nodes[wire->from].kind!="literal:string"){++dynamic;continue;}
                    name=graph.nodes[wire->from].ref;
                }
                else for(const auto& value:node.values)if(value.pin=="name")name=value.value;
                // Local assets can be resolved exactly. Global assets may be
                // provided by the installed Redux media or cooked alternatives.
                if(name.rfind("asset:",0)!=0){++dynamic;continue;}
                const auto relative=name.substr(6);
                if(relative.empty()||relative.find("..")!=std::string::npos||relative.find_first_of("\\\\:")!=std::string::npos){++dynamic;continue;}
                if(root.empty()||!platform.fileTime(("own/"+root+"/"+graph.owner+"/asset/"+relative).c_str()))
                {if(firstMissing.empty())firstMissing=graph.owner+": "+name;++missing;}
            }
        }
        char media[128];std::snprintf(media,sizeof(media),"%zu source files / %.2f MiB on disk (not resident RAM)",count,static_cast<double>(bytes)/1048576.0);
        summary=media;
        if(missing)summary+=" | "+std::to_string(missing)+" unresolved local references; first: "+firstMissing;
        if(dynamic)summary+=" | "+std::to_string(dynamic)+" dynamic/global references unverified";
        return true;
    }
    bool BlueprintWorkspace::compileAndExport(Services& s)
    {
        std::vector<BlueprintScreenOutput> screens;BlueprintLocation location;m_diagnostic={};
        struct ExportLighting
        {
            Platform* platform=nullptr;
            std::string screen;
            bool prepared=false;
            MeshBakeOcclusion trees[MeshBakeNeighbours::maxMeshes];
            // Independent receiver tree: the receiver need not be among
            // the four shadow-caster models. Valid only for its last probes.
            MeshBakeOcclusion receiverTree;
            bool receiverTreeReady=false;
            size_t nodes[MeshBakeNeighbours::maxMeshes]={};
            bakedIndirect::Patch emitters[MeshBakeNeighbours::maxMeshes][ModelBake::maxEmitterCandidates];
            Vec3 emission[MeshBakeNeighbours::maxMeshes][ModelBake::maxEmitterCandidates];
            u32 emitterSources[MeshBakeNeighbours::maxMeshes][ModelBake::maxEmitterCandidates]={};
            bakedIndirect::EmitterSamples emitterQuadrature[MeshBakeNeighbours::maxMeshes][ModelBake::maxEmitterCandidates];
            u32 emitterCounts[MeshBakeNeighbours::maxMeshes]={};
            u32 count=0;
            // Match the runtime model importer, but bound and constrain
            // companion reads to the source model's own directory tree.
            static ModelData* load(Platform& platform,const std::string& path)
            {
                FileData data;
                if(!platform.readFile(path.c_str(),data,MemTag::General)||data.size>32*1024*1024)return nullptr;
                struct Source {Platform* platform;std::string folder;size_t total;bool failed=false;};
                Source source{&platform,path.substr(0,path.find_last_of('/')+1),data.size};
                const auto read=[](const char* raw,std::vector<u8>& bytes,void* user)->bool
                {
                    auto& context=*static_cast<Source*>(user);
                    const std::string name=raw?raw:"";
                    if(name.empty()||name.size()>128||name.front()=='/'||name.find("..")!=std::string::npos||
                        name.find_first_of("\\:")!=std::string::npos)
                    {context.failed=true;return false;}
                    std::string relative=name;
                    for(auto& ch:relative)if(ch!='/')ch=plainLetter(ch);
                    size_t at=0;
                    while(true)
                    {
                        const size_t slash=relative.find('/',at);
                        const bool last=slash==std::string::npos;
                        if(!blueprintAssetName(relative.substr(at,last?std::string::npos:slash-at),!last))
                        {context.failed=true;return false;}
                        if(last)break;
                        at=slash+1;
                    }
                    const auto beside=context.folder+relative;
                    FileData file;
                    if(beside.size()>=192||!context.platform->readFile(beside.c_str(),file,MemTag::General)||
                        file.size>32*1024*1024||file.size>64*1024*1024-context.total)
                    {context.failed=true;return false;}
                    context.total+=file.size;
                    bytes.assign(file.data,file.data+file.size);return true;
                };
                auto* model=loadModel(data.data,data.size,path.c_str(),read,&source);
                if(source.failed){destroy(model);return nullptr;}
                return model;
            }
            MeshBakeNeighbours except(size_t node)const
            {
                MeshBakeNeighbours result;
                for(u32 i=0;i<count;++i)if(nodes[i]!=node)result.meshes[result.count++]=&trees[i];
                return result;
            }
        } lighting{};
        lighting.platform=s.platform;
        BlueprintBakeExport offline;offline.user=&lighting;
        offline.prepare=[](void* user,const std::string& screen,const std::vector<BlueprintBakeCaster>& casters)
        {
            auto& state=*static_cast<ExportLighting*>(user);
            if(state.prepared&&state.screen==screen)return;
            state.prepared=true;state.screen=screen;state.count=0;
            for(auto& tree:state.trees){tree.triangles.free();tree.nodes.free();}
            for(const auto& caster:casters)
            {
                if(state.count==MeshBakeNeighbours::maxMeshes)break;
                auto* model=ExportLighting::load(*state.platform,caster.path);
                if(!model)continue;
                Mat4 world;for(u32 i=0;i<16;++i)world.m[i]=caster.world[i];
                bool solid=!model->weights.count()&&!model->animations.count()&&model->parts.count()>0;
                for(const auto& part:model->parts)if(part.see||part.color.a<1)solid=false;
                if(solid&&state.trees[state.count].build(model->mesh,model->parts.begin(),model->parts.count(),world))
                {
                    state.emitterCounts[state.count]=ModelBake::indirectEmitters(*model,world,
                        {caster.tint[0],caster.tint[1],caster.tint[2]},state.emitters[state.count],ModelBake::maxEmitterCandidates,state.emission[state.count],state.emitterSources[state.count],true,state.emitterQuadrature[state.count]);
                    state.nodes[state.count++]=caster.node;
                }
                destroy(model);
            }
        };
        offline.blocked=[](void* user,const Vec3& point,const Vec3& way,float distance,size_t skip)
        {return static_cast<ExportLighting*>(user)->except(skip).blocked(point,way,distance);};
        offline.emitterSamples=[](void* user,size_t owner,unsigned sourceTriangle,bakedIndirect::EmitterSamples& samples)
        {
            const auto& state=*static_cast<ExportLighting*>(user);
            for(u32 i=0;i<state.count;++i)if(state.nodes[i]==owner)
                for(u32 face=0;face<state.emitterCounts[i];++face)
                    if(state.emitterSources[i][face]==sourceTriangle)
                    {samples=state.emitterQuadrature[i][face];return samples.count>0;}
            return false;
        };
        offline.emitterBlocked=[](void* user,size_t owner,unsigned sourceTriangle,const Vec3& point,const Vec3& way,float limit)
        {
            const auto& state=*static_cast<ExportLighting*>(user);
            for(u32 i=0;i<state.count;++i)
                if(state.nodes[i]==owner)return state.trees[i].blocked(point,way,limit,sourceTriangle);
            return false;
        };
        offline.emitters=[](void* user,size_t skip,bakedIndirect::Patch* patches,Vec3* emission,size_t* owners,unsigned* sources,unsigned capacity)->unsigned
        {
            const auto& state=*static_cast<ExportLighting*>(user);
            unsigned used=0;
            // Collect the bounded offline shortlist, round robin on ties.
            for(u32 face=0;face<ModelBake::maxEmitterCandidates&&used<capacity;++face)
                for(u32 i=0;i<state.count&&used<capacity;++i)
                    if(state.nodes[i]!=skip&&face<state.emitterCounts[i])
                    {
                        patches[used]=state.emitters[i][face];emission[used]=state.emission[i][face];
                        sources[used]=state.emitterSources[i][face];owners[used++]=state.nodes[i];
                    }
            return used;
        };
        offline.receiverProbes=[](void* user,const std::string& path,const Mat4& world,bakedIndirect::ReceiverProbe* probes,unsigned capacity)->unsigned
        {
            auto& state=*static_cast<ExportLighting*>(user);
            state.receiverTreeReady=false;
            auto* model=ExportLighting::load(*state.platform,path);
            if(!model)return 0;
            const unsigned count=ModelBake::receiverProbes(*model,world,probes,capacity);
            if(count)state.receiverTreeReady=state.receiverTree.build(model->mesh,model->parts.begin(),model->parts.count(),world);
            destroy(model);return count;
        };
        offline.receiverBlocked=[](void* user,const bakedIndirect::ReceiverProbe& probe,const Vec3& way,float limit)
        {
            const auto& state=*static_cast<ExportLighting*>(user);
            return state.receiverTreeReady&&state.receiverTree.blocked(probe.place,way,limit,probe.source);
        };
        offline.bake=[](void* user,const std::string& path,const std::string& json,const Mat4& world,size_t node,std::string& bytes,const bakedIndirect::ExpandedPatches* expanded)
        {
            auto& state=*static_cast<ExportLighting*>(user);
            auto& platform=*state.platform;
            JsonTree tree;ModelBake recipe;
            if(!tree.parse(json.data(),json.size())||!recipe.read(tree.root()["entities"][0u]["bakedModel"]))return false;
            auto* model=ExportLighting::load(platform,path);
            if(!model)return false;
            const auto neighbours=state.except(node);
            const bool success=OfflineModelBake::encode(recipe,*model,world,bytes,&neighbours,expanded);
            destroy(model);return success;
        };
        if(!compileBlueprintProject(m_document,screens,m_status,&location,&offline)){focusDiagnostic(location);appendOutput("Export",m_status,true,location);return false;}
        if(!validateProject(s,screens))return false;
        static unsigned sequence=0;
        std::string root;
        for(unsigned attempt=0;attempt<100;++attempt)
        {
            const auto folder="bp-"+std::to_string(static_cast<long long>(std::time(nullptr)))+"-"+std::to_string(++sequence);
            if(s.platform->createOwnFolder(folder.c_str())){root=folder;break;}
        }
        if(root.empty()){m_status="Cannot create a new export folder.";return false;}
        // Export every script before any screen manifests; install only the complete folder.
        for(const auto& screen:screens)
        {
            const auto folder=root+"/"+screen.id;
            if(!s.platform->createOwnFolder(folder.c_str())||!writeVerified(s,"own/"+folder+"/main.as",screen.source))
            {m_status="Incomplete project export. Do not install own/"+root;return false;}
        }
        for(const auto& screen:screens)
            if(!blueprintCopyAssets(*s.platform,m_document.assetRoot,root,screen.id,m_status))
            {m_status="Incomplete export: "+m_status;return false;}
        if(!blueprintCopySharedAssets(*s.platform,m_document.assetRoot,root,m_status))
        {m_status="Incomplete export: "+m_status;return false;}
        for(const auto& baked:offline.files)
            if(!writeVerified(s,"own/"+root+"/"+baked.screen+"/"+baked.name,baked.bytes))
            {m_status="Incomplete lightmap export. Do not install own/"+root;return false;}
        for(const auto& screen:screens)
            if(!writeVerified(s,"own/"+root+"/"+screen.id+"/screen.json",screen.manifest))
            {m_status="Incomplete project export. Do not install own/"+root;return false;}
        if(screens.empty()){m_status="No screens to export.";return false;}
        JsonValue game;
        game.put("title")->setText(m_document.name);
        game.put("folder")->setText(projectGameFolder(m_document.name));
        game.put("home")->setText(screens.front().id);
        if(!writeVerified(s,"own/"+root+"/game.json",game.write(false)))
        {m_status="Incomplete game manifest. Do not install own/"+root;return false;}
        m_deviceExport="own/"+root;
        m_status="Exported own/"+root+" | "+std::to_string(offline.files.size())+" offline mesh bakes | Install into a separate project folder.";
        appendOutput("Export",m_status,false);
        NX_INFO("Blueprint Studio: %s",m_status.c_str());return true;
    }

    bool BlueprintWorkspace::startTrace(Services& s)
    {
        stopTrace();m_liveTraceClock=0;m_traceHits.clear();m_traceValues.clear();m_traceLocation={};m_traceBudget=128;m_traceSelected=m_traceFirst=m_traceDetailFirst=0;m_traceShowStack=false;
        m_traceRunFiltered=false;m_traceRunFilter=0;m_traceActorEpoch=m_traceActorEntity=0;
        if(!m_traceEnabled)return true;
        if(!s.debugger||!s.debugger->startLocalTrace(*s.host,[](void* user,const char* section,int line,u32 run,asIScriptContext* context)
        {static_cast<BlueprintWorkspace*>(user)->traceLine(section,line,run,context);},this))
        {m_status="Local trace unavailable while the external script debugger is active.";return false;}
        m_traceDebugger=s.debugger;return true;
    }

    void BlueprintWorkspace::stopTrace()
    {
        if(m_traceDebugger)m_traceDebugger->stopLocalTrace();
        m_traceDebugger=nullptr;m_liveTraceView=m_liveTraceKey=false;m_tracePaused=false;m_tracePending=false;m_traceStep=false;m_traceKey=false;
    }

    void BlueprintWorkspace::traceLine(const char* section,int line,unsigned run,asIScriptContext* context)
    {
        if(!m_traceDebugger||m_tracePaused||m_tracePending||line<=0)return;
        BlueprintLocation location;
        for(const auto& screen:m_previewOutputs)
            if(strncmp(section,screen.id.c_str(),screen.id.size())==0&&strcmp(section+screen.id.size(),"/main.as")==0)
            {location=blueprintSourceLocation(screen.map,static_cast<size_t>(line));break;}
        if(location.graph>=m_document.graphs.size()||location.node>=m_document.graphs[location.graph].nodes.size())return;
        const auto& node=m_document.graphs[location.graph].nodes[location.node];
        const bool firstWatch=(node.watch&&breakpointConditionMatches(context,node.watchCondition))||m_traceStep;
        if(!firstWatch&&!m_traceBudget)return;
        if(!m_traceHits.empty())
        {
            const auto& last=m_traceHits.back();
            if(!firstWatch&&last.location.graph==location.graph&&last.location.node==location.node&&last.run==run&&last.line==line)return;
        }
        if(m_traceBudget)--m_traceBudget;
        if(m_traceHits.size()>=32)m_traceHits.erase(m_traceHits.begin());
        TraceHit hit{location,line,run};hit.time=m_liveTraceClock;
        ScriptDebugger::traceActorIdentity(context,hit.epoch,hit.entity);
        m_traceDebugger->traceValues(context,hit.values);m_traceDebugger->traceStack(context,hit.stack);
        m_traceHits.push_back(std::move(hit));
        // Snapshot first watched statement before it executes. Otherwise keep the last sampled node.
        if(!m_tracePending)
        {
            m_traceLocation=location;m_traceValues=m_traceHits.back().values;
            if(firstWatch)m_tracePending=true;
        }
    }

    void BlueprintWorkspace::focusTraceNode()
    {
        focusDiagnostic(m_traceLocation);m_diagnostic={};
        if(m_traceLocation.graph==m_graph&&m_traceLocation.node<m_document.graphs[m_graph].nodes.size())
            m_y=80.f-m_document.graphs[m_graph].nodes[m_traceLocation.node].y*m_zoom;
    }

    std::vector<size_t> BlueprintWorkspace::traceDisplayRows() const
    {
        std::vector<size_t> rows;
        for(size_t i=0;i<m_traceHits.size();++i)
            if((!m_traceRunFiltered||m_traceHits[i].run==m_traceRunFilter)&&
                (!m_traceActorEntity||(m_traceHits[i].epoch==m_traceActorEpoch&&m_traceHits[i].entity==m_traceActorEntity)))rows.push_back(i);
        return rows;
    }
    void BlueprintWorkspace::cycleTraceRun()
    {
        m_traceActorEpoch=m_traceActorEntity=0;
        std::vector<unsigned> runs;
        for(const auto& hit:m_traceHits)
            if(std::find(runs.begin(),runs.end(),hit.run)==runs.end())runs.push_back(hit.run);
        if(runs.empty()){m_traceRunFiltered=false;return;}
        if(!m_traceRunFiltered){m_traceRunFiltered=true;m_traceRunFilter=runs.front();}
        else
        {
            const auto at=std::find(runs.begin(),runs.end(),m_traceRunFilter);
            if(at==runs.end()||at+1==runs.end())m_traceRunFiltered=false;
            else m_traceRunFilter=*(at+1);
        }
        const auto rows=traceDisplayRows();
        m_traceFirst=rows.size()>8?rows.size()-8:0;m_traceDetailFirst=0;
        if(!rows.empty()){m_traceSelected=rows.back();m_traceLocation=m_traceHits[m_traceSelected].location;focusTraceNode();}
    }
    void BlueprintWorkspace::cycleTraceActor()
    {
        m_traceRunFiltered=false;
        std::vector<std::pair<u32,u32>> actors;
        for(const auto& hit:m_traceHits)if(hit.epoch&&hit.entity)
        {
            const auto key=std::make_pair(hit.epoch,hit.entity);
            if(std::find(actors.begin(),actors.end(),key)==actors.end())actors.push_back(key);
        }
        const auto at=std::find(actors.begin(),actors.end(),std::make_pair(m_traceActorEpoch,m_traceActorEntity));
        if(actors.empty()||(at!=actors.end()&&at+1==actors.end()))m_traceActorEpoch=m_traceActorEntity=0;
        else
        {
            const auto key=at==actors.end()?actors.front():*(at+1);
            m_traceActorEpoch=key.first;m_traceActorEntity=key.second;
        }
        const auto rows=traceDisplayRows();
        m_traceFirst=rows.size()>8?rows.size()-8:0;m_traceDetailFirst=0;
        if(!rows.empty()){m_traceSelected=rows.back();m_traceLocation=m_traceHits[m_traceSelected].location;focusTraceNode();}
    }
    std::string BlueprintWorkspace::debugTargetSummary() const
    {
        if(m_playing&&!m_sceneEditor)return m_traceDebugger?"Desktop preview / sampled execution":"Desktop preview / trace inactive";
        if(m_device.ready())return "Xbox "+m_device.address()+(m_device.paused()?" / paused":m_device.tracing()?" / tracing":" / connected");
        if(m_device.active())return "Xbox / connecting";
        return m_traceEnabled?"Desktop preview / trace armed":"No live target / desktop preview available";
    }
    void BlueprintWorkspace::pauseTrace(Services& s)
    {
        m_tracePaused=true;m_tracePending=false;m_traceStep=false;
        // Every new pause initially shows all real sampled runs, including a breakpoint hit.
        m_traceRunFiltered=false;m_traceActorEpoch=m_traceActorEntity=0;
        m_traceSelected=m_traceHits.empty()?0:m_traceHits.size()-1;m_traceFirst=m_traceHits.size()>8?m_traceHits.size()-8:0;m_traceDetailFirst=0;
        m_tracePointer=s.input->wantsPointer();m_traceTyping=s.input->typing();
        s.screens->setDevelopmentPaused(true);
        s.input->setWantsPointer(true);s.input->setTyping(false);s.platform->lockMouse(false);s.input->consume();
        focusTraceNode();
        m_left=s.input->raw().mouseButtons[0];
        m_status="Trace paused at a safe update boundary. Values were sampled before the highlighted statement.";
    }

    void BlueprintWorkspace::resumeTrace(Services& s,bool step)
    {
        m_tracePaused=false;m_tracePending=false;m_traceStep=step;m_traceBudget=128;
        if(step){m_traceLocation={};m_traceValues.clear();}
        s.input->setWantsPointer(m_tracePointer);s.input->setTyping(m_traceTyping);
        s.input->consume();s.screens->setDevelopmentPaused(false);
    }

    bool BlueprintWorkspace::launchCompiledPreview(Services& s,const std::string& owner)
    {
        std::vector<Screens::PreviewScreen> screens;
        for(const auto& output:m_previewOutputs)
        {
            Screens::PreviewScreen item;
            snprintf(item.info.id,sizeof(item.info.id),"%s",output.id.c_str());
            snprintf(item.info.title,sizeof(item.info.title),"%s",output.id.c_str());
            item.source=output.source;item.manifest=output.manifest;screens.push_back(std::move(item));
        }
        if(!startTrace(s)){focusPreviewError(m_status);return false;}
        s.platform->setEditorChrome(false);
        if(!s.screens->startProjectPreview(screens,owner,m_status,m_document.assetRoot))
        {
            s.platform->setEditorChrome(true);stopTrace();focusPreviewError(m_status);
            s.input->setWantsPointer(true);s.input->setTyping(false);return false;
        }
        m_playing=true;m_playPaused=false;m_previewStart=owner;m_profileNext=0;m_profileRows.clear();clearWire();
        m_status="Playing "+owner+". Ctrl+P pauses; Ctrl+R restarts; Ctrl+O profiler; Escape stops.";
        appendOutput("Preview",m_status,false);
        NX_INFO("Blueprint Studio: preview started: %s",owner.c_str());return true;
    }
    void BlueprintWorkspace::setPlayPaused(Services& s,bool paused)
    {
        if(m_playPaused==paused)return;
        if(paused){m_playPointer=s.input->wantsPointer();m_playTyping=s.input->typing();s.input->setWantsPointer(true);s.input->setTyping(false);s.platform->lockMouse(false);}
        else {s.input->setWantsPointer(m_playPointer);s.input->setTyping(m_playTyping);}
        m_playPaused=paused;s.screens->setDevelopmentPaused(paused);s.input->consume();
        m_left=s.input->raw().mouseButtons[0];
    }
    void BlueprintWorkspace::stopPreview(Services& s)
    {
        if(!m_playing)return;
        const bool scene=m_sceneEditor;
        stopTrace();
        s.screens->stopPreview();
        m_playing=false;m_sceneEditor=false;m_sceneExit=false;m_playPaused=false;m_playPauseKey=m_playStepKey=m_playRestartKey=false;m_profileKey=false;m_profileRows.clear();
        s.platform->setEditorChrome(true);
        s.input->setWantsPointer(true);
        s.input->setTyping(false);
        s.platform->lockMouse(false);
        s.input->consume();
        m_left=s.input->raw().mouseButtons[0];
        if(scene)
        {
            if(m_sceneReturnToPlacement)
            {
                releasePlacementPreview();
                m_assetBrowser=m_assetLibrary=m_visualPlacement=true;
                m_widgetDesigner=false;
                m_status="Returned to scene placement. Saved native scene files are ready.";
                NX_INFO("Blueprint Studio: restored scene placement tab");
            }
            else
            {
                browseAssets(s);
                if(m_assetBrowser)m_status="Returned from Scene editor. Saved scene files are ready.";
            }
            m_sceneReturnToPlacement=false;
        }
        else
        {
            if(m_previewVisualReturn){m_previewVisualReturn=false;openVisualTab(m_previewReturnTab);NX_INFO("Blueprint Studio: restored preview origin %s",m_widgetDesigner?"UMG":"Scene");}
            m_status="Preview stopped. Original save unchanged.";
            appendOutput("Preview",m_status,false);
            NX_INFO("Blueprint Studio: preview stopped");
        }
    }

    void BlueprintWorkspace::updatePreview(Services& s,float dt)
    {
        if(!m_playing)return;
        if(m_detachedDebugger){m_device.setWatchNames(m_document.debugWatches());m_device.update(s.platform->seconds());if(auto discovered=m_device.takeDiscoveredAddress();!discovered.empty()){m_deviceAddress=discovered;m_deployFields[3]=discovered;}updateRemoteGraph(s.platform->seconds());updateDetachedDebugger(s);}
        m_liveTraceClock+=std::max(0.f,dt);
        if(m_sceneEditor)
        {
            auto& input=*s.input;const auto& raw=input.raw();
            const bool left=raw.mouseButtons[0],click=left&&!m_left;m_left=left;
            // These are Studio-owned shortcuts, even when the embedded tool is typing.
            const bool escape=raw.keys[static_cast<size_t>(Key::Escape)],enter=raw.keys[static_cast<size_t>(Key::Enter)];
            const bool escapePressed=escape&&!m_sceneEscapeKey,enterPressed=enter&&!m_sceneEnterKey;
            m_sceneEscapeKey=escape;m_sceneEnterKey=enter;
            if(m_sceneExit)
            {
                const auto& canvas=*s.canvas;
                const float scale=std::min(canvas.pixelWidth()/kBaseWidth,canvas.pixelHeight()/kBaseHeight);
                const float x=scale>0?(raw.mouseX-(canvas.pixelWidth()-kBaseWidth*scale)*0.5f)/scale:0;
                const float y=scale>0?(raw.mouseY-(canvas.pixelHeight()-kBaseHeight*scale)*0.5f)/scale:0;
                if(enterPressed||input.pressed(Action::Accept)||(click&&in(x,y,650,392,960,442)))
                {stopPreview(s);return;}
                if(escapePressed||input.pressed(Action::Menu)||input.pressed(Action::Cancel)||(click&&in(x,y,320,392,630,442)))
                {m_sceneExit=false;input.consume();}
                return;
            }
            if(escapePressed||input.pressed(Action::Menu))
            {
                m_sceneExit=true;input.consume();
                NX_INFO("Blueprint Studio: native scene return confirmation opened");
                return;
            }
        }
        else if(s.input->pressed(Action::Menu)||s.input->raw().keys[static_cast<size_t>(Key::Escape)])
        {stopPreview(s);return;}
        if(!m_sceneEditor&&!m_tracePaused)
        {
            const auto& raw=s.input->raw();const bool ctrl=raw.keys[static_cast<size_t>(Key::Control)];
            const bool o=ctrl&&raw.keys[static_cast<size_t>(Key::O)];if(o&&!m_profileKey){m_profileOpen=!m_profileOpen;m_profileNext=0;}m_profileKey=o;
            const bool p=ctrl&&raw.keys[static_cast<size_t>(Key::P)],n=ctrl&&raw.keys[static_cast<size_t>(Key::N)],r=ctrl&&raw.keys[static_cast<size_t>(Key::R)];
            const bool pause=p&&!m_playPauseKey,step=n&&!m_playStepKey,restart=r&&!m_playRestartKey;
            m_playPauseKey=p;m_playStepKey=n;m_playRestartKey=r;
            bool resumeClick=false,stepClick=false,restartClick=false,stopClick=false;
            if(m_playPaused)
            {
                const bool left=raw.mouseButtons[0],click=left&&!m_left;m_left=left;
                const auto& canvas=*s.canvas;const float scale=std::min(canvas.pixelWidth()/kBaseWidth,canvas.pixelHeight()/kBaseHeight);
                const float x=scale>0?(raw.mouseX-(canvas.pixelWidth()-kBaseWidth*scale)*0.5f)/scale:0;
                const float y=scale>0?(raw.mouseY-(canvas.pixelHeight()-kBaseHeight*scale)*0.5f)/scale:0;
                resumeClick=click&&in(x,y,220,624,416,660);stepClick=click&&in(x,y,428,624,624,660);
                restartClick=click&&in(x,y,636,624,832,660);stopClick=click&&in(x,y,844,624,1040,660);
            }
            if(stopClick){stopPreview(s);return;}
            if(restart||restartClick){const auto owner=m_previewStart;const bool visual=m_previewVisualReturn;stopPreview(s);if(visual&&visualTabOpen()){leaveVisualTab();m_previewVisualReturn=true;}m_playRestartKey=r;launchCompiledPreview(s,owner);return;}
            if(pause||resumeClick){setPlayPaused(s,!m_playPaused);return;}
            if(m_playPaused)
            {
                if(step||stepClick){setPlayPaused(s,false);s.screens->update(dt);setPlayPaused(s,true);if(s.screens->failed()){const std::string error=s.screens->error();stopPreview(s);m_status="Preview error: "+error;focusPreviewError(error);}}
                return;
            }
        }
        if(!m_sceneEditor&&m_traceDebugger)
        {
            const auto& raw=s.input->raw();
            const bool live=raw.keys[static_cast<size_t>(Key::Control)]&&raw.keys[static_cast<size_t>(Key::L)];if(live&&!m_liveTraceKey)m_liveTraceView=!m_liveTraceView;m_liveTraceKey=live;
            const bool key=raw.keys[static_cast<size_t>(Key::Control)]&&raw.keys[static_cast<size_t>(Key::T)];
            const bool toggle=key&&!m_traceKey;m_traceKey=key;
            if(m_tracePaused)
            {
                const bool left=raw.mouseButtons[0],click=left&&!m_left;m_left=left;
                const auto& canvas=*s.canvas;const float scale=std::min(canvas.pixelWidth()/kBaseWidth,canvas.pixelHeight()/kBaseHeight);
                const float x=scale>0?(raw.mouseX-(canvas.pixelWidth()-kBaseWidth*scale)*0.5f)/scale:0;
                const float y=scale>0?(raw.mouseY-(canvas.pixelHeight()-kBaseHeight*scale)*0.5f)/scale:0;
                const float wheel=s.input->wheel();
                if(click&&in(x,y,620,352,931,379))cycleTraceRun();
                if(click&&in(x,y,937,352,1256,379))cycleTraceActor();
                const auto traceRows=traceDisplayRows();
                if(in(x,y,24,415,604,600))
                {
                    if(wheel<0&&m_traceFirst+8<traceRows.size())++m_traceFirst;
                    if(wheel>0&&m_traceFirst)--m_traceFirst;
                    if(click&&y>=424)
                    {
                        const auto i=m_traceFirst+static_cast<size_t>((y-424)/22);
                        if(i<traceRows.size()){m_traceSelected=traceRows[i];m_traceDetailFirst=0;m_traceLocation=m_traceHits[m_traceSelected].location;focusTraceNode();}
                    }
                }
                if(click&&in(x,y,620,382,825,414)){m_traceShowStack=false;m_traceDetailFirst=0;}
                if(click&&in(x,y,832,382,1037,414)){m_traceShowStack=true;m_traceDetailFirst=0;}
                if(in(x,y,620,424,1256,600)&&m_traceSelected<m_traceHits.size())
                {
                    const auto& hit=m_traceHits[m_traceSelected];const auto& details=m_traceShowStack?hit.stack:hit.values;
                    if(wheel<0&&m_traceDetailFirst+8<details.size())++m_traceDetailFirst;
                    if(wheel>0&&m_traceDetailFirst)--m_traceDetailFirst;
                }
                if(click&&in(x,y,1044,382,1256,414))focusTraceNode();
                if(toggle||s.input->pressed(Action::Accept)||(click&&in(x,y,270,624,450,660)))resumeTrace(s,false);
                else if(click&&in(x,y,462,624,670,660))resumeTrace(s,true);
                else if(click&&in(x,y,682,624,890,660))stopPreview(s);
                return;
            }
            if(toggle||m_tracePending){pauseTrace(s);return;}
            m_traceBudget=128;
        }
        const double began=s.platform->seconds();const auto runs=s.host->runs();
        s.screens->update(dt);
        if(!m_sceneEditor&&m_profileOpen)samplePreviewProfile(s,(s.platform->seconds()-began)*1000.0,static_cast<unsigned>(s.host->runs()-runs));
        if(m_traceStep){m_traceStep=false;m_tracePending=true;}
        if(s.screens->failed())
        {
            const std::string error=s.screens->error();const bool scene=m_sceneEditor;
            stopPreview(s);
            m_status=(scene?"Scene editor error: ":"Preview error: ")+error;
            if(!scene)focusPreviewError(error);
            NX_ERROR("Blueprint Studio: %s",m_status.c_str());
        }
    }

    void BlueprintWorkspace::samplePreviewProfile(Services& s,double updateMs,unsigned scriptRuns)
    {
        const double now=s.platform->seconds();if(now<m_profileNext)return;m_profileNext=now+0.25;
        m_profileRows.clear();char line[160];
        const auto mib=[](size_t bytes){return static_cast<double>(bytes)/(1024.0*1024.0);};
        const auto mem=memStatsTotal();
        std::snprintf(line,sizeof(line),"Host FPS %.1f | draws %u",static_cast<double>(s.fps),static_cast<unsigned>(s.draws));m_profileRows.emplace_back(line);
        std::snprintf(line,sizeof(line),"Last update %.2f ms | script calls %u",updateMs,scriptRuns);m_profileRows.emplace_back(line);
        std::snprintf(line,sizeof(line),"Tracked RAM %.2f MiB | peak %.2f",mib(mem.bytes),mib(mem.peak));m_profileRows.emplace_back(line);
        if(m_document.target().xbox()){std::snprintf(line,sizeof(line),"%u MiB reference: %.1f%% (not Xbox usage)",m_document.target().ram,100.0*mib(mem.bytes)/m_document.target().ram);m_profileRows.emplace_back(line);}
        std::snprintf(line,sizeof(line),"Host free RAM %.1f MiB",mib(s.platform->freeMemory()));m_profileRows.emplace_back(line);
        std::snprintf(line,sizeof(line),"Texture %.2f | buffers %.2f MiB",mib(memStats(MemTag::Texture).bytes),mib(memStats(MemTag::Buffer).bytes));m_profileRows.emplace_back(line);
        std::snprintf(line,sizeof(line),"Scene %.2f | script %.2f MiB",mib(memStats(MemTag::Scene).bytes),mib(memStats(MemTag::Script).bytes));m_profileRows.emplace_back(line);
        std::snprintf(line,sizeof(line),"Audio %.2f MiB | voices %u",mib(memStats(MemTag::Audio).bytes),static_cast<unsigned>(s.audio->voicesInUse()));m_profileRows.emplace_back(line);
        if(s.world){const auto& stats=s.world->stats();std::snprintf(line,sizeof(line),"Entities %u | contacts %u",static_cast<unsigned>(stats.entities),static_cast<unsigned>(stats.contacts));m_profileRows.emplace_back(line);}
    }
    void BlueprintWorkspace::drawPreviewOverlay(Canvas& c)
    {
        if(liveTraceView()&&m_font){c.design(kBaseWidth,kBaseHeight);c.noClip();c.roundRect(340,638,600,36,5,{0.10f,0.14f,0.20f,0.95f});c.text(*m_font,"LIVE TRACE | Ctrl+L game view | Ctrl+T pause | Esc stop",640,646,text,Align::Center);return;}
        if(m_profileOpen&&!m_sceneEditor&&!tracePaused()&&!playPaused()&&m_font)
        {
            c.design(kBaseWidth,kBaseHeight);c.noClip();c.roundRect(16,16,490,268,7,{0.10f,0.14f,0.20f,0.94f});
            c.text(*m_font,"PREVIEW PROFILER / DESKTOP SAMPLE",28,25,accent);
            for(size_t i=0;i<m_profileRows.size();++i)c.text(*m_font,m_profileRows[i].c_str(),28,53+22.f*static_cast<float>(i),text);
            c.text(*m_font,"Ctrl+O hide | includes engine/editor overhead",28,258,muted);
        }
        if(tracePaused()&&m_font)
        {
            c.design(kBaseWidth,kBaseHeight);c.noClip();
            c.roundRect(12,348,1256,324,8,{0.10f,0.14f,0.20f,0.98f});
            c.text(*m_font,"EXECUTION TRACE / FRAME-BOUNDARY PAUSE",24,358,accent);
            c.text(*m_font,"Historical samples, not live VM state",24,386,muted);
            c.text(*m_font,"Recent statements (scroll and select)",24,407,muted);
            const auto runLabel=m_traceRunFiltered?"Run "+std::to_string(m_traceRunFilter):"All execution runs";
            const bool actors=std::any_of(m_traceHits.begin(),m_traceHits.end(),[](const TraceHit& hit){return hit.epoch&&hit.entity;});
            const auto actorLabel=m_traceActorEntity?"Actor "+std::to_string(m_traceActorEntity)+" / "+std::to_string(m_traceActorEpoch):actors?"All actors / select":"No verified actor samples";
            studioButton(c,620,352,311,27,studioRaised,m_traceRunFiltered?accent:studioBorder);
            c.text(*m_font,runLabel.c_str(),775,355,text,Align::Center);
            studioButton(c,937,352,319,27,studioRaised,m_traceActorEntity?accent:studioBorder);
            c.clip(940,352,313,27);c.text(*m_font,actorLabel.c_str(),1096,355,actors?text:muted,Align::Center);c.noClip();
            auto tab=[&](float x,float w,const char* label,bool selected){c.roundRect(x,382,w,32,4,selected?studioAction:studioField);c.text(*m_font,label,x+w*0.5f,388,text,Align::Center);};
            tab(620,205,"Sampled values",!m_traceShowStack);tab(832,205,"Call stack",m_traceShowStack);tab(1044,212,"Focus node",false);
            c.clip(24,424,580,176);
            const auto traceRows=traceDisplayRows();
            for(size_t i=m_traceFirst;i<std::min(m_traceFirst+8,traceRows.size());++i)
            {
                const auto at=traceRows[i];const auto& hit=m_traceHits[at];
                if(hit.location.graph>=m_document.graphs.size()||hit.location.node>=m_document.graphs[hit.location.graph].nodes.size())continue;
                const auto& graph=m_document.graphs[hit.location.graph];const float y=424+22*static_cast<float>(i-m_traceFirst);
                if(at==m_traceSelected)c.rect(24,y,580,22,studioAction);
                c.text(*m_font,shorten((hit.entity?"Actor "+std::to_string(hit.entity)+" / ":"")+"Run "+std::to_string(hit.run)+" / "+graph.name+" / "+title(graph.nodes[hit.location.node])+" : "+std::to_string(hit.line),64).c_str(),30,y+2,text);
            }
            c.noClip();c.clip(620,424,636,176);
            if(m_traceSelected<m_traceHits.size())
            {
                const auto& hit=m_traceHits[m_traceSelected];const auto& details=m_traceShowStack?hit.stack:hit.values;
                for(size_t i=m_traceDetailFirst;i<std::min(m_traceDetailFirst+8,details.size());++i)c.text(*m_font,shorten(details[i],72).c_str(),626,424+22*static_cast<float>(i-m_traceDetailFirst),text);
                if(details.empty())c.text(*m_font,"No sampled details",626,424,muted);
            }
            c.noClip();
            for(float x:{270.f,462.f,682.f})c.roundRect(x,624,x==270.f?180.f:208.f,36,4,studioAction);
            c.text(*m_font,"Continue",360,631,text,Align::Center);c.text(*m_font,"Step update",566,631,text,Align::Center);c.text(*m_font,"Stop preview",786,631,text,Align::Center);
            return;
        }
        if(playPaused()&&m_font)
        {
            c.design(kBaseWidth,kBaseHeight);c.noClip();
            c.roundRect(192,565,876,106,8,{0.10f,0.14f,0.20f,0.98f});
            c.text(*m_font,"PLAY TEST PAUSED / simulation halted",220,578,accent);
            c.text(*m_font,"Ctrl+P resume | Ctrl+N one update | Ctrl+R restart | Esc stop",220,601,muted);
            const char* labels[]={"Resume","Step update","Restart","Stop"};
            for(unsigned i=0;i<4;++i){const float x=220.f+208.f*static_cast<float>(i);c.roundRect(x,624,196,36,4,studioAction);c.text(*m_font,labels[i],x+98,631,text,Align::Center);}
            return;
        }
        if(!m_sceneEditor||!m_sceneExit||!m_font)return;
        c.design(kBaseWidth,kBaseHeight);c.noClip();
        c.rect(0,0,kBaseWidth,kBaseHeight,{0,0,0,0.72f});
        c.roundRect(300,250,680,220,9,studioChrome);
        c.text(*m_font,"Return to Blueprint Studio?",640,276,text,Align::Center);
        c.paragraph(*m_font,"Only scenes saved using the original editor's Save button are kept. Unsaved scene edits will be discarded.",320,316,640,muted);
        c.roundRect(320,392,310,50,6,studioAction);
        c.text(*m_font,"Keep editing (Esc / B)",475,407,text,Align::Center);
        c.roundRect(650,392,310,50,6,{0.32f,0.19f,0.23f,1});
        c.text(*m_font,"Return (Enter / A)",805,407,text,Align::Center);
    }

    void BlueprintWorkspace::recoveryWarning(const std::string& message)
    {
        if(m_recoveryWarning!=message)NX_WARN("Blueprint Studio: %s",message.c_str());
        m_recoveryWarning=message;
    }

    void BlueprintWorkspace::returnToRedux(Services& s)
    {
        checkpoint(s,true);
        if(!recoveryProtected())
        {
            m_status="Unsaved graph is not protected. Save as or retry after fixing storage.";
            return;
        }
        close(s);
    }

    void BlueprintWorkspace::checkpoint(Services& s,bool force)
    {
        if(!active()||m_document.graphs.empty())return;
        const double now=s.platform->seconds();
        if(!force&&(m_autosaveSeconds<=0||now<m_nextCheckpoint))return;
        m_nextCheckpoint=now+std::max(0.1f,m_autosaveSeconds);saveLayout(s);
        if(!force&&m_autosaveProject&&m_document.dirty()&&!m_filePath.empty()&&now>=m_nextProjectAutosave){m_nextProjectAutosave=now+std::max(0.1f,m_autosaveSeconds);if(saveCurrent(s))return;}
        const char* path="own/blueprint-recovery.bp.json";
        if(!m_document.dirty())
        {
            if(m_checkpointPresent)
            {
                // Never clear a newer recovery draft written outside this workspace.
                FileData current;
                const bool exists=s.platform->fileTime(path)!=0;
                const bool readable=!exists||s.platform->readFile(path,current,MemTag::General);
                const bool same=readable&&current.size==m_checkpointBytes.size()&&
                    (!current.size||std::memcmp(current.data,m_checkpointBytes.data(),current.size)==0);
                if(!exists||(!m_protectDamagedRecovery&&same&&s.platform->writeFile(path,"",0)))
                {
                    m_checkpointPresent=false;m_checkpointRevision=static_cast<size_t>(-1);
                    m_checkpointBytes.clear();m_protectDamagedRecovery=false;m_recoveryWarning.clear();
                }
                else if(!same||m_protectDamagedRecovery)
                {
                    m_checkpointPresent=false;m_checkpointRevision=static_cast<size_t>(-1);
                    m_protectDamagedRecovery=true;
                    recoveryWarning("External recovery retained; newer draft not cleared.");
                }
                else recoveryWarning("Could not clear old recovery; saved project is safe.");
            }
            else m_recoveryWarning.clear();
            return;
        }
        // Revalidate even if the graph revision has not changed. External tools
        // may remove or replace a previously verified checkpoint. Reading once
        // per checkpoint interval avoids reserializing unchanged graphs.
        FileData damaged;
        const bool exists=s.platform->fileTime(path)!=0;
        if(exists&&!s.platform->readFile(path,damaged,MemTag::General))
        {recoveryWarning("Cannot read recovery file; autosave deferred.");return;}
        const bool changed=exists&&(damaged.size!=m_checkpointBytes.size()||
            (damaged.size&&std::memcmp(damaged.data,m_checkpointBytes.data(),damaged.size)!=0));
        if(exists&&!changed&&!m_protectDamagedRecovery&&m_checkpointPresent&&
            m_checkpointRevision==m_document.revision()&&!m_checkpointBytes.empty())
        {
            m_recoveryWarning.clear();return;
        }
        std::string output,error;
        if(!m_document.serialize(output,error))
        {recoveryWarning("Recovery serialization failed: "+error);return;}
        if(exists&&damaged.size&&(m_protectDamagedRecovery||changed))
        {
            // Preserve the previous bytes before any overwrite, including a valid
            // draft from another workspace. Verify the archive before continuing.
            static unsigned sequence=0;
            std::string archive;
            for(unsigned attempt=0;attempt<100;++attempt)
            {
                const auto candidate=std::string("own/blueprint-recovery-")+(m_protectDamagedRecovery?"damaged-":"conflict-")+
                    std::to_string(static_cast<long long>(std::time(nullptr)))+"-"+std::to_string(++sequence)+".bak";
                if(!s.platform->fileTime(candidate.c_str())){archive=candidate;break;}
            }
            FileData verified;
            if(archive.empty()||!s.platform->writeFile(archive.c_str(),damaged.data,damaged.size)||
                !s.platform->readFile(archive.c_str(),verified,MemTag::General)||verified.size!=damaged.size||
                (damaged.size&&std::memcmp(verified.data,damaged.data,damaged.size)!=0))
            {recoveryWarning("Recovery archive failed; previous draft retained.");return;}
            NX_WARN("Blueprint Studio: previous recovery archived at %s",archive.c_str());
        }
        m_protectDamagedRecovery=false;
        m_checkpointBytes.clear();
        if(damaged.size)m_checkpointBytes.assign(reinterpret_cast<const char*>(damaged.data),damaged.size);
        if(!s.platform->writeFile(path,output.data(),output.size()))
        {recoveryWarning("Recovery write failed; latest edits are only in memory.");return;}
        FileData check;
        if(!s.platform->readFile(path,check,MemTag::General)||check.size!=output.size()||
            std::memcmp(check.data,output.data(),output.size())!=0)
        {
            m_protectDamagedRecovery=true;m_checkpointRevision=static_cast<size_t>(-1);
            recoveryWarning("Recovery verification failed; save a named project.");return;
        }
        m_checkpointPresent=true;m_checkpointRevision=m_document.revision();
        m_checkpointBytes=std::move(output);m_recoveryWarning.clear();
    }

    void BlueprintWorkspace::recover(Services& s)
    {
        // Normal shutdown preserves unsaved work as a draft, not a misleading manual save.
        checkpoint(s,true);
    }

    std::vector<BlueprintWorkspace::VariableRow> BlueprintWorkspace::variableRows() const
    {
        std::vector<VariableRow> rows;
        if(m_graph>=m_document.graphs.size())return rows;
        const auto* asset=m_document.visualAsset(m_document.widgetGraphAssets()[m_graph]);
        if(asset)
        {
            for(const auto& field:asset->widgetFields)rows.push_back({field,false,true});
            return rows;
        }
        const auto& owner=m_document.graphs[m_graph].owner;
        for(const auto& g:m_document.graphs)if(g.owner==owner&&g.dataRole!="struct")for(const auto& f:g.fields)rows.push_back({f,false,true});
        for(auto at=m_document.parentBehaviour(owner);!at.empty();at=m_document.parentBehaviour(at))
            for(const auto& g:m_document.graphs)if(g.owner==at)for(const auto& field:g.fields)
            {
                auto found=std::find_if(rows.begin(),rows.end(),[&](const VariableRow& row){return row.field.name==field.name;});
                if(found==rows.end())rows.push_back({field,false,false,true});
                else if(field.exposed){found->field.exposed=true;found->inheritedExposure=true;}
            }
        std::vector<BlueprintPin> inferred;std::string error;
        if(m_document.variables(inferred,error,owner))for(const auto& v:inferred)
            if(blueprintVariableType(v.type)&&std::none_of(rows.begin(),rows.end(),[&](const VariableRow& r){return r.field.name==v.name;}))
                rows.push_back({{v.name,v.type,"",false},false,false});
        for(const auto& f:m_document.moduleGlobals(owner))rows.push_back({f,true,true});
        std::sort(rows.begin(),rows.end(),[](const VariableRow& a,const VariableRow& b){return a.global!=b.global?a.global<b.global:a.field.name<b.field.name;});
        return rows;
    }
    std::vector<std::string> BlueprintWorkspace::variableTypeChoices() const
    {
        if(m_graph<m_document.graphs.size()&&!m_document.widgetGraphAssets()[m_graph].empty())return {"int","float","bool","string"};
        std::vector<std::string> types;for(const auto* type:variableTypes)types.emplace_back(type);
        const auto& owner=m_document.graphs[m_graph].owner;
        for(const auto& g:m_document.graphs)if(m_document.dataType(g.name)==&g)
        {
            const auto type="BP_Data_"+g.name;types.push_back(type);
            if(g.dataRole=="struct"){types.push_back(type+"@");types.push_back("array<"+type+">");types.push_back("array<"+type+"@>");}
        }
        for(const auto& type:m_document.behaviours())if(m_document.canAttach(owner,type))types.push_back("BP_Behaviour_"+type+"@");
        return types;
    }
    void BlueprintWorkspace::resetVariableEditor(bool global)
    {
        m_variableOld.clear();m_variableName.clear();m_variableType="int";m_variableValue.clear();
        m_variableGlobal=global;m_variableInitialized=false;m_variableTypes=false;m_variableInput=1;
    }
    std::vector<size_t> BlueprintWorkspace::commentMembers(size_t comment) const
    {
        std::vector<size_t> result;const auto& g=m_document.graphs[m_graph];
        if(comment>=g.comments.size())return result;
        for(size_t i=0;i<g.nodes.size();++i)if(std::find(g.comments[comment].members.begin(),g.comments[comment].members.end(),g.nodes[i].id)!=g.comments[comment].members.end())result.push_back(i);
        return result;
    }
    BlueprintDocument::Point BlueprintWorkspace::nodeLayoutPosition(size_t node) const
    {
        const auto& n=m_document.graphs[m_graph].nodes[node];
        if(m_drag&&m_dragMoved&&std::find(m_selectedNodes.begin(),m_selectedNodes.end(),node)!=m_selectedNodes.end())return {n.x+m_dragX-m_grabX,n.y+m_dragY-m_grabY};
        if(m_layoutDragging&&!m_commentResize&&m_layoutMoved&&m_layoutLink==static_cast<size_t>(-1)&&std::binary_search(m_layoutMembers.begin(),m_layoutMembers.end(),node))
            return {n.x+(m_layoutX-m_layoutStartX)/m_zoom,n.y+(m_layoutY-m_layoutStartY)/m_zoom};
        return {n.x,n.y};
    }
    BlueprintDocument::Point BlueprintWorkspace::routeLayoutPosition(size_t wire,size_t point) const
    {
        const auto& l=m_document.graphs[m_graph].links[wire];const auto& p=l.route[point];
        if(m_drag&&m_dragMoved&&std::find(m_selectedNodes.begin(),m_selectedNodes.end(),l.from)!=m_selectedNodes.end()&&std::find(m_selectedNodes.begin(),m_selectedNodes.end(),l.to)!=m_selectedNodes.end())return {p.x+m_dragX-m_grabX,p.y+m_dragY-m_grabY};
        if(m_layoutDragging&&m_layoutMoved)
        {
            if(m_layoutLink==wire&&m_layoutPoint==point)return {(m_layoutX-kLeft-m_x)/m_zoom,(m_layoutY-kTop-m_y)/m_zoom};
            if(!m_commentResize&&m_layoutLink==static_cast<size_t>(-1)&&std::binary_search(m_layoutMembers.begin(),m_layoutMembers.end(),l.from)&&std::binary_search(m_layoutMembers.begin(),m_layoutMembers.end(),l.to))
                return {p.x+(m_layoutX-m_layoutStartX)/m_zoom,p.y+(m_layoutY-m_layoutStartY)/m_zoom};
        }
        return p;
    }
    void BlueprintWorkspace::resizedComment(float& x,float& y,float& w,float& h) const
    {
        x=m_commentX;y=m_commentY;w=m_commentW;h=m_commentH;
        const float dx=(m_layoutX-m_layoutStartX)/m_zoom,dy=(m_layoutY-m_layoutStartY)/m_zoom;
        if(m_commentResize&1u){const float delta=std::min(dx,w-80.f);x+=delta;w-=delta;}
        if(m_commentResize&2u)w=std::max(80.f,w+dx);
        if(m_commentResize&4u){const float delta=std::min(dy,h-48.f);y+=delta;h-=delta;}
        if(m_commentResize&8u)h=std::max(48.f,h+dy);
    }
    bool BlueprintWorkspace::commentBounds(size_t comment,float& x,float& y,float& w,float& h) const
    {
        const auto& item=m_document.graphs[m_graph].comments[comment];
        if((m_layoutDragging&&m_commentResize&&m_layoutComment==comment)||item.width>0)
        {
            float gx=item.x,gy=item.y,gw=item.width,gh=item.height;
            if(m_layoutDragging&&m_layoutComment==comment&&m_commentResize)resizedComment(gx,gy,gw,gh);
            else if(m_layoutDragging&&m_layoutComment==comment&&m_layoutMoved){gx+=(m_layoutX-m_layoutStartX)/m_zoom;gy+=(m_layoutY-m_layoutStartY)/m_zoom;}
            x=kLeft+m_x+gx*m_zoom;y=kTop+m_y+gy*m_zoom;w=gw*m_zoom;h=gh*m_zoom;return true;
        }
        const auto members=commentMembers(comment);if(members.empty())return false;
        float left=1000000.f,top=1000000.f,right=-1000000.f,bottom=-1000000.f;
        for(const auto i:members)
        {
            const auto n=nodeLayoutPosition(i);left=std::min(left,n.x);top=std::min(top,n.y);
            right=std::max(right,n.x+m_rows[i].width);bottom=std::max(bottom,n.y+m_rows[i].height);
        }
        x=kLeft+m_x+(left-18)*m_zoom;y=kTop+m_y+(top-44)*m_zoom;w=(right-left+36)*m_zoom;h=(bottom-top+62)*m_zoom;return true;
    }
    size_t BlueprintWorkspace::hitWire(float x,float y,size_t* segment) const
    {
        float best=9.f;size_t found=static_cast<size_t>(-1);
        for(size_t i=0;i<m_document.graphs[m_graph].links.size();++i)
        {
            std::vector<size_t> segments;const auto points=wireRoute(i,&segments);
            for(size_t j=1;j<points.size();++j){const auto& a=points[j-1];const auto& b=points[j];const float dx=b.x-a.x,dy=b.y-a.y,len=dx*dx+dy*dy;if(!len)continue;const float t=std::clamp(((x-a.x)*dx+(y-a.y)*dy)/len,0.f,1.f),dist=std::hypot(x-a.x-t*dx,y-a.y-t*dy);if(dist<best){best=dist;found=i;if(segment)*segment=segments[j-1];}}
        }
        return found;
    }
    std::vector<BlueprintWorkspace::FindResult> BlueprintWorkspace::findResults() const
    {
        const auto lower=[](std::string value){for(char& ch:value)ch=static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));return value;};
        std::vector<FindResult> results;const auto query=lower(m_findText);
        if(query.empty())return results;
        for(size_t i=0;i<m_document.graphs.size();++i)
        {
            const auto& g=m_document.graphs[i];const auto prefix=g.owner+"/"+g.name;
            if(lower(prefix).find(query)!=std::string::npos)results.push_back({i,static_cast<size_t>(-1),prefix});
            for(size_t j=0;j<g.nodes.size();++j){const auto& n=g.nodes[j];std::string hay=title(n)+" "+n.kind+" "+n.ref+" "+n.comment;for(const auto& v:n.values)hay+=" "+v.pin+" "+v.value;if(lower(hay).find(query)!=std::string::npos)results.push_back({i,j,prefix+" / "+title(n)});}
            for(const auto& item:g.comments)if(lower(item.title).find(query)!=std::string::npos){size_t node=static_cast<size_t>(-1);for(size_t j=0;j<g.nodes.size();++j)if(std::find(item.members.begin(),item.members.end(),g.nodes[j].id)!=item.members.end()){node=j;break;}results.push_back({i,node,prefix+" / Comment: "+item.title});}
        }
        return results;
    }
    void BlueprintWorkspace::openFindResult(const FindResult& result,Input& input)
    {
        selectGraph(result.graph);m_focus=0;input.setTyping(false);
        if(result.node<m_rows.size()){m_selection=result.node;m_selectedNodes={result.node};const auto& n=m_document.graphs[m_graph].nodes[result.node];m_x=(graphAreaLeft()+graphAreaRight())*0.5f-kLeft-(n.x+m_rows[result.node].width*0.5f)*m_zoom;m_y=(graphAreaTop()+tabTop())*0.5f-kTop-(n.y+m_rows[result.node].height*0.5f)*m_zoom;}
    }
    std::vector<BlueprintDocument::Point> BlueprintWorkspace::wireRoute(size_t link,std::vector<size_t>* segments) const
    {
        const auto& g=m_document.graphs[m_graph];const auto& l=g.links[link];const auto& pins=m_wirePins[link];
        const auto from=nodeLayoutPosition(l.from),to=nodeLayoutPosition(l.to);
        const float x1=kLeft+m_x+(from.x+m_rows[l.from].width)*m_zoom,y1=kTop+m_y+(from.y+pinY(pins.output))*m_zoom;
        const float x2=kLeft+m_x+to.x*m_zoom,y2=kTop+m_y+(to.y+pinY(pins.input))*m_zoom;
        std::vector<BlueprintDocument::Point> anchors{{x1,y1}};
        for(size_t i=0;i<l.route.size();++i){const auto p=routeLayoutPosition(link,i);anchors.push_back({kLeft+m_x+p.x*m_zoom,kTop+m_y+p.y*m_zoom});}
        anchors.push_back({x2,y2});
        const float top=kTop+m_y+std::min(from.y,to.y)*m_zoom;
        const float bottom=kTop+m_y+std::max(from.y+m_rows[l.from].height,to.y+m_rows[l.to].height)*m_zoom;
        const float left=kLeft+m_x+std::min(from.x,to.x)*m_zoom;
        const float right=kLeft+m_x+std::max(from.x+m_rows[l.from].width,to.x+m_rows[l.to].width)*m_zoom;
        return blueprintGraphWire(anchors,m_wireStyle,m_zoom,top,bottom,segments,left,right);
    }
    std::vector<std::string> BlueprintWorkspace::namedSceneTargets() const
    {
        std::vector<std::string> names;
        const auto& current=m_document.graphs[m_graph];
        for(const auto& graph:m_document.graphs)
        {
            if(graph.owner!=current.owner)continue;
            for(size_t i=0;i<graph.nodes.size();++i)
            {
                const auto& n=graph.nodes[i];if(n.kind!="spawn:box"&&n.kind!="spawn:plane")continue;
                if(std::any_of(graph.links.begin(),graph.links.end(),[&](const BlueprintDocument::Link& l){return l.to==i&&l.input=="name";}))continue;
                std::string label=n.kind=="spawn:box"?"Box":"Floor";
                for(const auto& v:n.values)if(v.pin=="name")label=v.value;
                if(!label.empty()&&std::find(names.begin(),names.end(),label)==names.end())names.push_back(label);
            }
        }
        std::sort(names.begin(),names.end());return names;
    }
    std::vector<BlueprintWorkspace::InputDetail> BlueprintWorkspace::inputDetails(size_t node) const
    {
        std::vector<InputDetail> details;
        if(m_graph>=m_document.graphs.size())return details;
        const auto& g=m_document.graphs[m_graph];if(node>=g.nodes.size())return details;
        const auto& n=g.nodes[node];BlueprintNodeSpec spec;if(!m_document.nodeSpec(g,n,spec))return details;
        for(const auto& p:spec.inputs)
        {
            if(p.type=="exec")continue;
            InputDetail row{p.name,p.type,"Not set","Required",false};
            const auto wire=std::find_if(g.links.begin(),g.links.end(),[&](const BlueprintDocument::Link& l){return l.to==node&&l.input==p.name;});
            if(wire!=g.links.end())
            {row.value=title(g.nodes[wire->from])+" / "+wire->output;row.origin="Connected";}
            else
            {
                row.editable=blueprintInputLiteralType(p.type);
                const auto custom=std::find_if(n.values.begin(),n.values.end(),[&](const BlueprintDocument::InputValue& v){return v.pin==p.name;});
                const auto fallback=std::find_if(spec.defaults.begin(),spec.defaults.end(),[&](const BlueprintPin& d){return d.name==p.name;});
                if(custom!=n.values.end()){row.value=custom->value;row.origin="Custom";}
                else if(fallback!=spec.defaults.end())
                {
                    row.value=fallback->type;row.origin="Default";
                    const auto prefix=p.type+"(";
                    if(row.value.rfind(prefix,0)==0&&row.value.ends_with(")"))row.value=row.value.substr(prefix.size(),row.value.size()-prefix.size()-1);
                    if(row.value=="dt"&&p.type=="float")row.value="Event delta time";
                }
                else if(n.kind=="actor:spawn-asset"&&p.name.rfind("spawn_",0)==0)
                {
                    const auto id=std::find_if(n.values.begin(),n.values.end(),[](const BlueprintDocument::InputValue& v){return v.pin=="id";});
                    if(id!=n.values.end())for(const auto& field:m_document.actorSpawnFields(id->value))if("spawn_"+field.name==p.name)
                    {row.value=field.initialized?field.value:"Native default";row.origin="Class default";break;}
                }
                else if(!row.editable)row.value="Connect a wire";
            }
            details.push_back(std::move(row));
        }
        return details;
    }
    namespace
    {
        Color spectrum(float h,float s,float v,float a=1.f)
        {
            h=std::clamp(h,0.f,1.f)*6.f;const float c=v*s,k=c*(1.f-std::abs(std::fmod(h,2.f)-1.f)),m=v-c;
            if(h<1)return {c+m,k+m,m,a};
            if(h<2)return {k+m,c+m,m,a};
            if(h<3)return {m,c+m,k+m,a};
            if(h<4)return {m,k+m,c+m,a};
            if(h<5)return {k+m,m,c+m,a};
            return {c+m,m,k+m,a};
        }
        void spectrumCoordinates(Color c,float& h,float& s,float& v)
        {
            v=std::max({c.r,c.g,c.b});const float lo=std::min({c.r,c.g,c.b}),delta=v-lo;s=v>0?delta/v:0;h=0;
            if(delta>0){if(v==c.r)h=std::fmod((c.g-c.b)/delta+6.f,6.f);else if(v==c.g)h=(c.b-c.r)/delta+2.f;else h=(c.r-c.g)/delta+4.f;h/=6.f;}
        }
        std::string spectrumHex(Color c)
        {
            const auto byte=[](float n){return static_cast<unsigned>(std::round(std::clamp(n,0.f,1.f)*255.f));};
            return blueprintRGBHex(0x1000000u|(byte(c.r)<<16)|(byte(c.g)<<8)|byte(c.b));
        }
    }
    void BlueprintWorkspace::startRGB(const std::string& value,bool alpha,float opacity)
    {
        m_rgbOpen=true;m_rgbReplace=true;m_rgbApplied=false;m_rgbAlphaEnabled=alpha;m_rgbAlpha=std::clamp(opacity,0.f,1.f);m_rgbText=value.empty()?"FFFFFF":value;
    }
    bool BlueprintWorkspace::updateRGB(Input& input,float x,float y,bool left,bool click,unsigned& colour)
    {
        if(!m_rgbOpen)return false;
        if(click&&(!in(x,y,370,105,910,615)||in(x,y,770,565,890,603))){m_rgbOpen=false;return true;}
        unsigned current=0;blueprintParseRGB(m_rgbText,current);const Color base=rgbColour(current,{1,1,1,1});float h=0,s=0,v=1;spectrumCoordinates(base,h,s,v);
        if(left&&in(x,y,390,148,790,378)){h=std::clamp((x-390)/400.f,0.f,1.f);s=1.f-std::clamp((y-148)/230.f,0.f,1.f);m_rgbText=spectrumHex(spectrum(h,s,v));m_rgbReplace=true;}
        if(left&&in(x,y,390,395,890,419)){v=std::clamp((x-390)/500.f,0.f,1.f);m_rgbText=spectrumHex(spectrum(h,s,v));m_rgbReplace=true;}
        if(m_rgbAlphaEnabled&&left&&in(x,y,390,434,890,458))m_rgbAlpha=std::clamp((x-390)/500.f,0.f,1.f);
        if(click&&in(x,y,390,477,890,515))m_rgbReplace=true;
        bool apply=click&&in(x,y,640,565,760,603);
        for(u32 i=0;i<input.typedCount();++i){const auto ch=input.typed(i);if(ch==13){apply=true;break;}if(ch==8){if(m_rgbReplace)m_rgbText.clear();else if(!m_rgbText.empty())m_rgbText.pop_back();m_rgbReplace=false;}else if(ch<128&&std::string("0123456789abcdefABCDEF#").find(static_cast<char>(ch))!=std::string::npos){if(m_rgbReplace){m_rgbText.clear();m_rgbReplace=false;}appendCharacter(m_rgbText,ch,7);}}
        if(click&&in(x,y,390,565,510,603)){colour=0;m_rgbApplied=true;m_rgbOpen=false;return true;}
        if(apply){unsigned value;if(blueprintParseRGB(m_rgbText,value)){colour=value;m_rgbText=blueprintRGBHex(value);m_rgbApplied=true;m_rgbOpen=false;}else m_status="Enter six hexadecimal RGB digits (optional #).";}
        return true;
    }
    void BlueprintWorkspace::drawRGB(Canvas& c)
    {
        c.rect(0,0,1280,720,{0,0,0,0.48f});c.roundRect(370,105,540,510,7,{0.12f,0.16f,0.21f,1});c.text(*m_font,"COLOUR PICKER",390,116,accent);
        unsigned packed=0;blueprintParseRGB(m_rgbText,packed);const Color base=rgbColour(packed,{1,1,1,1});float h=0,s=0,v=1;spectrumCoordinates(base,h,s,v);
        for(unsigned y=0;y<24;++y)for(unsigned x=0;x<60;++x){const float hh=static_cast<float>(x)/59.f,ss=1.f-static_cast<float>(y)/23.f;c.rect(390.f+400.f*static_cast<float>(x)/60.f,148.f+230.f*static_cast<float>(y)/24.f,400.f/60.f+0.5f,230.f/24.f+0.5f,spectrum(hh,ss,v));}
        c.ring(390+400*h,148+230*(1-s),7,2,{0,0,0,1});c.ring(390+400*h,148+230*(1-s),9,1,{1,1,1,1});
        for(unsigned y=0;y<12;++y)for(unsigned x=0;x<5;++x)c.rect(806.f+16.f*static_cast<float>(x),148.f+19.f*static_cast<float>(y),16,19,(x+y)%2?Color{0.32f,0.32f,0.32f,1}:Color{0.7f,0.7f,0.7f,1});
        c.rect(806,148,80,228,{base.r,base.g,base.b,m_rgbAlphaEnabled?m_rgbAlpha:1.f});
        for(unsigned j=0;j<64;++j){const float f=static_cast<float>(j)/63.f;c.rect(390.f+500.f*static_cast<float>(j)/64.f,395,500.f/64.f+0.5f,24,spectrum(h,s,f));if(m_rgbAlphaEnabled){const float xx=390.f+500.f*static_cast<float>(j)/64.f;c.rect(xx,434,500.f/64.f+0.5f,24,j%2?Color{0.3f,0.3f,0.3f,1}:Color{0.7f,0.7f,0.7f,1});c.rect(xx,434,500.f/64.f+0.5f,24,{base.r,base.g,base.b,f});}}
        c.ring(390+500*v,407,7,2,text);if(m_rgbAlphaEnabled)c.ring(390+500*m_rgbAlpha,446,7,2,text);
        c.roundRect(390,477,500,38,4,{0.24f,0.35f,0.48f,1});drawEntryText(c,("HEX  "+m_rgbText).c_str(),400,486,text,true);
        const auto byte=[](float n){return static_cast<unsigned>(std::round(std::clamp(n,0.f,1.f)*255.f));};
        const auto channels="R "+std::to_string(byte(base.r))+"    G "+std::to_string(byte(base.g))+"    B "+std::to_string(byte(base.b))+(m_rgbAlphaEnabled?"    Alpha "+std::to_string(static_cast<unsigned>(std::round(m_rgbAlpha*100)))+"%":"");
        c.text(*m_font,channels.c_str(),390,520,text);c.text(*m_font,"Enter = Apply | Escape = Cancel",390,542,muted);
        c.roundRect(390,565,120,38,4,{0.22f,0.31f,0.43f,1});c.text(*m_font,"Default",450,574,text,Align::Center);
        c.roundRect(640,565,120,38,4,{0.19f,0.4f,0.3f,1});c.text(*m_font,"Apply",700,574,text,Align::Center);
        c.roundRect(770,565,120,38,4,{0.22f,0.31f,0.43f,1});c.text(*m_font,"Cancel",830,574,text,Align::Center);
    }
    void BlueprintWorkspace::beginNodeEditor(size_t node,Input& input)
    {
        if(m_graph>=m_document.graphs.size()||node>=m_document.graphs[m_graph].nodes.size())return;
        m_selection=node;m_selectedNodes={node};clearWire();cancelDrag();m_nodeClickTime=-1;
        m_inspectorRows=inputDetails(node);const auto& n=m_document.graphs[m_graph].nodes[node];
        m_inspectorLiteral=n.kind.rfind("literal:",0)==0;
        if(m_inspectorLiteral)m_inspectorRows.insert(m_inspectorRows.begin(),InputDetail{"Value",n.kind.substr(8),n.ref,"Custom",true});
        m_inspectorRows.insert(m_inspectorRows.begin(),InputDetail{"Comment","text",n.comment,"Node",true});
        m_inspectorRows.insert(m_inspectorRows.begin(),InputDetail{"Display name","text",m_document.nodeDisplayName(m_graph,n),"Shared",true});
        m_inspectorColour=n.colour;m_inspectorColourChanged=false;
        m_inspectorDraft.clear();for(const auto& row:m_inspectorRows)m_inspectorDraft.push_back(row.origin=="Required"||row.value=="Event delta time"||row.value=="Native default"?"":row.value);
        m_inspectorChanged.assign(m_inspectorRows.size(),false);m_inspectorFirst=0;m_inspectorRow=static_cast<size_t>(-1);
        m_focus=15;input.setTyping(true);m_status="Apply changes together. Clear display name to restore default. Connected inputs are read-only.";NX_INFO("Blueprint Studio: Edit Node opened");
    }
    bool BlueprintWorkspace::applyNodeEditor(Input& input)
    {
        std::vector<BlueprintDocument::InputValue> values;const std::string* literalValue=nullptr;
        for(size_t i=2;i<m_inspectorRows.size();++i)if(m_inspectorChanged[i])
        {if(i==2&&m_inspectorLiteral)literalValue=&m_inspectorDraft[i];else values.push_back({m_inspectorRows[i].name,m_inspectorDraft[i]});}
        if(!m_document.editNodeValues(m_graph,m_selection,values,literalValue,m_status,m_inspectorChanged[0]?&m_inspectorDraft[0]:nullptr,m_inspectorChanged[1]?&m_inspectorDraft[1]:nullptr,m_inspectorColourChanged?&m_inspectorColour:nullptr))return false;
        m_focus=0;input.setTyping(false);clearWire();rebuildPins();filterCatalogue();m_diagnostic={};m_status="Node edits applied.";return true;
    }
    bool BlueprintWorkspace::removeSelectedNode(Input& input)
    {
        if(m_graph>=m_document.graphs.size())return false;
        const auto& graph=m_document.graphs[m_graph];m_deleteSelection=m_selectedNodes;
        if(m_deleteSelection.empty()&&m_selection<graph.nodes.size())m_deleteSelection.push_back(m_selection);
        m_deleteSelection.erase(std::remove_if(m_deleteSelection.begin(),m_deleteSelection.end(),[&](size_t n){return n>=graph.nodes.size()||graph.nodes[n].kind=="entry";}),m_deleteSelection.end());
        if(m_deleteSelection.empty()){m_status="Select a deletable node. Event entry is protected.";return false;}
        m_skipDeleteConfirmation=false;
        if(!m_confirmDelete)return confirmNodeDeletion(input);
        m_focus=25;input.setTyping(false);m_status="Confirm node deletion; Undo restores deleted nodes.";return true;
    }
    bool BlueprintWorkspace::confirmNodeDeletion(Input& input)
    {
        if(!m_document.deleteNodes(m_graph,m_deleteSelection,m_status))return false;
        if(m_skipDeleteConfirmation)m_confirmDelete=false;
        const auto count=m_deleteSelection.size();m_deleteSelection.clear();m_skipDeleteConfirmation=false;
        m_focus=0;input.setTyping(false);m_selection=static_cast<size_t>(-1);m_selectedNodes.clear();clearWire();rebuildPins();filterCatalogue();m_diagnostic={};
        m_status=count==1?"Node deleted. Undo restores it.":"Selected nodes deleted. Undo restores them.";return true;
    }
    bool BlueprintWorkspace::beginInputEdit(size_t node,const std::string& pin,Input& input)
    {
        const auto details=inputDetails(node);
        const auto found=std::find_if(details.begin(),details.end(),[&](const InputDetail& d){return d.name==pin;});
        if(found==details.end()||!found->editable)return false;
        m_selection=node;m_editPin=pin;m_editType=found->type;m_edit.clear();
        for(const auto& v:m_document.graphs[m_graph].nodes[node].values)if(v.pin==pin)m_edit=v.value;
        prepareInputEditor(node);clearWire();m_focus=6;input.setTyping(true);
        m_status=m_inputComponents.empty()?"Enter a typed value. Drag the pin to connect a node.":"Click a component or use Tab to move between fields.";
        return true;
    }
    void BlueprintWorkspace::prepareInputEditor(size_t node)
    {
        m_inputComponents.clear();m_inputChoices.clear();m_inputChoiceFirst=m_inputComponent=0;m_inputReplace=true;m_inputEnum=m_inputEnumMenu=false;
        const auto& graph=m_document.graphs[m_graph];const auto& n=graph.nodes[node];
        const auto labels=blueprintInputComponentLabels(m_editType);
        if(!labels.empty())
        {
            std::string value=m_edit;
            if(value.empty())
            {
                BlueprintNodeSpec spec;
                if(m_document.nodeSpec(graph,n,spec))for(const auto& d:spec.defaults)if(d.name==m_editPin&&d.type.rfind(m_editType+"(",0)==0&&d.type.ends_with(")"))
                    value=d.type.substr(m_editType.size()+1,d.type.size()-m_editType.size()-2);
            }
            if(!blueprintInputComponents(m_editType,value,m_inputComponents))
            {m_inputComponents.assign(labels.size(),"0");if(m_editType=="Color"||m_editType=="Quat")m_inputComponents[3]="1";}
        }
        m_inputChoices=blueprintEnumChoices(m_editType);m_inputEnum=!m_inputChoices.empty();
        if(!m_inputChoices.empty()&&m_edit.empty())
        {
            BlueprintNodeSpec spec;
            if(m_document.nodeSpec(graph,n,spec))for(const auto& d:spec.defaults)
                if(d.name==m_editPin&&blueprintEnumValue(m_editType,d.type))m_edit=d.type;
        }
        if(n.kind=="camera:orbit-timed"&&m_editPin=="name")m_inputChoices=namedSceneTargets();
    }
    void BlueprintWorkspace::openSceneBrowser(Input& input)
    {
        m_sceneBrowserOwner=m_document.moduleForOwner(m_document.graphs[m_graph].owner);
        if(m_sceneBrowserOwner.empty())m_sceneBrowserOwner=m_document.screens().front();
        m_sceneBrowserAsset.clear();m_sceneFirst=m_sceneAssetFirst=0;m_sceneNaming=false;m_focus=22;input.setTyping(false);
        m_status="Select a scene or shared camera sequence.";
    }
    bool BlueprintWorkspace::beginSequenceAsset(const std::string& id,Input& input)
    {
        if(!m_document.cameraSequenceKeys(id,m_sequenceKeys,m_status))return false;
        m_sequenceAsset=id;m_sequenceKey=0;m_sequenceTime=0;m_sequenceLast=0;m_sequenceZoom=1;m_sequenceOffset=0;m_sequenceCurveTrack=0;m_sequenceCurveDragging=false;m_sequencePlaying=m_sequenceScrub=m_sequenceMoving=false;m_sequenceField=-1;m_focus=21;input.setTyping(true);clearWire();m_status="Editing reusable cinematic; all linked nodes use these keys.";return true;
    }
    void BlueprintWorkspace::updateSceneBrowser(Services& s,float x,float y,bool click)
    {
        auto& input=*s.input;const auto scenes=m_document.screens();std::vector<const BlueprintDocument::VisualAsset*> assets;
        for(const auto& asset:m_document.visualAssets())if(asset.kind=="sequence")assets.push_back(&asset);
        if(click&&(!in(x,y,100,64,1180,658)||in(x,y,1030,610,1160,646))){m_focus=0;input.setTyping(false);return;}
        if(m_sceneNaming)
        {
            bool apply=click&&in(x,y,830,556,980,590);
            if(click&&in(x,y,990,556,1140,590)){m_sceneNaming=false;input.setTyping(false);return;}
            for(u32 i=0;i<input.typedCount();++i){const auto ch=input.typed(i);if(ch==13){apply=true;break;}if(ch==8&&!m_sceneNameDraft.empty())m_sceneNameDraft.pop_back();else if(ch>=32)appendCharacter(m_sceneNameDraft,ch,128);}
            if(apply){if(m_document.renameVisualAsset(m_sceneBrowserAsset,m_sceneNameDraft,m_status)){m_sceneNaming=false;input.setTyping(false);}}return;
        }
        m_sceneFirst=std::min(m_sceneFirst,scenes.size()>8?scenes.size()-8:0);m_sceneAssetFirst=std::min(m_sceneAssetFirst,assets.size()>8?assets.size()-8:0);
        if(in(x,y,120,160,450,520)){if(input.wheel()<0&&m_sceneFirst+8<scenes.size())++m_sceneFirst;if(input.wheel()>0&&m_sceneFirst)--m_sceneFirst;}
        if(in(x,y,470,160,1150,520)){if(input.wheel()<0&&m_sceneAssetFirst+8<assets.size())++m_sceneAssetFirst;if(input.wheel()>0&&m_sceneAssetFirst)--m_sceneAssetFirst;}
        if(!click)return;
        if(in(x,y,120,160,450,512)){const auto at=m_sceneFirst+static_cast<size_t>((y-160)/44);if(at<scenes.size())m_sceneBrowserOwner=scenes[at];return;}
        if(in(x,y,470,160,1150,512)){const auto at=m_sceneAssetFirst+static_cast<size_t>((y-160)/44);if(at<assets.size())m_sceneBrowserAsset=assets[at]->id;return;}
        if(in(x,y,640,582,840,616)){m_focus=24;input.setTyping(false);m_status="Validate or export this project.";return;}
        if(in(x,y,120,582,450,616)){m_actionName="Jump";m_actionKey="Space";m_actionButton=8;m_actionField=0;m_actionFirst=0;m_focus=23;input.setTyping(true);m_status="Create a named held-input query.";return;}
        if(in(x,y,120,540,280,574)){for(size_t i=0;i<m_document.graphs.size();++i)if(m_document.graphs[i].owner==m_sceneBrowserOwner&&m_document.graphs[i].name=="update"){selectGraph(i);m_focus=0;input.setTyping(false);return;}}
        if(in(x,y,290,540,450,574)){m_focus=7;m_edit.clear();input.setTyping(true);m_status="New scene: enter a lowercase ID.";return;}
        if(in(x,y,470,540,630,574)){std::string id;if(m_document.createVisualAsset("sequence",id,m_status)){m_sceneBrowserAsset=id;beginSequenceAsset(id,input);}return;}
        if(in(x,y,640,540,800,574)&&!m_sceneBrowserAsset.empty()){beginSequenceAsset(m_sceneBrowserAsset,input);return;}
        if(in(x,y,810,540,970,574)&&!m_sceneBrowserAsset.empty()){size_t g=0,n=0;if(m_document.placeCameraSequence(m_sceneBrowserOwner,m_sceneBrowserAsset,g,n,m_status)){selectGraph(g);m_selection=n;m_selectedNodes={n};m_focus=0;input.setTyping(false);m_status="Placed cinematic. Connect execution and Play trigger."; }return;}
        if(in(x,y,980,540,1150,574)&&!m_sceneBrowserAsset.empty()){if(const auto* asset=m_document.visualAsset(m_sceneBrowserAsset)){m_sceneNameDraft=asset->title;m_sceneNaming=true;input.setTyping(true);}return;}
        if(in(x,y,470,582,630,616)&&!m_sceneBrowserAsset.empty()){if(m_document.removeVisualAsset(m_sceneBrowserAsset,m_status))m_sceneBrowserAsset.clear();}
    }
    void BlueprintWorkspace::updateInputActions(Services& s,float x,float y,bool click)
    {
        auto& input=*s.input;const auto actions=m_document.inputActions();
        if(click&&in(x,y,1000,600,1150,638)){m_focus=22;input.setTyping(false);return;}
        if(in(x,y,120,176,450,516)){if(input.wheel()<0&&m_actionFirst+8<actions.size())++m_actionFirst;if(input.wheel()>0&&m_actionFirst)--m_actionFirst;}
        if(click&&in(x,y,120,176,450,512)){const auto i=m_actionFirst+static_cast<size_t>((y-176)/42);if(i<actions.size()){m_actionName=actions[i].name;m_actionKey=actions[i].key;m_actionButton=actions[i].button;m_actionField=0;}return;}
        if(click&&in(x,y,120,540,450,574)){m_actionName.clear();m_actionKey="Space";m_actionButton=8;m_actionField=1;return;}
        if(click&&in(x,y,480,180,1140,220))m_actionField=1;
        if(click&&in(x,y,480,260,1140,300))m_actionField=2;
        if(click&&in(x,y,480,344,1140,386)){m_actionButton=(m_actionButton+1)%15;m_actionField=0;}
        if(click&&in(x,y,480,400,800,434)){m_actionKey="None";m_actionField=0;}
        bool apply=click&&in(x,y,820,540,1140,574);
        for(u32 i=0;i<input.typedCount();++i){const auto ch=input.typed(i);if(ch==13){apply=true;break;}if(!m_actionField)continue;auto& value=m_actionField==1?m_actionName:m_actionKey;if(ch==8&&!value.empty())value.pop_back();else if(ch>=32)appendCharacter(value,ch,58);}
        if(apply&&m_document.setInputAction(m_actionName,m_actionKey,m_actionButton,m_status)){m_actionField=0;rebuildPins();filterCatalogue();m_status="Saved Input_"+m_actionName+". Add its shared function call to your Blueprint.";}
    }
    void BlueprintWorkspace::drawInputActions(Canvas& c)
    {
        static const char* buttons[]={"D-pad up","D-pad down","D-pad left","D-pad right","Start","Back","Left stick","Right stick","A","B","X","Y","Left shoulder","Right shoulder","None"};
        c.roundRect(100,64,1080,594,8,{0.15f,0.17f,0.20f,1});c.text(*m_font,"INPUT ACTION EDITOR / HELD QUERIES",120,78,accent);
        c.text(*m_font,"Project-scoped keyboard and controller 1 bindings. Stored as shared Blueprint functions.",120,110,muted);
        const auto button=[&](float x,float y,float width,const char* label){c.roundRect(x,y,width,34,4,studioAction);c.text(*m_font,label,x+width/2,y+7,text,Align::Center);};
        const auto actions=m_document.inputActions();c.text(*m_font,"NAMED ACTIONS",120,150,accent);
        for(size_t i=0;i<8&&m_actionFirst+i<actions.size();++i){const auto& a=actions[m_actionFirst+i];const float yy=176.f+42.f*static_cast<float>(i);c.rect(120,yy,330,38,a.name==m_actionName?Color{0.20f,0.34f,0.47f,1}:Color{0.20f,0.23f,0.27f,1});c.clip(128,yy,314,38);c.text(*m_font,a.name.c_str(),132,yy+4,text);c.text(*m_font,(a.key+" / "+buttons[a.button]).c_str(),132,yy+20,muted);c.noClip();}
        if(actions.empty())c.text(*m_font,"No input actions yet.",132,190,muted);
        c.text(*m_font,"Action name (identifier)",480,152,accent);c.roundRect(480,180,660,40,4,m_actionField==1?Color{0.24f,0.35f,0.48f,1}:Color{0.20f,0.23f,0.27f,1});drawEntryText(c,m_actionName.c_str(),492,190,text,m_actionField==1);
        c.text(*m_font,"Keyboard (e.g. Space, E, Shift, or None)",480,232,accent);c.roundRect(480,260,660,40,4,m_actionField==2?Color{0.24f,0.35f,0.48f,1}:Color{0.20f,0.23f,0.27f,1});drawEntryText(c,m_actionKey.c_str(),492,270,text,m_actionField==2);
        c.text(*m_font,"Controller button / click to cycle",480,316,accent);button(480,344,660,buttons[m_actionButton]);button(480,400,320,"Disable keyboard");
        c.text(*m_font,"Returns true while either binding is held.",480,462,muted);c.text(*m_font,"Use the Input_ action in the shared function catalogue.",480,486,muted);
        button(120,540,330,"+ New action");button(820,540,320,"Apply binding");button(1000,600,150,"Back");
        c.clip(120,600,865,42);c.text(*m_font,m_status.c_str(),120,610,muted);c.noClip();
    }
    void BlueprintWorkspace::updateBuildManager(Services& s,float x,float y,bool click)
    {
        if(!click)return;
        if(in(x,y,140,600,425,638)){m_focus=27;return;}
        if(in(x,y,435,600,720,638)){m_focus=28;return;}
        if(in(x,y,1000,600,1150,638)){m_focus=22;return;}
        if(in(x,y,140,420,470,455)||in(x,y,480,420,790,455)||in(x,y,800,420,1140,455))
        {
            auto target=m_document.target();
            if(x<470)target.platform=(target.platform+1)%BlueprintTarget::platformCount;
            else if(x<790){if(!target.xbox())return;target.ram=target.ram==64?128:target.ram==128?256:64;}
            else target.resolution=(target.resolution+1)%BlueprintTarget::resolutionCount;
            if(m_document.setTarget(target))m_status=target.warning();
            return;
        }
        if(in(x,y,140,275,1140,330)){compileAndExport(s);return;}
        const bool validate=in(x,y,140,195,1140,250),package=in(x,y,140,355,1140,410);
        if(!validate&&!package)return;
        std::vector<BlueprintScreenOutput> outputs;BlueprintLocation location;m_diagnostic={};
        if(!compileBlueprintProject(m_document,outputs,m_status,&location)){focusDiagnostic(location);m_focus=0;return;}
        if(!validateProject(s,outputs)){m_focus=0;return;}
        if(validate)
        {
            m_targetAudit.clear();
            if(!auditTargetAssets(s,m_targetAudit)){m_status="Integrity check failed: "+m_targetAudit;return;}
            m_status="Script integrity passed ("+std::to_string(outputs.size())+" scenes). "+m_targetAudit+" | Xbox/runtime fit UNVERIFIED.";
            return;
        }
        std::string file;
        for(unsigned i=1;i<=10000;++i){const auto candidate="blueprint-package-"+std::to_string(i)+".bp.zip";if(!s.platform->fileTime(("own/"+candidate).c_str())){file=candidate;break;}}
        if(file.empty())m_status="No free project package name.";
        else if(blueprintExportPackage(*s.platform,m_document,file,m_status))m_status="Validated and exported own/"+file;
    }
    void BlueprintWorkspace::drawBuildManager(Canvas& c)
    {
        c.roundRect(100,64,1080,594,8,{0.15f,0.17f,0.20f,1});c.text(*m_font,"BUILD & PACKAGE MANAGER",120,78,accent);
        c.text(*m_font,m_document.name.c_str(),120,111,text);
        c.text(*m_font,("Scenes: "+std::to_string(m_document.screens().size())+" | Graphs: "+std::to_string(m_document.graphs.size())+" | Linked assets: "+std::to_string(m_document.visualAssets().size())).c_str(),120,140,muted);
        const auto row=[&](float y,const char* title,const char* detail){c.roundRect(140,y,1000,55,5,studioAction);c.text(*m_font,title,154,y+6,text);c.text(*m_font,detail,154,y+28,muted);};
        row(195,"Check runtime integrity","Compile every scene; check source media readability and direct local references.");
        row(275,"Compile & export native project","Export native screen manifests, generated scripts and project media into a new folder.");
        row(355,"Validate & package editable project","Export a portable Blueprint ZIP containing the document and media.");
        const auto& target=m_document.target();
        const auto setting=[&](float x,float width,const std::string& label){c.roundRect(x,420,width,35,4,studioAction);c.clip(x+5,420,width-10,35);c.text(*m_font,label.c_str(),x+width/2,428,text,Align::Center);c.noClip();};
        setting(140,330,std::string(target.platformName())+" >");
        setting(480,310,target.xbox()?std::to_string(target.ram)+" MiB RAM >":"Platform RAM / n/a");
        setting(800,340,std::string(target.resolutionName())+" >");
        char estimate[160];std::snprintf(estimate,sizeof(estimate),"Example render surfaces: %.2f MiB (2 x RGBA8 + 1 x D32; not total runtime RAM)",static_cast<double>(target.surfaceBytes())/1048576.0);
        c.text(*m_font,estimate,140,460,muted);
        c.text(*m_font,target.warning().c_str(),140,484,{1.f,0.72f,0.22f,1.f});
        c.text(*m_font,"Exports are source/media. Actual target runtime integrity and performance remain unverified.",140,508,muted);
        c.roundRect(140,600,285,38,4,studioAction);c.text(*m_font,"Xbox Debugger",282,609,text,Align::Center);
        c.roundRect(435,600,285,38,4,studioAction);c.text(*m_font,"Play on Xbox",577,609,text,Align::Center);
        c.roundRect(1000,600,150,38,4,studioAction);c.text(*m_font,"Back",1075,609,text,Align::Center);
        c.clip(120,535,1030,58);c.paragraph(*m_font,m_status.c_str(),120,540,1020,text);c.noClip();
    }
    void BlueprintWorkspace::syncDeviceBreakpoints()
    {
        if(!m_device.ready()||!m_device.sourceIdentity()){m_deviceFeedback="Attach to a matching source-identity runtime first.";return;}
        std::vector<BlueprintScreenOutput> screens;std::string error;
        if(!compileBlueprintProject(m_document,screens,error)){m_deviceFeedback=error;return;}
        for(const auto& graph:m_document.graphs)for(const auto& node:graph.nodes)
            if(node.watch&&!node.watchCondition.empty()&&!m_device.conditionalBreakpoints())
            {m_deviceFeedback="Attached runtime does not support conditional breakpoints; update it first.";return;}
        std::string commands="{\"cmd\":\"clearBreakpoints\"}\n";size_t total=0;
        for(const auto& screen:screens)
        {
            JsonValue message;message.put("cmd")->setText("breakpoints");message.put("file")->setText(projectGameFolder(m_document.name)+"/"+screen.id+"/main.as");
            message.put("fingerprint")->setText(scriptFingerprint(screen.source.data(),screen.source.size()));
            auto* lines=message.put("lines");lines->setArray();
            auto* conditions=message.put("conditions");conditions->setArray();
            std::vector<size_t> nodes;
            for(const auto& span:screen.map)
            {
                const auto g=span.location.graph,n=span.location.node;
                if(g>=m_document.graphs.size()||n>=m_document.graphs[g].nodes.size()||!m_document.graphs[g].nodes[n].watch)continue;
                if(std::find(nodes.begin(),nodes.end(),span.firstLine)!=nodes.end())continue;
                nodes.push_back(span.firstLine);lines->add()->setNumber(static_cast<double>(span.firstLine));++total;
                const auto& condition=m_document.graphs[g].nodes[n].watchCondition;
                if(!condition.empty()){auto* item=conditions->add();item->put("line")->setNumber(static_cast<double>(span.firstLine));item->put("when")->setText(condition);}
            }
            if(!nodes.empty()){commands+=message.write(true)+"\n";message.put("file")->setText("blueprint-game/"+screen.id+"/main.as");commands+=message.write(true)+"\n";message.put("file")->setText("showcase/"+screen.id+"/main.as");commands+=message.write(true)+"\n";}
        }
        m_deviceFeedback=m_device.sendBreakpoints(commands)?"Sent "+std::to_string(total)+" guarded breakpoint lines; matching source only.":"Breakpoint request too large or unavailable.";
    }
    void BlueprintWorkspace::locateDeviceNode()
    {
        if(!m_device.paused()||m_device.fingerprint().empty()){m_deviceFeedback="Pause a matching runtime and wait for its stack.";return;}
        std::vector<BlueprintScreenOutput> screens;std::string error;
        if(!compileBlueprintProject(m_document,screens,error)){m_deviceFeedback=error;return;}
        for(const auto& screen:screens)
        {
            if(m_device.file()!=projectGameFolder(m_document.name)+"/"+screen.id+"/main.as"&&m_device.file()!="blueprint-game/"+screen.id+"/main.as"&&m_device.file()!="showcase/"+screen.id+"/main.as")continue;
            if(m_device.fingerprint()!=scriptFingerprint(screen.source.data(),screen.source.size()))
            {m_deviceFeedback="Source mismatch: re-export/deploy the current project.";return;}
            const auto location=blueprintSourceLocation(screen.map,m_device.line());
            if(location.graph>=m_document.graphs.size()||location.node>=m_document.graphs[location.graph].nodes.size())break;
            m_focus=0;focusDiagnostic(location);m_diagnostic={};
            m_status="Remote paused node (source matched): "+m_device.file()+":"+std::to_string(m_device.line());
            return;
        }
        m_deviceFeedback="No mapped Blueprint node at the remote script location.";
    }
    BlueprintLocation BlueprintWorkspace::mapRemoteLocation(const std::string& file,const std::string& fingerprint,unsigned line) const
    {
        if(fingerprint.empty()||!line)return {};
        for(size_t i=0;i<m_remoteMaps.size()&&i<m_remoteFingerprints.size();++i)
            if((file==projectGameFolder(m_document.name)+"/"+m_remoteMaps[i].id+"/main.as"||file=="blueprint-game/"+m_remoteMaps[i].id+"/main.as"||file=="showcase/"+m_remoteMaps[i].id+"/main.as")&&fingerprint==m_remoteFingerprints[i])
                return blueprintSourceLocation(m_remoteMaps[i].map,line);
        return {};
    }
    void BlueprintWorkspace::toggleRemoteTrace()
    {
        if(!m_device.ready()||!m_device.traceSupported()){m_deviceFeedback="Matching runtime with remote trace is required.";return;}
        m_device.setTrace(!m_device.tracing());m_remoteGraphHits.clear();m_remoteGap=false;
        m_deviceFeedback=m_device.tracing()?"Bounded remote trace enabled.":"Remote trace disabled.";
    }
    void BlueprintWorkspace::updateRemoteGraph(double now)
    {
        m_remoteNow=now;
        if(!m_device.ready())
        {m_remoteActorFilter.clear();m_remoteGraphHits.clear();m_remoteMaps.clear();m_remoteFingerprints.clear();m_remoteRevision=static_cast<size_t>(-1);m_remotePaused={};m_remoteStopKey.clear();return;}
        if(m_remoteRevision!=m_document.revision()||m_remoteDocumentName!=m_document.name||m_remoteAssetRoot!=m_document.assetRoot)
        {
            m_remoteRevision=m_document.revision();m_remoteDocumentName=m_document.name;m_remoteAssetRoot=m_document.assetRoot;
            m_remoteActorFilter.clear();m_remoteMaps.clear();m_remoteFingerprints.clear();m_remoteGraphHits.clear();m_remotePaused={};m_remoteStopKey.clear();
            std::string error;
            if(compileBlueprintProject(m_document,m_remoteMaps,error))
                for(auto& output:m_remoteMaps){m_remoteFingerprints.push_back(scriptFingerprint(output.source.data(),output.source.size()));output.source.clear();}
        }
        if(!m_device.traceActorIdentitySupported())m_remoteActorFilter.clear();
        m_remoteActorFilter.observeWorld(m_device.actorEpoch());
        bool gap=false;const auto hits=m_device.takeTrace(gap);if(gap||!hits.empty())m_remoteGap=gap;
        for(const auto& hit:hits)
        {
            const auto location=mapRemoteLocation(hit.file,hit.fingerprint,hit.line);
            if(location.graph>=m_document.graphs.size()||location.node>=m_document.graphs[location.graph].nodes.size())continue;
            m_remoteGraphHits.push_back({location,now,hit.run,hit.epoch,hit.entity});
            if(m_remoteGraphHits.size()>64)m_remoteGraphHits.erase(m_remoteGraphHits.begin());
        }
        while(!m_remoteGraphHits.empty()&&now-m_remoteGraphHits.front().time>0.8)m_remoteGraphHits.erase(m_remoteGraphHits.begin());
        if(!m_device.paused()){m_remotePaused={};m_remoteStopKey.clear();return;}
        m_remotePaused=mapRemoteLocation(m_device.file(),m_device.fingerprint(),m_device.line());
        if(m_remotePaused.graph>=m_document.graphs.size()||m_remotePaused.node>=m_document.graphs[m_remotePaused.graph].nodes.size())return;
        // Do not steal focus from a modal, text field, asset tab, or a graph drag.
        const auto key=m_device.file()+":"+std::to_string(m_device.line())+":"+m_device.fingerprint();
        if(!m_playing&&m_remoteFollow&&m_remoteStopKey!=key&&!m_focus&&!modalOpen()&&!m_actorEditor&&!visualTabOpen()&&!m_drag&&!m_marquee&&!m_pinMenu&&!m_quickMenu&&!m_left)
        {
            m_remoteStopKey=key;focusDiagnostic(m_remotePaused);m_diagnostic={};
            m_status="Remote paused at verified Blueprint node.";
        }
    }
    const std::string* BlueprintWorkspace::remotePinValue(size_t graph,size_t node,const std::string& pin,bool output) const
    {
        if(!m_device.paused()||m_remotePaused.graph!=graph||graph>=m_document.graphs.size()||m_device.pinValues().empty())return nullptr;
        if(!output)
        {
            for(const auto& link:m_document.graphs[graph].links)if(link.to==node&&link.input==pin)
                return remotePinValue(graph,link.from,link.output,true);
            return nullptr;
        }
        const auto name=blueprintPausedPinLocal(m_document,graph,node,pin);
        if(name.empty())return nullptr;
        for(const auto& value:m_device.pinValues())if(value.name==name)return &value.value;
        return nullptr;
    }
    void BlueprintWorkspace::drawRemoteControls(Canvas& c)
    {
        if(!m_device.ready()||!m_recoveryWarning.empty())return;
        const float y=kBottom+24;
        const char* labels[]={m_device.paused()?"Resume":"Pause","Over","Into","Out","Sync BP",m_remoteFollow?"Follow on":"Follow off","Locate","Device"};
        for(unsigned i=0;i<8;++i)
        {
            const float x=12+100.f*static_cast<float>(i);
            c.roundRect(x,y,96,21,3,studioAction);c.text(*m_font,labels[i],x+48,y+1,text,Align::Center);
        }
        if(kWidth>1120)c.text(*m_font,m_device.paused()&&m_device.pinsSupported()?(m_device.pinsCapped()?"Pin snapshot capped":"Paused pin values"):m_remoteGap?"Trace capped / gaps":"Remote debug",824,y+1,muted);
    }
    bool BlueprintWorkspace::canPushLiveSource()const
    {
        return m_document.target().xbox()&&m_device.ready()&&m_device.liveSupported()&&!m_device.paused()&&!m_device.liveBusy()&&
            !m_deployBaseline.empty()&&!m_deployRunning&&m_device.address()==m_deployHost&&m_device.launchId()==m_deployInstallId&&
            m_document.name==m_deployProject&&m_document.assetRoot==m_deployAssetRoot&&!m_device.liveFingerprint().empty();
    }
    void BlueprintWorkspace::pushLiveSource(Services& s)
    {
        if(!canPushLiveSource()){m_deviceFeedback="Attach to the current project's installed development title first; resume gameplay.";return;}
        std::vector<BlueprintScreenOutput> screens;std::string error;
        if(!compileBlueprintProject(m_document,screens,error)){m_deviceFeedback=error;return;}
        for(const auto& screen:screens)
        {
            if(screen.id!=m_device.liveScreen())continue;
            if(screen.source.size()>StudioLiveSource::limit){m_deviceFeedback="Source exceeds 128 KiB. Use deployment instead.";return;}
            if(!s.platform->showMessage("Live Link","Restart the active screen with updated script logic? Screen state resets. Installed assets and files do not change.",true))return;
            for(const auto& key:m_deployLaunchKeys)if(key.first==m_device.launchId())
            {
                m_deviceFeedback=m_device.pushLive(screen.source,key.second,s.platform->seconds())?
                    "Live Link requested. Resync watches after reload.":"Live Link could not start.";
                return;
            }
            break;
        }
        m_deviceFeedback="No matching exported screen or installation key.";
    }
    void BlueprintWorkspace::updateDetachedDebugger(Services& s)
    {
        if(m_focus!=27&&!m_detachedDebugger)return;
        if(m_deviceAddress.empty()&&!m_deployFields[3].empty())m_deviceAddress=m_deployFields[3];
        StudioDebugView view;
        view.address=m_deviceAddress;view.scanning=m_device.scanning();view.scanStatus=m_device.scanStatus();view.active=m_device.active();view.ready=m_device.ready();view.paused=m_device.paused();
        view.trace=m_device.tracing();view.traceSupported=m_device.traceSupported();view.follow=m_remoteFollow;
        view.sourceIdentity=m_device.sourceIdentity()&&!m_device.liveBusy();view.preview=m_device.previewSupported();view.actors=m_device.actorsSupported();
        view.liveUpdate=canPushLiveSource();view.watches=m_device.watchesSupported();
        view.canNavigate=!m_tileActive&&!m_playing&&(!m_focus||m_focus==27)&&!m_visualInput&&!m_actorEditor&&!visualTabOpen()&&!m_browsing&&!m_assetBrowser&&!m_drag&&!m_pinMenu&&!m_quickMenu;
        view.deployFields.assign(m_deployFields,m_deployFields+6);view.deployScreens=m_document.screens();
        view.deployContext=m_document.name+"/"+m_document.assetRoot;view.deployStatus=m_deployStatus;
        if(!view.deployScreens.empty())view.deployStart=view.deployScreens[m_deployStart%view.deployScreens.size()];
        view.deployBusy=m_deployRunning;view.deployReady=m_document.target().xbox()&&!view.deployScreens.empty()&&!m_device.active();
        view.deployUpdate=canUpdateXbox();view.deployLaunch=canLaunchXbox();
        for(const auto& watch:m_document.debugWatches()){if(!view.watchNames.empty())view.watchNames+=", ";view.watchNames+=watch;}
        auto& info=view.summary;
        info=view.ready?(view.paused?"PAUSED - game is waiting for you.":"CONNECTED - game is running."):view.active?"CONNECTING...":"NOT CONNECTED";
        info+="\r\n"+m_device.status()+"\r\n";
        info+=m_device.traceActorIdentitySupported()?"Trace can include verified actor ID + world epoch. Unassigned samples have no proven actor.\r\n":"This runtime does not report actor identities in traces; run IDs are not actors.\r\n";
        if(!view.scanStatus.empty())info+=view.scanStatus+"\r\n";
        if(!view.ready)info+="Launch the exported game on your Xbox (not the dashboard). It needs a media/debug folder. Auto-scan or enter its IPv4 address.\r\n";
        else if(view.paused)
        {
            info+="Resume game continues normally. Next statement steps over calls; Enter function steps into one; Finish function returns to its caller.\r\n";
            info+="Stopped at "+m_device.file()+":"+std::to_string(m_device.line())+"\r\n";
            info+="Use Show paused node to locate the matching Blueprint.\r\n";
            info+="\r\nVARIABLES IN THIS FUNCTION\r\n";
            for(const auto& row:m_device.variables())info+=row+"\r\n";
            info+="\r\nYOUR WATCHED VARIABLES\r\n";
            for(const auto& row:m_device.watchRows())info+=row+"\r\n";
        }
        else info+="Highlight running nodes shows recent execution on the graph without pausing. Mark nodes with Watch in Studio, then Send breakpoints to stop when they run.\r\n";
        if(!m_deviceFeedback.empty())info+="\r\nLAST ACTION: "+m_deviceFeedback+"\r\n";
        if(view.ready)
        {
            info+="\r\nXBOX PERFORMANCE (CPU timings are not CPU usage)\r\n";
            for(const auto& row:m_device.rows())info+=row+"\r\n";
            if(m_remoteActorFilter.active())info+="\r\nTrace filter: actor "+std::to_string(m_remoteActorFilter.entity)+" @"+std::to_string(m_remoteActorFilter.epoch)+" (change in Live actors; breakpoints remain global).\r\n";
            else info+="\r\nTrace filter: all actors / unassigned.\r\n";
            std::vector<size_t> matching;
            for(size_t i=0;i<m_remoteGraphHits.size();++i)
                if(m_remoteActorFilter.matches(m_remoteGraphHits[i].epoch,m_remoteGraphHits[i].entity))matching.push_back(i);
            if(!matching.empty())
            {
                info+="\r\nRECENT BLUEPRINT EXECUTION\r\n";
                const auto first=matching.size()>10?matching.size()-10:0;
                for(size_t row=first;row<matching.size();++row)
                {
                    const auto i=matching[row];
                    const auto& location=m_remoteGraphHits[i].location;
                    if(location.graph<m_document.graphs.size()&&location.node<m_document.graphs[location.graph].nodes.size())
                        info+=(m_remoteGraphHits[i].entity?"Actor "+std::to_string(m_remoteGraphHits[i].entity)+" @"+std::to_string(m_remoteGraphHits[i].epoch)+" / ":"")+"Run "+std::to_string(m_remoteGraphHits[i].run)+" / "+m_document.graphs[location.graph].name+" / "+title(m_document.graphs[location.graph].nodes[location.node])+"\r\n";
                }
            }
        }
        if(m_focus==27&&!m_deviceWatchEditing&&s.platform->openStudioDebugger(view))
        {
            m_detachedDebugger=true;m_focus=0;m_deviceAddressEditing=false;s.input->setTyping(false);
            m_status="Xbox debugger opened in a separate window. Move it to another monitor.";
        }
        if(!m_detachedDebugger)return;
        const auto command=s.platform->updateStudioDebugger(view);
        if(!studioDebugActionEnabled(command.action,view))return;
        switch(command.action)
        {
            case StudioDebugAction::Scan:m_device.scan(s.platform->seconds(),command.text.empty()?m_deviceAddress:command.text);break;
            case StudioDebugAction::ScanFtp:
                m_deployStatus.clear();m_device.scanFtp(s.platform->seconds(),command.text);break;
            case StudioDebugAction::CancelScan:m_device.cancelScan();break;
            case StudioDebugAction::SetAddress:{u32 address=0;if(netParseAddress(command.text.c_str(),address)&&address&&address!=kBroadcast)m_deviceAddress=command.text;else m_deviceFeedback="Enter a valid Xbox IPv4 address.";break;}
            case StudioDebugAction::Close:m_detachedDebugger=false;m_deployPassword="xbox";m_device.cancelScan();break;
            case StudioDebugAction::Connect:
                if(!m_device.active()){m_deviceAddress=command.text;m_deviceFeedback.clear();m_device.connect(m_deviceAddress,s.platform->seconds());}
                break;
            case StudioDebugAction::Disconnect:m_device.disconnect();m_deviceFeedback="Disconnected. Reconnect when your game is running.";break;
            case StudioDebugAction::PauseResume:if(view.ready)m_device.control(view.paused?1:0);break;
            case StudioDebugAction::StepOver:if(view.ready&&view.paused)m_device.control(2);break;
            case StudioDebugAction::StepInto:if(view.ready&&view.paused)m_device.control(3);break;
            case StudioDebugAction::StepOut:if(view.ready&&view.paused)m_device.control(4);break;
            case StudioDebugAction::Trace:toggleRemoteTrace();break;
            case StudioDebugAction::Sync:if(view.sourceIdentity)syncDeviceBreakpoints();break;
            case StudioDebugAction::Locate:if(view.canNavigate)locateDeviceNode();break;
            case StudioDebugAction::Follow:m_remoteFollow=!m_remoteFollow;break;
            case StudioDebugAction::Preview:
                if(view.canNavigate&&view.ready&&view.preview){m_focus=30;m_remotePreviewOn=false;m_device.setTrace(false);}break;
            case StudioDebugAction::Actors:
                if(view.canNavigate&&view.ready&&view.actors){m_focus=29;m_actorFirst=m_actorPropertyFirst=0;m_actorEditName.clear();m_device.requestActors(0,s.platform->seconds());}break;
            case StudioDebugAction::LiveUpdate:if(view.canNavigate&&view.liveUpdate)pushLiveSource(s);break;
            case StudioDebugAction::Deploy:if(view.canNavigate)m_focus=28;break;
            case StudioDebugAction::BuildTitle:case StudioDebugAction::UpdateTitle:
            {
                if(command.context!=view.deployContext||command.fields.size()!=7)break;
                const auto start=std::find(view.deployScreens.begin(),view.deployScreens.end(),command.screen);
                if(start==view.deployScreens.end())break;
                bool valid=true;
                for(size_t i=0;i<command.fields.size();++i)
                {
                    const auto& field=command.fields[i];
                    if(field.size()>(i<3?4096u:256u)||field.find_first_of("\r\n")!=std::string::npos||field.find('\0')!=std::string::npos)valid=false;
                }
                if(!valid){m_deployStatus="Invalid deployment field (length or line break).";break;}
                for(size_t i=0;i<6;++i)m_deployFields[i]=command.fields[i];
                m_deployStart=static_cast<size_t>(start-view.deployScreens.begin());
                m_deployPassword=command.fields[6];beginXboxDeploy(s,command.action==StudioDebugAction::UpdateTitle);
                break;
            }
            case StudioDebugAction::LaunchTitle:if(command.context==view.deployContext)launchXboxTitle(s);break;
            case StudioDebugAction::SaveWatches:
                if(view.watches)
                {
                    std::vector<std::string> names;std::string watch;
                    for(char ch:command.text+","){if(ch==','||ch==' '){if(!watch.empty()){names.push_back(watch);watch.clear();}}else watch+=ch;}
                    if(m_document.setDebugWatches(names,m_deviceFeedback))m_deviceFeedback="Saved. Pause the game to read these variables.";
                }break;
            default:break;
        }
    }
    void BlueprintWorkspace::updateDeviceManager(Services& s,float x,float y,bool click)
    {
        auto& input=*s.input;
        if(m_deviceWatchEditing)
        {
            bool apply=click&&in(x,y,930,402,1140,440);
            if(click&&in(x,y,710,402,920,440)){m_deviceWatchEditing=false;input.setTyping(false);return;}
            for(u32 i=0;i<input.typedCount();++i)
            {const auto ch=input.typed(i);if(ch==13)apply=true;else if(ch==8&&!m_deviceWatchDraft.empty())m_deviceWatchDraft.pop_back();else if(ch>=32&&ch<127)appendCharacter(m_deviceWatchDraft,ch,1164);}
            if(apply)
            {
                std::vector<std::string> names;std::string name;
                for(char ch:m_deviceWatchDraft+",")
                {
                    if(ch==','||ch==' '){if(!name.empty()){names.push_back(name);name.clear();}}
                    else name+=ch;
                }
                if(m_document.setDebugWatches(names,m_deviceFeedback)){m_deviceWatchEditing=false;input.setTyping(false);m_deviceFeedback="Watch list saved in project. Values refresh at the next pause.";}
            }
            return;
        }
        if(in(x,y,140,310,1140,474))
        {
            const auto& rows=m_deviceView==1?m_device.variables():m_device.rows();
            if(m_deviceView!=2)
            {if(input.wheel()<0&&m_deviceFirst+14<rows.size())++m_deviceFirst;if(input.wheel()>0&&m_deviceFirst)--m_deviceFirst;}
            if(m_deviceView==2&&click&&in(x,y,940,450,1140,474))
            {
                m_deviceWatchDraft.clear();
                for(const auto& name:m_document.debugWatches()){if(!m_deviceWatchDraft.empty())m_deviceWatchDraft+=", ";m_deviceWatchDraft+=name;}
                m_deviceWatchEditing=true;m_deviceAddressEditing=false;input.setTyping(true);return;
            }
        }
        if(click&&in(x,y,520,150,710,190)&&!m_device.active()){m_deviceAddressEditing=false;input.setTyping(false);if(m_device.scanning())m_device.cancelScan();else m_device.scan(s.platform->seconds(),m_deviceAddress);return;}
        bool attach=click&&in(x,y,730,150,900,190);
        if(!m_device.active()&&!m_device.scanning()&&click&&in(x,y,140,150,510,190)){m_deviceAddressEditing=true;input.setTyping(true);}
        if(m_deviceAddressEditing)for(u32 i=0;i<input.typedCount();++i)
        {
            const auto ch=input.typed(i);
            if(ch==13){attach=true;break;}
            if(ch==8&&!m_deviceAddress.empty())m_deviceAddress.pop_back();
            else if(((ch>='0'&&ch<='9')||ch=='.')&&m_deviceAddress.size()<15)m_deviceAddress+=static_cast<char>(ch);
        }
        if(attach&&!m_device.active()&&!m_device.scanning()){m_deviceAddressEditing=false;input.setTyping(false);m_device.connect(m_deviceAddress,s.platform->seconds());return;}
        if(!click)return;
        if(in(x,y,920,150,1140,190)){m_device.disconnect();return;}
        if(in(x,y,140,258,1140,298))
        {
            const auto action=static_cast<unsigned>((x-140)/200);
            if(action<5)m_device.control(action);
            return;
        }
        if(in(x,y,380,480,620,512)&&m_device.ready()&&m_device.previewSupported())
        {m_focus=30;m_deviceAddressEditing=false;input.setTyping(false);m_remotePreviewOn=false;m_device.setTrace(false);return;}
        if(in(x,y,630,480,880,512)&&m_device.ready()&&m_device.actorsSupported())
        {m_focus=29;m_deviceAddressEditing=false;input.setTyping(false);m_actorFirst=m_actorPropertyFirst=0;m_actorEditName.clear();m_device.requestActors(0,s.platform->seconds());return;}
        if(in(x,y,900,480,1140,512)){pushLiveSource(s);return;}
        if(in(x,y,140,600,340,638)){if(!m_device.liveBusy())syncDeviceBreakpoints();return;}
        if(in(x,y,350,600,550,638)){m_deviceAddressEditing=false;input.setTyping(false);locateDeviceNode();return;}
        if(in(x,y,560,600,760,638)){m_deviceView=(m_deviceView+1)%3;m_deviceFirst=0;return;}
        if(in(x,y,770,600,990,638))
        {
            m_focus=28;m_deviceAddressEditing=false;input.setTyping(false);return;
        }
        if(in(x,y,1000,600,1150,638)){m_deviceAddressEditing=false;input.setTyping(false);m_focus=24;}
    }
    void BlueprintWorkspace::drawDeviceManager(Canvas& c)
    {
        c.roundRect(100,64,1080,594,8,{0.15f,0.17f,0.20f,1});
        c.text(*m_font,"XBOX DEBUGGER / CONNECT AND CONTROL",120,78,accent);
        c.text(*m_font,"Start Redux on the console with a media/debug folder. Trusted LAN only; TCP 4711.",140,116,muted);
        const auto button=[&](float x,float y,float w,const char* label,bool enabled)
        {c.roundRect(x,y,w,40,4,enabled?studioAction:Color{0.20f,0.22f,0.25f,1});c.text(*m_font,label,x+w/2,y+10,enabled?text:muted,Align::Center);};
        c.roundRect(140,150,370,40,4,m_deviceAddressEditing?Color{0.24f,0.35f,0.48f,1}:Color{0.18f,0.22f,0.29f,1});
        drawEntryText(c,m_deviceAddress.c_str(),154,160,text,m_deviceAddressEditing,"Enter console IPv4 address");
        button(520,150,190,m_device.scanning()?"Cancel scan":"Auto-scan Xbox",!m_device.active());
        button(730,150,170,"Connect to Xbox",!m_device.active()&&!m_device.scanning());button(920,150,220,"Disconnect",m_device.active());
        c.clip(140,200,1000,28);c.text(*m_font,(m_device.scanStatus().empty()?m_device.status():m_device.scanStatus()).c_str(),140,205,m_device.ready()?accent:muted);c.noClip();
        c.text(*m_font,("Project target: "+m_document.target().label()).c_str(),140,233,muted);
        constexpr const char* actions[]={"Pause game","Resume game","Next statement","Enter function","Finish function"};
        for(unsigned i=0;i<5;++i)button(140+200.f*i,258,190,actions[i],m_device.ready()&&(i==0?!m_device.paused():m_device.paused()));
        if(m_deviceWatchEditing)
        {
            c.text(*m_font,"WATCH LIST / up to 12 VM names separated by commas",140,318,accent);
            c.rect(140,350,1000,40,{0.24f,0.35f,0.48f,1});c.clip(146,350,988,40);
            const auto tail=m_deviceWatchDraft.size()>100?m_deviceWatchDraft.substr(m_deviceWatchDraft.size()-100):m_deviceWatchDraft;
            drawEntryText(c,tail.c_str(),150,360,text,true);c.noClip();
            button(710,402,210,"Cancel",true);button(930,402,210,"Save watches",true);
        }
        else
        {
            std::vector<std::string> watchRows;
            if(m_deviceView==2)
            {
                watchRows=m_device.watchRows();
                if(watchRows.empty())for(const auto& name:m_document.debugWatches())watchRows.push_back(name+" = (pause to read)");
            }
            const auto& rows=m_deviceView==2?watchRows:m_deviceView==1?m_device.variables():m_device.rows();
            if(rows.empty())c.text(*m_font,m_deviceView==2?"Add variable names to watch at breakpoints.":m_deviceView==1?"Pause the remote script to inspect its locals.":"No measured telemetry. Older runtimes may not support counters.",140,318,muted);
            const size_t first=m_deviceView==2?0:std::min(m_deviceFirst,rows.size());
            const size_t capacity=m_deviceView==2?12:14;
            const size_t perColumn=m_deviceView==2?6:7;
            for(size_t i=0;i+first<rows.size()&&i<capacity;++i)
            {const float x=140+500.f*static_cast<float>(i/perColumn),y=314+23.f*static_cast<float>(i%perColumn);c.clip(x,y,490,26);c.text(*m_font,rows[first+i].c_str(),x,y,text);c.noClip();}
            if(m_deviceView==2){c.rect(940,450,200,24,studioAction);c.text(*m_font,"Edit watches",1040,452,text,Align::Center);}
        }
        c.clip(140,480,230,32);c.text(*m_font,(m_device.liveStatus().empty()?"Live Link: "+m_device.liveScreen():m_device.liveStatus()).c_str(),140,490,muted);c.noClip();
        c.roundRect(380,480,240,32,4,m_device.ready()&&m_device.previewSupported()?studioAction:Color{0.20f,0.22f,0.25f,1});c.text(*m_font,"Console preview",500,486,text,Align::Center);
        c.roundRect(630,480,250,32,4,m_device.ready()&&m_device.actorsSupported()?studioAction:Color{0.20f,0.22f,0.25f,1});c.text(*m_font,"Live actors",755,486,text,Align::Center);
        c.roundRect(900,480,240,32,4,canPushLiveSource()?studioAction:Color{0.20f,0.22f,0.25f,1});
        c.text(*m_font,m_device.liveBusy()?"Updating...":"Apply script changes",1020,486,canPushLiveSource()?text:muted,Align::Center);
        c.clip(140,520,1000,24);c.text(*m_font,m_device.file().empty()?"Script location: none":(m_device.file()+":"+std::to_string(m_device.line())).c_str(),140,520,accent);c.noClip();
        c.clip(140,550,1000,24);c.text(*m_font,("Last log: "+m_device.log()).c_str(),140,550,muted);c.noClip();
        c.clip(140,576,1000,24);c.text(*m_font,m_deviceFeedback.empty()?"Scroll counters. CPU-side timings include waits; not CPU utilisation.":m_deviceFeedback.c_str(),140,578,muted);c.noClip();
        button(140,600,200,"Send breakpoints",m_device.ready()&&m_device.sourceIdentity());
        button(350,600,200,"Show paused node",m_device.paused()&&!m_device.fingerprint().empty());
        button(560,600,200,m_deviceView==0?"Show locals":m_deviceView==1?"Show watches":"Show telemetry",true);
        button(770,600,220,"Play on Xbox",m_document.target().xbox());
        button(1000,600,150,"Back",true);
    }
    void BlueprintWorkspace::releaseRemotePreview(Services& s)
    {
        if(m_remotePreviewTexture)s.assets->release(m_remotePreviewTexture);
        m_remotePreviewTexture=nullptr;m_remotePreviewOn=m_remotePadOpen=false;m_remotePreviewSequence=0;
    }
    void BlueprintWorkspace::updateRemotePreview(Services& s,float x,float y,bool click)
    {
        const auto now=s.platform->seconds();
        if(click&&in(x,y,1000,600,1150,638)){releaseRemotePreview(s);m_focus=27;return;}
        if(!m_device.ready()){releaseRemotePreview(s);return;}
        if(click&&in(x,y,140,600,350,638)){m_remotePreviewOn=!m_remotePreviewOn;m_remotePreviewNext=now;}
        if(click&&in(x,y,580,600,820,638)&&m_device.inputSupported()){m_remotePadOpen=!m_remotePadOpen;return;}
        if(m_remotePadOpen&&click&&in(x,y,815,195,1135,420)&&canPushLiveSource())
        {
            const auto control=static_cast<unsigned>((y-195)/45)*4+static_cast<unsigned>((x-815)/80);
            if(control<studioPadCount)for(const auto& key:m_deployLaunchKeys)if(key.first==m_device.launchId())
            {m_device.pulseInput(control,key.second,now);break;}
        }
        if(click&&in(x,y,360,600,570,638)&&now>=m_remotePreviewNext)
        {if(m_device.requestPreview(now))m_remotePreviewNext=now+1;}
        if(m_remotePreviewOn&&now>=m_remotePreviewNext&&m_device.requestPreview(now))m_remotePreviewNext=now+1;
        if(m_remotePreviewSequence!=m_device.previewSequence()&&!m_device.previewPixels().empty())
        {
            const auto w=m_device.previewWidth(),h=m_device.previewHeight();
            if(m_remotePreviewTexture&&(m_remotePreviewTexture->width!=w||m_remotePreviewTexture->height!=h))
            {s.assets->release(m_remotePreviewTexture);m_remotePreviewTexture=nullptr;}
            if(!m_remotePreviewTexture)m_remotePreviewTexture=s.assets->dynamicTexture(w,h);
            if(m_remotePreviewTexture&&s.device->updateTexture(m_remotePreviewTexture->texture,m_device.previewPixels().data()))
                m_remotePreviewSequence=m_device.previewSequence();
        }
    }
    void BlueprintWorkspace::drawRemotePreview(Canvas& c)
    {
        c.roundRect(100,64,1080,594,8,{0.15f,0.17f,0.20f,1});
        c.text(*m_font,"CONSOLE PREVIEW / LOW BANDWIDTH",120,78,accent);
        c.text(*m_font,"Opt-in front-buffer thumbnails. Maximum one capture per second; not a video stream.",140,110,muted);
        const float previewWidth=m_remotePadOpen?660.f:1000.f,center=140+previewWidth*0.5f;
        c.rect(140,144,previewWidth,420,{0.025f,0.025f,0.03f,1});
        if(m_remotePreviewTexture)
        {
            const float w=static_cast<float>(m_remotePreviewTexture->width),h=static_cast<float>(m_remotePreviewTexture->height);
            const float scale=std::min(previewWidth/w,420.f/h);
            c.push();c.setFilter(gpu::Filter::Nearest);
            c.image(*m_remotePreviewTexture,center-w*scale/2,354-h*scale/2,w*scale,h*scale,{1,1,1,1});c.pop();
        }
        else c.text(*m_font,"Start preview or capture a single frame.",center,340,muted,Align::Center);
        if(m_remotePadOpen)
        {
            c.roundRect(810,144,330,420,4,{0.16f,0.20f,0.25f,1});c.text(*m_font,"REMOTE GAMEPAD / 150 ms",820,158,accent);
            const bool enabled=canPushLiveSource();
            for(unsigned i=0;i<studioPadCount;++i)
            {
                const float bx=815+80.f*static_cast<float>(i%4),by=195+45.f*static_cast<float>(i/4);
                c.roundRect(bx,by,75,40,4,enabled?studioAction:Color{0.20f,0.22f,0.25f,1});
                c.text(*m_font,studioPadLabels[i],bx+37.5f,by+10,enabled?text:muted,Align::Center);
            }
            c.paragraph(*m_font,enabled?"Click a control to send one short pulse. Physical pads take priority.":"Attach to the current installed development title and resume.",820,435,305,muted);
            c.clip(820,500,305,52);c.paragraph(*m_font,m_device.inputStatus().c_str(),820,500,305,text);c.noClip();
        }
        const std::string status=m_device.paused()?"Paused: last frame held.":m_device.previewStatus();
        c.clip(140,570,1000,26);c.text(*m_font,status.c_str(),140,573,muted);c.noClip();
        const auto button=[&](float x,float w,const char* label,bool enabled)
        {c.roundRect(x,600,w,38,4,enabled?studioAction:Color{0.20f,0.22f,0.25f,1});c.text(*m_font,label,x+w/2,608,enabled?text:muted,Align::Center);};
        button(140,210,m_remotePreviewOn?"Stop preview":"Start preview",m_device.ready());
        button(360,210,"Capture frame",m_device.ready()&&!m_device.paused()&&!m_device.previewBusy());
        button(580,240,m_remotePadOpen?"Hide gamepad":"Remote gamepad",m_device.inputSupported());
        button(1000,150,"Back",true);
    }
    void BlueprintWorkspace::updateRemoteActors(Services& s,float x,float y,bool click)
    {
        auto& input=*s.input;const auto now=s.platform->seconds();
        const auto cancel=[&](){m_actorEditName.clear();m_actorEditValue.clear();input.setTyping(false);};
        if(click&&in(x,y,1000,600,1150,638)){cancel();m_focus=27;return;}
        if(!m_actorEditName.empty()&&(m_actorEditEpoch!=m_device.actorEpoch()||m_actorEditId!=m_device.selectedActor()||!m_device.ready()))cancel();
        const auto& actors=m_device.actors();const auto& props=m_device.actorProperties();
        if(m_actorFirst>=actors.size())m_actorFirst=0;
        if(m_actorPropertyFirst>=props.size())m_actorPropertyFirst=0;
        if(in(x,y,140,182,520,514))
        {
            if(input.wheel()<0&&m_actorFirst+9<actors.size())++m_actorFirst;
            if(input.wheel()>0&&m_actorFirst)--m_actorFirst;
        }
        if(in(x,y,540,182,1140,514))
        {
            if(input.wheel()<0&&m_actorPropertyFirst+9<props.size())++m_actorPropertyFirst;
            if(input.wheel()>0&&m_actorPropertyFirst)--m_actorPropertyFirst;
        }
        if(!m_actorEditName.empty())
        {
            for(u32 i=0;i<input.typedCount();++i)
            {
                const auto ch=input.typed(i);
                if(ch==13){if(m_device.editActor(m_actorEditName,m_actorEditValue,now))cancel();return;}
                if(ch==8&&!m_actorEditValue.empty())m_actorEditValue.pop_back();
                else if(ch>=32&&ch<127&&m_actorEditValue.size()<96)m_actorEditValue+=static_cast<char>(ch);
            }
        }
        if(!click)return;
        if(in(x,y,140,600,310,638)){cancel();m_device.requestActors(m_device.actorOffset(),now);return;}
        if(in(x,y,320,600,410,638)&&m_device.actorOffset()>=48)
        {cancel();m_actorFirst=0;m_device.requestActors(m_device.actorOffset()-48,now);return;}
        if(in(x,y,420,600,510,638)&&m_device.actorOffset()+48<m_device.actorCount())
        {cancel();m_actorFirst=0;m_device.requestActors(m_device.actorOffset()+48,now);return;}
        if(in(x,y,800,140,964,178))
        {
            if(m_device.ready()&&m_device.traceActorIdentitySupported()&&!m_device.actorBusy()&&!m_device.liveBusy()&&!props.empty()&&m_remoteActorFilter.select(m_device.actorEpoch(),m_device.selectedActor()))
                m_deviceFeedback="Remote trace display restricted to selected runtime actor. Breakpoints remain global.";
            return;
        }
        if(in(x,y,974,140,1140,178)){m_remoteActorFilter.clear();m_deviceFeedback="Remote trace display shows all actors.";return;}
        if(in(x,y,540,600,710,638)&&!props.empty()){cancel();m_device.inspectActor(m_device.selectedActor(),now);return;}
        if(in(x,y,720,600,850,638)&&!m_actorEditName.empty()){if(m_device.editActor(m_actorEditName,m_actorEditValue,now))cancel();return;}
        if(in(x,y,860,600,990,638)){cancel();return;}
        if(m_device.actorBusy())return;
        if(in(x,y,140,182,520,506))
        {
            const auto at=m_actorFirst+static_cast<size_t>((y-182)/36);
            if(at<actors.size()){cancel();m_actorPropertyFirst=0;m_device.inspectActor(actors[at].id,now);}
            return;
        }
        if(in(x,y,540,182,1140,506))
        {
            const auto at=m_actorPropertyFirst+static_cast<size_t>((y-182)/36);
            if(at<props.size()&&props[at].editable)
            {m_actorEditName=props[at].name;m_actorEditValue=props[at].value;m_actorEditEpoch=m_device.actorEpoch();m_actorEditId=m_device.selectedActor();input.setTyping(true);}
        }
    }
    void BlueprintWorkspace::drawRemoteActors(Canvas& c)
    {
        c.roundRect(100,64,1080,594,8,{0.15f,0.17f,0.20f,1});
        c.text(*m_font,"LIVE ACTORS / RUNTIME COMPONENTS",120,78,accent);
        c.text(*m_font,"Remote snapshot only. Edits change the running game, not the authored Blueprint or saved assets.",140,110,muted);
        const auto button=[&](float x,float y,float w,const char* label,bool enabled)
        {c.roundRect(x,y,w,38,4,enabled?studioAction:Color{0.20f,0.22f,0.25f,1});c.text(*m_font,label,x+w/2,y+8,enabled?text:muted,Align::Center);};
        const auto& actors=m_device.actors();const auto& props=m_device.actorProperties();
        const std::string screen="Scene: "+m_device.actorScreen()+" | "+std::to_string(m_device.actorCount())+" actors";
        c.clip(140,145,380,32);c.text(*m_font,screen.c_str(),140,151,accent);c.noClip();
        c.text(*m_font,"DETAILS / COMPONENTS",540,151,accent);
        const bool traceSelect=m_device.ready()&&m_device.traceActorIdentitySupported()&&!m_device.actorBusy()&&!m_device.liveBusy()&&!props.empty()&&m_device.actorEpoch()&&m_device.selectedActor();
        button(800,140,164,"Trace selected",traceSelect);button(974,140,166,"All actors",m_remoteActorFilter.active());
        for(size_t i=0;i<9&&m_actorFirst+i<actors.size();++i)
        {
            const auto& a=actors[m_actorFirst+i];const float yy=182+36.f*static_cast<float>(i);
            c.rect(140,yy,380,34,a.id==m_device.selectedActor()&&!props.empty()?studioAction:Color{0.20f,0.23f,0.27f,1});
            const std::string label=(a.spatial?"3D ":"2D ")+(a.name.empty()?std::string("(unnamed)"):a.name)+" #"+std::to_string(a.id)+(a.parent?" / parent "+std::to_string(a.parent):"");
            c.clip(146,yy,368,34);c.text(*m_font,label.c_str(),150,yy+8,text);c.noClip();
        }
        for(size_t i=0;i<9&&m_actorPropertyFirst+i<props.size();++i)
        {
            const auto& p=props[m_actorPropertyFirst+i];const float yy=182+36.f*static_cast<float>(i);
            c.rect(540,yy,600,34,p.name==m_actorEditName?studioAction:Color{0.20f,0.23f,0.27f,1});
            c.text(*m_font,p.name.c_str(),550,yy+8,p.editable?text:muted);
            c.clip(725,yy,408,34);drawEntryText(c,(p.name==m_actorEditName?m_actorEditValue:p.value).c_str(),730,yy+8,p.editable?accent:muted,p.name==m_actorEditName);c.noClip();
        }
        if(actors.empty())c.text(*m_font,"No actors in this snapshot.",150,200,muted);
        if(props.empty())c.text(*m_font,"Select an actor to inspect it.",550,200,muted);
        c.clip(140,528,1000,26);c.text(*m_font,m_device.actorStatus().c_str(),140,530,muted);c.noClip();
        const auto traceLabel=m_remoteActorFilter.active()?"Trace: actor #"+std::to_string(m_remoteActorFilter.entity)+" @"+std::to_string(m_remoteActorFilter.epoch)+" / display only; breakpoints global.":m_device.traceActorIdentitySupported()?"Trace: all actors. Select an actor and Trace selected to isolate verified samples.":"Actor trace filtering requires a newer runtime.";
        c.clip(140,554,1000,38);c.text(*m_font,traceLabel.c_str(),140,560,muted);c.noClip();
        const bool ready=m_device.ready()&&!m_device.actorBusy()&&!m_device.liveBusy();
        button(140,600,170,"Refresh actors",ready);button(320,600,90,"Prev",ready&&m_device.actorOffset()>=48);button(420,600,90,"Next",ready&&m_device.actorOffset()+48<m_device.actorCount());
        button(540,600,170,"Refresh detail",ready&&!props.empty());button(720,600,130,"Apply",ready&&!m_actorEditName.empty());button(860,600,130,"Cancel edit",!m_actorEditName.empty());button(1000,600,150,"Back",true);
    }
    bool BlueprintWorkspace::canUpdateXbox()const
    {
        return !m_deployRunning&&!m_deployBaseline.empty()&&m_deployHost==m_deployFields[3]&&m_deployRemote==m_deployFields[5]&&
            m_deployProject==m_document.name&&m_deployAssetRoot==m_document.assetRoot&&!m_device.active();
    }
    bool BlueprintWorkspace::canLaunchXbox()const
    {
        if(m_deployRunning||m_deployBaseline.empty()||!m_device.ready()||m_device.paused()||
            m_device.address()!=m_deployHost||studioLaunchPath(m_deployRemote).empty())return false;
        for(const auto& key:m_deployLaunchKeys)if(key.first==m_device.launchId())return true;
        return false;
    }
    void BlueprintWorkspace::pollXboxDeploy(Services& s)
    {
        if(!m_deployRunning)return;
        const int code=s.platform->pollBlueprintProcess();if(code==-1)return;
        m_deployRunning=false;
        FileData result;
        if(!m_deployResult.empty()&&s.platform->fileTime(m_deployResult.c_str())&&s.platform->readFile(m_deployResult.c_str(),result,MemTag::General))
        {
            JsonTree json;
            if(result.size<=16384&&json.parse(reinterpret_cast<const char*>(result.data),result.size))
            {
                const auto root=json.root();
                const bool ok=code==0&&root["ok"].flag();
                m_deployStatus=(ok?"Complete: ":"Failed: ")+std::string(root["message"].text());
                if(!ok&&m_deployStatus.find("Unexpected export entry: game.json")!=std::string::npos)
                    m_deployStatus="Outdated deployment helper: game.json is required by current Redux. Reinstall Studio to restore its built-in deployment helper. Do not delete game.json.";
                if(ok&&!m_deployJobHost.empty())
                {
                    m_deployInstallId.clear();m_deployBaseline=m_deployCandidate;m_deployHost=m_deployJobHost;m_deployRemote=m_deployJobRemote;
                    m_deployProject=m_deployJobProject;m_deployAssetRoot=m_deployJobRoot;
                    FileData identity,secret;
                    if(s.platform->readFile((m_deployCandidate+"/media/studio-install.id").c_str(),identity,MemTag::General)&&identity.size==32&&
                        s.platform->readFile((m_deployCandidate+"/media/studio-launch.key").c_str(),secret,MemTag::General)&&secret.size==32)
                    {
                        const std::string id(reinterpret_cast<const char*>(identity.data),identity.size);
                        const std::string key(reinterpret_cast<const char*>(secret.data),secret.size);
                        if(studioLaunchIdentity(id)&&studioLaunchIdentity(key))
                        {
                            if(m_deployLaunchKeys.size()>=8)m_deployLaunchKeys.erase(m_deployLaunchKeys.begin());
                            m_deployLaunchKeys.emplace_back(id,key);m_deployInstallId=id;
                        }
                    }
                }
                else if(!ok&&m_deployJobHost==m_deployHost&&m_deployJobRemote==m_deployRemote)
                    m_deployBaseline.clear(); // uncertain remote state: require a fresh install
                return;
            }
        }
        if(m_deployJobHost==m_deployHost&&m_deployJobRemote==m_deployRemote)m_deployBaseline.clear();
        m_deployStatus="Deployment helper exited without a valid result. Check Python, helper path and permissions.";
    }
    void BlueprintWorkspace::updateXboxDeploy(Services& s,float x,float y,bool click)
    {
        auto& input=*s.input;
        if(click&&in(x,y,1000,600,1150,638)){m_focus=27;m_deployField=-1;input.setTyping(false);return;}
        if(m_deployRunning)return;
        const auto screens=m_document.screens();
        if(click&&in(x,y,140,493,1140,526)&&!screens.empty())
        {m_deployStart=(m_deployStart+1)%screens.size();m_deployField=-1;input.setTyping(false);return;}
        if(click&&in(x,y,1000,278,1140,314)&&!m_device.active())
        {m_deployField=-1;input.setTyping(false);m_deployStatus.clear();if(m_device.scanning())m_device.cancelScan();else m_device.scanFtp(s.platform->seconds(),m_deployFields[3]);return;}
        if(click&&in(x,y,420,152,1140,446))
        {m_deployField=static_cast<int>((y-152)/42);input.setTyping(true);}
        if(m_deployField>=0&&m_deployField<7)
        {
            auto& value=m_deployField==6?m_deployPassword:m_deployFields[m_deployField];
            const auto& raw=input.raw();const bool paste=raw.keys[static_cast<size_t>(Key::Control)]&&raw.keys[static_cast<size_t>(Key::V)];
            if(paste&&!m_deployPaste)
            {
                std::string clip;if(s.platform->clipboard(clip))for(unsigned char ch:clip)if(ch>=32&&ch<127&&value.size()<256)value+=static_cast<char>(ch);
            }
            m_deployPaste=paste;
            for(u32 i=0;i<input.typedCount();++i)
            {
                const auto ch=input.typed(i);
                if(ch==13){m_deployField=-1;input.setTyping(false);break;}
                if(ch==8&&!value.empty())value.pop_back();
                else if(ch>=32&&ch<127&&value.size()<256)value+=static_cast<char>(ch);
            }
        }
        if(click&&in(x,y,740,600,990,638)){launchXboxTitle(s);return;}
        const bool incremental=click&&in(x,y,440,600,730,638);
        if(!incremental&&(!click||!in(x,y,140,600,430,638)))return;
        m_deployField=-1;input.setTyping(false);beginXboxDeploy(s,incremental);
    }
    void BlueprintWorkspace::launchXboxTitle(Services& s)
    {
            if(!canLaunchXbox()){m_deployStatus="Attach to a running Studio development title installed during this session first.";return;}
            if(!s.platform->showMessage("Launch Xbox title","Exit the running Xbox title and launch the last verified installation?",true))return;
            for(const auto& key:m_deployLaunchKeys)if(key.first==m_device.launchId())
            {
                m_deployStatus=m_device.launchTitle(m_deployRemote,key.second)?"Launch requested; check the device status.":"Launch could not be queued.";
                return;
            }
            return;
    }
    void BlueprintWorkspace::beginXboxDeploy(Services& s,bool incremental)
    {
        if(m_deployRunning)return;
        if(m_device.scanning()){m_deployStatus="Finish or cancel Xbox discovery before installing.";return;}
        const auto screens=m_document.screens();
        if(incremental&&!canUpdateXbox()){m_deployStatus="Use the last successful FTP installation of this project, same address and folder; disconnect and exit to dashboard.";return;}
        if(!m_document.target().xbox()||screens.empty()){m_deployStatus="Select an Original Xbox project with a start screen.";return;}
        if(m_deployFields[0].empty()||m_deployFields[1].empty()||m_deployFields[2].empty())
        {m_deployStatus="Set Python executable, Xbox runtime folder and cooker.";return;}
        const bool ftp=!m_deployFields[3].empty();
        if(ftp)
        {
            u32 ip=0;
            if(!netParseAddress(m_deployFields[3].c_str(),ip)||!ip||ip==kBroadcast||m_deployFields[4].empty()||m_deployFields[5].empty()||m_deployPassword.empty())
            {m_deployStatus="For FTP, supply IPv4, user, new remote title folder and password.";return;}
            if(studioLaunchPath(m_deployFields[5]).empty())
            {m_deployStatus="Enter a valid absolute E, F or G folder, e.g. /F/1test/Redux.";return;}
            const char* question=incremental?"Confirm the game is closed and the dashboard FTP server is running. Update ONLY verified existing project files?":"Upload a NEW title using plaintext FTP on your trusted LAN? Existing titles will not be overwritten.";
            if(!s.platform->showMessage("Play on Xbox",question,true))
            {m_deployStatus="FTP cancelled.";return;}
        }
        if(!compileAndExport(s)){m_deployStatus=m_status;return;}
        const std::string job=m_deviceExport+"-job",output=m_deviceExport+"-xbox";
        if(!s.platform->createOwnFolder(job.substr(4).c_str())){m_deployStatus="Cannot create deployment job folder.";return;}
        std::string exportPath,outputPath,requestPath,helperPath;
        if(!s.platform->blueprintOwnPath(m_deviceExport.c_str(),exportPath)||!s.platform->blueprintOwnPath(output.c_str(),outputPath)||!s.platform->blueprintOwnPath((job+"/request.json").c_str(),requestPath))
        {m_deployStatus="Cannot resolve desktop export paths.";return;}
        // Extract the exact helper compiled into this Studio executable into the
        // unique private job directory. No user-selected or stale external script.
        const auto helper=job+"/deploy_xbox.py";
        if(!writeVerified(s,helper,std::string(reinterpret_cast<const char*>(studioDeployHelper),sizeof(studioDeployHelper)))||
            !s.platform->blueprintOwnPath(helper.c_str(),helperPath))
        {m_deployStatus="Could not stage the built-in Xbox deployment helper.";return;}
        JsonValue request;
        request.put("protocol")->setNumber(2);
        request.put("export")->setText(exportPath);request.put("output")->setText(outputPath);
        request.put("runtime")->setText(m_deployFields[1]);request.put("cook")->setText(m_deployFields[2]);
        request.put("start")->setText(screens[m_deployStart%screens.size()]);
        request.put("host")->setText(m_deployFields[3]);request.put("user")->setText(m_deployFields[4]);request.put("remote")->setText(m_deployFields[5]);
        if(incremental)
        {
            std::string previous;
            if(!s.platform->blueprintOwnPath(m_deployBaseline.c_str(),previous)){m_deployStatus="Cannot resolve the previous verified build.";return;}
            request.put("previous")->setText(previous);
        }
        if(!writeVerified(s,job+"/request.json",request.write(false))){m_deployStatus=m_status;return;}
        m_deployResult=job+"/result.json";m_deployCandidate=output;
        m_deployJobHost=m_deployFields[3];m_deployJobRemote=m_deployFields[5];m_deployJobProject=m_document.name;m_deployJobRoot=m_document.assetRoot;
        m_deployRunning=s.platform->startBlueprintProcess(m_deployFields[0],{helperPath,"--request",requestPath},ftp?m_deployPassword:std::string());
        m_deployStatus=m_deployRunning?"Cooking / preparing title in a separate process...":"Could not start the deployment helper.";
    }
    void BlueprintWorkspace::drawXboxDeploy(Canvas& c)
    {
        c.roundRect(100,64,1080,594,8,{0.15f,0.17f,0.20f,1});
        c.text(*m_font,"PLAY ON XBOX / BUILD & DEPLOY",120,78,accent);
        c.text(*m_font,"Build a new title, update an installed title from dashboard FTP, or launch from a connected development title.",140,110,muted);
        const char* labels[]={"Python executable","Extracted Xbox runtime","Redux cook executable","FTP IPv4 (blank = local only)","FTP username","Remote title folder","FTP password (session only)"};
        for(int i=0;i<7;++i)
        {
            const float y=152+42.f*static_cast<float>(i);
            c.text(*m_font,labels[i],140,y+9,muted);
            c.roundRect(420,y,i==3?570.f:720.f,36,4,m_deployField==i?Color{0.24f,0.35f,0.48f,1}:Color{0.18f,0.22f,0.29f,1});
            const std::string value=i==6?std::string(m_deployPassword.size(),'*'):m_deployFields[i];
            c.clip(430,y,i==3?550.f:700.f,36);drawEntryText(c,value.c_str(),430,y+8,text,m_deployField==i,nullptr,Align::Left,i==3?546.f:696.f);c.noClip();
            if(i==3){c.roundRect(1000,y,140,36,4,studioAction);c.text(*m_font,m_device.scanning()?"Cancel scan":"Auto-scan",1070,y+8,text,Align::Center);}
        }
        const auto screens=m_document.screens();
        c.roundRect(140,493,1000,33,4,studioAction);
        c.text(*m_font,("Start screen: "+(screens.empty()?std::string("None"):screens[m_deployStart%screens.size()])+" >").c_str(),150,500,text);
        const auto status=m_device.scanning()||(!m_device.scanStatus().empty()&&m_deployStatus.empty())?m_device.scanStatus():m_device.launchStatus().empty()?m_deployStatus:m_deployStatus+" | "+m_device.launchStatus();
        c.clip(140,533,1000,62);c.paragraph(*m_font,status.empty()?"Use matching runtime and cooker. FTP is optional; password is not written to the job file.":status.c_str(),140,535,1000,muted);c.noClip();
        c.roundRect(140,600,290,38,4,m_deployRunning?Color{0.20f,0.22f,0.25f,1}:studioAction);
        c.text(*m_font,m_deployRunning?"Working...":"Build / install new title",285,608,text,Align::Center);
        c.roundRect(440,600,290,38,4,canUpdateXbox()?studioAction:Color{0.20f,0.22f,0.25f,1});c.text(*m_font,"Update installed title",585,608,canUpdateXbox()?text:muted,Align::Center);
        c.roundRect(740,600,250,38,4,canLaunchXbox()?studioAction:Color{0.20f,0.22f,0.25f,1});c.text(*m_font,"Launch installed title",865,608,canLaunchXbox()?text:muted,Align::Center);
        c.roundRect(1000,600,150,38,4,studioAction);c.text(*m_font,"Back",1075,608,text,Align::Center);
    }
    void BlueprintWorkspace::drawSceneBrowser(Canvas& c)
    {
        c.roundRect(100,64,1080,594,8,{0.15f,0.17f,0.20f,1});c.text(*m_font,"SCENES & CINEMATICS",120,78,accent);
        c.text(*m_font,"Scenes are native Redux screens. Cinematics are reusable project assets.",120,108,muted);
        c.text(*m_font,"SCENES",120,137,accent);c.text(*m_font,"CAMERA SEQUENCES / shared assets",470,137,accent);
        const auto button=[&](float x,float y,float w,const char* label){c.roundRect(x,y,w,34,4,studioAction);c.text(*m_font,label,x+w/2,y+7,text,Align::Center);};
        const auto scenes=m_document.screens();for(size_t i=0;i<8&&m_sceneFirst+i<scenes.size();++i){const auto& scene=scenes[m_sceneFirst+i];const float yy=160.f+44.f*static_cast<float>(i);c.rect(120,yy,330,40,scene==m_sceneBrowserOwner?Color{0.20f,0.34f,0.47f,1}:Color{0.20f,0.23f,0.27f,1});c.clip(128,yy,314,40);c.text(*m_font,scene.c_str(),132,yy+10,text);c.noClip();}
        size_t index=0;for(const auto& asset:m_document.visualAssets())if(asset.kind=="sequence")
        {
            const auto i=index++;if(i<m_sceneAssetFirst||i>=m_sceneAssetFirst+8)continue;const float yy=160.f+44.f*static_cast<float>(i-m_sceneAssetFirst);
            unsigned used=0;for(const auto& g:m_document.graphs)if(g.owner==m_sceneBrowserOwner)for(const auto& n:g.nodes)if(n.kind=="camera:sequence")for(const auto& v:n.values)if(v.pin=="asset"&&v.value==asset.id)++used;
            c.rect(470,yy,680,40,asset.id==m_sceneBrowserAsset?Color{0.20f,0.34f,0.47f,1}:Color{0.20f,0.23f,0.27f,1});c.clip(478,yy,500,40);c.text(*m_font,asset.title.c_str(),482,yy+4,text);c.text(*m_font,asset.id.c_str(),482,yy+21,muted);c.noClip();c.text(*m_font,("In scene: "+std::to_string(used)).c_str(),1000,yy+10,muted);
        }
        if(!index)c.text(*m_font,"Create your first reusable cinematic.",482,175,muted);
        button(120,540,160,"Open Blueprint");button(290,540,160,"+ Scene");button(470,540,160,"+ Sequence");button(640,540,160,"Edit Sequence");button(810,540,160,"Place in Scene");button(980,540,170,"Rename");button(120,582,330,"Input Action Editor");button(470,582,160,"Delete Asset");button(640,582,200,"Build & Package");button(1030,610,130,"Close");
        c.clip(120,620,880,26);c.text(*m_font,m_status.c_str(),120,626,muted);c.noClip();
        if(m_sceneNaming){c.rect(100,64,1080,594,{0,0,0,0.65f});c.roundRect(280,440,880,170,6,{0.16f,0.20f,0.25f,1});c.text(*m_font,"Rename cinematic",300,454,accent);c.roundRect(300,490,840,38,4,{0.24f,0.35f,0.48f,1});drawEntryText(c,m_sceneNameDraft.c_str(),310,498,text,true);c.text(*m_font,"Enter = Apply | Escape = Cancel",300,568,muted);button(830,556,150,"Apply");button(990,556,150,"Cancel");}
    }
    bool BlueprintWorkspace::beginSequenceEditor(Input& input)
    {
        if(m_selection>=m_document.graphs[m_graph].nodes.size())return false;
        const auto& node=m_document.graphs[m_graph].nodes[m_selection];if(node.kind!="camera:sequence")return false;
        m_sequenceAsset.clear();for(const auto& v:node.values)if(v.pin=="asset"&&!v.value.empty())return beginSequenceAsset(v.value,input);
        std::string raw="0,0,2,8,0,1,0,60,0;3,5,3,5,0,1,0,50,0;6,0,2,4,0,1,0,60,0";
        for(const auto& v:node.values)if(v.pin=="keys")raw=v.value;
        if(!blueprintCameraKeys(raw,m_sequenceKeys,m_status))return false;
        m_sequenceKey=0;m_sequenceTime=0;m_sequenceLast=0;m_sequenceZoom=1;m_sequenceOffset=0;m_sequenceCurveTrack=0;m_sequenceCurveDragging=false;m_sequencePlaying=m_sequenceScrub=m_sequenceMoving=false;m_sequenceField=-1;m_focus=21;input.setTyping(true);clearWire();m_status="Edit camera keys. Apply commits the sequence.";return true;
    }
    bool BlueprintWorkspace::finishSequenceField()
    {
        if(m_sequenceField<0)return true;
        if(m_sequenceField==8){auto candidate=m_sequenceKeys;candidate[m_sequenceKey].event=m_sequenceText;std::vector<BlueprintCameraKey> checked;if(!blueprintCameraKeys(blueprintCameraKeyText(candidate),checked,m_status))return false;m_sequenceKeys=std::move(checked);m_sequenceField=-1;return true;}
        char* end=nullptr;const float v=std::strtof(m_sequenceText.c_str(),&end);
        if(m_sequenceText.empty()||end!=m_sequenceText.c_str()+m_sequenceText.size()||!std::isfinite(v)){m_status="Enter a finite number.";return false;}
        auto candidate=m_sequenceKeys;auto& key=candidate[m_sequenceKey];
        if(m_sequenceField==0)key.time=v;else if(m_sequenceField<=3)key.from[m_sequenceField-1]=v;else if(m_sequenceField<=6)key.to[m_sequenceField-4]=v;else key.fov=v;
        std::vector<BlueprintCameraKey> checked;if(!blueprintCameraKeys(blueprintCameraKeyText(candidate),checked,m_status))return false;
        m_sequenceKeys=std::move(checked);m_sequenceTime=m_sequenceKeys[m_sequenceKey].time;m_sequenceField=-1;return true;
    }
    float BlueprintWorkspace::sequenceEditorScale() const
    {return std::clamp(std::min(kWidth/1280.f,kHeight/720.f),1.f,1.5f);}
    void BlueprintWorkspace::updateSequenceEditor(Services& s,float x,float y,bool left,bool click)
    {
        auto& input=*s.input;
        if(click&&(!in(x,y,100,64,1180,658)||in(x,y,1040,610,1160,646))){m_focus=0;input.setTyping(false);return;}
        const double now=s.platform->seconds();if(m_sequencePlaying&&m_sequenceLast>0){m_sequenceTime=std::min(m_sequenceKeys.back().time,m_sequenceTime+static_cast<float>(std::clamp(now-m_sequenceLast,0.0,0.1)));if(m_sequenceTime>=m_sequenceKeys.back().time)m_sequencePlaying=false;}m_sequenceLast=now;
        bool apply=click&&in(x,y,910,610,1030,646);
        for(u32 i=0;i<input.typedCount();++i)
        {
            const auto ch=input.typed(i);if(ch==13){if(m_sequenceField>=0){finishSequenceField();return;}apply=true;break;}
            if(ch==9&&m_sequenceField>=0)
            {
                const int next=(m_sequenceField+(input.raw().keys[static_cast<size_t>(Key::Shift)]?8:1))%9;
                if(!finishSequenceField())return;
                const auto& key=m_sequenceKeys[m_sequenceKey];const float values[]={key.time,key.from[0],key.from[1],key.from[2],key.to[0],key.to[1],key.to[2],key.fov};
                m_sequenceField=next;m_sequenceText=next==8?key.event:std::to_string(values[next]);m_sequenceReplace=true;return;
            }
            if(m_sequenceField<0)continue;
            if(ch==8){if(m_sequenceReplace)m_sequenceText.clear();else if(!m_sequenceText.empty())m_sequenceText.pop_back();m_sequenceReplace=false;}
            else if(ch<128&&(m_sequenceField==8?(std::isalnum(static_cast<unsigned char>(ch))||ch==95):std::string("0123456789.eE+-").find(static_cast<char>(ch))!=std::string::npos)){if(m_sequenceReplace){m_sequenceText.clear();m_sequenceReplace=false;}appendCharacter(m_sequenceText,ch,48);}
        }
        if(apply){if(finishSequenceField()&&(m_sequenceAsset.empty()?m_document.setInputValue(m_graph,m_selection,"keys",blueprintCameraKeyText(m_sequenceKeys),m_status):m_document.setCameraSequenceKeys(m_sequenceAsset,m_sequenceKeys,m_status))){m_focus=0;input.setTyping(false);rebuildPins();m_status="Camera sequence applied."; }return;}
        if(m_sequenceCurveDragging)
        {
            if(!left){m_sequenceCurveDragging=false;return;}
            const float fraction=std::clamp((570.f-y)/100.f,0.f,1.f);
            float value=m_sequenceCurveRange.low+fraction*(m_sequenceCurveRange.high-m_sequenceCurveRange.low);
            if(!input.raw().keys[static_cast<size_t>(Key::Shift)])value=std::round(value*100.f)/100.f;
            value=std::clamp(value,m_sequenceCurveTrack==7?1.f:-1000000.f,m_sequenceCurveTrack==7?179.f:1000000.f);
            if(studioSetSequenceValue(m_sequenceKeys,m_sequenceKey,m_sequenceCurveTrack,value,m_status))
                m_status="Curve key edited. Apply to commit the sequence.";
            return;
        }
        if(m_sequenceMoving)
        {
            if(!left){m_sequenceMoving=false;return;}
            if(std::abs(x-m_sequenceMoveX)>4.f&&m_sequenceKey>0)
            {
                float time=m_sequenceMoveOffset+m_sequenceMoveSpan*std::clamp((x-280)/870.f,0.f,1.f);
                if(!input.raw().keys[static_cast<size_t>(Key::Shift)])time=std::round(time*10.f)/10.f;
                const float low=m_sequenceKeys[m_sequenceKey-1].time+0.001f;
                const float high=m_sequenceKey+1<m_sequenceKeys.size()?m_sequenceKeys[m_sequenceKey+1].time-0.001f:m_sequenceMoveDuration;
                if(low<=high){m_sequenceKeys[m_sequenceKey].time=std::clamp(time,low,high);m_sequenceTime=m_sequenceKeys[m_sequenceKey].time;}
            }
            return;
        }
        if(click&&!finishSequenceField())return;
        if(click&&in(x,y,800,515,1150,538))
        {m_sequenceCurveTrack=(m_sequenceCurveTrack+1)%8;m_sequencePlaying=false;return;}
        if(m_sequenceCurveTrack&&click&&in(x,y,120,460,770,580))
        {
            m_sequencePlaying=false;
            const auto range=studioSequenceRange(m_sequenceKeys,m_sequenceCurveTrack);
            const float duration=m_sequenceKeys.back().time;
            float best=12.f;size_t nearest=m_sequenceKeys.size();
            for(size_t i=0;i<m_sequenceKeys.size();++i)
            {
                const auto& key=m_sequenceKeys[i];
                const float px=130+630*key.time/duration,py=570-100*(studioSequenceValue(key,m_sequenceCurveTrack)-range.low)/(range.high-range.low);
                const float distance=std::sqrt((x-px)*(x-px)+(y-py)*(y-py));
                if(distance<best){best=distance;nearest=i;}
            }
            if(nearest<m_sequenceKeys.size()){m_sequenceKey=nearest;m_sequenceTime=m_sequenceKeys[nearest].time;m_sequenceCurveRange=range;m_sequenceCurveDragging=true;}
            else m_sequenceTime=duration*std::clamp((x-130)/630.f,0.f,1.f);
            return;
        }
        if(click&&in(x,y,1120,78,1160,104)){openFloatingPanel(s,0);return;}
        if(click&&in(x,y,800,78,950,104)){if(!finishSequenceField())return;m_sequenceKey=m_sequenceKey?m_sequenceKey-1:0;m_sequenceTime=m_sequenceKeys[m_sequenceKey].time;m_sequencePlaying=false;return;}
        if(click&&in(x,y,960,78,1110,104)){if(!finishSequenceField())return;m_sequenceKey=std::min(m_sequenceKey+1,m_sequenceKeys.size()-1);m_sequenceTime=m_sequenceKeys[m_sequenceKey].time;m_sequencePlaying=false;return;}
        if(click&&in(x,y,120,207,280,323)){if(!finishSequenceField())return;const auto row=static_cast<unsigned>((y-207)/29);if(row<3)m_sequenceCurveTrack=row==0?1u:row==1?4u:7u;else{m_sequenceField=8;m_sequenceText=m_sequenceKeys[m_sequenceKey].event;m_sequenceReplace=true;}m_sequencePlaying=false;return;}
        if(click&&in(x,y,800,540,1150,574)&&!m_sequenceAsset.empty())
        {
            if(finishSequenceField()&&m_document.setCameraSequenceKeys(m_sequenceAsset,m_sequenceKeys,m_status))
            {
                m_floatingSequence=m_sequenceAsset;m_focus=0;m_sequencePlaying=false;input.setTyping(false);rebuildPins();
                openFloatingPanel(s,static_cast<unsigned>(StudioPanel::SequenceKeys));
            }
            return;
        }
        if(click&&in(x,y,800,540,1150,574)&&m_sequenceAsset.empty()){std::string id;if(m_document.promoteCameraSequence(m_graph,m_selection,"Camera Sequence",m_sequenceKeys,id,m_status)){m_sequenceAsset=id;rebuildPins();m_status="Saved as reusable sequence asset."; }return;}
        if(click&&in(x,y,120,115,230,148)){if(m_sequenceTime>=m_sequenceKeys.back().time)m_sequenceTime=0;m_sequencePlaying=!m_sequencePlaying;return;}
        if(click&&in(x,y,240,115,350,148)){m_sequencePlaying=false;m_sequenceTime=0;return;}
        if(click&&(in(x,y,360,115,500,148)||in(x,y,830,115,970,148)))
        {
            m_sequencePlaying=false;
            if(m_sequenceKeys.size()>=64){m_status="Maximum 64 keys.";return;}
            const bool append=x>=830;
            const float time=append?m_sequenceKeys.back().time+1.f:m_sequenceTime;
            if(time>3600){m_status="Maximum sequence duration is 3600 seconds.";return;}
            for(size_t i=0;i<m_sequenceKeys.size();++i)if(std::abs(m_sequenceKeys[i].time-time)<0.001f){m_sequenceKey=i;m_sequenceTime=m_sequenceKeys[i].time;m_status="A key already exists here. Scrub to another time or append a key.";return;}
            auto key=blueprintCameraSample(m_sequenceKeys,std::min(time,m_sequenceKeys.back().time));key.time=time;key.cut=false;key.smooth=false;key.event.clear();
            const auto at=std::lower_bound(m_sequenceKeys.begin(),m_sequenceKeys.end(),key.time,[](const BlueprintCameraKey& k,float time){return k.time<time;});
            m_sequenceKey=static_cast<size_t>(at-m_sequenceKeys.begin());m_sequenceKeys.insert(at,key);m_sequenceTime=key.time;return;
        }
        if(click&&in(x,y,510,115,650,148)){if(m_sequenceKey>0&&m_sequenceKeys.size()>2){m_sequenceKeys.erase(m_sequenceKeys.begin()+static_cast<std::ptrdiff_t>(m_sequenceKey));m_sequenceKey=std::min(m_sequenceKey,m_sequenceKeys.size()-1);m_sequenceTime=m_sequenceKeys[m_sequenceKey].time;}else m_status="Keep the first key and at least two keys.";return;}
        if(click&&in(x,y,660,115,820,148)){auto& key=m_sequenceKeys[m_sequenceKey];if(key.cut){key.cut=false;key.smooth=true;}else if(key.smooth)key.smooth=false;else key.cut=true;return;}
        const float duration=m_sequenceKeys.back().time;
        m_sequenceOffset=std::clamp(m_sequenceOffset,0.f,duration-duration/m_sequenceZoom);
        if(in(x,y,280,165,1150,330)&&input.wheel()!=0&&!m_sequenceScrub)
        {
            const float position=std::clamp((x-280)/870.f,0.f,1.f),span=duration/m_sequenceZoom;
            if(input.raw().keys[static_cast<size_t>(Key::Shift)])
                m_sequenceOffset+=input.wheel()>0?-span*0.2f:span*0.2f;
            else
            {
                const float anchor=m_sequenceOffset+position*span;
                m_sequenceZoom=std::clamp(m_sequenceZoom*(input.wheel()>0?1.5f:1.f/1.5f),1.f,16.f);
                m_sequenceOffset=anchor-position*duration/m_sequenceZoom;
            }
            m_sequenceOffset=std::clamp(m_sequenceOffset,0.f,duration-duration/m_sequenceZoom);
            return;
        }
        const float visibleSpan=duration/m_sequenceZoom;
        if(click&&in(x,y,280,175,1150,320))
        {
            m_sequencePlaying=false;const float time=m_sequenceOffset+visibleSpan*std::clamp((x-280)/870.f,0.f,1.f);
            if(y>=207){float distance=9;for(size_t i=0;i<m_sequenceKeys.size();++i){const float d=std::abs(x-(280+870*(m_sequenceKeys[i].time-m_sequenceOffset)/visibleSpan));if(d<distance){distance=d;m_sequenceKey=i;}}if(distance<9){m_sequenceTime=m_sequenceKeys[m_sequenceKey].time;m_sequenceMoving=m_sequenceKey>0;m_sequenceMoveX=x;m_sequenceMoveDuration=duration;m_sequenceMoveOffset=m_sequenceOffset;m_sequenceMoveSpan=visibleSpan;return;}}
            m_sequenceScrub=true;m_sequenceTime=time;
        }
        if(m_sequenceScrub){if(left)m_sequenceTime=m_sequenceOffset+visibleSpan*std::clamp((x-280)/870.f,0.f,1.f);else m_sequenceScrub=false;}
        if(click&&in(x,y,800,475,1150,512)){m_sequenceField=8;m_sequenceText=m_sequenceKeys[m_sequenceKey].event;m_sequenceReplace=true;m_sequencePlaying=false;return;}
        if(click&&in(x,y,120,374,1152,421))
        {
            const int field=std::min(7,static_cast<int>((x-120)/129.f));const auto& key=m_sequenceKeys[m_sequenceKey];const float values[]={key.time,key.from[0],key.from[1],key.from[2],key.to[0],key.to[1],key.to[2],key.fov};
            m_sequenceField=field;m_sequenceText=std::to_string(values[field]);m_sequenceReplace=true;m_sequencePlaying=false;
        }
    }
    void BlueprintWorkspace::drawSequenceEditor(Canvas& c)
    {
        studioButton(c,100,64,1080,594,studioChrome);studioSection(c,108,69,1064,42);
        c.clip(120,74,660,30);c.text(*m_font,("SEQUENCER / "+(m_sequenceAsset.empty()?m_document.graphs[m_graph].owner:m_sequenceAsset)).c_str(),120,78,accent);c.noClip();
        studioButton(c,800,78,150,26,studioRaised);c.text(*m_font,"< Previous key",875,82,text,Align::Center);
        studioButton(c,960,78,150,26,studioRaised);c.text(*m_font,"Next key >",1035,82,text,Align::Center);
        studioButton(c,1120,78,40,26,studioRaised);c.text(*m_font,"...",1140,82,text,Align::Center);
        const auto button=[&](float x,float y,float w,const char* label){studioButton(c,x,y,w,33,studioAction);c.text(*m_font,label,x+w/2,y+7,text,Align::Center);};
        button(120,115,110,m_sequencePlaying?"Pause":"Play");button(240,115,110,"Rewind");button(360,115,140,"+ Key here");button(510,115,140,"Delete key");button(660,115,160,m_sequenceKeys[m_sequenceKey].cut?"Cut":m_sequenceKeys[m_sequenceKey].smooth?"Ease in/out":"Linear");button(830,115,140,"Append +1s");
        const float duration=m_sequenceMoving?m_sequenceMoveDuration:m_sequenceKeys.back().time;
        char timeLabel[64];std::snprintf(timeLabel,sizeof(timeLabel),"%.2f / %.2fs",m_sequenceTime,duration);c.text(*m_font,timeLabel,982,123,text);
        const float span=m_sequenceMoving?m_sequenceMoveSpan:duration/m_sequenceZoom;
        const float offset=m_sequenceMoving?m_sequenceMoveOffset:std::clamp(m_sequenceOffset,0.f,duration-span);
        const auto atTime=[&](float time){return 280+870*(time-offset)/span;};
        studioButton(c,120,165,1030,165,studioCanvas);const char* tracks[]={"Position XYZ >","Look target XYZ >","Field of view >","Events >"};
        const Color trackColors[]={{0.35f,0.65f,0.95f,1},{0.36f,0.79f,0.55f,1},{0.93f,0.66f,0.30f,1},{0.83f,0.49f,0.93f,1}};
        for(unsigned i=0;i<4;++i){const float yy=207.f+29.f*static_cast<float>(i);c.rect(120,yy,1030,27,i%2?Color{0.16f,0.18f,0.21f,1}:Color{0.20f,0.22f,0.25f,1});c.rect(120,yy,3,27,trackColors[i]);c.text(*m_font,tracks[i],132,yy+5,text);}
        c.clip(280,165,870,158);
        // A coloured segment represents the interpolation between real camera keys.
        // Event rows have point markers only; a cut does not imply an interpolated span.
        for(size_t i=1;i<m_sequenceKeys.size();++i)
        {
            if(m_sequenceKeys[i].cut)continue;
            const float x0=std::max(280.f,atTime(m_sequenceKeys[i-1].time));
            const float x1=std::min(1150.f,atTime(m_sequenceKeys[i].time));
            if(x1-x0<2)continue;
            for(unsigned track=0;track<3;++track)
            {
                const float yy=211.f+29.f*static_cast<float>(track);
                c.roundRect(x0,yy,x1-x0,18,3,studioShade(trackColors[track],0.44f));
                c.roundLine(x0,yy,x1-x0,18,3,1,studioShade(trackColors[track],0.78f));
            }
        }
        for(unsigned i=0;i<=10;++i){const float xx=280.f+87.f*static_cast<float>(i);c.line(xx,184,xx,320,1,{0.29f,0.31f,0.34f,1});char tick[24];std::snprintf(tick,sizeof(tick),"%.2f",offset+span*static_cast<float>(i)/10.f);c.text(*m_font,tick,xx,169,muted,Align::Center);}
        for(size_t i=0;i<m_sequenceKeys.size();++i)
        {
            const float xx=atTime(m_sequenceKeys[i].time);if(xx<280||xx>1150)continue;
            for(unsigned j=0;j<4;++j)
            {
                if(j==3&&m_sequenceKeys[i].event.empty())continue;
                const float yy=220.f+29.f*static_cast<float>(j),radius=i==m_sequenceKey?6.f:4.f;
                const Color ink=i==m_sequenceKey?Color{1,0.86f,0.55f,1}:trackColors[j];
                c.line(xx-radius,yy,xx,yy-radius,2,ink);c.line(xx,yy-radius,xx+radius,yy,2,ink);c.line(xx+radius,yy,xx,yy+radius,2,ink);c.line(xx,yy+radius,xx-radius,yy,2,ink);
            }
        }
        const float cursor=atTime(m_sequenceTime);c.line(cursor,181,cursor,320,2,accent);c.triangle({cursor-5,181},{cursor+5,181},{cursor,190},accent,accent,accent);c.noClip();
        const auto& key=m_sequenceKeys[m_sequenceKey];const float values[]={key.time,key.from[0],key.from[1],key.from[2],key.to[0],key.to[1],key.to[2],key.fov};const char* labels[]={"Time (s)","Position X","Position Y","Position Z","Target X","Target Y","Target Z","FOV"};
        studioSection(c,120,338,1030,29);const auto keyLabel="KEY "+std::to_string(m_sequenceKey+1)+" / "+std::to_string(m_sequenceKeys.size())+"    |    Drag to retime (Shift = free)";c.text(*m_font,keyLabel.c_str(),130,344,accent);
        for(unsigned i=0;i<8;++i){const float xx=120.f+129.f*static_cast<float>(i);c.text(*m_font,labels[i],xx,374,muted);const auto value=static_cast<int>(i)==m_sequenceField?m_sequenceText:std::to_string(values[i]);drawInspectorField(c,xx,395,123,26,value,static_cast<int>(i)==m_sequenceField);}
        const char* curves[]={"Camera path XZ","Position X","Position Y","Position Z","Target X","Target Y","Target Z","Field of view"};
        if(m_sequenceCurveTrack)
        {
            c.text(*m_font,("CURVE / "+std::string(curves[m_sequenceCurveTrack])+"   Drag a key vertically").c_str(),120,438,muted);
            const auto range=m_sequenceCurveDragging?m_sequenceCurveRange:studioSequenceRange(m_sequenceKeys,m_sequenceCurveTrack);
            const auto curveX=[&](float time){return 130+630*time/duration;};
            const auto curveY=[&](float value){return 570-100*(value-range.low)/(range.high-range.low);};
            c.rect(120,460,650,120,{0.10f,0.12f,0.15f,1});c.clip(120,460,650,120);
            for(unsigned j=0;j<=4;++j){const float yy=470+25.f*static_cast<float>(j);c.line(130,yy,760,yy,1,{0.23f,0.25f,0.28f,1});}
            float last=studioSequenceValue(blueprintCameraSample(m_sequenceKeys,0),m_sequenceCurveTrack);
            for(unsigned j=1;j<=100;++j)
            {
                const float time=duration*static_cast<float>(j)/100.f,value=studioSequenceValue(blueprintCameraSample(m_sequenceKeys,time),m_sequenceCurveTrack);
                c.line(curveX(duration*static_cast<float>(j-1)/100.f),curveY(last),curveX(time),curveY(value),2,accent);last=value;
            }
            for(size_t i=0;i<m_sequenceKeys.size();++i)c.circle(curveX(m_sequenceKeys[i].time),curveY(studioSequenceValue(m_sequenceKeys[i],m_sequenceCurveTrack)),i==m_sequenceKey?6.f:4.f,i==m_sequenceKey?Color{1,0.75f,0.25f,1}:accent);
            c.line(curveX(m_sequenceTime),460,curveX(m_sequenceTime),580,1,{1,0.45f,0.25f,1});c.noClip();
        }
        else
        {
        c.text(*m_font,"CAMERA PATH PREVIEW / XZ (schematic)",120,438,muted);
        float loX=key.from[0],hiX=loX,loZ=key.from[2],hiZ=loZ;
        for(const auto& k:m_sequenceKeys){loX=std::min({loX,k.from[0],k.to[0]});hiX=std::max({hiX,k.from[0],k.to[0]});loZ=std::min({loZ,k.from[2],k.to[2]});hiZ=std::max({hiZ,k.from[2],k.to[2]});}
        const float scale=std::min(650.f/std::max(1.f,hiX-loX),100.f/std::max(1.f,hiZ-loZ));const auto px=[&](float v){return 445+(v-(loX+hiX)/2)*scale;};const auto pz=[&](float v){return 520+(v-(loZ+hiZ)/2)*scale;};
        c.rect(120,460,650,120,{0.10f,0.12f,0.15f,1});
        for(size_t i=1;i<m_sequenceKeys.size();++i){const auto& a=m_sequenceKeys[i-1];const auto& b=m_sequenceKeys[i];if(!b.cut)c.line(px(a.from[0]),pz(a.from[2]),px(b.from[0]),pz(b.from[2]),2,accent);}
        const auto sample=blueprintCameraSample(m_sequenceKeys,m_sequenceTime);c.line(px(sample.from[0]),pz(sample.from[2]),px(sample.to[0]),pz(sample.to[2]),2,{1,0.75f,0.25f,1});c.circle(px(sample.from[0]),pz(sample.from[2]),5,accent);c.circle(px(sample.to[0]),pz(sample.to[2]),4,{1,0.75f,0.25f,1});
        }
        c.roundRect(800,515,350,23,3,studioAction);
        c.text(*m_font,(std::string("Preview: ")+curves[m_sequenceCurveTrack]+" >").c_str(),975,518,text,Align::Center);
        c.text(*m_font,"Event at selected key (local void function)",800,447,muted);
        c.roundRect(800,475,350,37,4,m_sequenceField==8?Color{0.24f,0.35f,0.48f,1}:Color{0.20f,0.23f,0.28f,1});const auto marker=m_sequenceField==8?m_sequenceText:key.event;c.clip(805,475,340,37);drawEntryText(c,marker.c_str(),810,483,text,m_sequenceField==8,"Optional function name");c.noClip();
        if(m_sequenceAsset.empty())button(800,540,350,"Save as reusable sequence");
        else button(800,540,350,"Apply & float key editor");
        c.clip(120,582,1040,25);c.text(*m_font,m_status.c_str(),120,586,muted);c.noClip();
        c.text(*m_font,"Wheel zoom | Shift+wheel pan | Drag keys | Enter = Apply | Esc = Cancel",120,620,muted);button(910,610,120,"Apply");button(1040,610,120,"Cancel");
    }
    bool BlueprintWorkspace::beginCurveEditor(Input& input)
    {
        std::vector<std::string> values;
        if(!m_document.cubicPoints(m_graph,m_selection,values,m_status))return false;
        float minX=0,maxX=0,minY=0,maxY=0;
        for(size_t i=0;i<4;++i)
        {
            std::vector<std::string> parts;
            if(!blueprintInputComponents("Vec2",values[i],parts))return false;
            const float x=std::strtof(parts[0].c_str(),nullptr),y=std::strtof(parts[1].c_str(),nullptr);
            if(std::abs(x)>1000000||std::abs(y)>1000000){m_status="Visual editor supports coordinates within +/-1,000,000. Use the input inspector for larger values.";return false;}
            m_curveX[i]=x;m_curveY[i]=y;
            if(i==0){minX=maxX=x;minY=maxY=y;}
            else {minX=std::min(minX,x);maxX=std::max(maxX,x);minY=std::min(minY,y);maxY=std::max(maxY,y);}
        }
        m_curveCenterX=(minX+maxX)*0.5f;m_curveCenterY=(minY+maxY)*0.5f;
        m_curveScale=std::min(650.f/std::max(1.f,maxX-minX),330.f/std::max(1.f,maxY-minY));
        m_curveDrag=-1;m_curveChanged=false;m_focus=17;input.setTyping(false);clearWire();
        m_status="Drag the four control points. Apply saves all four in one undo step.";NX_INFO("Blueprint Studio: cubic curve editor opened");return true;
    }
    bool BlueprintWorkspace::jointPoint(const InputDetail& detail,float& x,float& y) const
    {
        if(detail.type!="Vec2"&&detail.type!="Vec3")return false;
        if(!detail.editable)return false;
        std::vector<std::string> parts;
        const auto value=detail.origin=="Required"?(detail.type=="Vec2"?"0,0":"0,0,0"):detail.value;
        if(!blueprintInputComponents(detail.type,value,parts))return false;
        const unsigned a=m_jointPlane==2?1:0,b=m_jointPlane==0?1:2;
        if(a>=parts.size()||b>=parts.size())return false;
        x=std::strtof(parts[a].c_str(),nullptr);y=std::strtof(parts[b].c_str(),nullptr);
        return std::isfinite(x)&&std::isfinite(y);
    }
    void BlueprintWorkspace::beginJointEditor(Input& input)
    {
        m_jointPlane=0;m_jointPin.clear();m_jointExtent=4;
        for(const auto& detail:inputDetails(m_selection))
        {
            float x=0,y=0;
            if(jointPoint(detail,x,y))
            {
                if(m_jointPin.empty())m_jointPin=detail.name;
                m_jointExtent=std::max(m_jointExtent,std::max(std::abs(x),std::abs(y))*1.15f);
            }
        }
        m_focus=18;input.setTyping(false);clearWire();
        m_status="Select a constant vector and click the grid. Other values: click Edit.";
    }
    void BlueprintWorkspace::updateJointEditor(Input& input,float x,float y,bool click)
    {
        if(!click)return;
        if(in(x,y,990,110,1090,144)){m_focus=0;return;}
        const auto details=inputDetails(m_selection);
        const bool three=std::any_of(details.begin(),details.end(),[](const InputDetail& row){return row.type=="Vec3";});
        if(in(x,y,230,155,510,186))
        {
            if(three)m_jointPlane=std::min(2u,static_cast<unsigned>((x-230)/94));
            m_jointExtent=4;
            for(const auto& detail:details){float a=0,b=0;if(jointPoint(detail,a,b))m_jointExtent=std::max(m_jointExtent,std::max(std::abs(a),std::abs(b))*1.15f);}
            return;
        }
        if(in(x,y,520,155,610,186)){m_jointExtent=std::max(0.25f,m_jointExtent*0.5f);return;}
        if(in(x,y,620,155,710,186)){m_jointExtent=std::min(1000000.f,m_jointExtent*2.f);return;}
        for(size_t i=0;i<details.size();++i)
        {
            const auto& detail=details[i];const float yy=196+40*static_cast<float>(i);
            if(!in(x,y,730,yy,1090,yy+36)||!detail.editable)continue;
            if(x>=1000){beginInputEdit(m_selection,detail.name,input);return;}
            if(detail.type=="Vec2"||detail.type=="Vec3"){m_jointPin=detail.name;m_status="Selected "+detail.name+"; click the grid to place it.";}
            else beginInputEdit(m_selection,detail.name,input);
            return;
        }
        if(!m_jointPin.empty()&&in(x,y,230,196,710,556))
        {
            const float u=(x-470)/170*m_jointExtent,v=(376-y)/170*m_jointExtent;
            if(m_document.setJointProjection(m_graph,m_selection,m_jointPin,m_jointPlane,u,v,m_status))
            {rebuildPins();m_diagnostic={};m_status="Updated "+m_jointPin+" (undo available).";}
        }
    }
    void BlueprintWorkspace::drawJointEditor(Canvas& c)
    {
        const auto details=inputDetails(m_selection);
        const bool three=std::any_of(details.begin(),details.end(),[](const InputDetail& row){return row.type=="Vec3";});
        const Color panel=studioAction,dark={0.13f,0.15f,0.18f,1};
        const auto button=[&](float x,float y,float width,const char* label,bool active)
        {c.roundRect(x,y,width,31,4,active?panel:dark);c.text(*m_font,label,x+width/2,y+5,text,Align::Center);};
        c.roundRect(210,95,900,530,8,studioChrome);
        const auto& node=m_document.graphs[m_graph].nodes[m_selection];
        c.text(*m_font,("PHYSICS JOINT / "+title(node)).c_str(),230,117,accent);button(990,110,100,"Close",false);
        button(230,155,90,"XY",m_jointPlane==0);if(three){button(324,155,90,"XZ",m_jointPlane==1);button(418,155,90,"YZ",m_jointPlane==2);}
        button(520,155,90,"Zoom +",false);button(620,155,90,"Zoom -",false);
        c.rect(230,196,480,360,dark);c.push();c.clip(230,196,480,360);
        for(int i=-4;i<=4;++i)
        {
            const float offset=42.5f*static_cast<float>(i);const Color ink=i==0?muted:Color{0.23f,0.26f,0.30f,1};
            c.line(470+offset,196,470+offset,556,1,ink);c.line(230,376+offset,710,376+offset,1,ink);
        }
        c.text(*m_font,m_jointPlane==2?"Y":"X",690,379,muted);c.text(*m_font,m_jointPlane==0?"Y":"Z",475,200,muted);
        std::vector<Vec2> anchors;
        for(const auto& row:details)
        {
            float u=0,v=0;if(!jointPoint(row,u,v))continue;
            if(row.name!="axis")anchors.push_back({470+u/m_jointExtent*170,376-v/m_jointExtent*170});
        }
        if(anchors.size()>=2)c.line(anchors[0].x,anchors[0].y,anchors[1].x,anchors[1].y,2,muted);
        for(const auto& row:details)
        {
            float u=0,v=0;if(!jointPoint(row,u,v))continue;
            const float px=470+u/m_jointExtent*170,py=376-v/m_jointExtent*170;
            const auto ink=row.name==m_jointPin?accent:Color{0.35f,0.82f,0.58f,1};
            if(row.name=="axis")c.line(470,376,px,py,2,ink);
            c.circle(px,py,6,ink);c.text(*m_font,row.name.c_str(),px+9,py-16,ink);
        }
        c.pop();
        for(size_t i=0;i<details.size();++i)
        {
            const auto& row=details[i];const float yy=196+40*static_cast<float>(i);
            c.rect(730,yy,360,36,row.name==m_jointPin?panel:dark);
            c.push();c.clip(738,yy,255,36);
            c.text(*m_font,(row.name+" / "+row.type).c_str(),738,yy+1,text);c.text(*m_font,row.value.c_str(),738,yy+18,muted);c.pop();
            if(row.editable)button(1000,yy+2,90,"Edit",false);
        }
        c.clip(230,569,860,42);c.text(*m_font,m_status.c_str(),230,573,muted);c.noClip();
        c.text(*m_font,"World-coordinate schematic | Connected body/parameter pins remain graph-driven.",230,595,muted);
    }
    StudioPanelView BlueprintWorkspace::floatingPanelView(unsigned panel) const
    {
        StudioPanelView view;
        const auto kind=static_cast<StudioPanel>(panel);
        const char* labels[]={"Window / Floating panels","My Blueprint","Components","Variables","Node Library","Node Details","Content Browser","Widget Hierarchy","Widget Palette","Widget Details","Scene Outliner","Sequence Key Editor","Scene Instance Details","Actor Components","Actor Component Details","Widget Animation","Editor Settings","Preview Lighting","Class Defaults","Class Settings","Events"};
        view.title=labels[panel];
        view.context=m_document.name+"/"+m_document.assetRoot+"/"+std::to_string(m_document.revision())+"/"+std::to_string(m_graph)+"/"+std::to_string(m_selection)+"/"+m_visualSelection+"/"+m_widgetSelection;
        const bool graphReady=m_graph<m_document.graphs.size();
        const bool graphEditing=graphReady&&!m_playing&&!m_focus&&!modalOpen()&&!m_actorEditor&&!m_drag&&!m_marquee&&!m_pinMenu&&!m_quickMenu&&!m_layoutMenu;
        const bool widgetEditing=m_widgetDesigner&&m_assetBrowser&&!m_visualInput&&!m_rgbOpen&&!m_playing&&!m_widgetDragging&&!m_widgetPreviewDrag;
        const auto add=[&](std::string key,std::string label,std::string value={},bool editable=false)
        {view.rows.push_back({std::move(key),std::move(label),std::move(value),editable});};
        if(kind==StudioPanel::ClassDefaults||kind==StudioPanel::ClassSettings||kind==StudioPanel::Events)
        {
            const auto actor=classPanelActor(),owner=classPanelOwner();
            const auto* asset=m_document.visualAsset(actor);
            view.context+="/"+actor+"/"+owner;
            // The actor viewport deliberately sets m_assetBrowser; modalOpen() therefore
            // cannot distinguish it from an actual blocking browser. Reuse the main
            // menu interaction guard and refuse edits during viewport gestures.
            const bool actorEditing=m_actorEditor&&!actor.empty()&&!m_actorOrbit&&!m_actorCollisionMenu&&!m_rgbOpen;
            view.enabled=studioMenuAvailable()&&!m_layoutMenu&&!m_layoutDragging&&(graphEditing||actorEditing);
            if(kind==StudioPanel::ClassDefaults)
            {
                view.enabled=view.enabled&&asset;view.action="Reset inherited root overrides";
                view.help="Edit the actor class root, not a placed instance. Reset removes a local override to inherit future parent changes. Parent-only fields must be edited in the parent.";
                if(asset)
                {
                    std::string source,error;JsonTree tree;
                    if(m_document.visualActorRoot(actor,source,error)&&tree.parse(source.data(),source.size()))
                    {
                        const auto item=tree.root();
                        const bool derived=!asset->dependencies.empty();
                        const auto property=[&](const std::string& key,const std::string& label,const std::string& value)
                        {
                            const bool editable=!derived||BlueprintDocument::supportsActorRootOverride(key);
                            const bool overridden=derived&&m_document.hasActorRootOverride(actor,key);
                            const std::string state=!derived?"":!editable?" [parent only]":overridden?" [override]":" [inherited]";
                            add(key,label+state,value,editable);
                            if(overridden)add("reset:"+key,"Reset / "+label+(key=="model"?" (mesh + animation)":""));
                        };
                        for(const char* key:{"place","angles","size"})property(key,std::string("Transform / ")+key,actorVector(item[key],key));
                        for(const auto& prop:sceneClassProperties)property(prop.key,std::string(scenePropertyGroups[prop.category])+" / "+prop.label,sceneClassValue(item,prop.key));
                        if(!asset->dependencies.empty())add("resetInherited","Reset inherited root overrides");
                    }
                }
                else view.help="Open an actor viewport or its unambiguous class graph.";
            }
            else if(kind==StudioPanel::ClassSettings)
            {
                view.action="Open / create";view.help="Actor parents follow asset inheritance; standalone Behaviour parents can be edited after validation.";
                if(asset)
                {
                    const auto* parent=asset->dependencies.empty()?nullptr:m_document.visualAsset(asset->dependencies.front());
                    add("identity",asset->title,parent?parent->title:"Root actor");
                    add("derive","Create derived actor");
                    if(parent)add("parentActor","Open parent actor",parent->title);
                    add("construction","Open Construction Script");
                }
                if(owner.rfind("behaviour:",0)==0)
                {
                    const auto parent=m_document.parentBehaviour(owner);
                    add("parentBehaviour","Parent Behaviour (name or blank)",parent.empty()?"":parent.substr(10),!asset);
                    if(!asset)
                    {
                        add("construction","Open Construction Script");
                        for(const auto& candidate:m_document.behaviours())if("behaviour:"+candidate!=owner)add("base:"+candidate,"Parent candidate / "+candidate);
                    }
                }
                for(const auto index:m_document.availableFunctionOverrides(owner,actor))
                {
                    const auto& fn=m_document.graphs[index];
                    add("override:"+fn.name,"Override / "+fn.name,m_document.functionSignature(index)+" / "+fn.owner);
                }
                if(!asset&&owner.rfind("behaviour:",0)!=0){view.enabled=false;view.help="Select an actor or Behaviour class.";}
            }
            else
            {
                view.action="Add / open event";view.help="Only supported native callbacks are listed. Existing events open rather than duplicating.";
                const bool behaviour=asset||owner.rfind("behaviour:",0)==0;
                const auto screens=m_document.screens();
                if(!behaviour&&std::find(screens.begin(),screens.end(),owner)==screens.end())
                {view.enabled=false;view.help="Select an actor, Behaviour or screen with native callbacks.";return view;}
                if(graphReady&&!m_actorEditor&&!m_document.widgetGraphAssets()[m_graph].empty()){view.enabled=false;view.help="Use the widget designer Events controls for widget callbacks.";return view;}
                const auto eventRow=[&](const char* event)
                {
                    const bool exists=std::any_of(m_document.graphs.begin(),m_document.graphs.end(),[&](const BlueprintDocument::Graph& g){return g.owner==owner&&g.name==event&&g.kind=="event";});
                    add(event,std::string(exists?"Open / ":"+ ")+event,exists?"Existing":"Available");
                };
                if(behaviour)for(const char* event:{"start","update","onHit","onLeave","onGone"})eventRow(event);
                else for(const char* event:{"onEnter","update","draw","onSuspend","onResume","onExit","onLevelTouch","onLevelAgent"})eventRow(event);
            }
            return view;
        }
        if(kind==StudioPanel::Lighting)
        {
            view.context="preview-lighting";view.enabled=!m_playing;view.action="Toggle / preset";
            view.help="Live desktop preview only. SSR reflects visible upward-facing surfaces, not off-screen geometry. Smart lighting adds contact darkening and adaptive exposure.";
            const auto flag=[](bool b){return b?"On":"Off";};
            add("rasterPreset","Preset: Enhanced raster (no rays)");
            add("autoPreset","Preset: Automatic (rays with raster fallback)");
            add("resetLighting","Preset: Default raster");
            add("copyDetail","Force per-copy LOD (preview only)",flag(m_sceneCopyDetail));
            add("rays","Hardware ray tracing",flag(m_sceneRayPreview));
            add("rayReflections","Ray-traced reflections",flag(m_sceneRayReflections));
            add("rayAO","Ray ambient occlusion",flag(m_sceneRayOcclusion));
            add("raySamples","Ray samples (1-16)",std::to_string(m_sceneRaySamples),true);
            add("raySun","Sun size (degrees)",sceneNumber(m_sceneRaySunSize),true);
            add("rayLight","Light size (metres)",sceneNumber(m_sceneRayLightSize),true);
            add("rayRadius","Ray AO radius (metres)",sceneNumber(m_sceneRayRadius),true);
            add("ssr","Screen-space reflections (independent)",flag(m_previewLighting.reflections));
            add("ssrStrength","Screen-space reflection strength",sceneNumber(m_previewLighting.reflectionStrength),true);
            add("smart","Smart raster lighting (AO / exposure)",flag(m_previewLighting.smartLighting));
            add("aoStrength","Screen-space AO strength",sceneNumber(m_previewLighting.occlusionStrength),true);
            add("aoRadius","Screen-space AO radius (metres)",sceneNumber(m_previewLighting.occlusionRadius),true);
            add("exposure","Auto exposure target (0 disables)",sceneNumber(m_previewLighting.exposure),true);
            add("exposureRange","Auto exposure range",sceneNumber(m_previewLighting.exposureRange),true);
            if(!m_forestWorld&&!m_actorEditor&&m_visualPlacement&&m_assetBrowser)
            {
                if(const auto* authored=m_document.sceneLighting(assetScreen()))
                {
                    add("scene:inherit","Scene: inherit graph lighting",authored->mode=="inherit"?"Selected":"");
                    add("scene:raster","Scene: basic raster",authored->mode=="raster"?"Selected":"");
                    add("scene:enhanced","Scene: enhanced raster",authored->mode=="enhanced"?"Selected":"");
                    add("scene:automatic","Scene: automatic GPU quality",authored->mode=="automatic"?"Selected":"");
                    add("scene:sun","Scene sun intensity",sceneNumber(authored->sun),true);
                    add("scene:ambient","Scene ambient fill (approximate indirect)",sceneNumber(authored->ambient),true);
                    add("scene:shadows","Scene shadow strength",sceneNumber(authored->shadows),true);
                    add("scene:shadowDistance","Scene shadow distance",sceneNumber(authored->shadowDistance),true);
                    add("scene:bakeOff","Static lightmap bake: off",authored->bakeResolution==0?"Selected":"");
                    add("scene:bake16","Static lightmap bake: 16 x 16",authored->bakeResolution==16?"Selected":"");
                    add("scene:bake32","Static lightmap bake: 32 x 32",authored->bakeResolution==32?"Selected":"");
                    add("scene:bakeFast","Bake quality: Fast",authored->bakeQuality==0?"Selected":"");
                    add("scene:bakeBalanced","Bake quality: Balanced",authored->bakeQuality==1?"Selected":"");
                    add("scene:bakeHigh","Bake quality: High",authored->bakeQuality==2?"Selected":"");
                    add("scene:bakeUltra","Bake quality: Ultra",authored->bakeQuality==3?"Selected":"");
                    add("scene:bakeSunRadius","Baked sun angular radius (degrees, 0 = hard)",sceneNumber(authored->bakeSunRadius),true);
                    add("scene:bakeBounce","Baked diffuse bounce strength (0 = off)",sceneNumber(authored->bakeBounce),true);
                    add("scene:bakeBounceCount","Baked diffuse bounce count (1-4)",sceneNumber(authored->bakeBounceCount),true);
                    add("scene:reflections","Scene SSR strength",sceneNumber(authored->reflections),true);
                    add("scene:ao","Scene AO strength",sceneNumber(authored->ao),true);
                    add("scene:aoRadius","Scene AO radius",sceneNumber(authored->aoRadius),true);
                    add("scene:exposure","Scene exposure target",sceneNumber(authored->exposure),true);
                    add("scene:exposureRange","Scene exposure range",sceneNumber(authored->exposureRange),true);
                    view.context+="/"+m_document.assetRoot+"/"+assetScreen();
                    view.help+=" Scene rows save with the project and compile before On Enter graph actions. Static lightmap bake supports rotated planes, boxes and bounded diffuse imported models in simple constant actor-only On Enter scenes. Optional baked bounce transfers direct light from coloured box faces; other scenes keep dynamic lighting. Place a Reflection Probe from Lights for cached off-screen reflections.";
                }
            }
            add("infoRays","GPU ray capability",m_previewRayAvailable?"Available":"Unavailable");
            add("infoDepth","GPU depth effects",m_previewDepthAvailable?"Available":"Unavailable");
            return view;
        }
        if(kind==StudioPanel::EditorSettings)
        {
            view.context="editor-settings";view.enabled=!m_playing;view.action="Toggle / preset";view.help="Search preferences. Choose a value, toggle a switch, or reset an individual setting. Changes save immediately.";
            const auto flag=[](bool b){return b?"On":"Off";};
            add("appearanceTheme","Appearance theme (activate to cycle)",studioAppearance::themeName(m_appearanceTheme),true);
            add("appearanceVision","Graph colour accessibility (activate to cycle)",studioAppearance::visionName(m_appearanceVision),true);
            add("appearanceShapes","Extra graph pin shapes (automatic with accessible palette)",flag(m_appearanceShapes));
            add("appearanceAccent","Custom accent (#RRGGBB or Default)",studioAppearance::accentText(m_appearanceAccent),true);
            add("appearanceWireWidth","Graph wire weight (1 normal, 2 bold, 3 heavy)",std::to_string(m_appearanceWireWidth),true);
            add("appearanceExport","Export appearance profile","own/studio-appearance.json");
            add("appearanceImport","Import appearance profile","own/studio-appearance.json");
            add("appearanceReset","Reset appearance only");
            add("freeLook","Camera: first-person look",flag(m_sceneFreeLook));add("fov","Camera field of view (30-100)",sceneNumber(m_sceneCameraFov),true);
            add("speed","Camera speed (units/s)",sceneNumber(m_sceneFlightSpeed),true);add("plane","Placement plane Y",sceneNumber(m_sceneDefaultPlane),true);
            add("sky","Editor sky",flag(m_sceneSky));add("grid","World grid",flag(m_sceneGrid));add("selectedCollision","Scene selected collision",flag(m_sceneSelectedCollision));add("yaw","Invert horizontal rotation",flag(m_sceneInvertYaw));add("pitch","Invert vertical rotation",flag(m_sceneInvertPitch));
            add("interval","Autosave interval (seconds; 0 disables)",sceneNumber(m_autosaveSeconds),true);add("projectAutosave","Autosave named project (otherwise recovery only)",flag(m_autosaveProject));
            add("density","UI density (0 auto, 1=100%, 2=125%, 3=150%)",std::to_string(m_uiScale),true);add("wires","Graph wires (0 curved, 1 orthogonal, 2 straight)",std::to_string(m_wireStyle),true);
            add("confirm","Confirm deletion",flag(m_confirmDelete));add("cameraSlow","Camera preset: Precision (4 u/s, 50 deg)");add("cameraNormal","Camera preset: Standard (12 u/s, 55 deg)");add("cameraFast","Camera preset: Large scene (48 u/s, 75 deg)");add("reset","Reset editor preferences");
            return view;
        }
        if(kind==StudioPanel::Windows)
        {
            view.context="windows";view.enabled=true;view.action="Open panel";
            view.help="Open or dock tools. Graph columns reclaim space; scene, actor and widget tools mirror the active workspace.";
            add("left","Detach left column (three panels)");add("right","Detach right column (two panels)");
            for(unsigned i=1;i<static_cast<unsigned>(StudioPanel::Count);++i)add(std::to_string(i),std::string(labels[i])+((m_floatPanels&(1u<<i))?" [floating]":""));
            add("scene-tools","Float scene outliner and instance details");
            add("actor-tools","Float actor components and details");
            add("widget-tools","Float widget hierarchy, palette, details and animation");
            add("dock-all","Dock all floating tools");
            add("debug","Xbox Debugger");return view;
        }
        if(kind==StudioPanel::Graphs)
        {
            view.enabled=graphEditing&&graphNavigationAvailable();view.action="Open / add";view.help="Search Bookmarks or any graph, function, variable or dispatcher. Select an action to open, add or remove.";
            if(graphReady)
            {
                add("mark:add","Bookmarks / + Save current view");
                for(const auto& mark:m_graphBookmarks)
                {
                    const auto& location=mark.location;
                    const auto index=graphTabIndex(location.view);
                    const auto id=std::to_string(mark.id);
                    std::string label=mark.name+" / "+location.view.owner+" / "+location.view.name;
                    add("mark:rename:"+id,"Bookmarks / Rename / "+mark.name,mark.name,true);
                    if(index<m_document.graphs.size())
                    {
                        for(const auto& node:m_document.graphs[index].nodes)if(node.id==location.primary){label+=" / "+title(node);break;}
                        add("mark:open:"+id,"Bookmarks / Open / "+label);
                    }
                    else label+=" (missing graph)";
                    add("mark:remove:"+id,"Bookmarks / Remove / "+label);
                }
            }
            const char* groups[]={"Events","Construction Script","Functions","Macros","Event dispatchers","Shared library","Types"};
            for(unsigned group=0;group<7;++group)for(size_t i=0;i<m_document.graphs.size();++i)
            {
                const auto& graph=m_document.graphs[i];
                const unsigned kindAt=graph.dataRole=="enum"||graph.dataRole=="struct"?6u:graph.sharedLibrary?5u:graph.inlineMacro?3u:graph.dataRole=="event"?4u:(graph.kind=="event"||graph.dataRole=="customEvent")?0u:graph.name=="Construction"?1u:2u;
                if(kindAt==group)add(std::to_string(i),std::string(groups[group])+" / "+graph.owner+" / "+graph.name);
            }
            if(graphReady)
            {
                const auto vars=variableRows();
                for(size_t i=0;i<vars.size();++i)add("var:"+std::to_string(i),"Variables / "+vars[i].field.name+" : "+vars[i].field.type,vars[i].field.value);
                add("newFunction","+ Function");add("newVariable","+ Variable");add("events","Events inspector");
                if(m_document.graphs[m_graph].owner.rfind("behaviour:",0)==0)add("construction","Construction Script");
            }
        }
        else if(kind==StudioPanel::Components&&graphReady)
        {
            view.enabled=graphEditing;view.action="Open component";view.help="Open an actor or component in the main viewport.";
            const auto rows=componentNavigation();
            for(size_t i=0;i<rows.size();++i)add(std::to_string(i),std::string(rows[i].depth*2,' ')+rows[i].label);
        }
        else if(kind==StudioPanel::Variables&&graphReady)
        {
            view.enabled=graphEditing;view.action="Add getter to graph";view.help="Double-click a variable to create a getter. Edit a declared initial value below.";
            const auto rows=variableRows();
            for(size_t i=0;i<rows.size();++i){const auto& row=rows[i];add(std::to_string(i),(row.global?"Global / ":"")+row.field.name+" : "+row.field.type,row.field.value,row.explicitField&&!row.inherited&&blueprintLiteralType(row.field.type));}
        }
        else if(kind==StudioPanel::Nodes&&graphReady)
        {
            view.enabled=graphEditing;view.action="Add node";view.help="Search the compatible node catalogue. Double-click to add at the graph centre.";
            for(const auto* spec:compatibleCatalogue())add(spec->id,spec->category+" / "+spec->title);
        }
        else if(kind==StudioPanel::Details&&graphReady)
        {
            view.enabled=graphEditing;view.help="Select a graph node in the main editor. Edit unwired input values here.";
            if(m_selection<m_document.graphs[m_graph].nodes.size())
            {
                const auto& node=m_document.graphs[m_graph].nodes[m_selection];
                add("title",title(node));if(node.kind.rfind("literal:",0)==0)add("literal","Literal value",node.ref,true);
                for(const auto& item:inputDetails(m_selection))
                    add("input:"+item.name,item.name+" : "+item.type,item.value,item.editable);
            }
        }
        else if(kind==StudioPanel::Content)
        {
            view.enabled=graphEditing;view.action="Open asset";view.help="Open a reusable actor, widget or sequence in the main editor.";
            for(const auto& asset:m_document.visualAssets())add(asset.id,asset.kind+" / "+asset.title);
        }
        else if(kind==StudioPanel::SceneOutliner)
        {
            view.enabled=m_visualPlacement&&m_assetBrowser&&!m_playing&&!m_visualInput&&!m_placementDragging;
            view.action="Select actor";view.help="Open a scene in the editor. Choose an actor or edit its X,Y,Z position.";
            for(const auto& marker:actorMarkers(m_document,assetScreen()))
                add(marker.id,marker.label+" / "+marker.asset,std::to_string(marker.x)+","+std::to_string(marker.y)+","+std::to_string(marker.z),true);
        }
        else if(kind==StudioPanel::SceneDetails)
        {
            view.enabled=m_visualPlacement&&m_assetBrowser&&!m_playing&&!m_visualInput&&!m_placementDragging;
            view.context+="/"+m_placementSelectedId;view.help="Select an instance in the scene or floating outliner. Blank values inherit the actor class.";
            for(const auto& marker:actorMarkers(m_document,assetScreen()))if(marker.id==m_placementSelectedId)
            {
                add("identity",marker.label);
                const char* props[]={"place","rotationOverride","sizeOverride","instanceName"};
                const char* names[]={"Location XYZ","Rotation XYZ","Scale XYZ","Instance name"};
                const auto& node=m_document.graphs[marker.graph].nodes[marker.node];
                for(unsigned i=0;i<4;++i){std::string value;for(const auto& v:node.values)if(v.pin==props[i])value=v.value;add(props[i],names[i],value,true);}
                break;
            }
        }
        else if(kind==StudioPanel::ActorComponents||kind==StudioPanel::ActorDetails)
        {
            view.enabled=m_actorEditor&&!m_visualInput&&!m_playing&&m_actorDragAxis<0&&!m_actorOrbit;
            view.context+="/"+std::to_string(m_visualComponent);
            std::string source,error;JsonTree tree;
            if(m_actorEditor&&m_document.visualActorSource(m_visualSelection,source,error)&&tree.parse(source.data(),source.size()))
            {
                const auto entities=tree.root()["entities"];
                if(kind==StudioPanel::ActorComponents)
                {
                    view.action="Select component";view.help="Select a component in the actor viewport.";
                    for(u32 i=0;i<entities.count();++i){const auto item=entities[i];add(std::to_string(i),std::string(item["name"].text("Component"))+(i==m_visualComponent?" [selected]":""));}
                }
                else
                {
                    view.help="Edit selected component values. Transform fields accept X,Y,Z.";
                    const auto item=entities[static_cast<u32>(m_visualComponent)];
                    if(item.exists())for(unsigned i=0;i<sizeof(actorProperties)/sizeof(actorProperties[0]);++i)
                    {
                        // Collision shape and collider generation retain their specialized viewport controls.
                        if(i==7)continue;
                        const auto v=item[actorProperties[i]];
                        std::string value=v.isNumber()?std::to_string(v.exact()):v.type()==JsonTree::Type::Bool?(v.flag()?"true":"false"):v.text();
                        if(i>=1&&i<=3)value=actorVector(v,actorProperties[i]);else if(i==13)value=actorVector(v,"place");else if(i>=17)value=sceneClassValue(item,actorProperties[i]);
                        add(actorProperties[i],actorPropertyLabels[i],value,true);
                    }
                }
            }
        }
        else if(kind==StudioPanel::WidgetAnimation)
        {
            view.enabled=widgetEditing&&m_widgetPaletteDrag.empty()&&!m_widgetTimelineScrub;
            view.action="Seek / toggle playback";view.help="Select a widget. Edit existing animation keys or add a key at the current playhead.";
            const auto* page=m_document.visualAsset(m_visualSelection);JsonTree tree;
            if(page&&page->kind=="widget"&&!m_widgetSelection.empty()&&tree.parse(page->source.data(),page->source.size()))
            {
                const auto item=designItem(tree.root(),m_widgetSelection),animation=item["animation"];
                if(item.exists())
                {
                    view.context+=m_widgetTimelinePlay?"/playing":"/"+std::to_string(m_widgetTimelineTime);
                    add("play",m_widgetTimelinePlay?"Pause":"Play");add("rewind","Rewind");
                    const auto duration=animation["duration"];add("duration","Duration (seconds)",duration.exists()?std::to_string(duration.number()):"2",!m_widgetTimelinePlay);
                    for(unsigned i=0;i<5;++i)
                    {
                        const auto track=timelineTracks[i];
                        if(!m_widgetTimelinePlay)add(std::string("new:")+track,std::string("Set ")+track+" at playhead",i==2||i==3?"1":"0",true);
                        for(auto key=animation[track].first();key.exists();key=key.next())
                        {const auto time=std::to_string(key[0u].number());add(std::string("key:")+track+":"+time,std::string(track)+" / "+time+"s",std::to_string(key[1u].number()),!m_widgetTimelinePlay);}
                    }
                }
            }
        }
        else if(kind==StudioPanel::SequenceKeys)
        {
            view.enabled=graphEditing;view.action="Select sequence / append key";
            view.context+="/"+m_floatingSequence;
            view.help="Select a reusable sequence, then edit key values. Changes are undoable and update every linked node.";
            for(const auto& asset:m_document.visualAssets())if(asset.kind=="sequence")add("asset:"+asset.id,asset.title+(asset.id==m_floatingSequence?" [editing]":""));
            std::vector<BlueprintCameraKey> keys;std::string error;
            if(!m_floatingSequence.empty()&&m_document.cameraSequenceKeys(m_floatingSequence,keys,error)&&!keys.empty())
            {
                add("timeline","Open full Sequencer");
                if(keys.size()<64&&keys.back().time<3599.f)add("append","Append camera key (+1 second)");
                for(size_t i=0;i<keys.size();++i)
                {
                    const auto& key=keys[i];const std::string prefix="Key "+std::to_string(i+1)+" / ";
                    const float values[]={key.time,key.from[0],key.from[1],key.from[2],key.to[0],key.to[1],key.to[2],key.fov};
                    const char* fields[]={"Time","Camera X","Camera Y","Camera Z","Target X","Target Y","Target Z","Field of view"};
                    for(unsigned field=0;field<8;++field)add("key:"+std::to_string(i)+":"+std::to_string(field),prefix+fields[field],std::to_string(values[field]),i!=0||field!=0);
                    add("key:"+std::to_string(i)+":8",prefix+"Event",key.event,true);
                    add("mode:"+std::to_string(i),prefix+"Interpolation",key.cut?"Cut":key.smooth?"Ease in/out":"Linear");
                    if(i&&keys.size()>2)add("delete:"+std::to_string(i),prefix+"Delete key");
                }
            }
        }
        else
        {
            view.enabled=widgetEditing;view.help="Open a widget in UMG to use this panel.";
            const auto* page=m_document.visualAsset(m_visualSelection);JsonTree tree;
            if(m_widgetDesigner&&page&&page->kind=="widget"&&tree.parse(page->source.data(),page->source.size()))
            {
                if(kind==StudioPanel::WidgetHierarchy)
                {
                    view.action="Select widget";view.help="Choose a widget to edit in the main designer.";
                    add("@root","Page Root");std::vector<DesignRow> rows;designRows(tree.root(),rows,0);
                    for(const auto& row:rows)add(row.id,std::string(row.depth*2,' ')+row.kind+" / "+row.id+" "+row.label);
                }
                else if(kind==StudioPanel::WidgetPalette)
                {
                    view.action="Add widget";view.help="Adds a widget to the current hierarchy selection.";
                    for(const char* entry:designPalette)if(std::string(entry)!="component")add(entry,entry);
                }
                else if(kind==StudioPanel::WidgetDetails)
                {
                    view.help="Select a widget, then select and edit its property. Blank restores defaults.";
                    const auto item=designItem(tree.root(),m_widgetSelection);
                    if(item.exists())
                    {
                        const auto property=[&](const char* name)
                        {
                            const auto field=item[name];
                            std::string value=field.isString()?field.text():field.isNumber()?std::to_string(field.exact()):field.type()==JsonTree::Type::Bool?(field.flag()?"true":"false"):"";
                            if(field.isArray())for(auto part=field.first();part.exists();part=part.next()){if(!value.empty())value+=",";value+=std::to_string(part.exact());}
                            add(name,name,value,true);
                        };
                        for(const char* name:designProps)property(name);
                        for(const char* name:advancedDesignProps)property(name);
                    }
                }
            }
        }
        return view;
    }
    void BlueprintWorkspace::openFloatingPanel(Services& s,unsigned panel)
    {
        if(panel>=static_cast<unsigned>(StudioPanel::Count))return;
        if(s.platform->openStudioPanel(static_cast<StudioPanel>(panel),floatingPanelView(panel)))
        {m_floatPanels|=1u<<panel;m_status="Opened floating tool. Drag its title bar to another monitor.";saveLayout(s);}
        else m_status="Could not open the native floating panel on this platform.";
    }
    bool BlueprintWorkspace::classDockVisible() const
    {
        return m_dockedClass!=0&&!m_browsing&&!m_tileActive&&!m_forestWorld&&!m_playing&&
            (m_actorEditor||(!m_assetBrowser&&m_graph<m_document.graphs.size()));
    }
    void BlueprintWorkspace::toggleClassDock(Services& s,unsigned panel)
    {
        if(m_dockedClass==panel){m_dockedClass=0;return;}
        const auto view=floatingPanelView(panel);
        if(!view.enabled){m_status=view.help;return;}
        if(m_floatPanels&(1u<<panel))
        {
            s.platform->closeStudioPanel(static_cast<StudioPanel>(panel));
            m_floatPanels&=~(1u<<panel);saveLayout(s);
        }
        m_dockedClass=panel;m_classFirst=0;m_classFilter.clear();m_paletteDragging=false;
        m_status="Class inspector docked. Float or close it from its header.";
    }
    namespace
    {
        bool classVectorProperty(const std::string& key)
        {return key=="place"||key=="angles"||key=="size"||key=="probeBox";}
        bool classResetAvailable(const StudioPanelView& view,const std::string& key)
        {
            return std::any_of(view.rows.begin(),view.rows.end(),[&](const StudioPanelRow& row){return row.key=="reset:"+key;});
        }
        constexpr float classRowHeight=46.f;
    }
    std::vector<StudioPanelRow> BlueprintWorkspace::classDockRows(const StudioPanelView& view) const
    {
        const auto lower=[](std::string value){for(char& ch:value)ch=static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));return value;};
        const auto query=lower(m_classFilter);
        const bool defaults=m_dockedClass==static_cast<unsigned>(StudioPanel::ClassDefaults);
        std::vector<StudioPanelRow> rows;
        std::string previous;
        for(const auto& row:view.rows)
        {
            if(defaults&&row.key.rfind("reset:",0)==0)continue;
            if(!query.empty()&&lower(row.label+" "+row.value+(classResetAvailable(view,row.key)?" reset":"")).find(query)==std::string::npos)continue;
            if(defaults)
            {
                const auto slash=row.label.find(" / ");
                if(slash!=std::string::npos&&row.key!="resetInherited")
                {
                    // Match the real category prefix, not slashes in a property label.
                    size_t end=slash;
                    for(const auto* category:scenePropertyGroups)
                    {
                        const std::string prefix=std::string(category)+" / ";
                        if(row.label.rfind(prefix,0)==0){end=prefix.size()-3;break;}
                    }
                    const auto group=row.label.substr(0,end);
                    if(group!=previous){rows.push_back({"group:"+group,group,{},false});previous=group;}
                    if(query.empty()&&std::find(m_classCollapsed.begin(),m_classCollapsed.end(),group)!=m_classCollapsed.end())continue;
                    auto property=row;property.label=row.label.substr(end+3);rows.push_back(std::move(property));continue;
                }
            }
            rows.push_back(row);
        }
        return rows;
    }
    void BlueprintWorkspace::cancelClassEdit(Input& input)
    {
        m_classEditKey.clear();m_classSearch=false;m_classReplace=false;m_classAxes.clear();m_classAxis=0;input.setTyping(false);
    }
    void BlueprintWorkspace::applyClassCommand(StudioPanel kind,const StudioPanelCommand& command)
    {
        const auto actor=classPanelActor(),owner=classPanelOwner();
        if(kind==StudioPanel::ClassDefaults)
        {
            bool ok=false;
            if(command.action==StudioPanelAction::Apply)ok=m_document.setVisualActorProperty(actor,0,command.key,command.value,m_status);
            else if(command.key=="resetInherited")ok=m_document.resetVisualActorOverrides(actor,m_status,0);
            else if(command.action==StudioPanelAction::Activate&&command.key.rfind("reset:",0)==0)
                ok=m_document.resetActorRootOverride(actor,command.key.substr(6),m_status);
            if(ok){releasePlacementPreview();rebuildPins();filterCatalogue();m_status="Class root updated. Undo restores the previous definition.";}
        }
        else if(kind==StudioPanel::ClassSettings)
        {
            if(command.key=="derive"){std::string child;if(m_document.createVisualActorChild(actor,child,m_status))openActorViewport(child);}
            else if(command.key=="parentActor"){const auto* asset=m_document.visualAsset(actor);if(asset&&!asset->dependencies.empty())openActorViewport(asset->dependencies.front());}
            else if(command.key=="construction")openClassGraph("Construction",true);
            else if(command.action==StudioPanelAction::Activate&&command.key.rfind("override:",0)==0)openClassGraph(command.key.substr(9),false,true);
            else if(command.key=="parentBehaviour"&&command.action==StudioPanelAction::Apply)
            {if(m_document.setBehaviourParent(owner,command.value,m_status)){rebuildPins();filterCatalogue();}}
            else if(command.key.rfind("base:",0)==0&&actor.empty())
            {if(m_document.setBehaviourParent(owner,command.key.substr(5),m_status)){rebuildPins();filterCatalogue();}}
        }
        else if(kind==StudioPanel::Events&&command.action==StudioPanelAction::Activate)openClassGraph(command.key,false);
    }
    bool BlueprintWorkspace::updateClassDock(Services& s,float x,float y,bool click)
    {
        if(!classDockVisible()||m_classSearch||!m_classEditKey.empty())return false;
        const float right=m_actorEditor?kWidth-m_actorRightPanel:kRight;
        if(!in(x,y,right+5,kTop,kWidth,kBottom))return false;
        // A resting pointer must not consume keyboard shortcuts or graph updates.
        if(!click&&s.input->wheel()==0)return false;
        if(!studioMenuAvailable()||m_splitter||m_actorOrbit||m_actorCollisionMenu||m_rgbOpen||m_layoutDragging||m_layoutMenu||m_pinDrag||m_pan||m_quickDrag||m_minimapDragging||m_moveWire!=static_cast<size_t>(-1))return false;
        const auto view=floatingPanelView(m_dockedClass);
        if(click&&in(x,y,kWidth-34,kTop+3,kWidth-5,kTop+31)){m_dockedClass=0;return true;}
        if(!view.enabled)return true; // Do not activate the covered component controls.
        if(click&&in(x,y,kWidth-101,kTop+3,kWidth-39,kTop+31))
        {
            const auto panel=m_dockedClass;
            openFloatingPanel(s,panel);
            if(m_floatPanels&(1u<<panel))m_dockedClass=0;
            return true;
        }
        if(click&&in(x,y,right+8,kTop+39,kWidth-8,kTop+69))
        {m_classSearch=true;s.input->setTyping(true);return true;}
        const auto rows=classDockRows(view);
        const float top=kTop+80;
        const size_t visible=static_cast<size_t>(std::max(1.f,std::floor((kBottom-top-6)/46.f)));
        const size_t maxFirst=rows.size()>visible?rows.size()-visible:0;
        m_classFirst=std::min(m_classFirst,maxFirst);
        if(s.input->wheel()<0&&m_classFirst<maxFirst)++m_classFirst;
        else if(s.input->wheel()>0&&m_classFirst)--m_classFirst;
        if(click&&y>=top&&y<top+46.f*static_cast<float>(visible))
        {
            const size_t i=m_classFirst+static_cast<size_t>((y-top)/46.f);
            if(i<rows.size())
            {
                const auto& row=rows[i];
                if(row.key.rfind("group:",0)==0)
                {
                    if(m_classFilter.empty())
                    {
                        const auto group=row.key.substr(6);
                        const auto at=std::find(m_classCollapsed.begin(),m_classCollapsed.end(),group);
                        if(at==m_classCollapsed.end())m_classCollapsed.push_back(group);else m_classCollapsed.erase(at);
                    }
                    return true;
                }
                if(classResetAvailable(view,row.key)&&x>=kWidth-42)
                {
                    const StudioPanelCommand command{StudioPanelAction::Activate,view.context,"reset:"+row.key,{}};
                    if(studioPanelCommandMatches(command,view))applyClassCommand(StudioPanel::ClassDefaults,command);
                    return true;
                }
                if(row.editable)
                {
                    if(m_dockedClass==static_cast<unsigned>(StudioPanel::ClassDefaults)&&(row.value=="true"||row.value=="false")&&
                        (row.key=="wall"||row.key=="twoSided"||row.key=="shadow"||row.key=="lightShadows"))
                    {
                        const StudioPanelCommand command{StudioPanelAction::Apply,view.context,row.key,row.value=="true"?"false":"true"};
                        if(studioPanelCommandMatches(command,view))applyClassCommand(StudioPanel::ClassDefaults,command);
                        return true;
                    }
                    m_classEditKey=row.key;m_classEditLabel=row.label;m_classEditValue=row.value;m_classEditContext=view.context;
                    m_classAxes.clear();m_classAxis=0;
                    if(m_dockedClass==static_cast<unsigned>(StudioPanel::ClassDefaults)&&classVectorProperty(row.key)&&
                        blueprintInputComponents("Vec3",row.value,m_classAxes)&&m_classAxes.size()==3)
                    {
                        const float cell=(kWidth-right-24.f-(classResetAvailable(view,row.key)?34.f:0.f))/3.f;
                        const float rowY=top+classRowHeight*static_cast<float>(i-m_classFirst);
                        if(y>=rowY+22&&x>=right+12)m_classAxis=std::min<size_t>(2,static_cast<size_t>((x-right-12)/cell));
                    }
                    else m_classAxes.clear();
                    m_classReplace=true;s.input->setTyping(true);
                }
                else if(row.key!="identity"&&row.key!="parentBehaviour"&&(m_dockedClass!=static_cast<unsigned>(StudioPanel::ClassDefaults)||row.key=="resetInherited"||row.key.rfind("reset:",0)==0))
                {
                    const StudioPanelCommand command{StudioPanelAction::Activate,view.context,row.key,{}};
                    if(studioPanelCommandMatches(command,view))applyClassCommand(static_cast<StudioPanel>(m_dockedClass),command);
                }
            }
        }
        return true;
    }
    bool BlueprintWorkspace::updateClassEdit(Services& s,float x,float y,bool click)
    {
        if(!m_classSearch&&m_classEditKey.empty())return false;
        auto& input=*s.input;
        if(!classDockVisible()){cancelClassEdit(input);return true;}
        const auto eraseLast=[](std::string& value)
        {if(!value.empty()){size_t end=value.size()-1;while(end&&(static_cast<unsigned char>(value[end])&0xc0)==0x80)--end;value.resize(end);}};
        if(m_classSearch)
        {
            const float right=m_actorEditor?kWidth-m_actorRightPanel:kRight;
            if(click&&!in(x,y,right+8,kTop+39,kWidth-8,kTop+69))
            {cancelClassEdit(input);return true;}
            for(u32 i=0;i<input.typedCount();++i)
            {
                const auto ch=input.typed(i);
                if(ch==13){cancelClassEdit(input);break;}
                if(ch==8)eraseLast(m_classFilter);else if(ch>=32)appendCharacter(m_classFilter,ch,128);
                m_classFirst=0;
            }
            return true;
        }
        const float dx=(kWidth-560)*.5f,dy=(kHeight-190)*.5f;
        bool apply=click&&in(x,y,dx+324,dy+137,dx+424,dy+173);
        if(click&&in(x,y,dx+434,dy+137,dx+544,dy+173)){cancelClassEdit(input);return true;}
        if(m_classAxes.size()==3&&click&&in(x,y,dx+16,dy+50,dx+544,dy+88))
        {
            m_classAxis=std::min<size_t>(2,static_cast<size_t>((x-dx-16)/176.f));m_classReplace=true;
        }
        for(u32 i=0;i<input.typedCount();++i)
        {
            const auto ch=input.typed(i);
            if(ch==13){apply=true;break;}
            if(ch==9&&m_classAxes.size()==3){m_classAxis=(m_classAxis+1)%3;m_classReplace=true;continue;}
            auto& value=m_classAxes.size()==3?m_classAxes[m_classAxis]:m_classEditValue;
            if(ch==8){if(m_classReplace)value.clear();else eraseLast(value);m_classReplace=false;}
            else if(ch>=32){if(m_classReplace){value.clear();m_classReplace=false;}appendCharacter(value,ch,m_classAxes.empty()?4096:64);}
        }
        if(apply)
        {
            if(m_classAxes.size()==3)m_classEditValue=m_classAxes[0]+","+m_classAxes[1]+","+m_classAxes[2];
            const auto view=floatingPanelView(m_dockedClass);
            const StudioPanelCommand command{StudioPanelAction::Apply,m_classEditContext,m_classEditKey,m_classEditValue};
            cancelClassEdit(input);
            if(studioPanelCommandMatches(command,view))applyClassCommand(static_cast<StudioPanel>(m_dockedClass),command);
            else m_status="Class selection changed. Reopen the property to edit it.";
        }
        return true;
    }
    void BlueprintWorkspace::drawClassDock(Canvas& c)
    {
        if(!classDockVisible())return;
        const float right=m_actorEditor?kWidth-m_actorRightPanel:kRight,width=kWidth-right;
        const auto view=floatingPanelView(m_dockedClass);
        c.rect(right+2,kTop,width-2,kBottom-kTop,studioPanel);
        studioSection(c,right+2,kTop,width-2,34);
        c.clip(right+8,kTop+4,std::max(1.f,width-112),28);c.text(*m_font,view.title.c_str(),right+10,kTop+8,accent);c.noClip();
        studioButton(c,kWidth-101,kTop+3,62,28,studioRaised);c.text(*m_font,"Float",kWidth-70,kTop+8,text,Align::Center);
        studioButton(c,kWidth-34,kTop+3,29,28,studioRaised);c.text(*m_font,"X",kWidth-19.5f,kTop+8,text,Align::Center);
        studioButton(c,right+8,kTop+39,width-16,30,studioField,m_classSearch?accent:studioBorder);
        c.clip(right+12,kTop+39,width-24,30);drawEntryText(c,m_classFilter.c_str(),right+14,kTop+44,text,m_classSearch,"Search properties...",Align::Left,width-28);c.noClip();
        const auto rows=classDockRows(view);
        const float top=kTop+80;
        const size_t visible=static_cast<size_t>(std::max(1.f,std::floor((kBottom-top-6)/46.f)));
        const size_t maxFirst=rows.size()>visible?rows.size()-visible:0,first=std::min(m_classFirst,maxFirst);
        for(size_t i=0;i<visible&&first+i<rows.size();++i)
        {
            const auto& row=rows[first+i];const float yy=top+classRowHeight*static_cast<float>(i);
            if(row.key.rfind("group:",0)==0)
            {
                const bool closed=m_classFilter.empty()&&std::find(m_classCollapsed.begin(),m_classCollapsed.end(),row.label)!=m_classCollapsed.end();
                c.rect(right+8,yy+8,width-16,28,studioChrome);
                c.clip(right+12,yy+8,width-24,28);c.text(*m_font,(std::string(closed?">  ":"v  ")+row.label).c_str(),right+14,yy+13,accent);c.noClip();
                continue;
            }
            const bool reset=classResetAvailable(view,row.key);
            const float fieldWidth=width-24-(reset?34.f:0.f);
            const bool actionable=row.editable||(row.key!="identity"&&row.key!="parentBehaviour"&&
                (m_dockedClass!=static_cast<unsigned>(StudioPanel::ClassDefaults)||row.key=="resetInherited"||row.key.rfind("reset:",0)==0));
            const bool hover=view.enabled&&actionable&&in(m_studioPointerX,m_studioPointerY,right+7,yy,kWidth-7,yy+44);
            c.rect(right+8,yy,width-16,44,hover?studioSelected:studioRaised);
            c.clip(right+12,yy,width-28,22);c.text(*m_font,row.label.c_str(),right+13,yy+2,view.enabled?text:muted);c.noClip();
            const std::string value=row.editable?(row.value.empty()?"Default / empty":row.value):row.value.empty()?(actionable?"Open / apply":""):row.value;
            if(reset)
            {
                studioButton(c,kWidth-41,yy+22,29,20,studioRaised);
                c.text(*m_font,"R",kWidth-26.5f,yy+22,accent,Align::Center);
            }
            std::vector<std::string> axes;
            if(classVectorProperty(row.key)&&blueprintInputComponents("Vec3",row.value,axes)&&axes.size()==3)
            {
                const float cell=fieldWidth/3.f;
                for(size_t k=0;k<3;++k)
                {
                    const float xx=right+12+cell*static_cast<float>(k);
                    studioButton(c,xx,yy+22,cell-2,20,studioField);
                    const std::string label=std::string(1,"XYZ"[k])+" "+axes[k];
                    c.clip(xx+3,yy+22,std::max(1.f,cell-6),20);c.text(*m_font,label.c_str(),xx+4,yy+22,row.editable?text:muted);c.noClip();
                }
                continue;
            }
            if(row.editable)studioButton(c,right+12,yy+22,fieldWidth,20,studioField);
            const bool checkbox=row.editable&&m_dockedClass==static_cast<unsigned>(StudioPanel::ClassDefaults)&&(row.value=="true"||row.value=="false")&&
                (row.key=="wall"||row.key=="twoSided"||row.key=="shadow"||row.key=="lightShadows");
            if(checkbox){c.roundLine(right+17,yy+25,14,14,2,1,accent);if(row.value=="true"){c.line(right+20,yy+32,right+23,yy+36,2,accent);c.line(right+23,yy+36,right+28,yy+28,2,accent);}}
            const float valueX=checkbox?right+37:right+16;
            c.clip(valueX,yy+21,std::max(1.f,kWidth-valueX-12-(reset?34.f:0.f)),22);c.text(*m_font,value.c_str(),valueX,yy+22,row.editable?text:muted);c.noClip();
        }
        if(rows.empty())c.paragraph(*m_font,(m_classFilter.empty()?view.help:"No matching properties.").c_str(),right+12,top,width-24,muted);
        if(maxFirst){const float track=std::max(1.f,kBottom-top-6),thumb=std::max(14.f,track*static_cast<float>(visible)/static_cast<float>(rows.size()));c.rect(kWidth-5,top+(track-thumb)*static_cast<float>(first)/static_cast<float>(maxFirst),3,thumb,accent);}
    }
    void BlueprintWorkspace::drawClassEdit(Canvas& c)
    {
        if(m_classEditKey.empty())return;
        const float x=(kWidth-560)*.5f,y=(kHeight-190)*.5f;
        c.rect(0,0,kWidth,kHeight,{0,0,0,0.65f});c.roundRect(x,y,560,190,6,studioChrome);
        c.clip(x+16,y+12,528,30);c.text(*m_font,m_classEditLabel.c_str(),x+16,y+15,accent);c.noClip();
        if(m_classAxes.size()==3)
        {
            for(size_t k=0;k<3;++k)
            {
                const float xx=x+16+176.f*static_cast<float>(k);
                studioButton(c,xx,y+50,172,38,studioField,k==m_classAxis?accent:studioBorder);
                const std::string label(1,"XYZ"[k]);
                c.text(*m_font,label.c_str(),xx+8,y+59,accent);
                c.clip(xx+25,y+50,142,38);drawEntryText(c,m_classAxes[k].c_str(),xx+28,y+59,text,k==m_classAxis,nullptr,Align::Left,136);c.noClip();
            }
        }
        else
        {
            studioButton(c,x+16,y+50,528,38,studioField,accent);
            c.clip(x+22,y+50,516,38);drawEntryText(c,m_classEditValue.c_str(),x+24,y+59,text,true,nullptr,Align::Left,512);c.noClip();
        }
        c.text(*m_font,m_classAxes.size()==3?"Click axis / Tab | Enter = Apply | Escape = Cancel":"Enter = Apply | Escape = Cancel",x+16,y+105,muted);
        studioButton(c,x+324,y+137,100,36,studioAction);c.text(*m_font,"Apply",x+374,y+145,text,Align::Center);
        studioButton(c,x+434,y+137,110,36,studioRaised);c.text(*m_font,"Cancel",x+489,y+145,text,Align::Center);
    }
    void BlueprintWorkspace::updateFloatingPanels(Services& s)
    {
        if(!m_floatPanels||!m_classEditKey.empty()||m_classSearch||m_outputOpen)return;
        const double panelNow=s.platform->seconds();
        if(panelNow<m_panelRefresh)return;
        m_panelRefresh=panelNow+0.10;
        for(unsigned panel=0;panel<static_cast<unsigned>(StudioPanel::Count);++panel)
        {
            if(!(m_floatPanels&(1u<<panel)))continue;
            const auto kind=static_cast<StudioPanel>(panel);
            const auto view=floatingPanelView(panel);
            const auto command=s.platform->updateStudioPanel(kind,view);
            if(command.action==StudioPanelAction::Close)
            {
                m_floatPanels&=~(1u<<panel);
                if(kind==StudioPanel::Graphs||kind==StudioPanel::Components||kind==StudioPanel::Variables)m_detachLeft=false;
                if(kind==StudioPanel::Nodes||kind==StudioPanel::Details)m_detachRight=false;
                saveLayout(s);continue;
            }
            if(command.action==StudioPanelAction::None)continue;
            if(!studioPanelCommandMatches(command,view))
            {m_status="Panel selection changed or editor is busy. Select the item again.";continue;}
            if(kind==StudioPanel::ClassDefaults||kind==StudioPanel::ClassSettings||kind==StudioPanel::Events)
            {
                applyClassCommand(kind,command);
                continue;
            }
            if(kind==StudioPanel::Lighting)
            {
                const auto& key=command.key;
                if(key.rfind("scene:",0)==0&&!m_forestWorld&&!m_actorEditor&&m_visualPlacement&&m_assetBrowser)
                {
                    const auto field=key.substr(6);
                    if(command.action==StudioPanelAction::Apply)
                        m_document.setSceneLighting(assetScreen(),field,command.value,m_status);
                    else if(command.action==StudioPanelAction::Activate)
                    {
                        if(field=="bakeOff"||field=="bake16"||field=="bake32")m_document.setSceneLighting(assetScreen(),"bakeResolution",field=="bakeOff"?"0":field=="bake16"?"16":"32",m_status);
                        else if(field=="bakeFast"||field=="bakeBalanced"||field=="bakeHigh"||field=="bakeUltra")
                            m_document.setSceneLighting(assetScreen(),"bakeQuality",field=="bakeFast"?"0":field=="bakeBalanced"?"1":field=="bakeHigh"?"2":"3",m_status);
                        else m_document.setSceneLighting(assetScreen(),"mode",field,m_status);
                    }
                    continue;
                }
                if(command.action==StudioPanelAction::Apply)
                {
                    char* tail=nullptr;const float value=std::strtof(command.value.c_str(),&tail);
                    if(command.value.empty()||tail!=command.value.c_str()+command.value.size()||!std::isfinite(value)){m_status="Enter a finite number.";continue;}
                    if(key=="raySamples")m_sceneRaySamples=static_cast<unsigned>(std::clamp(value,1.f,16.f)+0.5f);
                    else if(key=="raySun")m_sceneRaySunSize=std::clamp(value,0.f,20.f);
                    else if(key=="rayLight")m_sceneRayLightSize=std::clamp(value,0.f,10.f);
                    else if(key=="rayRadius")m_sceneRayRadius=std::clamp(value,0.f,10.f);
                    else if(key=="ssrStrength")m_previewLighting.reflectionStrength=std::clamp(value,0.f,1.f);
                    else if(key=="aoStrength")m_previewLighting.occlusionStrength=std::clamp(value,0.f,1.f);
                    else if(key=="aoRadius")m_previewLighting.occlusionRadius=std::clamp(value,0.05f,10.f);
                    else if(key=="exposure")m_previewLighting.exposure=std::clamp(value,0.f,1.f);
                    else if(key=="exposureRange")m_previewLighting.exposureRange=std::clamp(value,1.f,8.f);
                    else continue;
                }
                else if(command.action==StudioPanelAction::Activate)
                {
                    if(key=="copyDetail")m_sceneCopyDetail=!m_sceneCopyDetail;
                    else if(key=="rays")m_sceneRayPreview=!m_sceneRayPreview;
                    else if(key=="rayReflections")m_sceneRayReflections=!m_sceneRayReflections;
                    else if(key=="rayAO")m_sceneRayOcclusion=!m_sceneRayOcclusion;
                    else if(key=="ssr")m_previewLighting.reflections=!m_previewLighting.reflections;
                    else if(key=="smart")m_previewLighting.smartLighting=!m_previewLighting.smartLighting;
                    else if(key=="rasterPreset"||key=="autoPreset"||key=="resetLighting")
                    {
                        m_sceneRayPreview=key=="autoPreset";m_sceneRayReflections=m_sceneRayOcclusion=true;
                        m_sceneRaySamples=4;m_sceneRaySunSize=1.5f;m_sceneRayLightSize=0.15f;m_sceneRayRadius=0.8f;
                        m_previewLighting={};m_previewLighting.reflections=m_previewLighting.smartLighting=key!="resetLighting";
                    }
                    else continue;
                }
                m_sceneRayTraced=false;m_status="Preview lighting updated.";
                NX_INFO("Blueprint Studio: preview lighting %s changed",key.c_str());continue;
            }
            if(kind==StudioPanel::EditorSettings)
            {
                const auto& key=command.key;
                const auto* defaultValue=studioSettingDefault(key);
                const bool resetting=command.action==StudioPanelAction::Reset;
                const std::string valueText=resetting&&defaultValue?defaultValue:command.value;
                if(resetting&&(valueText=="On"||valueText=="Off"))
                {
                    const bool value=valueText=="On";
                    if(key=="appearanceShapes")m_appearanceShapes=value;
                    else if(key=="freeLook")m_sceneFreeLook=value;
                    else if(key=="sky")m_sceneSky=value;
                    else if(key=="grid")m_sceneGrid=value;
                    else if(key=="selectedCollision")m_sceneSelectedCollision=value;
                    else if(key=="yaw")m_sceneInvertYaw=value;
                    else if(key=="pitch")m_sceneInvertPitch=value;
                    else if(key=="projectAutosave")m_autosaveProject=value;
                    else if(key=="confirm")m_confirmDelete=value;
                    else continue;
                }
                else if((resetting||command.action==StudioPanelAction::Apply)&&key=="appearanceAccent")
                {
                    if(!studioAppearance::parseAccent(valueText,m_appearanceAccent))
                    {m_status="Use #RRGGBB or Default.";continue;}
                }
                else if(resetting||command.action==StudioPanelAction::Apply)
                {
                    char* tail=nullptr;const float value=std::strtof(valueText.c_str(),&tail);
                    if(valueText.empty()||tail!=valueText.c_str()+valueText.size()||!std::isfinite(value)){m_status="Enter a finite number.";continue;}
                    if(key=="appearanceTheme")m_appearanceTheme=static_cast<unsigned>(std::clamp(std::round(value),0.f,static_cast<float>(studioAppearance::themeCount-1)));
                    else if(key=="appearanceVision")m_appearanceVision=static_cast<unsigned>(std::clamp(std::round(value),0.f,static_cast<float>(studioAppearance::visionCount-1)));
                    else if(key=="fov")m_sceneCameraFov=std::clamp(value,30.f,100.f);
                    else if(key=="speed")m_sceneFlightSpeed=std::clamp(value,0.1f,2000.f);
                    else if(key=="plane"){m_sceneDefaultPlane=m_placementHeight=std::clamp(value,-100000.f,100000.f);for(auto& tab:m_visualTabs)if(!tab.widget)tab.height=m_sceneDefaultPlane;}
                    else if(key=="interval"){m_autosaveSeconds=std::clamp(value,0.f,3600.f);m_nextCheckpoint=m_nextProjectAutosave=0;}
                    else if(key=="density")m_uiScale=static_cast<unsigned>(std::clamp(value,0.f,3.f));
                    else if(key=="wires")m_wireStyle=static_cast<unsigned>(std::clamp(value,0.f,2.f));
                    else if(key=="appearanceWireWidth")m_appearanceWireWidth=static_cast<unsigned>(std::clamp(std::round(value),1.f,3.f));
                    else continue;
                }
                else if(command.action==StudioPanelAction::Activate)
                {
                    if(key=="appearanceTheme")m_appearanceTheme=(m_appearanceTheme+1)%studioAppearance::themeCount;
                    else if(key=="appearanceVision")m_appearanceVision=(m_appearanceVision+1)%studioAppearance::visionCount;
                    else if(key=="appearanceShapes")m_appearanceShapes=!m_appearanceShapes;
                    else if(key=="appearanceReset"){m_appearanceTheme=m_appearanceVision=m_appearanceAccent=0;m_appearanceWireWidth=1;m_appearanceShapes=false;}
                    else if(key=="appearanceExport")
                    {
                        const studioAppearance::Profile profile{m_appearanceTheme,m_appearanceVision,m_appearanceAccent,m_appearanceWireWidth,m_appearanceShapes};
                        if(writeVerified(s,"own/studio-appearance.json",studioAppearance::exportProfile(profile)))
                            m_status="Exported own/studio-appearance.json. Share this file or keep a backup.";
                        continue;
                    }
                    else if(key=="appearanceImport")
                    {
                        FileData file;studioAppearance::Profile profile;
                        if(!s.platform->readFile("own/studio-appearance.json",file,MemTag::General)||
                            !studioAppearance::importProfile(reinterpret_cast<const char*>(file.data),file.size,profile))
                        {m_status="Invalid or missing own/studio-appearance.json. Preferences unchanged.";continue;}
                        m_appearanceTheme=profile.theme;m_appearanceVision=profile.vision;m_appearanceAccent=profile.accent;
                        m_appearanceWireWidth=profile.wireWidth;m_appearanceShapes=profile.shapes;
                    }
                    else if(key=="cameraSlow"){m_sceneFlightSpeed=4;m_sceneCameraFov=50;}
                    else if(key=="cameraNormal"){m_sceneFlightSpeed=12;m_sceneCameraFov=55;}
                    else if(key=="cameraFast"){m_sceneFlightSpeed=48;m_sceneCameraFov=75;}
                    else if(key=="freeLook")m_sceneFreeLook=!m_sceneFreeLook;
                    else if(key=="sky")m_sceneSky=!m_sceneSky;else if(key=="grid")m_sceneGrid=!m_sceneGrid;else if(key=="selectedCollision")m_sceneSelectedCollision=!m_sceneSelectedCollision;else if(key=="yaw")m_sceneInvertYaw=!m_sceneInvertYaw;else if(key=="pitch")m_sceneInvertPitch=!m_sceneInvertPitch;
                    else if(key=="projectAutosave")m_autosaveProject=!m_autosaveProject;else if(key=="confirm")m_confirmDelete=!m_confirmDelete;
                    else if(key=="reset"){m_sceneFlightSpeed=12;m_sceneCameraFov=55;m_sceneDefaultPlane=m_placementHeight=0;m_sceneFreeLook=m_sceneSky=m_sceneGrid=m_sceneInvertYaw=m_sceneSelectedCollision=m_confirmDelete=true;m_sceneInvertPitch=m_autosaveProject=false;m_autosaveSeconds=2;m_uiScale=m_wireStyle=m_appearanceTheme=m_appearanceVision=m_appearanceAccent=0;m_appearanceWireWidth=1;m_appearanceShapes=false;for(auto& tab:m_visualTabs)if(!tab.widget)tab.height=0;}
                    else continue;
                }
                applyAppearance(m_appearanceTheme,m_appearanceVision,m_appearanceShapes,m_appearanceAccent,m_appearanceWireWidth);
                m_placementReady=false;saveLayout(s);m_status="Editor preference saved.";NX_INFO("Blueprint Studio: editor setting %s changed",key.c_str());continue;
            }
            if(kind==StudioPanel::Windows)
            {
                if(command.key=="left"){for(unsigned i=1;i<=3;++i)openFloatingPanel(s,i);m_detachLeft=(m_floatPanels&14u)==14u;}
                else if(command.key=="right"){for(unsigned i=4;i<=5;++i)openFloatingPanel(s,i);m_detachRight=(m_floatPanels&48u)==48u;}
                else if(command.key=="scene-tools"){openFloatingPanel(s,static_cast<unsigned>(StudioPanel::SceneOutliner));openFloatingPanel(s,static_cast<unsigned>(StudioPanel::SceneDetails));}
                else if(command.key=="actor-tools"){openFloatingPanel(s,static_cast<unsigned>(StudioPanel::ActorComponents));openFloatingPanel(s,static_cast<unsigned>(StudioPanel::ActorDetails));}
                else if(command.key=="widget-tools"){for(auto tool:{StudioPanel::WidgetHierarchy,StudioPanel::WidgetPalette,StudioPanel::WidgetDetails,StudioPanel::WidgetAnimation})openFloatingPanel(s,static_cast<unsigned>(tool));}
                else if(command.key=="debug"){if(!m_focus&&!modalOpen())m_focus=27;else m_status="Close the current dialog before opening the debugger.";}
                else if(command.key=="dock-all")
                {
                    for(unsigned i=1;i<static_cast<unsigned>(StudioPanel::Count);++i)if(m_floatPanels&(1u<<i))s.platform->closeStudioPanel(static_cast<StudioPanel>(i));
                    m_floatPanels&=1u;m_restoreFloatPanels=0;m_detachLeft=m_detachRight=false;saveLayout(s);m_status="All tools docked.";
                }
                else for(unsigned i=1;i<static_cast<unsigned>(StudioPanel::Count);++i)if(command.key==std::to_string(i))
                {
                    if(m_floatPanels&(1u<<i))
                    {
                        s.platform->closeStudioPanel(static_cast<StudioPanel>(i));m_floatPanels&=~(1u<<i);
                        if(i<=3)m_detachLeft=false;else if(i<=5)m_detachRight=false;
                        saveLayout(s);m_status="Tool docked.";
                    }
                    else openFloatingPanel(s,i);
                    break;
                }
                continue;
            }
            const float px=((graphAreaLeft()+graphAreaRight())*0.5f-kLeft-m_x)/m_zoom;
            float py=((graphAreaTop()+tabTop())*0.5f-kTop-m_y)/m_zoom;
            if(m_graph<m_document.graphs.size())for(const auto& node:m_document.graphs[m_graph].nodes)if(std::abs(node.x-px)<640.f&&std::abs(node.y-py)<200.f)py=node.y+200.f;
            if(kind==StudioPanel::Graphs)
            {
                if(command.key.rfind("mark:",0)==0)
                {
                    if(command.key.rfind("mark:rename:",0)==0)
                    {if(command.action==StudioPanelAction::Apply)activateGraphBookmark(s,command.key,command.value);}
                    else if(command.action==StudioPanelAction::Activate)activateGraphBookmark(s,command.key);
                }
                else if(command.key=="newFunction"){m_edit.clear();m_focus=4;s.input->setTyping(true);}
                else if(command.key=="newVariable"){m_variableFirst=0;resetVariableEditor();m_focus=10;s.input->setTyping(true);}
                else if(command.key=="events")openFloatingPanel(s,static_cast<unsigned>(StudioPanel::Events));
                else if(command.key=="construction")openClassGraph("Construction",true);
            else if(command.action==StudioPanelAction::Activate&&command.key.rfind("override:",0)==0)openClassGraph(command.key.substr(9),false,true);
                else if(command.key.rfind("var:",0)==0)
                {
                    const auto vars=variableRows();
                    for(size_t i=0;i<vars.size();++i)if(command.key=="var:"+std::to_string(i))
                    {
                        const auto widget=m_document.widgetGraphAssets()[m_graph];
                        const bool ok=widget.empty()?m_document.addVariableNode(m_graph,vars[i].field.name,vars[i].global,false,px,py,m_status):m_document.addWidgetVariableNode(m_graph,vars[i].field.name,false,px,py,m_status);
                        if(ok){clearWire();rebuildPins();filterCatalogue();}break;
                    }
                }
                else for(size_t i=0;i<m_document.graphs.size();++i)if(command.key==std::to_string(i)){selectGraph(i);break;}
            }
            else if(kind==StudioPanel::Components)
            {
                const auto rows=componentNavigation();for(size_t i=0;i<rows.size();++i)if(command.key==std::to_string(i))
                {const auto item=rows[i];openActorViewport(item.id);if(item.index!=static_cast<size_t>(-1)){m_visualComponent=item.index;m_visualComponentFirst=item.index>2?item.index-2:0;}break;}
            }
            else if(kind==StudioPanel::Variables)
            {
                const auto rows=variableRows();for(size_t i=0;i<rows.size();++i)if(command.key==std::to_string(i))
                {
                    const auto& variable=rows[i];bool ok=false;
                    const auto widget=m_document.widgetGraphAssets()[m_graph];
                    if(command.action==StudioPanelAction::Apply)
                        ok=widget.empty()?m_document.editVariableDeclaration(m_document.graphs[m_graph].owner,std::string(variable.global?"global ":"field ")+variable.field.name+":"+variable.field.type+"="+command.value,m_status):m_document.editWidgetVariable(widget,variable.field.name+":"+variable.field.type+"="+command.value,m_status);
                    else ok=widget.empty()?m_document.addVariableNode(m_graph,variable.field.name,variable.global,false,px,py,m_status):m_document.addWidgetVariableNode(m_graph,variable.field.name,false,px,py,m_status);
                    if(ok){clearWire();rebuildPins();filterCatalogue();}
                    break;
                }
            }
            else if(kind==StudioPanel::Nodes)
            {
                // Reuse the main catalogue's graph compatibility filter, independent of its search text.
                const auto compatible=compatibleCatalogue();
                const bool allowed=std::any_of(compatible.begin(),compatible.end(),[&](const BlueprintNodeSpec* spec){return spec->id==command.key;});
                if(allowed&&m_document.addNode(m_graph,command.key,px,py,m_status))
                {clearWire();rebuildPins();m_selection=m_document.graphs[m_graph].nodes.size()-1;m_selectedNodes={m_selection};}
                else if(!allowed)m_status="This node is not available in the selected graph.";
            }
            else if(kind==StudioPanel::Details&&command.action==StudioPanelAction::Apply)
            {
                const bool ok=command.key=="literal"?m_document.setLiteral(m_graph,m_selection,command.value,m_status):
                    command.key.rfind("input:",0)==0&&m_document.setInputValue(m_graph,m_selection,command.key.substr(6),command.value,m_status);
                if(ok){clearWire();rebuildPins();filterCatalogue();}
            }
            else if(kind==StudioPanel::Content)
            {
                const auto* asset=m_document.visualAsset(command.key);if(!asset)continue;
                const auto assetKind=asset->kind;const auto id=asset->id;
                if(assetKind=="actor")openActorViewport(id);
                else if(assetKind=="sequence"){m_floatingSequence=id;openFloatingPanel(s,static_cast<unsigned>(StudioPanel::SequenceKeys));}
                else
                {
                    browseAssets(s);if(m_assetBrowser){m_assetLibrary=true;m_visualSelection=id;
                        if(assetKind=="widget"){m_widgetDesigner=true;m_widgetSelection.clear();m_widgetFirst=0;m_widgetTimeline=m_widgetTimelinePlay=false;}}
                }
            }
            else if(kind==StudioPanel::SceneOutliner)
            {
                for(const auto& marker:actorMarkers(m_document,assetScreen()))if(marker.id==command.key)
                {
                    m_placementSelectedOwner=assetScreen();m_placementSelectedId=marker.id;m_visualSelection=marker.asset;
                    if(command.action==StudioPanelAction::Apply&&m_document.editVisualActorPlacement(m_placementSelectedOwner,marker.id,"place",command.value,m_status)){rebuildPins();m_placementReady=false;}
                    break;
                }
            }
            else if(kind==StudioPanel::SceneDetails&&command.action==StudioPanelAction::Apply)
            {
                if(m_document.editVisualActorPlacement(assetScreen(),m_placementSelectedId,command.key,command.value,m_status)){rebuildPins();m_placementReady=false;}
            }
            else if(kind==StudioPanel::ActorComponents)
            {
                std::string source,error;JsonTree tree;
                if(m_document.visualActorSource(m_visualSelection,source,error)&&tree.parse(source.data(),source.size()))
                    for(u32 i=0;i<tree.root()["entities"].count();++i)if(command.key==std::to_string(i)){m_visualComponent=i;m_visualComponentFirst=i>2?i-2:0;break;}
            }
            else if(kind==StudioPanel::ActorDetails&&command.action==StudioPanelAction::Apply)
            {
                if(m_document.setVisualActorProperty(m_visualSelection,m_visualComponent,command.key,command.value,m_status))releasePlacementPreview();
            }
            else if(kind==StudioPanel::WidgetAnimation)
            {
                m_widgetTimeline=true;m_widgetAnchors=m_widgetEvents=false;
                if(command.action==StudioPanelAction::Activate)
                {
                    if(command.key=="play"){m_widgetTimelinePlay=!m_widgetTimelinePlay;m_widgetTimelineLast=s.platform->seconds();}
                    else if(command.key=="rewind"){m_widgetTimelinePlay=false;m_widgetTimelineTime=0;}
                    else for(unsigned i=0;i<5;++i)
                    {
                        const auto prefix=std::string("key:")+timelineTracks[i]+":";
                        if(command.key.rfind(prefix,0)==0){m_widgetTimelinePlay=false;m_widgetTimelineTrack=i;m_widgetTimelineTime=std::strtof(command.key.c_str()+prefix.size(),nullptr);break;}
                    }
                }
                else
                {
                    if(command.key=="duration")m_document.setWidgetKey(m_visualSelection,m_widgetSelection,"duration",command.value,0,m_status);
                    else for(unsigned i=0;i<5;++i)
                    {
                        const auto track=std::string(timelineTracks[i]),prefix="key:"+track+":";
                        if(command.key=="new:"+track||command.key.rfind(prefix,0)==0)
                        {
                            const float time=command.key=="new:"+track?m_widgetTimelineTime:std::strtof(command.key.c_str()+prefix.size(),nullptr);
                            m_widgetTimelinePlay=false;m_widgetTimelineTrack=i;m_widgetTimelineTime=time;
                            m_document.setWidgetKey(m_visualSelection,m_widgetSelection,track,command.value,time,m_status);break;
                        }
                    }
                }
            }
            else if(kind==StudioPanel::SequenceKeys)
            {
                if(command.key.rfind("asset:",0)==0){m_floatingSequence=command.key.substr(6);continue;}
                std::vector<BlueprintCameraKey> keys;
                if(!m_document.cameraSequenceKeys(m_floatingSequence,keys,m_status)||keys.empty())continue;
                if(command.key=="timeline"){beginSequenceAsset(m_floatingSequence,*s.input);continue;}
                if(command.key=="append"&&keys.size()<64&&keys.back().time<3599.f)
                {auto key=keys.back();key.time+=1.f;key.event.clear();keys.push_back(key);m_document.setCameraSequenceKeys(m_floatingSequence,keys,m_status);continue;}
                if(command.action==StudioPanelAction::Activate)
                {
                    for(size_t i=0;i<keys.size();++i)
                    {
                        if(command.key=="mode:"+std::to_string(i)){auto& key=keys[i];if(key.cut){key.cut=false;key.smooth=true;}else if(key.smooth)key.smooth=false;else key.cut=true;m_document.setCameraSequenceKeys(m_floatingSequence,keys,m_status);break;}
                        if(i&&keys.size()>2&&command.key=="delete:"+std::to_string(i)){keys.erase(keys.begin()+static_cast<std::ptrdiff_t>(i));m_document.setCameraSequenceKeys(m_floatingSequence,keys,m_status);break;}
                    }
                    continue;
                }
                if(command.action!=StudioPanelAction::Apply)continue;
                bool changed=false;
                for(size_t i=0;i<keys.size();++i)for(unsigned field=0;field<9;++field)if(command.key=="key:"+std::to_string(i)+":"+std::to_string(field))
                {
                    if(field==8){keys[i].event=command.value;changed=true;continue;}
                    char* end=nullptr;const float value=std::strtof(command.value.c_str(),&end);
                    if(command.value.empty()||end!=command.value.c_str()+command.value.size()||!std::isfinite(value)){m_status="Enter a finite numeric key value.";continue;}
                    if(field==0)keys[i].time=value;else if(field<=3)keys[i].from[field-1]=value;else if(field<=6)keys[i].to[field-4]=value;else keys[i].fov=value;
                    changed=true;
                }
                if(changed)m_document.setCameraSequenceKeys(m_floatingSequence,keys,m_status);
            }
            else if(kind==StudioPanel::WidgetHierarchy){selectWidget(command.key=="@root"?"":command.key);m_widgetTimelinePlay=false;m_widgetTimelineTime=0;}
            else if(kind==StudioPanel::WidgetPalette){std::string addedId;if(m_document.appendVisualWidget(m_visualSelection,command.key,"",m_status,m_widgetSelection,&addedId)){m_widgetMulti.clear();m_widgetSelection=addedId;m_widgetTimelinePlay=false;m_widgetTimelineTime=0;}}
            else if(kind==StudioPanel::WidgetDetails&&command.action==StudioPanelAction::Apply)
                m_document.setVisualWidgetProperty(m_visualSelection,m_widgetSelection,command.key,command.value,m_status);
        }
    }
    void BlueprintWorkspace::update(Services& s)
    {
        if(m_visualInput!=27&&!m_sceneTexturePreviews.empty())releaseSceneTexturePicker(s);
        auto& input = *s.input;
        m_caretVisible=std::fmod(s.platform->seconds(),1.0)<0.55||input.typedCount()>0;
        m_device.setWatchNames(m_document.debugWatches());m_device.update(s.platform->seconds());if(auto discovered=m_device.takeDiscoveredAddress();!discovered.empty()){m_deviceAddress=discovered;m_deployFields[3]=discovered;}updateRemoteGraph(s.platform->seconds());pollXboxDeploy(s);
        updateDetachedDebugger(s);
        resizeWorkspace(*s.canvas);
        m_previewRayAvailable=s.device&&s.device->rayTracing();m_previewDepthAvailable=s.device&&s.device->seesDepth();
        if(m_forestWorld){updateFloatingPanels(s);updateForestPreview(s);return;}
        if(!m_tileActive)
        {
            if(m_restoreFloatPanels&&!m_browsing&&!m_focus&&!modalOpen()&&!m_playing)
            {
                const auto restore=m_restoreFloatPanels;m_restoreFloatPanels=0;
                for(unsigned i=1;i<static_cast<unsigned>(StudioPanel::Count);++i)if(restore&(1u<<i))openFloatingPanel(s,i);
                m_detachLeft=(m_floatPanels&14u)==14u;m_detachRight=(m_floatPanels&48u)==48u;saveLayout(s);
            }
            updateFloatingPanels(s);
        }
        rememberVisualTab();refreshWidgetPreview(s);refreshPlacementPreview(s);refreshContentPreviews(s);
        if (input.pressed(Action::Menu))
        {
            if(m_outputOpen){closeOutput(input);m_left=input.raw().mouseButtons[0];return;}
            if(m_studioMenu>=0){m_studioMenu=-1;return;}
            if(m_classSearch||!m_classEditKey.empty()){cancelClassEdit(input);m_left=input.raw().mouseButtons[0];return;}
            if(m_tileActive){if(m_tileDraft==m_tileBase||s.platform->showMessage("Discard tile changes","Close without saving the native scene draft?",true)){m_tileActive=false;m_tileUndo.clear();m_tileLayers.clear();m_placementReady=false;}return;}
            if(!m_notice.empty()){m_notice.clear();m_left=input.raw().mouseButtons[0];return;}
            if(m_audioEditor){stopTone(s);m_audioEditor=false;m_status="Audio editor closed.";return;}
            if(m_widgetSplitter||m_splitter||m_sceneSplitter){m_widgetSplitter=m_splitter=m_sceneSplitter=0;saveLayout(s);return;}
            if(m_contentPanelDrag||m_contentResize){m_contentPanelDrag=m_contentResize=false;m_status="Content panel move ended.";return;}
            if(!m_contentDrag.empty()){m_contentDrag.clear();m_status="Content drag cancelled.";return;}
            if(m_actorEditor){if(m_actorCollisionMenu){m_actorCollisionMenu=false;return;}if(m_visualInput){m_rgbOpen=false;m_visualInput=0;m_visualText.clear();input.setTyping(false);}else if(m_actorDragAxis>=0){cancelActorDrag();m_status="Component drag cancelled.";}else{leaveActorViewport(true);}return;}
            if(m_assetBrowser){if(m_widgetDesigner&&!m_widgetChoiceProperty.empty()){m_widgetChoiceProperty.clear();return;}if(m_widgetDesigner&&m_targetResolutionMenu){m_targetResolutionMenu=false;return;}if(m_sceneCollisionMenu){m_sceneCollisionMenu=false;return;}if(m_sceneDeleteConfirm){m_sceneDeleteConfirm=false;m_scenePendingDelete.clear();return;}if(m_sceneViewMenu){m_sceneViewMenu=false;return;}if(!m_sceneFolderDrag.empty()){m_sceneFolderDrag.clear();m_sceneFolderDragging=false;return;}if(m_visualInput){m_rgbOpen=false;m_visualInput=0;m_visualText.clear();input.setTyping(false);m_status="Input cancelled.";return;}if(m_placementDragging){cancelVisualPlacement();m_status="Placement cancelled.";return;}if(m_visualPlacement){if(m_visualWorkspace)leaveVisualTab();else m_visualPlacement=false;return;}if(m_widgetDesigner){if(m_widgetMarquee||m_widgetPanning){m_widgetMarquee=m_widgetPanning=false;m_status="Viewport interaction cancelled.";return;}if(!m_widgetPaletteDrag.empty()){m_widgetPaletteDrag.clear();return;}if(m_widgetPreviewDrag){m_widgetPreviewDrag=false;m_widgetResizeParts.clear();m_widgetGuideX=m_widgetGuideY=false;m_status="Widget drag cancelled.";return;}if(m_widgetDragging){m_widgetDragging=false;m_widgetDragId.clear();return;}if(m_visualWorkspace)leaveVisualTab();else{m_widgetDesigner=false;releaseWidgetPreview();}return;}m_assetBrowser=false;m_status="Asset browser closed.";return;}
            if(m_browsing){if(!m_projectDelete.empty()){m_projectDelete.clear();m_projectDeleteBaseline.clear();}else if(m_projectCreate){m_projectCreate=0;m_projectName.clear();input.setTyping(false);}else if(m_projectPage){m_projectPage=0;m_fileFirst=0;m_referenceExpanded=false;m_referenceSearch=false;input.setTyping(false);}else{m_browsing=false;m_status="Project browser closed.";}return;}
            if(m_rgbOpen){m_rgbOpen=false;return;}
            if(m_moveWire!=static_cast<size_t>(-1)){m_moveWire=static_cast<size_t>(-1);m_status="Connection move cancelled.";return;}
            if(m_focus==30){releaseRemotePreview(s);m_focus=27;return;}
            if(m_focus==29){m_actorEditName.clear();m_actorEditValue.clear();input.setTyping(false);m_focus=27;return;}
            if(m_focus==28){m_deployField=-1;input.setTyping(false);m_focus=27;return;}
            if(m_focus==27){if(m_deviceWatchEditing){m_deviceWatchEditing=false;input.setTyping(false);return;}m_deviceAddressEditing=false;input.setTyping(false);m_focus=24;return;}
            if(m_focus==22&&m_sceneNaming){m_sceneNaming=false;input.setTyping(false);return;}
            if(m_focus==6&&m_inputEnumMenu){m_inputEnumMenu=false;return;}
            if(m_focus){const bool save=m_focus==5;if(m_focus==25){m_deleteSelection.clear();m_skipDeleteConfirmation=false;}m_focus=0;input.setTyping(false);if(save)restoreSaveOrigin();m_status="Input cancelled.";return;}
            if(m_marquee){m_marquee=false;m_selectedNodes=m_marqueeBase;m_selection=m_selectedNodes.empty()?static_cast<size_t>(-1):m_selectedNodes.back();m_left=input.raw().mouseButtons[0];return;}
            if(m_minimapDragging){m_minimapDragging=false;return;}
            if(m_pinContext){m_pinContext=false;return;}
            if(m_nodeContext){m_nodeContext=false;return;}
            if(m_layoutDragging||m_layoutMenu){m_commentResize=0;m_layoutDragging=m_layoutMenu=false;m_status="Layout action cancelled.";return;}
            if(m_quickDrag||m_quickMenu){m_quickDrag=m_quickMenu=false;m_status="Variable placement cancelled.";return;}
            if(m_pinMenu){closePinMenu(s);m_status="Node search cancelled.";return;}
            if(m_pending!=static_cast<size_t>(-1)){clearWire();m_status="Connection cancelled.";return;}
            if(m_drag){cancelDrag();m_left=input.raw().mouseButtons[0];m_status="Drag cancelled.";return;}
            returnToRedux(s);return;
        }
        std::string dropped;
        if (!m_outputOpen && !m_classSearch && m_classEditKey.empty() && !m_tileActive && !m_marquee && !m_drag && !m_layoutDragging && !m_layoutMenu && !m_pinMenu && !m_pinDrag && !m_quickDrag && !m_quickMenu && !m_focus && !m_browsing && s.platform->takeDropped(dropped))
        {
            if(m_audioEditor)m_status="Close audio synthesis before importing files.";
            else if(m_assetBrowser&&m_assetLibrary)m_status="Switch to Media before importing files.";
            else if(m_assetBrowser)importAsset(s,dropped);
            else if(blueprintFileName(dropped)||blueprintPackageName(dropped))openFile(s,dropped,false);
            else if(dropped.ends_with(".as"))importSource(s,dropped);
            else m_status="Open Assets before dropping a scene or media file.";
        }
        auto& canvas = *s.canvas;
        const auto& raw = input.raw();
        // Match draw()'s adaptive canvas and modal transform.
        const float scale = std::min(canvas.pixelWidth()/kWidth, canvas.pixelHeight()/kHeight);
        if (!(scale > 0)) return;
        float x = (raw.mouseX - (canvas.pixelWidth()-kWidth*scale)*0.5f)/scale;
        float y = (raw.mouseY - (canvas.pixelHeight()-kHeight*scale)*0.5f)/scale;
        m_studioPointerX=x;m_studioPointerY=y;
        const bool over = in(x,y,graphAreaLeft(),graphAreaTop(),graphAreaRight(),tabTop());
        const bool left = raw.mouseButtons[0], pan = raw.mouseButtons[1] || raw.mouseButtons[2];
        const auto held=[&](Key key){return raw.keys[static_cast<size_t>(key)];};
        const bool control=held(Key::Control);
        const bool panelsKey=control&&held(Key::Shift)&&held(Key::P);
        if(panelsKey&&!m_panelShortcut&&!m_tileActive)openFloatingPanel(s,0);
        m_panelShortcut=panelsKey;
        const unsigned keys=(control&&held(Key::S)?1u:0u)|(control&&held(Key::Z)&&!held(Key::Shift)?2u:0u)|
            (control&&(held(Key::Y)||(held(Key::Z)&&held(Key::Shift)))?4u:0u)|(!control&&held(Key::Q)?8u:0u)|(control&&held(Key::F)?16u:0u)|(!control&&held(Key::C)?32u:0u)|(held(Key::Delete)?64u:0u)|(held(Key::Enter)?128u:0u);
        const unsigned pressed=keys&~m_shortcuts;m_shortcuts=keys;
        const bool click=left&&!m_left;
        if(m_tileActive){updateTileEditor(s,x,y,click,pressed);m_left=left;return;}
        if(!left)m_paletteDragging=false;
        const bool right=raw.mouseButtons[1];
        if(kWidth>1500&&click&&!modalOpen()&&!m_actorEditor&&!m_tileActive&&in(x,y,1400,39,1500,69)){openFloatingPanel(s,0);m_left=left;return;}
        if(updateOutput(s,x,y,click)){m_left=left;return;}
        if(updateClassEdit(s,x,y,click)){m_left=left;return;}
        if(updateStudioMenu(s,x,y,click)){m_left=left;return;}
        if(updateClassDock(s,x,y,click)){m_left=left;return;}
        if(updateWorkspaceModes(s,x,y,click)){m_left=left;return;}
        if(m_visualWorkspace&&visualTabOpen()&&!m_sceneDeleteConfirm&&!m_visualInput&&!m_placementDragging&&!m_widgetDragging&&m_widgetPaletteDrag.empty()&&!m_widgetPreviewDrag&&click&&in(x,y,504,39,742,69))
        {if(x<604)playWorkspace(s);else if(x>=610)compileAndExport(s);m_left=left;return;}
        if(m_visualWorkspace&&m_widgetDesigner&&!m_visualInput&&m_widgetPaletteDrag.empty()&&click&&in(x,y,8,39,246,69))
        {if(x<126){if(m_document.connectVisualWidget(assetScreen(),m_visualSelection,m_status)){rebuildPins();m_status="UI linked to screen; Play to test.";}}else openWidgetWorkspace(s,true);m_left=left;return;}
        const auto placeInlineCaret=[&](const std::string& value,float position)
        {
            size_t caret=0;
            for(size_t p=0;p<value.size();)
            {
                size_t end=p+1;while(end<value.size()&&(static_cast<unsigned char>(value[end])&0xc0)==0x80)++end;
                const float a=m_font?canvas.measure(*m_font,value.substr(0,p).c_str()).x:8.f*static_cast<float>(p);
                const float b=m_font?canvas.measure(*m_font,value.substr(0,end).c_str()).x:8.f*static_cast<float>(end);
                if(position<(a+b)*.5f)break;
                caret=end;p=end;
            }
            return caret;
        };
        const auto selectInlineField=[&](float fx,float fw)
        {
            m_inlineSelectAll=false;
            const auto labels=blueprintInputComponentLabels(m_editType);
            if(!labels.empty()&&m_inputComponents.size()==labels.size())
            {
                const float cell=fw/static_cast<float>(labels.size());
                m_inputComponent=std::min(labels.size()-1,static_cast<size_t>(std::max(0.f,x-fx)/cell));
                m_inlineCaret=placeInlineCaret(m_inputComponents[m_inputComponent],(x-fx-cell*static_cast<float>(m_inputComponent))/m_zoom-17.f);
            }
            else m_inlineCaret=placeInlineCaret(m_edit,(x-fx)/m_zoom-4.f);
        };

        struct HitPin{size_t node=static_cast<size_t>(-1);bool output=false;std::string name,type;};
        const auto hitPin=[&](float px,float py)
        {
            HitPin hit;
            if(m_graph>=m_document.graphs.size())return hit;
            for(size_t i=m_rows.size();i>0;--i)
            {
                const auto pos=nodeLayoutPosition(i-1);const auto& row=m_rows[i-1];
                for(unsigned side=0;side<2;++side)
                {
                    const auto& pins=side?row.outputs:row.inputs;const auto& types=side?row.outputTypes:row.inputTypes;
                    const float xx=kLeft+m_x+(pos.x+(side?row.width:0))*m_zoom,yy=kTop+m_y+pos.y*m_zoom;
                    for(size_t p=0;p<pins.size();++p)if(std::abs(px-xx)<=std::min(9.f,10.f*m_zoom)&&std::abs(py-yy-pinY(p)*m_zoom)<=std::min(9.f,0.45f*kPinStep*m_zoom))
                        return HitPin{i-1,side!=0,pins[p],types[p]};
                }
            }
            return hit;
        };
        m_pinHover.clear();
        if(over&&!m_focus&&!modalOpen()&&!m_pinMenu&&!m_pinContext&&!m_nodeContext&&!m_drag&&!m_marquee&&!m_assetBrowser&&!m_actorEditor&&!m_layoutMenu)
        {
            const auto hit=hitPin(x,y);
            if(hit.node<m_rows.size())
            {
                m_pinHover=hit.name+" : "+hit.type;m_pinHoverX=x;m_pinHoverY=y;
                if(m_pinDrag&&m_pending<m_rows.size())
                {
                    if(hit.output==m_pendingOutput||hit.node==m_pending)m_pinHover+=" | incompatible direction";
                    else
                    {
                        const auto& row=m_rows[m_pending];const auto& pins=m_pendingOutput?row.outputs:row.inputs;
                        const auto it=std::find(pins.begin(),pins.end(),m_pendingPin);
                        if(it!=pins.end())
                        {
                            const auto& type=(m_pendingOutput?row.outputTypes:row.inputTypes)[static_cast<size_t>(it-pins.begin())];
                            const auto& from=m_pendingOutput?type:hit.type;const auto& to=m_pendingOutput?hit.type:type;
                            const auto src=m_pendingOutput?m_pending:hit.node,dst=m_pendingOutput?hit.node:m_pending;
                            const auto& out=m_pendingOutput?m_pendingPin:hit.name;const auto& in=m_pendingOutput?hit.name:m_pendingPin;
                            const auto& links=m_document.graphs[m_graph].links;
                            const bool occupied=std::any_of(links.begin(),links.end(),[&](const BlueprintDocument::Link& l){return (l.to==dst&&l.input==in)||(from=="exec"&&l.from==src&&l.output==out);});
                            m_pinHover+=occupied?" | disconnect existing link first":from==to||m_document.classAssignable(from,to)?" | matching type":m_document.canAutoConvertPin(m_graph,src,out,to)?" | conversion available":" | incompatible types";
                        }
                    }
                }
            }
        }
        if(m_moveWire!=static_cast<size_t>(-1))
        {
            m_moveWireX=x;m_moveWireY=y;
            if(!left){bool done=false;for(size_t i=m_rows.size();i>0&&!done;--i){const auto& n=m_document.graphs[m_graph].nodes[i-1];const auto& row=m_rows[i-1];const float nx=kLeft+m_x+n.x*m_zoom,ny=kTop+m_y+n.y*m_zoom,px=nx+(m_moveWireOutput?row.width*m_zoom:0);const auto& pins=m_moveWireOutput?row.outputs:row.inputs;for(size_t j=0;j<pins.size();++j)if(std::abs(x-px)<=9&&std::abs(y-ny-pinY(j)*m_zoom)<=9){done=true;if(m_document.moveConnection(m_graph,m_moveWire,i-1,pins[j],m_moveWireOutput,m_status)){rebuildPins();m_diagnostic={};m_status="Connection moved.";}break;}}if(!done)m_status="Connection move cancelled.";m_moveWire=m_highlightWire=static_cast<size_t>(-1);}
            m_left=left;return;
        }
        if(m_pinContext)
        {
            if(right){m_pinContext=false;m_left=left;return;}
            if(click)
            {
                m_pinContext=false;
                if(in(x,y,m_pinContextX,m_pinContextY+30,m_pinContextX+260,m_pinContextY+150))
                {
                    const int action=static_cast<int>((y-m_pinContextY-30)/30);
                    if(action==0){if(m_document.disconnect(m_graph,m_pinContextNode,m_pinContextName,m_pinContextOutput)){rebuildPins();m_diagnostic={};m_status="Pin links removed.";}else m_status="Pin has no links.";}
                    else if(action==1){if(!m_pinContextOutput&&m_document.clearInputValue(m_graph,m_pinContextNode,m_pinContextName)){rebuildPins();m_diagnostic={};m_status="Input reset.";}else m_status="No editable override to reset.";}
                    else if(action==2){m_pending=m_pinContextNode;m_pendingPin=m_pinContextName;m_pendingOutput=m_pinContextOutput;openPinMenu(x,y);if(m_pinMenu)input.setTyping(true);}
                    else if(action==3){m_selection=m_pinContextNode;m_editPin=m_pinContextName;m_edit="";m_focus=26;input.setTyping(true);m_status="Name the new variable.";}
                }
            }
            m_left=left;return;
        }
        if(m_nodeContext)
        {
            if(right){m_nodeContext=false;m_left=left;return;}
            if(click)
            {
                m_nodeContext=false;
                if(in(x,y,m_nodeContextX,m_nodeContextY+32,m_nodeContextX+270,m_nodeContextY+320))
                {
                    const int action=static_cast<int>((y-m_nodeContextY-32)/32);
                    if(action==8){m_edit=m_document.graphs[m_graph].nodes[m_selection].watchCondition;m_focus=31;input.setTyping(true);m_status="Enter a VM boolean local/global name, !name, or blank.";}
                    else if(action==6){m_extractCollapsed=true;m_extractNodes=m_selectedNodes;m_edit.clear();m_focus=12;input.setTyping(true);m_status="Name the private collapsed graph.";}
                    else if(action==7){const auto owner=m_document.graphs[m_graph].owner,name=m_document.graphs[m_graph].name;if(m_document.expandCollapsed(m_graph,m_selection,m_status)){for(size_t k=0;k<m_document.graphs.size();++k)if(m_document.graphs[k].owner==owner&&m_document.graphs[k].name==name){selectGraph(k);break;}m_status="Expanded graph; undo restores the collapsed node.";}}
                    else if(action==2)removeSelectedNode(input);
                    else if(action==3){if(m_document.disconnectNode(m_graph,m_selection)){clearWire();rebuildPins();m_diagnostic={};m_status="All node connections removed. Undo restores them.";}else m_status="Node has no connections.";}
                    else {beginNodeEditor(m_selection,input);if(action==1||action==5){m_inspectorRow=action==1?0u:1u;m_inspectorReplace=true;}if(action==4)m_status="Choose a header colour, then Apply.";}
                }
            }
            m_left=left;return;
        }
        if(!m_notice.empty()){if(click||input.pressed(Action::Accept))m_notice.clear();m_left=left;return;}
        if(m_marquee)
        {
            m_marqueeEndX=std::clamp(x,graphAreaLeft(),graphAreaRight());m_marqueeEndY=std::clamp(y,graphAreaTop(),tabTop());
            const float x1=std::min(m_marqueeX,m_marqueeEndX),x2=std::max(m_marqueeX,m_marqueeEndX),y1=std::min(m_marqueeY,m_marqueeEndY),y2=std::max(m_marqueeY,m_marqueeEndY);
            m_selectedNodes=m_marqueeMode?m_marqueeBase:std::vector<size_t>{};const auto& nodes=m_document.graphs[m_graph].nodes;
            if(x2-x1>3||y2-y1>3)for(size_t i=0;i<nodes.size();++i)
            {
                const float nx=kLeft+m_x+nodes[i].x*m_zoom,ny=kTop+m_y+nodes[i].y*m_zoom;
                if(nx>x2||nx+m_rows[i].width*m_zoom<x1||ny>y2||ny+m_rows[i].height*m_zoom<y1)continue;
                const auto found=std::find(m_selectedNodes.begin(),m_selectedNodes.end(),i);
                if(found==m_selectedNodes.end())m_selectedNodes.push_back(i);else if(m_marqueeMode==2)m_selectedNodes.erase(found);
            }
            m_selection=m_selectedNodes.empty()?static_cast<size_t>(-1):m_selectedNodes.back();
            if(x2-x1>3||y2-y1>3)m_wireClickTime=-1;
            if(!left)m_marquee=false;
            m_left=left;return;
        }
        if(m_actorEditor){updateActorEditor(s,x,y,left,click,pressed);m_left=left;return;}
        if(visualTabOpen()&&!m_visualInput&&!m_placementDragging&&!m_widgetDragging&&m_widgetPaletteDrag.empty()&&!m_widgetPreviewDrag&&updateGraphTabs(s,x,y,click)){m_left=left;return;}
        if(!modalOpen()&&!m_focus&&!m_layoutDragging&&!m_layoutMenu&&!m_pinMenu&&!m_pinDrag&&!m_drag&&!m_quickDrag&&!m_quickMenu)
        {
            if(updateContentDrawer(s,x,y,left,click)||updateGraphTabs(s,x,y,click)||updateGraphMap(x,y,left,click)){m_left=left;return;}
        }
        if(m_device.ready()&&!m_focus&&!modalOpen()&&!visualTabOpen()&&m_recoveryWarning.empty()&&click&&in(x,y,12,kBottom+24,812,kBottom+45))
        {
            const auto action=static_cast<unsigned>((x-12)/100.f);
            if(action==0)m_device.control(m_device.paused()?1:0);
            else if(action<4)m_device.control(action+1);
            else if(action==4)syncDeviceBreakpoints();
            else if(action==5)m_remoteFollow=!m_remoteFollow;
            else if(action==6)locateDeviceNode();
            else if(action==7)m_focus=27;
            m_left=left;return;
        }
        if(!modalOpen()&&!m_focus&&click&&in(x,y,kWidth*0.56f,kBottom+2,kWidth-12,kBottom+24))
        {m_focus=27;m_left=left;return;}
        if(modalOpen()){x-=modalX();y-=modalY();}
        if(m_focus==31)
        {
            bool apply=click&&in(x,y,790,400,930,440);
            if(click&&in(x,y,640,400,780,440)){m_focus=0;input.setTyping(false);m_left=left;return;}
            for(u32 i=0;i<input.typedCount();++i){const auto ch=input.typed(i);if(ch==13)apply=true;else if(ch==8&&!m_edit.empty())m_edit.pop_back();else if(ch>=32&&ch<127)appendCharacter(m_edit,ch,96);}
            if(apply&&m_document.setWatchCondition(m_graph,m_selection,m_edit,m_status)){m_focus=0;input.setTyping(false);m_traceEnabled=true;m_status="Breakpoint condition saved. Sync watches for remote debugging.";}
            m_left=left;return;
        }
        if(m_focus==26)
        {
            bool apply=click&&in(x,y,790,400,930,440);
            if(click&&in(x,y,640,400,780,440)){m_focus=0;input.setTyping(false);m_left=left;return;}
            for(u32 i=0;i<input.typedCount();++i){const auto ch=input.typed(i);if(ch==13)apply=true;else if(ch==8&&!m_edit.empty())m_edit.pop_back();else if(ch>=32&&ch<127)appendCharacter(m_edit,ch,64);}
            if(apply&&m_document.promotePin(m_graph,m_pinContextNode,m_pinContextName,m_pinContextOutput,m_edit,m_status)){m_focus=0;input.setTyping(false);rebuildPins();filterCatalogue();m_diagnostic={};m_status="Promoted pin to variable. Undo restores original graph.";}
            m_left=left;return;
        }
        if(m_focus==25)
        {
            if(click&&in(x,y,350,355,930,385))m_skipDeleteConfirmation=!m_skipDeleteConfirmation;
            if(click&&in(x,y,660,405,790,445)){m_deleteSelection.clear();m_skipDeleteConfirmation=false;m_focus=0;m_status="Deletion cancelled.";}
            else if((pressed&128u)||(click&&in(x,y,800,405,930,445))){if(confirmNodeDeletion(input))saveLayout(s);}
            m_left=left;return;
        }
        if(m_focus==30){updateRemotePreview(s,x,y,click);m_left=left;return;}
        if(m_focus==29){updateRemoteActors(s,x,y,click);m_left=left;return;}
        if(m_focus==28){updateXboxDeploy(s,x,y,click);m_left=left;return;}
        if(m_focus==27){updateDeviceManager(s,x,y,click);m_left=left;return;}
        if(m_focus==24){updateBuildManager(s,x,y,click);m_left=left;return;}
        if(m_focus==23){updateInputActions(s,x,y,click);m_left=left;return;}
        if(m_focus==22){updateSceneBrowser(s,x,y,click);m_left=left;return;}
        if(m_focus==21){const float zoom=sequenceEditorScale();updateSequenceEditor(s,640+(x-640)/zoom,360+(y-360)/zoom,left,click);m_left=left;return;}
        if(m_focus==20){const auto results=findResults();if(click&&!in(x,y,220,100,1060,620)){m_focus=0;input.setTyping(false);m_left=left;return;}if(input.wheel()<0&&m_findFirst+10<results.size())++m_findFirst;if(input.wheel()>0&&m_findFirst)--m_findFirst;if(click&&in(x,y,240,190,1040,570)){const auto at=m_findFirst+static_cast<size_t>((y-190)/38);if(at<results.size()){openFindResult(results[at],input);m_left=left;return;}}for(u32 i=0;i<input.typedCount();++i){const auto ch=input.typed(i);if(ch==13){if(!results.empty())openFindResult(results[std::min(m_findFirst,results.size()-1)],input);break;}if(ch==8&&!m_findText.empty())m_findText.pop_back();else if(ch>=32)appendCharacter(m_findText,ch,128);m_findFirst=0;}m_left=left;return;}
        // A modal editor owns its own input and resize handles. Hidden graph
        // splitters must not consume palette or property clicks through it.
        else if(!modalOpen()&&!visualTabOpen()&&!m_focus&&!m_layoutDragging&&!m_layoutMenu&&!m_pinMenu&&!m_pinDrag&&!m_drag&&!m_quickDrag&&!m_quickMenu&&resizePanels(x,y,left,click,false)){m_left=left;return;}
        if(m_layoutDragging)
        {
            m_layoutX=x;m_layoutY=y;
            if(std::abs(x-m_layoutStartX)>3||std::abs(y-m_layoutStartY)>3)m_layoutMoved=true;
            if(!left)
            {
                m_layoutDragging=false;
                if(m_layoutLink!=static_cast<size_t>(-1))
                {
                    if(m_layoutMoved)m_document.moveRoutePoint(m_graph,m_layoutLink,m_layoutPoint,(x-kLeft-m_x)/m_zoom,(y-kTop-m_y)/m_zoom);
                    m_layoutLink=static_cast<size_t>(-1);
                }
                else if(m_layoutComment!=static_cast<size_t>(-1))
                {
                    if(m_commentResize){float gx,gy,gw,gh;resizedComment(gx,gy,gw,gh);if(m_layoutMoved)m_document.resizeComment(m_graph,m_layoutComment,gx,gy,gw,gh);m_commentResize=0;}
                    else if(m_layoutMoved)m_document.moveNodes(m_graph,m_layoutMembers,(x-m_layoutStartX)/m_zoom,(y-m_layoutStartY)/m_zoom);
                    else {m_edit=m_document.graphs[m_graph].comments[m_layoutComment].title;m_commentColour=m_document.graphs[m_graph].comments[m_layoutComment].colour;m_focus=11;input.setTyping(true);m_status="Edit comment title or colour.";}
                }
            }
            m_left=left;return;
        }
        if(m_layoutMenu)
        {
            if(click)
            {
                const auto nodes=m_selectedNodes.empty()&&m_selection<m_document.graphs[m_graph].nodes.size()?std::vector<size_t>{m_selection}:m_selectedNodes;
                if(in(x,y,300,35,550,65))
                {std::vector<float> widths;for(const auto& row:m_rows)widths.push_back(row.width);if(m_document.arrange(m_graph,m_status,widths)){fitGraph();m_status="Arranged graph; manual routes reset. Undo restores layout.";}}
                else if(in(x,y,300,65,550,95))
                {if(m_document.alignNodes(m_graph,nodes,false,m_status))m_status="Aligned selected nodes left.";}
                else if(in(x,y,300,95,550,125))
                {if(m_document.alignNodes(m_graph,nodes,true,m_status))m_status="Aligned selected nodes top.";}
                else if(in(x,y,300,125,550,155))
                {
                    if(m_document.addComment(m_graph,nodes,"Comment",m_status))
                    {m_layoutComment=m_document.graphs[m_graph].comments.size()-1;m_edit="Comment";m_commentColour=0;m_focus=11;input.setTyping(true);}
                }
                else if(in(x,y,300,155,550,185))
                {m_extractCollapsed=false;m_extractNodes=nodes;m_edit.clear();m_focus=12;input.setTyping(true);m_status="Name the extracted function.";}
                else if(in(x,y,300,185,550,215)&&m_document.graphs[m_graph].kind=="function")
                {m_edit=m_document.graphs[m_graph].name;m_focus=13;input.setTyping(true);m_status="Rename function and update its calls.";}
                else if(in(x,y,300,215,550,245)&&m_document.graphs[m_graph].kind=="function")
                {m_edit=m_document.graphs[m_graph].name+"_Copy";m_focus=14;input.setTyping(true);m_status="Name the duplicate function.";}
                else if(in(x,y,300,245,550,275))openSelectedFunction();
                else if(in(x,y,300,275,550,305))returnToCaller();
                else if(in(x,y,300,305,550,335)&&m_document.graphs[m_graph].kind=="function")
                {
                    const bool enable=!m_document.graphs[m_graph].inlineMacro;
                    if(m_document.setInlineMacro(m_graph,enable,m_status)){rebuildPins();filterCatalogue();m_status=enable?"Inline macro enabled. Calls expand in place.":"Converted to a callable function.";}
                }
                else if(in(x,y,300,335,550,365)&&m_document.graphs[m_graph].kind=="function")
                {
                    const bool enable=!m_document.graphs[m_graph].sharedLibrary;
                    if(m_document.setSharedLibrary(m_graph,enable,m_status)){rebuildPins();filterCatalogue();m_status=enable?"Published to project library.":"Made function local.";}
                }
                else if(in(x,y,300,365,550,395))
                {
                    std::string bytes;
                    if(m_document.exportLibrary(bytes,m_status))
                    {
                        std::string file;
                        for(unsigned i=1;i<=10000;++i){const auto candidate="blueprint-library-"+std::to_string(i)+".bplib.bp.json";if(!s.platform->fileTime(("own/"+candidate).c_str())){file=candidate;break;}}
                        if(file.empty())m_status="No free library package name.";
                        else if(writeVerified(s,"own/"+file,bytes))m_status="Exported "+file;
                    }
                }
                else if(in(x,y,300,395,550,425)){m_uiScale=(m_uiScale+1)%4;m_status="Changed desktop UI density (small windows fit automatically).";}
                else if(in(x,y,300,425,550,455)){s.platform->closeStudioPanels();m_floatPanels=m_restoreFloatPanels=0;m_detachLeft=m_detachRight=false;m_componentRowBias=m_navRowBias=m_paletteRowBias=0;m_widgetLeftWidth=330;m_widgetRightWidth=370;m_widgetTimelineHeight=194;m_widgetSplitter=0;m_sceneLeftWidth=224;m_sceneRightWidth=300;m_sceneContentHeight=112;m_sceneDetailsHeight=280;m_sceneSplitter=0;m_leftPanel=248;m_graphRightPanel=268;m_actorRightPanel=310;m_uiScale=0;m_actorCollapsed=0;m_actorDetailsScroll=0;m_contentDrawer=false;m_contentFloating=false;m_contentPanelX=0.25f;m_contentPanelY=0.65f;m_contentPanelWidth=620;m_contentDockTop=false;m_contentPanelHeight=174;m_contentDockSide=0;m_contentSideWidth=300;m_graphTree=true;m_minimap=m_minimapDragging=false;m_graphHideLeft=m_graphHideRight=false;m_navigationFirst=0;m_navigationCollapsed.clear();m_wireStyle=0;resizeWorkspace(canvas);fitGraph();m_status="Reset editor panel sizes and density.";}
                else if(in(x,y,300,455,550,485)){m_minimap=!m_minimap;m_status=m_minimap?"Graph overview enabled. Click or drag to navigate.":"Graph overview hidden.";NX_INFO("Blueprint Studio: minimap %s",m_minimap?"enabled":"hidden");}
                else if(in(x,y,300,485,550,515)){m_graphHideLeft=!m_graphHideLeft;m_status=m_graphHideLeft?"Navigator hidden.":"Navigator shown.";NX_INFO("Blueprint Studio: %s",m_status.c_str());}
                else if(in(x,y,300,515,550,545)){m_graphHideRight=!m_graphHideRight;m_status=m_graphHideRight?"Node library hidden.":"Node library shown.";NX_INFO("Blueprint Studio: %s",m_status.c_str());}
                else if(in(x,y,300,545,550,575))
                {
                    std::string file;
                    for(unsigned i=1;i<=10000;++i)
                    {
                        const auto candidate="blueprint-package-"+std::to_string(i)+".bp.zip";
                        if(!s.platform->fileTime(("own/"+candidate).c_str())){file=candidate;break;}
                    }
                    if(file.empty())m_status="No free project package name.";
                    else if(blueprintExportPackage(*s.platform,m_document,file,m_status))m_status="Exported own/"+file;
                }
                else if(in(x,y,300,575,550,605))
                {m_wireStyle=(m_wireStyle+1)%3;saveLayout(s);m_status=std::string("Wire style: ")+(m_wireStyle==0?"Curved":m_wireStyle==1?"Orthogonal":"Straight");}
                else if(in(x,y,300,635,550,665)){openFloatingPanel(s,0);}
                else if(in(x,y,300,605,550,635)){m_confirmDelete=!m_confirmDelete;saveLayout(s);m_status=m_confirmDelete?"Node deletion confirmation enabled.":"Node deletion confirmation disabled.";}
                m_layoutMenu=false;
            }
            m_left=left;return;
        }
        if(m_pinMenu)
        {
            auto choose=[&](size_t index)
            {
                if(index>=m_contextResults.size())return false;
                const auto choice=m_contextResults[index];
                if(choice.kind=="open:actor-event"){const auto owner=m_document.graphs[m_graph].owner;for(size_t k=0;k<m_document.graphs.size();++k)if(m_document.graphs[k].owner==owner&&m_document.graphs[k].name==choice.reference&&m_document.graphs[k].kind=="event"){closePinMenu(s);selectGraph(k);m_status="Opened actor event graph.";return true;}return false;}
                const size_t added=m_document.graphs[m_graph].nodes.size();
                if(!m_document.placeContextNode(m_graph,m_pending,m_pendingPin,m_pendingOutput,choice.kind,choice.reference,choice.pin,(m_pinX-kLeft-m_x)/m_zoom,(m_pinY-kTop-m_y)/m_zoom,m_status))return false;
                closePinMenu(s);m_diagnostic={};rebuildPins();m_selection=added;m_selectedNodes.clear();m_status="Added "+choice.title+".";return true;
            };
            for(u32 i=0;i<input.typedCount();++i)
            {
                const auto ch=input.typed(i);
                if(ch==8&&!m_pinQuery.empty()){size_t end=m_pinQuery.size()-1;while(end&&(static_cast<unsigned char>(m_pinQuery[end])&0xc0)==0x80)--end;m_pinQuery.resize(end);filterCatalogue();}
                else if(ch==13){choose(m_paletteFirst);break;}
                else if(ch>=32&&appendCharacter(m_pinQuery,ch,80))filterCatalogue();
            }
            if(!m_pinMenu){m_left=left;return;}
            if(input.wheel()<0&&m_paletteFirst+8<m_contextResults.size())++m_paletteFirst;
            if(input.wheel()>0&&m_paletteFirst)--m_paletteFirst;
            if(click)
            {
                if(in(x,y,m_pinMenuX,m_pinMenuY+64,m_pinMenuX+300,m_pinMenuY+304))
                {
                    const auto index=m_paletteFirst+static_cast<size_t>((y-m_pinMenuY-64)/30);
                    choose(index);
                }
                else if(!in(x,y,m_pinMenuX,m_pinMenuY,m_pinMenuX+300,m_pinMenuY+320))closePinMenu(s);
            }
            m_left=left;return;
        }
        if(m_pinDrag)
        {
            m_pinX=x;m_pinY=y;
            if(!left)
            {
                m_pinDrag=false;
                const bool moved=std::abs(x-m_pinStartX)>5||std::abs(y-m_pinStartY)>5;
                if(over&&moved)
                {
                    const auto& nodes=m_document.graphs[m_graph].nodes;bool hit=false;
                    for(size_t i=nodes.size();i>0&&!hit;--i)
                    {
                        const auto& n=nodes[i-1];const auto& row=m_rows[i-1];
                        const float nx=kLeft+m_x+n.x*m_zoom,ny=kTop+m_y+n.y*m_zoom;
                        const auto& pins=m_pendingOutput?row.inputs:row.outputs;
                        const float px=nx+(m_pendingOutput?0:row.width*m_zoom);
                        for(size_t p=0;p<pins.size();++p)if(std::abs(x-px)<=9&&std::abs(y-ny-pinY(p)*m_zoom)<=std::min(9.f,0.45f*kPinStep*m_zoom))
                        {
                            hit=true;
                            const bool ok=m_pendingOutput?m_document.connectCompatible(m_graph,m_pending,m_pendingPin,i-1,pins[p],m_status):m_document.connectCompatible(m_graph,i-1,pins[p],m_pending,m_pendingPin,m_status);
                            if(ok){clearWire();rebuildPins();m_status="Connected pins.";}break;
                        }
                        if(in(x,y,nx,ny,nx+row.width*m_zoom,ny+row.height*m_zoom))hit=true;
                    }
                    if(!hit){openPinMenu(x,y);if(m_pinMenu)input.setTyping(true);}
                }
                else if(!moved&&!m_pendingOutput&&m_pending<m_rows.size())
                {
                    const auto& row=m_rows[m_pending];const auto pin=std::find(row.inputs.begin(),row.inputs.end(),m_pendingPin);
                    if(pin!=row.inputs.end()&&blueprintInputLiteralType(row.inputTypes[static_cast<size_t>(pin-row.inputs.begin())]))
                    {
                        const auto name=m_pendingPin;beginInputEdit(m_pending,name,input);
                    }
                }
                else if(!over&&moved)clearWire();
            }
            m_left=left;return;
        }
        if(m_quickMenu)
        {
            if(click)
            {
                const bool get=in(x,y,m_quickMenuX,m_quickMenuY+28,m_quickMenuX+210,m_quickMenuY+58);
                const bool set=in(x,y,m_quickMenuX,m_quickMenuY+58,m_quickMenuX+210,m_quickMenuY+88);
                if(set&&!blueprintArrayElement(m_quickVariable.field.type).empty()){m_status="Use array operations to modify elements.";m_quickMenu=false;m_left=left;return;}
                if(get||set)
                {
                    const auto px=(m_quickX-kLeft-m_x)/m_zoom,py=(m_quickY-kTop-m_y)/m_zoom;
                    if(m_document.widgetGraphAssets()[m_graph].empty()?m_document.addVariableNode(m_graph,m_quickVariable.field.name,m_quickVariable.global,set,px,py,m_status):m_document.addWidgetVariableNode(m_graph,m_quickVariable.field.name,set,px,py,m_status))
                    {m_diagnostic={};clearWire();rebuildPins();m_selection=m_document.graphs[m_graph].nodes.size()-1;m_selectedNodes.clear();m_status=std::string(set?"Set ":"Get ")+m_quickVariable.field.name+" added.";}
                }
                m_quickMenu=false;
            }
            m_left=left;return;
        }
        if(m_quickDrag)
        {
            m_quickX=x;m_quickY=y;
            if(!left)
            {
                m_quickDrag=false;
                if(over)
                {
                    m_quickMenu=true;m_quickMenuX=std::clamp(x,kLeft+4,kRight-214);m_quickMenuY=std::clamp(y,kTop+4,kBottom-92);
                    m_status="Choose Get or Set for "+m_quickVariable.field.name+".";
                }
                else m_status="Drag a variable onto the graph to place it.";
            }
            m_left=left;return;
        }
        if(m_assetBrowser)
        {
            if(m_audioEditor){updateTone(s,x,y,click);m_left=left;return;}
            if(m_assetLibrary){updateVisualLibrary(s,x,y,left,click,pressed);m_left=left;return;}
            if(click&&in(x,y,280,116,380,150)){if(m_sharedMedia){m_status="Switch to Screen media for the audio editor.";m_left=left;return;}m_clipSource.clear();m_audioClip=BlueprintAudioClip{};m_clipEdit=BlueprintClipEdit{};m_audioEditor=true;m_toneEffects=false;refreshTone();m_status="Create a sound effect, then save a native WAV asset.";m_left=left;return;}
            if(click&&in(x,y,384,116,524,150)){m_assetLibrary=true;m_visualInput=0;m_visualText.clear();m_visualFirst=0;m_status="Project-wide reusable actors and widget pages.";m_left=left;return;}
            if(input.wheel()<0&&m_assetFirst+10<m_assetFiles.size())++m_assetFirst;
            if(input.wheel()>0&&m_assetFirst)--m_assetFirst;
            if(click&&(in(x,y,860,116,1000,150)||!in(x,y,260,100,1020,625))){m_assetBrowser=false;m_left=left;return;}
            if(click&&in(x,y,704,116,850,150))
            {
                if(m_sharedMedia)blueprintListSharedAssets(*s.platform,m_document.assetRoot,m_assetFiles,m_status);
                else blueprintListAssets(*s.platform,m_document.assetRoot,assetScreen(),m_assetFiles,m_status);
                m_assetFirst=0;m_left=left;return;
            }
            if(click&&in(x,y,810,155,1000,185))
            {
                const bool next=!m_sharedMedia;
                const bool listed=next?blueprintListSharedAssets(*s.platform,m_document.assetRoot,m_assetFiles,m_status):
                    blueprintListAssets(*s.platform,m_document.assetRoot,assetScreen(),m_assetFiles,m_status);
                if(listed){m_sharedMedia=next;m_assetFirst=0;m_status=next?"Shared media: reference with shared:":"Screen media: reference with asset:";}
                m_left=left;return;
            }
            if(click&&in(x,y,534,116,694,150))launchSceneEditor(s);
            if(click&&in(x,y,280,190,1000,550))
            {
                const auto row=m_assetFirst+static_cast<size_t>((y-190)/36);
                if(m_sharedMedia&&row<m_assetFiles.size())m_status="Reference: shared:"+m_assetFiles[row];
                else if(row<m_assetFiles.size()&&m_assetFiles[row].ends_with(".bptone.json"))
                {
                    BlueprintTone candidate;
                    if(blueprintLoadTonePreset(*s.platform,m_document.assetRoot,assetScreen(),m_assetFiles[row],candidate,m_status))
                    {stopTone(s);m_clipSource.clear();m_audioClip=BlueprintAudioClip{};m_tone=candidate;m_toneRight=false;m_audioEditor=true;m_toneEffects=false;refreshTone();if(!m_toneWav.empty())m_status="Loaded editable audio preset.";}
                }
                else if(row<m_assetFiles.size()&&m_assetFiles[row].ends_with(".bpclip.json"))
                {
                    std::string source;BlueprintAudioClip clip;BlueprintClipEdit edit;BlueprintTone output;
                    if(blueprintLoadClipPreset(*s.platform,m_document.assetRoot,assetScreen(),m_assetFiles[row],source,clip,edit,output,m_status))
                    {
                        stopTone(s);m_clipSource=source;m_audioClip=std::move(clip);m_clipEdit=edit;m_tone=output;
                        m_audioEditor=true;m_toneEffects=false;m_toneRight=false;refreshTone();
                        if(!m_toneWav.empty())m_status="Loaded non-destructive clip preset.";
                    }
                }
                else if(row<m_assetFiles.size()&&blueprintAudioAsset(m_assetFiles[row]))
                {
                    BlueprintAudioClip candidate;
                    if(blueprintLoadAudioClip(*s.platform,m_document.assetRoot,assetScreen(),m_assetFiles[row],candidate,m_status))
                    {
                        stopTone(s);m_audioClip=std::move(candidate);m_clipSource=m_assetFiles[row];m_clipEdit=BlueprintClipEdit{};
                        m_tone=BlueprintTone{};m_tone.channels=m_audioClip.channels;
                        if(m_audioClip.rate==11025||m_audioClip.rate==22050||m_audioClip.rate==44100||m_audioClip.rate==48000)m_tone.rate=m_audioClip.rate;
                        m_audioEditor=true;m_toneEffects=false;refreshTone();if(!m_toneWav.empty())m_status="Clip opened. Save creates a new WAV; original is unchanged.";
                    }
                }
            }
            m_left=left;return;
        }
        if(m_browsing)
        {
            if(!m_projectDelete.empty())
            {
                if(click&&in(x,y,690,398,850,438))
                {
                    if(!managedProjectFile(m_projectDelete)){m_projectDelete.clear();m_projectDeleteBaseline.clear();m_status="Reference projects cannot be deleted.";m_left=left;return;}
                    const std::string path="own/"+m_projectDelete;
                    FileData current;
                    const bool unchanged=s.platform->readFile(path.c_str(),current,MemTag::General)&&
                        current.size==m_projectDeleteBaseline.size()&&(!current.size||std::memcmp(current.data,m_projectDeleteBaseline.data(),current.size)==0);
                    if(!unchanged)m_status="Project changed outside Studio. Nothing was deleted.";
                    else if(path==m_filePath&&m_document.dirty())m_status="Save or close the active project before deleting it.";
                    else
                    {
                        const std::string archive="own/blueprint-deleted-"+std::to_string(static_cast<long long>(std::time(nullptr)))+"-"+m_projectDelete.substr(18)+".bak";
                        if(s.platform->archiveBlueprintProject(path.c_str(),archive.c_str()))
                        {
                            if(path==m_filePath)
                            {
                                resetGraphTabs();m_document.create();m_document.markSaved();m_filePath.clear();m_fileBaseline.clear();
                                m_checkpointRevision=static_cast<size_t>(-1);m_graphBack.clear();m_first=0;selectGraph(0);checkpoint(s,true);
                            }
                            const auto label=projectDisplayName(m_projectDelete);
                            browseFiles(s);m_status="Deleted "+label+". Project backup and media retained.";
                            NX_INFO("Blueprint Studio: project deleted: %s",label.c_str());
                        }
                        else m_status="Could not archive project. Nothing was deleted.";
                    }
                    m_projectDelete.clear();m_projectDeleteBaseline.clear();
                }
                else if(click&&in(x,y,510,398,670,438)){m_projectDelete.clear();m_projectDeleteBaseline.clear();}
                m_left=left;return;
            }
            std::string droppedProject;
            if(s.platform->takeDropped(droppedProject))
            {
                if(blueprintFileName(droppedProject)||blueprintPackageName(droppedProject))openFile(s,droppedProject,false);
                else if(standaloneSourceName(droppedProject))importSource(s,droppedProject);
                else m_status="Drop a Blueprint project, portable ZIP or AngelScript source.";
                if(!m_browsing){m_projectCreate=0;input.setTyping(false);}
                m_left=left;return;
            }
            const char* const templateIds[]={"blank","first-person","third-person","cinematic","flight","rolling-ball","hud-health","bouncing-sphere","redux-tiles","digger","lighting-lab","physics-playground","terrain-lab"};
            const char* const templateNames[]={"","First Person","Third Person","Cinematic Showcase","Flight","Rolling Ball","Segmented Health HUD","Bouncing Sphere","Redux Tiles","Digger","Lighting Lab","Physics Playground","Terrain Lab"};
            if(click&&in(x,y,28,166,250,302))
            {
                if(y<206)m_projectPage=0;else if(y>=214&&y<254)m_projectPage=1;else if(y>=262)m_projectPage=2;else {m_left=left;return;}
                m_referenceExpanded=false;m_referenceSearch=false;
                m_projectCreate=0;m_projectName.clear();m_fileFirst=0;input.setTyping(false);m_status=m_projectPage==0?"Choose a project.":m_projectPage==1?"Choose a template.":"Open an import or recovery archive.";
                m_left=left;return;
            }
            if(click&&in(x,y,28,318,250,360))
            {
                m_referenceExpanded=!m_referenceExpanded;m_projectPage=m_referenceExpanded?3u:0u;
                m_projectCreate=0;m_projectName.clear();m_referenceFirst=0;m_referenceSearch=false;input.setTyping(false);
                m_status=m_referenceExpanded?"Permanent Redux references. Open a private editable copy; originals cannot be deleted.":"Choose a project.";
                NX_INFO("Blueprint Studio: reference folder %s",m_referenceExpanded?"expanded":"collapsed");
                m_left=left;return;
            }
            if(m_projectPage==3)
            {
                if(click&&in(x,y,28,400,250,436))
                {m_referenceSearch=true;input.setTyping(true);m_left=left;return;}
                if(m_referenceSearch)
                {
                    for(u32 i=0;i<input.typedCount();++i)
                    {
                        const auto ch=input.typed(i);
                        if(ch==13){m_referenceSearch=false;input.setTyping(false);break;}
                        if(ch==8&&!m_referenceQuery.empty())m_referenceQuery.pop_back();
                        else if(ch>=32&&ch<127&&m_referenceQuery.size()<96)m_referenceQuery+=static_cast<char>(ch);
                        m_referenceFirst=0;
                    }
                    if(click){m_referenceSearch=false;input.setTyping(false);}
                }
            }
            const auto selectTemplate=[&](unsigned kind)
            {
                m_projectCreate=kind;m_projectName=templateNames[kind-1];
                input.setTyping(true);m_status="Enter a unique project name, then Create.";
            };
            if(m_projectCreate)
            {
                for(u32 i=0;i<input.typedCount();++i)
                {
                    const auto ch=input.typed(i);
                    if(ch==13){createTemplate(s,templateIds[m_projectCreate-1],m_projectName);break;}
                    if(ch==8&&!m_projectName.empty())
                    {
                        size_t end=m_projectName.size()-1;while(end&&(static_cast<unsigned char>(m_projectName[end])&0xc0)==0x80)--end;m_projectName.resize(end);
                    }
                    else if(ch>=32)appendCharacter(m_projectName,ch,64);
                }
                if(!m_browsing){m_left=left;return;}
                if(click&&in(x,y,280,544,965,590)){m_projectName.clear();input.setTyping(true);}
                if(click&&in(x,y,980,544,1235,590)){createTemplate(s,templateIds[m_projectCreate-1],m_projectName);m_left=left;return;}
            }
            if(m_projectPage==1&&click&&in(x,y,280,502,595,537))
            {selectTemplate(12);m_left=left;return;}
            if(m_projectPage==1&&click&&in(x,y,980,502,1235,537))
            {selectTemplate(11);m_left=left;return;}
            if(m_projectPage==1&&click&&in(x,y,610,502,790,537))
            {selectTemplate(10);m_left=left;return;}
            if(m_projectPage==1&&click&&in(x,y,800,502,965,537))
            {selectTemplate(13);m_left=left;return;}
            if(m_projectPage==1&&click&&in(x,y,280,166,1240,508))
            {
                const unsigned column=static_cast<unsigned>((x-280)/320),row=static_cast<unsigned>((y-166)/114);
                const unsigned index=row*3+column;
                if(index<9&&in(x,y,280+320.f*column,166+114.f*row,580+320.f*column,268+114.f*row))selectTemplate(index+1);
            }
            else if(click&&in(x,y,860,116,1000,150))
            {m_browsing=false;m_projectCreate=0;input.setTyping(false);}
            else if(click&&in(x,y,550,116,650,150))
            {m_browsing=false;m_projectCreate=0;input.setTyping(false);saveCurrent(s);}
            else if(click&&in(x,y,660,116,850,150))
            {m_browsing=false;m_projectCreate=0;m_edit.clear();m_focus=5;input.setTyping(true);m_status="Type a new project name to save a copy.";}
            else if(click&&in(x,y,1010,116,1235,150))returnToRedux(s);
            else if(m_projectPage==3&&in(x,y,280,166,1240,598))
            {
                const auto rows=visibleReferences();
                if(input.wheel()<0&&m_referenceFirst+12<rows.size())++m_referenceFirst;
                if(input.wheel()>0&&m_referenceFirst)--m_referenceFirst;
                if(click)
                {
                    const auto row=m_referenceFirst+static_cast<size_t>((y-166)/36);
                    if(row<rows.size()){const auto index=rows[row];if(m_references[index].id=="forest"&&x>=1110)openForestPreview(s);else openReference(s,index);}
                }
            }
            else if(m_projectPage!=1&&in(x,y,280,166,1240,598))
            {
                const auto files=visibleProjectFiles();
                if(m_projectPage==0&&files.empty()&&click&&in(x,y,610,330,910,374)){m_projectPage=1;m_left=left;return;}
                if(input.wheel()<0&&m_fileFirst+12<files.size())++m_fileFirst;
                if(input.wheel()>0&&m_fileFirst)--m_fileFirst;
                if(click)
                {
                    const size_t row=m_fileFirst+static_cast<size_t>((y-166)/36);
                    if(row<files.size())
                    {
                        const auto file=files[row];
                        if(x>=1180&&managedProjectFile(file))
                        {
                            FileData data;
                            if("own/"+file==m_filePath&&m_document.dirty())m_status="Save or close the active project before deleting it.";
                            else if(s.platform->readFile(("own/"+file).c_str(),data,MemTag::General)&&data.size&&data.size<=16*1024*1024)
                            {m_projectDelete=file;m_projectDeleteBaseline.assign(reinterpret_cast<const char*>(data.data),data.size);m_projectCreate=0;input.setTyping(false);}
                            else m_status="Cannot read project for safe deletion.";
                        }
                        else if(projectFolderName(file))importProjectFolder(s,file);
                        else if(standaloneSourceName(file))importSource(s,file);
                        else openFile(s,file,true);
                        if(!m_browsing){m_projectCreate=0;input.setTyping(false);}
                    }
                }
            }
            m_left=left;return;
        }
        if(m_rgbOpen&&(m_focus==15||m_focus==11||m_focus==6)){auto& colour=m_focus==15?m_inspectorColour:m_focus==11?m_commentColour:m_pinColour;const auto before=colour;updateRGB(input,x,y,left,click,colour);if(m_focus==15&&colour!=before)m_inspectorColourChanged=true;if(m_focus==6&&!m_rgbOpen&&m_rgbApplied){blueprintInputComponents("Color",colour?blueprintRGBHex(colour):"FFFFFF",m_inputComponents);m_inputComponents[3]=std::to_string(m_rgbAlpha);}m_left=left;return;}
        if(click&&((m_focus==10&&!in(x,y,150,100,1130,625))||(m_focus==17&&!in(x,y,210,100,1070,620))||(m_focus==15&&!in(x,y,160,68,1140,652))||(m_focus==6&&!in(x,y,340,226,940,m_inputChoices.empty()?450.f:628.f))||(m_focus==5&&!in(x,y,340,240,940,445))||(m_focus==9&&!in(x,y,200,226,1080,466))||(m_focus>=11&&m_focus<=14&&!in(x,y,260,230,1020,450))))
        {m_focus=0;input.setTyping(false);m_left=left;return;}
        if(m_focus==10)
        {
            const auto rows=variableRows();const auto owner=m_document.graphs[m_graph].owner;
            const auto widget=m_document.widgetGraphAssets()[m_graph];
            const bool canGlobal=widget.empty()&&!m_document.moduleForOwner(owner).empty();
            const auto selectedField=std::find_if(rows.begin(),rows.end(),[&](const VariableRow& row){return !row.global&&row.field.name==m_variableOld;});
            auto apply=[&]()
            {
                if(m_variableName.empty()){m_status="Enter a variable name.";return;}
                if(m_variableOld.empty()&&std::any_of(rows.begin(),rows.end(),[&](const VariableRow& r){return r.global==m_variableGlobal&&r.field.name==m_variableName;}))
                {m_status="Name already exists. Select that variable to edit it.";return;}
                const std::string command=std::string(m_variableGlobal?"global ":"field ")+(m_variableOld.empty()||m_variableOld==m_variableName?"":m_variableOld+">")+m_variableName+":"+m_variableType+(m_variableInitialized?"="+m_variableValue:"");
                if(widget.empty()?m_document.editVariableDeclaration(owner,command,m_status):m_document.editWidgetVariable(widget,command.substr(6),m_status))
                {m_variableOld=m_variableName;clearWire();rebuildPins();filterCatalogue();m_diagnostic={};m_status="Variable saved. Undo is available after closing.";}
            };
            if(in(x,y,170,190,620,550))
            {
                if(input.wheel()<0&&m_variableFirst+10<rows.size())++m_variableFirst;
                if(input.wheel()>0&&m_variableFirst)--m_variableFirst;
            }
            for(u32 i=0;i<input.typedCount();++i)
            {
                const auto ch=input.typed(i);
                if(ch==13){apply();break;}
                if(!m_variableInput)continue;
                auto& value=m_variableInput==1?m_variableName:m_variableValue;
                if(ch==8&&!value.empty()){size_t end=value.size()-1;while(end&&(static_cast<unsigned char>(value[end])&0xc0)==0x80)--end;value.resize(end);}
                else if(ch>=32&&(m_variableInput==2||(ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='_'))appendCharacter(value,ch,m_variableInput==1?64u:4096u);
            }
            const auto types=variableTypeChoices();
            if(m_variableTypes&&in(x,y,650,302,1100,302+8*28))
            {
                if(input.wheel()<0&&m_variableTypeFirst+24<types.size())m_variableTypeFirst+=8;
                if(input.wheel()>0&&m_variableTypeFirst>=8)m_variableTypeFirst-=8;
            }
            if(click)
            {
                if(m_variableTypes&&in(x,y,650,302,1100,302+8*28))
                {
                    const size_t i=m_variableTypeFirst+static_cast<size_t>((y-302)/28)+8*static_cast<size_t>((x-650)/150);
                    if(i<types.size()){m_variableType=types[i];if(!blueprintFieldDefaultType(m_variableType)){m_variableInitialized=false;m_variableValue.clear();}}
                    m_variableTypes=false;
                }
                else if(m_variableTypes){m_variableTypes=false;}
                else if(in(x,y,974,116,1110,150)){m_focus=0;input.setTyping(false);m_status="Variables closed.";}
                else if(in(x,y,170,156,370,186)){resetVariableEditor(false);m_status="New instance variable.";}
                else if(in(x,y,380,156,620,186)&&!widget.empty())
                {
                    const auto* asset=m_document.visualAsset(widget);const bool enable=asset&&!asset->independentScript;
                    if(asset&&m_document.setWidgetIndependent(widget,enable,m_status)){rebuildPins();filterCatalogue();m_status=enable?"Independent widget script enabled.":"Legacy screen callback mode enabled.";}
                }
                else if(in(x,y,380,156,620,186)&&canGlobal){resetVariableEditor(true);m_status="New module variable.";}
                else if(in(x,y,170,190,620,550))
                {
                    const auto index=m_variableFirst+static_cast<size_t>((y-190)/36);
                    if(index<rows.size())
                    {
                        const auto& r=rows[index];m_variableOld=m_variableName=r.field.name;m_variableType=r.field.type;m_variableValue=r.field.value;
                        m_variableGlobal=r.global;m_variableInitialized=r.field.initialized;m_variableInput=0;
                        m_status=r.explicitField?"Edit selected declaration.":"Inferred field: Apply creates an explicit declaration.";
                    }
                }
                else if(in(x,y,650,222,1100,258))m_variableInput=1;
                else if(in(x,y,650,266,1100,302)){m_variableTypes=true;m_variableTypeFirst=0;m_variableInput=0;}
                else if(in(x,y,650,322,1100,354)&&blueprintFieldDefaultType(m_variableType)){m_variableInitialized=!m_variableInitialized;m_variableInput=m_variableInitialized?2:0;}
                else if(in(x,y,650,370,1100,406)&&m_variableInitialized)m_variableInput=2;
                else if(in(x,y,650,510,1100,544)&&!m_variableGlobal&&owner.rfind("behaviour:",0)==0&&selectedField!=rows.end()&&selectedField->explicitField&&!selectedField->inheritedExposure)
                {
                    if(m_document.setActorFieldExposed(owner,m_variableOld,!selectedField->field.exposed,m_status))
                    {rebuildPins();filterCatalogue();m_status="Spawn exposure updated.";}
                }
                else if(in(x,y,650,464,860,500))apply();
                else if(in(x,y,870,464,1100,500)&&!m_variableOld.empty())
                {
                    if(widget.empty()?m_document.editVariableDeclaration(owner,std::string(m_variableGlobal?"global -":"field -")+m_variableOld,m_status):m_document.editWidgetVariable(widget,"-"+m_variableOld,m_status))
                    {resetVariableEditor(m_variableGlobal);clearWire();rebuildPins();filterCatalogue();m_diagnostic={};m_status="Declaration removed.";}
                }
            }
            const auto count=variableRows().size();m_variableFirst=std::min(m_variableFirst,count>10?count-10:0);
            m_left=left;return;
        }
        if(m_focus==18){updateJointEditor(input,x,y,click);m_left=left;return;}
        if(m_focus==17)
        {
            if(click&&in(x,y,940,555,1050,595)){m_focus=0;m_curveDrag=-1;m_status="Curve edit cancelled.";}
            else if(input.pressed(Action::Accept)||(click&&in(x,y,810,555,930,595)))
            {
                std::vector<std::string> points;
                for(size_t i=0;i<4;++i){char pair[96];snprintf(pair,sizeof(pair),"%.9g,%.9g",m_curveX[i],m_curveY[i]);points.emplace_back(pair);}
                if(!m_curveChanged||m_document.setCubicPoints(m_graph,m_selection,points,m_status))
                {rebuildPins();m_focus=0;m_curveDrag=-1;m_diagnostic={};m_status="Curve points applied.";NX_INFO("Blueprint Studio: cubic curve points applied");}
            }
            else
            {
                if(click&&in(x,y,240,165,1040,535))
                {
                    float best=225;m_curveDrag=-1;
                    for(int i=0;i<4;++i)
                    {
                        const float dx=x-(640+(m_curveX[i]-m_curveCenterX)*m_curveScale),dy=y-(350+(m_curveY[i]-m_curveCenterY)*m_curveScale);
                        const float distance=dx*dx+dy*dy;if(distance<=best){best=distance;m_curveDrag=i;}
                    }
                }
                if(left&&m_curveDrag>=0)
                {
                    const auto i=m_curveDrag;
                    const float px=m_curveCenterX+(std::clamp(x,250.f,1030.f)-640)/m_curveScale;
                    const float py=m_curveCenterY+(std::clamp(y,175.f,525.f)-350)/m_curveScale;
                    if(px!=m_curveX[i]||py!=m_curveY[i]){m_curveX[i]=px;m_curveY[i]=py;m_curveChanged=true;}
                }
                if(!left)m_curveDrag=-1;
            }
            m_left=left;return;
        }
        if(m_focus==16||m_focus==19)
        {
            const bool literal=m_focus==19;
            const auto apply=[&](){if(!m_inlineDirty)return true;std::string value=m_edit;if(!m_inputComponents.empty()){value.clear();for(size_t i=0;i<m_inputComponents.size();++i){if(i)value+=",";value+=m_inputComponents[i];}}return literal?m_document.setLiteral(m_graph,m_selection,value,m_status):m_document.setInputValue(m_graph,m_selection,m_editPin,value,m_status);};
            if(click)
            {
                if(m_selection<m_rows.size())
                {
                    const auto& row=m_rows[m_selection];const auto pos=nodeLayoutPosition(m_selection);
                    const float nx=kLeft+m_x+pos.x*m_zoom,ny=kTop+m_y+pos.y*m_zoom;
                    if(literal&&row.literalFieldW>12.f&&in(x,y,nx+13*m_zoom,ny+(pinY(0)-9)*m_zoom,nx+(13.f+row.literalFieldW)*m_zoom,ny+(pinY(0)+9)*m_zoom)){selectInlineField(nx+13*m_zoom,row.literalFieldW*m_zoom);m_left=left;return;}
                    if(!literal)for(size_t p=0;p<row.inputs.size();++p)if(row.inputs[p]==m_editPin&&row.fieldW[p]>12.f&&in(x,y,nx+row.fieldX[p]*m_zoom,ny+(pinY(p)-9)*m_zoom,nx+(row.fieldX[p]+row.fieldW[p])*m_zoom,ny+(pinY(p)+9)*m_zoom)){selectInlineField(nx+row.fieldX[p]*m_zoom,row.fieldW[p]*m_zoom);m_left=left;return;}
                }
                if(!apply()){m_left=left;return;}
                m_focus=0;input.setTyping(false);clearWire();rebuildPins();filterCatalogue();m_diagnostic={};m_status="Inline edit applied.";
            }
            else
            {
            auto active=[&]() -> std::string& {return m_inputComponents.empty()?m_edit:m_inputComponents[m_inputComponent];};
            const unsigned arrows=(held(Key::Left)?1u:0u)|(held(Key::Right)?2u:0u)|(control&&held(Key::A)?4u:0u);
            const unsigned fresh=arrows&~m_inlineKeys;m_inlineKeys=arrows;
            const auto previous=[&](const std::string& value){if(m_inlineCaret){--m_inlineCaret;while(m_inlineCaret&&(static_cast<unsigned char>(value[m_inlineCaret])&0xc0)==0x80)--m_inlineCaret;}};
            if(fresh&4u){m_inlineSelectAll=true;m_inlineCaret=active().size();}
            if(fresh&1u){if(m_inlineSelectAll){m_inlineCaret=0;m_inlineSelectAll=false;}else previous(active());}
            if(fresh&2u)m_inlineSelectAll=false;
            if((fresh&2u)&&m_inlineCaret<active().size()){++m_inlineCaret;while(m_inlineCaret<active().size()&&(static_cast<unsigned char>(active()[m_inlineCaret])&0xc0)==0x80)++m_inlineCaret;}
            for(u32 i=0;i<input.typedCount();++i)
            {
                const auto ch=input.typed(i);
                if(ch==13)
                {
                    if(!apply())break;
                    m_focus=0;input.setTyping(false);clearWire();rebuildPins();filterCatalogue();m_diagnostic={};
                    m_status="Inline input applied.";NX_INFO("Blueprint Studio: inline input applied: %s",m_editPin.c_str());break;
                }
                if(ch==9&&!m_inputComponents.empty()){m_inputComponent=(m_inputComponent+1)%m_inputComponents.size();m_inlineCaret=active().size();m_inlineSelectAll=false;continue;}
                auto& value=active();
                if(m_inlineSelectAll&&(ch==8||ch==127||(ch>=32&&!control))){value.clear();m_inlineCaret=0;m_inlineSelectAll=false;m_inlineDirty=true;}
                if(control&&ch!=8)continue;
                if(ch==8&&m_inlineCaret){const auto end=m_inlineCaret;previous(value);value.erase(m_inlineCaret,end-m_inlineCaret);m_inlineDirty=true;}
                else if(ch==127&&m_inlineCaret<value.size()){size_t end=m_inlineCaret+1;while(end<value.size()&&(static_cast<unsigned char>(value[end])&0xc0)==0x80)++end;value.erase(m_inlineCaret,end-m_inlineCaret);m_inlineDirty=true;}
                else if(ch>=32&&ch!=127&&(m_inputComponents.empty()||(ch<128&&std::string("0123456789.eE+-").find(static_cast<char>(ch))!=std::string::npos)))
                {std::string part;appendCharacter(part,ch,4096);if(value.size()+part.size()<=4096){value.insert(m_inlineCaret,part);m_inlineCaret+=part.size();m_inlineDirty=true;}}
            }
            m_left=left;return;
            }
        }
        if(m_focus==15)
        {
            if(click&&in(x,y,650,603,840,640)){removeSelectedNode(input);m_left=left;return;}
            if(click&&in(x,y,760,82,1104,116)){startRGB(m_inspectorColour?blueprintRGBHex(m_inspectorColour):"34577A");m_left=left;return;}
            const auto count=m_inspectorRows.size();m_inspectorFirst=std::min(m_inspectorFirst,count>9?count-9:0);
            if(input.wheel()<0&&m_inspectorFirst+9<count)++m_inspectorFirst;
            if(input.wheel()>0&&m_inspectorFirst)--m_inspectorFirst;
            if(click&&in(x,y,990,603,1120,640)){m_focus=0;input.setTyping(false);m_left=left;return;}
            if(click&&in(x,y,850,603,980,640)){applyNodeEditor(input);m_left=left;return;}
            if(click&&in(x,y,180,156,1100,552))
            {
                const auto row=m_inspectorFirst+static_cast<size_t>((y-156)/44);
                if(row<count&&m_inspectorRows[row].editable){m_inspectorRow=row;m_inspectorReplace=true;}
            }
            for(u32 i=0;i<input.typedCount();++i)
            {
                const auto ch=input.typed(i);
                if(ch==13){applyNodeEditor(input);break;}
                if(ch==9&&count)
                {
                    for(size_t n=0;n<count;++n){m_inspectorRow=m_inspectorRow<count?(m_inspectorRow+1)%count:0;if(m_inspectorRows[m_inspectorRow].editable){m_inspectorReplace=true;if(m_inspectorRow<m_inspectorFirst||m_inspectorRow>=m_inspectorFirst+9)m_inspectorFirst=std::min(m_inspectorRow,count>9?count-9:0);break;}}
                    continue;
                }
                if(m_inspectorRow>=count||!m_inspectorRows[m_inspectorRow].editable)continue;
                auto& value=m_inspectorDraft[m_inspectorRow];
                if(ch==8||ch>=32)
                {
                    if(m_inspectorReplace){value.clear();m_inspectorReplace=false;}
                    if(ch==8&&!value.empty()){size_t end=value.size()-1;while(end&&(static_cast<unsigned char>(value[end])&0xc0)==0x80)--end;value.resize(end);}
                    else if(ch>=32)appendCharacter(value,ch,4096);
                    m_inspectorChanged[m_inspectorRow]=true;
                }
            }
            m_left=left;return;
        }
        if(m_focus==6&&m_inputEnum)
        {
            if(m_inputEnumMenu)
            {
                const size_t visible=std::min<size_t>(5,m_inputChoices.size());
                const float top=309,bottom=top+comboRowHeight*static_cast<float>(visible);
                if(in(x,y,360,top,920,bottom))
                {
                    if(input.wheel()<0&&m_inputChoiceFirst+visible<m_inputChoices.size())++m_inputChoiceFirst;
                    if(input.wheel()>0&&m_inputChoiceFirst)--m_inputChoiceFirst;
                    if(click)
                    {
                        const auto index=m_inputChoiceFirst+static_cast<size_t>((y-top)/comboRowHeight);
                        if(index<m_inputChoices.size()){m_edit=m_inputChoices[index];m_status="Selected value. Enter = Apply.";}
                    }
                }
                if(click)m_inputEnumMenu=false;
                m_left=left;return;
            }
            if(click&&in(x,y,360,285,920,309)){m_inputEnumMenu=true;m_left=left;return;}
        }
        const bool inputApply=m_focus==6&&click&&in(x,y,650,391,780,430);
        if(m_focus==6&&click&&in(x,y,790,391,920,430)){m_focus=0;input.setTyping(false);m_left=left;return;}
        if(m_focus==6&&!m_inputComponents.empty())
        {
            if(m_editType=="Color"&&m_inputComponents.size()==4&&click&&in(x,y,550,391,640,430)){const auto byte=[](const std::string& v){return static_cast<unsigned>(std::round(std::clamp(std::strtof(v.c_str(),nullptr),0.f,1.f)*255.f));};m_pinColour=0x1000000u|(byte(m_inputComponents[0])<<16)|(byte(m_inputComponents[1])<<8)|byte(m_inputComponents[2]);startRGB(blueprintRGBHex(m_pinColour),true,std::strtof(m_inputComponents[3].c_str(),nullptr));m_left=left;return;}
            if(click&&in(x,y,360,285,920,341))
            {m_inputComponent=std::min(m_inputComponents.size()-1,static_cast<size_t>((x-360)/(560.f/static_cast<float>(m_inputComponents.size()))));m_inputReplace=true;}
            for(u32 i=0;i<input.typedCount()+(inputApply?1u:0u);++i)
            {
                const auto ch=i<input.typedCount()?input.typed(i):13u;auto& part=m_inputComponents[m_inputComponent];
                if(ch==9){m_inputComponent=(m_inputComponent+1)%m_inputComponents.size();m_inputReplace=true;}
                else if(ch==8){if(m_inputReplace){part.clear();m_inputReplace=false;}else if(!part.empty())part.pop_back();}
                else if(ch==13)
                {
                    std::string joined;for(const auto& component:m_inputComponents){if(!joined.empty())joined+=",";joined+=component;}
                    // Preserve empty components as invalid rather than collapsing their positions.
                    if(std::any_of(m_inputComponents.begin(),m_inputComponents.end(),[](const std::string& component){return component.empty();})){m_status="Every component requires a finite number.";break;}
                    if(m_document.setInputValue(m_graph,m_selection,m_editPin,joined,m_status)){rebuildPins();m_focus=0;input.setTyping(false);m_diagnostic={};m_status="Input components applied.";}break;
                }
                else if(ch<128&&std::string("0123456789.eE+-").find(static_cast<char>(ch))!=std::string::npos)
                {if(m_inputReplace){part.clear();m_inputReplace=false;}appendCharacter(part,ch,64);}
            }
            if(click&&in(x,y,360,391,540,430)){m_document.clearInputValue(m_graph,m_selection,m_editPin);rebuildPins();m_focus=0;input.setTyping(false);m_status="Input reset to default, or requires a wire.";}
            m_left=left;return;
        }
        if(m_focus==6&&!m_inputEnum&&!m_inputChoices.empty())
        {
            if(in(x,y,360,452,920,620))
            {
                const float scroll=input.wheel();if(scroll<0&&m_inputChoiceFirst+5<m_inputChoices.size())++m_inputChoiceFirst;if(scroll>0&&m_inputChoiceFirst)--m_inputChoiceFirst;
                if(click&&y>=472)
                {
                    const auto index=m_inputChoiceFirst+static_cast<size_t>((y-472)/28);
                    if(index<m_inputChoices.size()){m_edit=m_inputChoices[index];m_status="Selected value. Enter = Apply.";}
                }
            }
        }
        if(m_focus)
        {
            const int focus=m_focus;
            if(focus==11&&click&&in(x,y,820,244,1000,280)){startRGB(m_commentColour?blueprintRGBHex(m_commentColour):"405F6B");m_left=left;return;}
            const bool form=focus==5||focus==9||(focus>=11&&focus<=14);
            const float footerY=focus==9?420.f:focus==5?400.f:400.f;
            const bool applyClick=inputApply||(form&&click&&in(x,y,720,footerY,840,footerY+36));
            if(form&&click&&in(x,y,850,footerY,focus==5?920.f:980.f,footerY+36)){m_focus=0;input.setTyping(false);if(focus==5)restoreSaveOrigin();m_left=left;return;}
            auto& value=focus==1?m_query:m_edit;
            bool changed=false;
            for(u32 i=0;i<input.typedCount()+(applyClick?1u:0u);++i)
            {
                const u32 ch=i<input.typedCount()?input.typed(i):13u;
                if(ch==8&&!value.empty())
                {
                    size_t end=value.size()-1;while(end&&(static_cast<unsigned char>(value[end])&0xc0)==0x80)--end;
                    value.resize(end);changed=true;
                }
                else if(ch>=32&&(focus==1||focus==2||focus==6||focus==10||focus==11||ch<127)&&appendCharacter(value,ch,focus==1?80u:(focus==2||focus==6||focus==10)?4096u:focus==9?1024u:focus==11?256u:64u))changed=true;
                else if(ch==13)
                {
                    if(focus==2){if(!m_document.setLiteral(m_graph,m_selection,m_edit,m_status))break;rebuildPins();}
                    if(focus==3)
                    {
                        if(!m_document.setReference(m_graph,m_selection,m_edit,m_status))break;
                        clearWire();rebuildPins();
                    }
                    if(focus==12)
                    {
                        const auto& g=m_document.graphs[m_graph];const auto caller=std::make_pair(g.owner,g.name);
                        if(!m_document.collapseToFunction(m_graph,m_extractNodes,m_edit,m_status,m_extractCollapsed))break;
                        if(m_graphBack.size()>=32)m_graphBack.erase(m_graphBack.begin());
                        m_graphBack.push_back(caller);selectGraph(m_document.graphs.size()-1);
                    }
                    if(focus==13)
                    {
                        const auto owner=m_document.graphs[m_graph].owner,old=m_document.graphs[m_graph].name;
                        if(!m_document.renameFunction(m_graph,m_edit,m_status))break;
                        for(auto& key:m_graphBack)if(key.first==owner&&key.second==old)key.second=m_edit;
                        for(auto* history:{&m_locationBack,&m_locationForward})for(auto& location:*history)
                            if(location.view.owner==owner&&location.view.name==old)location.view.name=m_edit;
                        for(auto& mark:m_graphBookmarks)if(mark.location.view.owner==owner&&mark.location.view.name==old)mark.location.view.name=m_edit;
                        // Persist renamed graph identities on the next explicit project save.
                        if(m_activeTab==std::make_pair(owner,old))m_activeTab.second=m_edit;
                        for(auto& tab:m_graphTabs)if(tab.owner==owner&&tab.name==old)tab.name=m_edit;
                        selectGraph(m_graph);
                    }
                    if(focus==14)
                    {
                        if(!m_document.duplicateFunction(m_graph,m_edit,m_status))break;
                        selectGraph(m_document.graphs.size()-1);
                    }
                    if(focus==11&&!m_document.editComment(m_graph,m_layoutComment,m_edit,m_commentColour,m_status))break;
                    if(focus==9)
                    {
                        if(!m_document.editFunctionSignature(m_graph,m_edit,m_status))break;
                        clearWire();rebuildPins();
                    }
                    if(focus==5&&!saveNamed(s,m_edit))break;
                    if(focus==6)
                    {
                        if(!m_document.setInputValue(m_graph,m_selection,m_editPin,m_edit,m_status))break;
                        clearWire();rebuildPins();filterCatalogue();
                    }
                    if(focus==8)
                    {
                        const size_t first=m_document.graphs.size();
                        if(!m_document.addBehaviour(m_edit,m_status))break;
                        selectGraph(first);
                    }
                    if(focus==7)
                    {
                        const size_t first=m_document.graphs.size();
                        if(!m_document.addScreen(m_edit,m_status))break;
                        selectGraph(first);
                    }
                    if(focus==4)
                    {
                        const auto widget=m_document.widgetGraphAssets()[m_graph];
                        if(!m_document.addFunction(m_edit,m_status,m_document.graphs[m_graph].owner,widget))break;
                        selectGraph(m_document.graphs.size()-1);
                    }
                    m_focus=0;input.setTyping(false);if(focus==5){const auto saved=m_status;restoreSaveOrigin();m_status=saved;}else{m_status="Ready.";if(focus!=1)m_diagnostic={};}break;
                }
            }
            if(changed&&focus==1)filterCatalogue();
            if(focus==6&&click&&in(x,y,360,391,540,430))
            {
                const bool cleared=m_document.clearInputValue(m_graph,m_selection,m_editPin);m_focus=0;input.setTyping(false);
                clearWire();rebuildPins();filterCatalogue();
                m_status=cleared?"Input reset to its class/API default, or requires a wire.":"Input unchanged; clear dependent spawn pins first.";
            }
            if(click&&m_focus==1&&!in(x,y,kRight+8,kTop+38,kWidth-8,kTop+68)){m_focus=0;input.setTyping(false);}
            else {m_left=left;return;}
        }
        if(!m_drag)
        {
            if((pressed&64u)&&!m_focus&&!m_pinDrag&&!m_pan&&m_pending==static_cast<size_t>(-1)){if(removeSelectedNode(input)&&!m_confirmDelete)saveLayout(s);m_left=left;return;}
            if((pressed&16u)&&!m_focus){m_focus=20;m_findText.clear();m_findFirst=0;input.setTyping(true);m_left=left;return;}
            if((pressed&32u)&&!m_focus){const auto nodes=m_selectedNodes.empty()&&m_selection<m_rows.size()?std::vector<size_t>{m_selection}:m_selectedNodes;if(!nodes.empty()&&m_document.addComment(m_graph,nodes,"Comment",m_status)){m_layoutComment=m_document.graphs[m_graph].comments.size()-1;m_edit="Comment";m_commentColour=0;m_focus=11;input.setTyping(true);}m_left=left;return;}
            if((pressed&8u)&&m_selectedNodes.size()>1){if(m_document.alignNodes(m_graph,m_selectedNodes,true,m_status))m_status="Aligned selected nodes horizontally.";m_left=left;return;}
            if(click&&in(x,y,18,39,245,69)&&!m_actorTabId.empty()&&m_document.visualAsset(m_actorTabId))
            {openActorViewport(m_actorTabId);m_left=left;return;}
            if(click&&in(x,y,300,5,404,33)){m_layoutMenu=true;clearWire();m_left=left;return;}
            if(click&&in(x,y,1134,39,1266,69)){returnToRedux(s);m_left=left;return;}
            if(click&&in(x,y,505,5,560,33)&&m_graph<m_document.graphs.size()&&
                !m_document.widgetGraphAssets()[m_graph].empty())
            {
                const bool enable=!m_document.graphs[m_graph].widgetPrivate;
                if(m_document.setWidgetFunctionPrivate(m_graph,enable,m_status)){rebuildPins();filterCatalogue();m_status=enable?"Widget-private function.":"Public widget function.";}
                m_left=left;return;
            }
            if(click&&in(x,y,410,5,560,33)&&m_graph<m_document.graphs.size()&&m_document.graphs[m_graph].kind=="function")
            {m_edit=m_document.functionSignature(m_graph);m_focus=9;input.setTyping(true);m_status="Signature: struct(x:int), constructor Enemy void(hp:int), method Enemy.hit void(damage:int), or void(value:int).";m_left=left;return;}
            if(click&&in(x,y,410,5,560,33)&&m_graph<m_document.graphs.size()&&m_document.graphs[m_graph].owner.rfind("behaviour:",0)!=0)
            {
                const auto owner=m_document.graphs[m_graph].owner;
                const auto& graphs=m_document.graphs;
                const auto found=std::find_if(graphs.begin(),graphs.end(),[&](const BlueprintDocument::Graph& g){return g.owner==owner&&g.name=="onLevelTouch";});
                const size_t first=found==graphs.end()?graphs.size():static_cast<size_t>(found-graphs.begin());
                if(m_document.addLevelEvents(owner,m_status)){selectGraph(first);m_status="Added native Level trigger and agent events.";}
                else if(first<graphs.size()){selectGraph(first);m_status="Level trigger event. Choose onLevelAgent in the graph list for agent events.";}
                m_left=left;return;
            }
            if(click&&in(x,y,566,5,734,33)){m_edit.clear();m_focus=8;input.setTyping(true);m_status="Type a behaviour name, then Enter.";m_left=left;return;}
            if(click&&in(x,y,740,5,862,33)){browseFiles(s);m_left=left;return;}
            if(click&&in(x,y,868,5,966,33)){m_focus=27;m_left=left;return;}
            if(click&&in(x,y,972,5,1082,33)){browseAssets(s);m_left=left;return;}
            if(click&&in(x,y,1088,5,1174,33))
            {
                if(m_document.toggleWatch(m_graph,m_selection)){m_traceEnabled=true;m_status="Toggled pause-after-node watch. Trace enabled.";}
                else m_status="Select an execution node to watch.";
                m_left=left;return;
            }
            if(click&&in(x,y,1180,5,1268,33))
            {if(m_device.ready()){toggleRemoteTrace();m_left=left;return;}m_traceEnabled=!m_traceEnabled;m_status=m_traceEnabled?"Trace enabled. Ctrl+L live graph; Ctrl+T pauses during play test.":"Trace disabled.";m_left=left;return;}
            if(m_document.graphs.empty()){m_left=left;return;}
            if(click&&in(x,y,504,39,604,69))
            {
                BlueprintLocation location;m_diagnostic={};m_previewOutputs.clear();
                checkpoint(s,true);
                if(!compileBlueprintProject(m_document,m_previewOutputs,m_status,&location)){focusDiagnostic(location);appendOutput("Preview compile",m_status,true,location);}
                else if(validateProject(s,m_previewOutputs))
                {
                    const auto selected=m_document.graphs[m_graph].owner;
                    const auto scope=m_document.moduleForOwner(selected);
                    const auto owner=scope.empty()?m_document.screens().front():scope;
                    if(!m_document.assetRoot.empty()&&!s.platform->fileTime(("own/"+m_document.assetRoot).c_str()))
                        m_status="Project asset folder is missing. Restore it before play testing.";
                    else launchCompiledPreview(s,owner);
                }
                m_left=left;return;
            }
            if(click&&in(x,y,748,39,858,69)){compileOnly(s);m_left=left;return;}
            if(click&&in(x,y,610,39,742,69))compileAndExport(s);
            if(pressed&1u){saveCurrent(s,true);m_left=left;return;}
            if(((pressed&2u)||(click&&in(x,y,864,39,948,69)))&&m_document.undo()){selectGraph(std::min(m_graph,m_document.graphs.size()-1));m_status="Undid graph change.";}
            if(((pressed&4u)||(click&&in(x,y,954,39,1038,69)))&&m_document.redo()){selectGraph(std::min(m_graph,m_document.graphs.size()-1));m_status="Redid graph change.";}
            if(click&&in(x,y,1044,39,1128,69))fitGraph();
        }
        if(!graphLeftHidden()&&click&&in(x,y,0,kNavTop-29,kLeft-83,kNavTop-2)){openFloatingPanel(s,static_cast<unsigned>(StudioPanel::Graphs));m_left=left;return;}
        if(!graphLeftHidden()&&click&&in(x,y,kLeft-82,kNavTop-29,kLeft-4,kNavTop-2)){openSceneBrowser(input);m_left=left;return;}
        if(!graphLeftHidden()&&in(x,y,0,kTop,kLeft,kNavTop-30))
        {
            const auto components=componentNavigation();const size_t count=m_componentRows;
            m_componentNavFirst=std::min(m_componentNavFirst,components.size()>count?components.size()-count:0);
            if(input.wheel()<0&&m_componentNavFirst+count<components.size())++m_componentNavFirst;
            if(input.wheel()>0&&m_componentNavFirst)--m_componentNavFirst;
            if(click&&in(x,y,kLeft-76,kTop+2,kLeft-4,kTop+26)){browseAssets(s);m_assetLibrary=true;m_left=left;return;}
            if(click&&y>=kTop+30){const auto index=m_componentNavFirst+static_cast<size_t>((y-kTop-30)/29);if(index<components.size()&&index<m_componentNavFirst+count){const auto item=components[index];openActorViewport(item.id);if(item.index!=static_cast<size_t>(-1)){m_visualComponent=item.index;m_visualComponentFirst=item.index>2?item.index-2:0;}}m_left=left;return;}
        }
        if(!graphLeftHidden()&&click&&in(x,y,0,kBottom-66,kLeft/3.f,kBottom-36))
        {
            m_variableFirst=0;resetVariableEditor();m_focus=10;input.setTyping(true);m_status="Select a variable or create a new one.";m_left=left;return;
        }
        if(!graphLeftHidden()&&click&&in(x,y,kLeft/3.f,kBottom-66,2*kLeft/3.f,kBottom-36))
        {
            m_edit.clear();m_focus=7;input.setTyping(true);m_status="Type a lowercase screen ID, then Enter.";m_left=left;return;
        }
        if(!graphLeftHidden()&&click&&in(x,y,2*kLeft/3.f,kBottom-66,kLeft,kBottom-36))
        {
            const std::string owner=m_document.graphs[m_graph].owner;
            const bool removed=owner.rfind("behaviour:",0)==0?m_document.removeBehaviour(owner.substr(10),m_status):m_document.removeScreen(owner,m_status);
            if(removed){m_first=0;selectGraph(0);m_status="Removed owner. Undo restores it.";}
            m_left=left;return;
        }
        if(!graphLeftHidden()&&click&&in(x,y,0,kBottom-34,kLeft/3.f,kBottom-4))
        {
            m_edit.clear();m_focus=4;input.setTyping(true);m_status="Type a new function name, then Enter.";m_left=left;return;
        }
        if(!graphLeftHidden()&&click&&in(x,y,kLeft/3.f,kBottom-34,2*kLeft/3.f,kBottom-4))
        {
            if(m_document.removeFunction(m_graph,m_status)){m_first=0;selectGraph(0);m_status="Removed function.";}
            m_left=left;return;
        }
        if(!graphLeftHidden()&&click&&in(x,y,2*kLeft/3.f,kBottom-34,kLeft,kBottom-4))
        {
            if(!preserveBeforeSwitch(s)){}
            else{m_actorTabId.clear();m_actorTabScreen.clear();m_contentFirst=0;m_contentDrag.clear();resetGraphTabs();m_document.create();m_filePath.clear();m_fileBaseline.clear();m_checkpointRevision=static_cast<size_t>(-1);m_graphBack.clear();m_first=0;selectGraph(0);m_status="New Blueprint.";}
            m_left=left;return;
        }
        if(!classDockVisible()&&!graphRightHidden()&&!m_drag&&(m_paletteDragging||in(x,y,kRight,kTop,kWidth,kBottom)))
        {
            const bool back=m_query.empty()&&!m_paletteGroup.empty();
            const size_t visible=kPaletteRows-(back?1u:0u);
            const size_t maxFirst=m_paletteRows.size()>visible?m_paletteRows.size()-visible:0;
            const float listTop=kTop+80+(back?26.f:0.f),listHeight=26.f*static_cast<float>(visible);
            m_paletteFirst=std::min(m_paletteFirst,maxFirst);
            if(!left)m_paletteDragging=false;
            if(y>=listTop&&y<listTop+listHeight)
            {
                const float wheel=input.wheel();
                const auto steps=static_cast<size_t>(std::clamp(std::ceil(std::abs(wheel)*3.f),1.f,static_cast<float>(visible)));
                if(wheel<0)m_paletteFirst=std::min(maxFirst,m_paletteFirst+steps);
                if(wheel>0)m_paletteFirst=m_paletteFirst>steps?m_paletteFirst-steps:0;
            }
            if(maxFirst&&click&&in(x,y,kWidth-20,listTop,kWidth-4,listTop+listHeight))m_paletteDragging=true;
            if(m_paletteDragging&&left)
            {
                const float thumb=std::max(18.f,listHeight*static_cast<float>(visible)/static_cast<float>(m_paletteRows.size()));
                const float fraction=std::clamp((y-listTop-thumb*.5f)/std::max(1.f,listHeight-thumb),0.f,1.f);
                m_paletteFirst=static_cast<size_t>(std::round(fraction*static_cast<float>(maxFirst)));
                m_left=left;return;
            }
            if(back&&click&&in(x,y,kRight+8,kTop+80,kWidth-8,kTop+104))
            {m_paletteGroup.clear();m_query.clear();filterCatalogue();m_left=left;return;}
            if(click&&in(x,y,kRight+8,kTop+38,kWidth-8,kTop+68)){m_focus=1;input.setTyping(true);m_left=left;return;}
            if(click&&in(x,y,kRight+8,listTop,kWidth-(maxFirst?20:8),listTop+listHeight))
            {
                const size_t row=m_paletteFirst+static_cast<size_t>((y-listTop)/26);
                if(row<m_paletteRows.size())
                {
                    if(!m_paletteRows[row].spec){m_paletteGroup=m_paletteRows[row].group;rebuildPaletteRows();m_left=left;return;}
                    float px=(((graphAreaLeft()+graphAreaRight())*0.5f-kLeft)-m_x)/m_zoom,py=((kBottom-kTop)*0.4f-m_y)/m_zoom;
                    const auto& nodes=m_document.graphs[m_graph].nodes;
                    const auto* spec=m_paletteRows[row].spec;
                    const float height=std::max(kNodeHeight,kPinStart+kPinStep*static_cast<float>(std::max(spec->inputs.size(),spec->outputs.size()))+8);
                    for(size_t attempt=0;attempt<=nodes.size();++attempt)
                    {
                        bool overlap=false;
                        float next=py;
                        for(size_t i=0;i<nodes.size();++i)
                        {
                            const auto& n=nodes[i];
                            if(px<n.x+m_rows[i].width+12&&px+640.f+12>n.x&&py<n.y+m_rows[i].height+12&&py+height+12>n.y)
                            {overlap=true;next=std::max(next,n.y+m_rows[i].height+16);}
                        }
                        if(!overlap)break;
                        py=next;
                    }
                    if(m_document.addNode(m_graph,spec->id,px,py,m_status))
                    {
                        m_diagnostic={};clearWire();rebuildPins();m_selection=m_document.graphs[m_graph].nodes.size()-1;m_selectedNodes.clear();
                        if(kTop+m_y+py*m_zoom>kBottom-40)m_y=(kBottom-kTop-height*m_zoom)*0.5f-py*m_zoom;
                        m_status="Added "+spec->title;
                    }
                }
                m_left=left;return;
            }
            if(click&&m_selection<m_document.graphs[m_graph].nodes.size())
            {
                const auto& n=m_document.graphs[m_graph].nodes[m_selection];
                if(n.kind=="camera:sequence"&&in(x,y,kRight+8,kTop+456+kPaletteExtra,kWidth-8,kTop+486+kPaletteExtra)){beginSequenceEditor(input);}
                else if(blueprintPhysicsJoint(n.kind)&&in(x,y,kRight+8,kTop+456+kPaletteExtra,kWidth-8,kTop+486+kPaletteExtra)){beginJointEditor(input);}
                else if(n.kind=="curve:cubic"&&in(x,y,kRight+8,kTop+456+kPaletteExtra,kWidth-8,kTop+486+kPaletteExtra))
                {beginCurveEditor(input);}
                else if(in(x,y,kRight+8,kTop+456+kPaletteExtra,kWidth-8,kTop+486+kPaletteExtra)&&(n.kind.rfind("literal:",0)==0||n.kind.rfind("var:",0)==0||n.kind.rfind("global:",0)==0||n.kind.rfind("capture:",0)==0||blueprintNamedCall(n.kind)||blueprintBehaviourReference(n.kind)||n.kind.rfind("data:",0)==0||n.kind.rfind("typed:",0)==0))
                {m_edit=n.ref;m_focus=n.kind.rfind("literal:",0)==0?2:3;input.setTyping(true);}
                else if(in(x,y,kRight+8,kTop+520+kPaletteExtra,kWidth-8,kTop+552+kPaletteExtra))
                {beginNodeEditor(m_selection,input);}
                else if(in(x,y,kRight+8,kBottom-40,kWidth-8,kBottom-8))removeSelectedNode(input);
            }
            m_left=left;return;
        }
        if(!graphLeftHidden()&&in(x,y,0,kVariableTop,kLeft,kVariableBottom))
        {
            const auto vars=variableRows();
            m_quickVariableFirst=std::min(m_quickVariableFirst,vars.size()>kVariableRows?vars.size()-kVariableRows:0);
            if(input.wheel()<0&&m_quickVariableFirst+kVariableRows<vars.size())++m_quickVariableFirst;
            if(input.wheel()>0&&m_quickVariableFirst)--m_quickVariableFirst;
            if(click)
            {
                const size_t row=m_quickVariableFirst+static_cast<size_t>((y-kVariableTop)/31);
                if(row<vars.size()){m_quickVariable=vars[row];m_quickDrag=true;m_quickX=x;m_quickY=y;clearWire();m_status="Drag "+m_quickVariable.field.name+" into the graph.";}
            }
            m_left=left;return;
        }
        if(!graphLeftHidden()&&click&&in(x,y,kLeft-77,kVariableTop-24,kLeft-4,kVariableTop-2))
        {
            m_graphTree=!m_graphTree;m_navigationFirst=0;
            revealNavigationGraph(m_graph);saveLayout(s);
            m_status=m_graphTree?"Categorized graph navigation. Click a section to collapse or expand.":"Flat graph navigation.";
            NX_INFO("Blueprint Studio: graph navigator %s",m_graphTree?"categorized":"flat");
            m_left=left;return;
        }
        if (!graphLeftHidden() && left && !m_left && in(x,y,0,kNavTop,kLeft,kNavTop+kRows*31))
        {
            const size_t row = static_cast<size_t>((y-kNavTop)/31);
            if(m_graphTree)
            {
                const auto rows=navigationRows();
                m_navigationFirst=std::min(m_navigationFirst,rows.size()>kRows?rows.size()-kRows:0);
                const auto at=m_navigationFirst+row;
                if(at<rows.size())
                {
                    const auto& item=rows[at];
                    if(item.graph<m_document.graphs.size())selectGraph(item.graph);
                    else if(!item.key.empty())
                    {
                        const auto found=std::find(m_navigationCollapsed.begin(),m_navigationCollapsed.end(),item.key);
                        if(found==m_navigationCollapsed.end())m_navigationCollapsed.push_back(item.key);
                        else m_navigationCollapsed.erase(found);
                        const auto count=navigationRows().size();
                        m_navigationFirst=std::min(m_navigationFirst,count>kRows?count-kRows:0);
                    }
                }
            }
            else if (row < kRows) selectGraph(m_first + row);
        }
        if (left && !m_left && over)
        {
            const auto& layout=m_document.graphs[m_graph];
            for(size_t i=0;i<layout.links.size();++i)for(size_t j=0;j<layout.links[i].route.size();++j)
            {
                const auto& p=layout.links[i].route[j];
                if(std::abs(x-(kLeft+m_x+p.x*m_zoom))>8||std::abs(y-(kTop+m_y+p.y*m_zoom))>8)continue;
                if(control)m_document.deleteRoutePoint(m_graph,i,j);
                else {m_layoutDragging=true;m_layoutMoved=false;m_layoutLink=i;m_layoutPoint=j;m_layoutStartX=m_layoutX=x;m_layoutStartY=m_layoutY=y;}
                clearWire();m_left=left;return;
            }
            for(size_t i=layout.comments.size();i>0;--i)
            {
                float cx,cy,cw,ch;if(!commentBounds(i-1,cx,cy,cw,ch)||!in(x,y,cx-5,cy-5,cx+cw+5,cy+ch+5))continue;
                const float grip=std::max(5.f,8.f*m_zoom);unsigned edges=0;
                if(std::abs(x-cx)<grip)edges|=1u;else if(std::abs(x-cx-cw)<grip)edges|=2u;
                if(std::abs(y-cy)<grip)edges|=4u;else if(std::abs(y-cy-ch)<grip)edges|=8u;
                if(!edges&&!in(x,y,cx,cy,cx+cw,cy+26*m_zoom))continue;
                m_commentResize=edges;m_commentX=(cx-kLeft-m_x)/m_zoom;m_commentY=(cy-kTop-m_y)/m_zoom;m_commentW=cw/m_zoom;m_commentH=ch/m_zoom;
                if(control){m_document.deleteComment(m_graph,i-1);m_layoutComment=static_cast<size_t>(-1);m_commentResize=0;}
                else {m_layoutDragging=true;m_layoutMoved=false;m_layoutLink=static_cast<size_t>(-1);m_layoutComment=i-1;m_layoutMembers=commentMembers(i-1);m_layoutStartX=m_layoutX=x;m_layoutStartY=m_layoutY=y;}
                clearWire();m_left=left;return;
            }
            const auto& graph=m_document.graphs[m_graph];const auto& nodes=graph.nodes;
            const auto& rows=m_rows;
            // Pin clicks take precedence over node dragging. Ctrl+click removes a connection.
            for(size_t i=nodes.size();i>0;--i)
            {
                const auto& n=nodes[i-1];const auto& row=rows[i-1];
                const float nx=kLeft+m_x+n.x*m_zoom,ny=kTop+m_y+n.y*m_zoom;
                for(unsigned side=0;side<2;++side)
                {
                    const auto& pins=side?row.outputs:row.inputs;
                    const float px=nx+(side?rows[i-1].width*m_zoom:0);
                    for(size_t p=0;p<pins.size();++p)
                    {
                        if(std::abs(x-px)>std::min(9.f,10.f*m_zoom)||std::abs(y-(ny+pinY(p)*m_zoom))>std::min(9.f,0.45f*kPinStep*m_zoom))continue;
                        m_nodeClickTime=-1;m_selection=i-1;m_selectedNodes.clear();
                        if(held(Key::Alt)||control){m_highlightWire=static_cast<size_t>(-1);if(m_document.disconnect(m_graph,i-1,pins[p],side!=0)){m_diagnostic={};rebuildPins();m_status="Disconnected pin.";}clearWire();}
                        else if(m_pending!=static_cast<size_t>(-1)&&m_pendingOutput!=(side!=0))
                        {
                            const bool ok=m_pendingOutput?m_document.connectCompatible(m_graph,m_pending,m_pendingPin,i-1,pins[p],m_status):m_document.connectCompatible(m_graph,i-1,pins[p],m_pending,m_pendingPin,m_status);
                            if(ok){m_diagnostic={};rebuildPins();clearWire();m_status="Connected pins.";}
                        }
                        else
                        {
                            m_pending=i-1;m_pendingPin=pins[p];m_pendingOutput=side!=0;m_pinDrag=true;
                            m_pinStartX=m_pinX=x;m_pinStartY=m_pinY=y;m_status="Drag to a compatible pin or empty graph space.";
                        }
                        m_left=left;return;
                    }
                }
            }
            if(m_pending!=static_cast<size_t>(-1)&&std::none_of(nodes.begin(),nodes.end(),[&](const BlueprintDocument::Node& n){const auto i=static_cast<size_t>(&n-nodes.data());const float nx=kLeft+m_x+n.x*m_zoom,ny=kTop+m_y+n.y*m_zoom;return in(x,y,nx,ny,nx+rows[i].width*m_zoom,ny+rows[i].height*m_zoom);}))
            {openPinMenu(x,y);if(m_pinMenu)input.setTyping(true);m_left=left;return;}
            // All visible, unconnected literal fields are editable directly.
            if(!control&&!held(Key::Shift)&&m_pending==static_cast<size_t>(-1))
            {
                for(size_t i=nodes.size();i>0;--i)
                {
                    const auto index=i-1;const auto& n=nodes[index];const auto& row=rows[index];
                    const float nx=kLeft+m_x+n.x*m_zoom,ny=kTop+m_y+n.y*m_zoom;
                    if(!in(x,y,nx,ny,nx+row.width*m_zoom,ny+row.height*m_zoom))continue;
                    if(n.kind.rfind("literal:",0)==0&&row.inputs.empty()&&!row.outputs.empty())
                    {
                        const float py=ny+pinY(0)*m_zoom;
                        if(row.literalFieldW>12.f&&in(x,y,nx+13*m_zoom,py-9*m_zoom,nx+(13.f+row.literalFieldW)*m_zoom,py+9*m_zoom))
                        {m_nodeClickTime=-1;m_selection=index;m_selectedNodes={index};m_edit=n.ref;m_editPin="literal";m_editType=row.outputTypes.front();m_inputComponents.clear();blueprintInputComponents(m_editType,m_edit,m_inputComponents);if(m_editType=="bool"){m_document.setLiteral(m_graph,index,m_edit=="true"?"false":"true",m_status);rebuildPins();m_diagnostic={};m_left=left;return;}m_inlineDirty=false;m_inlineKeys=0;selectInlineField(nx+13*m_zoom,row.literalFieldW*m_zoom);m_focus=19;input.setTyping(true);m_left=left;return;}
                    }
                    const auto details=inputDetails(index);
                    for(size_t p=0;p<row.inputs.size();++p)
                    {
                        const float py=ny+pinY(p)*m_zoom;
                        if(row.fieldW[p]<=12.f||!in(x,y,nx+row.fieldX[p]*m_zoom,py-9*m_zoom,nx+(row.fieldX[p]+row.fieldW[p])*m_zoom,py+9*m_zoom))continue;
                        const auto field=std::find_if(details.begin(),details.end(),[&](const InputDetail& d){return d.name==row.inputs[p]&&d.editable;});
                        if(field==details.end())continue;
                        if(beginInputEdit(index,field->name,input))
                        {
                            m_nodeClickTime=-1;m_selectedNodes={index};m_edit=(field->origin=="Required"||field->value=="Event delta time"||field->value=="Native default")?"":field->value;
                            if(m_editType=="bool"){m_document.setInputValue(m_graph,index,m_editPin,m_edit=="true"?"false":"true",m_status);m_focus=0;input.setTyping(false);rebuildPins();m_diagnostic={};m_left=left;return;}
                            m_inlineDirty=false;m_inlineKeys=0;selectInlineField(nx+row.fieldX[p]*m_zoom,row.fieldW[p]*m_zoom);
                            m_focus=16;m_status="Click to place caret; Tab changes component; Enter = Apply; Escape = Cancel.";
                            m_left=left;return;
                        }
                    }
                    break;
                }
            }
            clearWire();
            bool hitNode=false;
            for(size_t i=nodes.size();i>0;--i)
            {
                const auto& n=nodes[i-1];const float nx=kLeft+m_x+n.x*m_zoom,ny=kTop+m_y+n.y*m_zoom;
                if(!in(x,y,nx,ny,nx+rows[i-1].width*m_zoom,ny+rows[i-1].height*m_zoom))continue;
                hitNode=true;const auto found=std::find(m_selectedNodes.begin(),m_selectedNodes.end(),i-1);
                if(control)
                {
                    m_nodeClickTime=-1;
                    if(found==m_selectedNodes.end())m_selectedNodes.push_back(i-1);else m_selectedNodes.erase(found);
                    m_selection=m_selectedNodes.empty()?static_cast<size_t>(-1):m_selectedNodes.back();m_left=left;return;
                }
                const double now=s.platform->seconds();
                if(!held(Key::Shift)&&m_nodeClickTime>=0&&now-m_nodeClickTime<0.35&&m_nodeClickGraph==m_graph&&m_nodeClickIndex==i-1&&std::hypot(x-m_nodeClickX,y-m_nodeClickY)<9)
                {m_selection=i-1;const auto& kind=n.kind;if(kind=="data:method-call"||kind=="data:method-value"||kind=="call:function"||kind=="call:expression"||kind=="call:library"||kind=="call:parent"||kind=="call:event"||kind=="async:start")openSelectedFunction();else if(kind=="camera:sequence")beginSequenceEditor(input);else beginNodeEditor(i-1,input);m_left=left;return;}
                m_nodeClickTime=held(Key::Shift)?-1:now;m_nodeClickGraph=m_graph;m_nodeClickIndex=i-1;m_nodeClickX=x;m_nodeClickY=y;
                if(found==m_selectedNodes.end())m_selectedNodes={i-1};
                m_selection=i-1;m_drag=true;m_dragMoved=false;m_dragX=n.x;m_dragY=n.y;
                m_pressX=x;m_pressY=y;m_grabX=n.x;m_grabY=n.y;break;
            }
            if(!hitNode)
            {
                m_nodeClickTime=-1;
                size_t segment=0;const size_t wire=hitWire(x,y,&segment);
                if(wire<graph.links.size())
                {
                    if(held(Key::Shift)){m_highlightWire=m_highlightWire==wire?static_cast<size_t>(-1):wire;m_left=left;return;}
                    if(control){const auto& link=graph.links[wire];const auto from=nodeLayoutPosition(link.from),to=nodeLayoutPosition(link.to);const float ax=kLeft+m_x+(from.x+rows[link.from].width)*m_zoom,ay=kTop+m_y+(from.y+pinY(m_wirePins[wire].output))*m_zoom,bx=kLeft+m_x+to.x*m_zoom,by=kTop+m_y+(to.y+pinY(m_wirePins[wire].input))*m_zoom;m_moveWireOutput=std::hypot(x-ax,y-ay)<std::hypot(x-bx,y-by);m_moveWire=wire;m_moveWireX=x;m_moveWireY=y;m_left=left;return;}
                    const double now=s.platform->seconds();
                    if(m_lastClickedWire==wire&&m_wireClickTime>=0&&now-m_wireClickTime<0.35&&std::hypot(x-m_wireClickX,y-m_wireClickY)<9)
                    {
                        if(m_document.insertRoutePoint(m_graph,wire,segment,(x-kLeft-m_x)/m_zoom,(y-kTop-m_y)/m_zoom)){m_status="Reroute added. Drag to reposition.";m_layoutDragging=true;m_layoutMoved=false;m_layoutLink=wire;m_layoutPoint=segment;m_layoutStartX=m_layoutX=x;m_layoutStartY=m_layoutY=y;}
                        m_wireClickTime=-1;m_lastClickedWire=static_cast<size_t>(-1);m_left=left;return;
                    }
                    m_wireClickTime=now;m_lastClickedWire=wire;m_wireClickX=x;m_wireClickY=y;m_left=left;return;
                }
                m_highlightWire=m_lastClickedWire=static_cast<size_t>(-1);m_wireClickTime=-1;
                m_marqueeMode=control?2u:held(Key::Shift)?1u:0u;m_marqueeBase=m_selectedNodes;if(!m_marqueeMode){m_selectedNodes.clear();m_selection=static_cast<size_t>(-1);}m_marquee=true;m_marqueeX=m_marqueeEndX=x;m_marqueeY=m_marqueeEndY=y;
                m_left=left;return;
            }
        }
        if(m_drag)
        {
            if(left)
            {
                // Selecting a node must never round or move it. Begin dragging only after a small threshold.
                if(std::abs(x-m_pressX)>3||std::abs(y-m_pressY)>3)m_dragMoved=true;
                if(m_dragMoved)
                {
                    m_nodeClickTime=-1;
                    m_dragX=std::clamp(m_grabX+(x-m_pressX)/m_zoom,-1000000.0f,1000000.0f);
                    m_dragY=std::clamp(m_grabY+(y-m_pressY)/m_zoom,-1000000.0f,1000000.0f);
                    if(held(Key::Shift)){m_dragX=std::round(m_dragX/16.f)*16.f;m_dragY=std::round(m_dragY/16.f)*16.f;}
                }
            }
            else
            {
                if(m_dragMoved&&m_document.moveNodes(m_graph,m_selectedNodes,m_dragX-m_grabX,m_dragY-m_grabY))m_status="Layout changed. Ctrl+S saves your Blueprint.";
                cancelDrag();
            }
            m_pan=false;m_left=left;m_lastX=x;m_lastY=y;
            return;
        }
        // A stationary right click opens the context menu; right-button dragging still pans.
        if(right&&!m_rightDown&&over){m_rightDown=true;m_rightMoved=false;m_rightX=x;m_rightY=y;}
        if(right&&m_rightDown&&(std::abs(x-m_rightX)>5||std::abs(y-m_rightY)>5))m_rightMoved=true;
        if(!right&&m_rightDown)
        {
            m_rightDown=false;
            if(!m_rightMoved&&over)
            {
                clearWire();
                if(control)
                {
                    float best=9.f;size_t bestLink=static_cast<size_t>(-1),bestPoint=0;
                    const auto& links=m_document.graphs[m_graph].links;
                    for(size_t i=0;i<links.size();++i)
                    {
                        std::vector<size_t> segments;const auto points=wireRoute(i,&segments);
                        for(size_t j=1;j<points.size();++j)
                        {
                            const auto& a=points[j-1];const auto& b=points[j];const float dx=b.x-a.x,dy=b.y-a.y,len=dx*dx+dy*dy;
                            if(len==0)continue;
                            const float t=std::clamp(((x-a.x)*dx+(y-a.y)*dy)/len,0.f,1.f);
                            const float distance=std::hypot(x-a.x-t*dx,y-a.y-t*dy);
                            if(distance<best){best=distance;bestLink=i;bestPoint=segments[j-1];}
                        }
                    }
                    if(bestLink!=static_cast<size_t>(-1)&&m_document.insertRoutePoint(m_graph,bestLink,bestPoint,(x-kLeft-m_x)/m_zoom,(y-kTop-m_y)/m_zoom))m_status="Reroute added. Drag it, or Ctrl+click to remove.";
                    else m_status="Ctrl+right-click a wire to add a reroute.";
                }
                else
                {
                    const auto pin=hitPin(x,y);
                    if(pin.node<m_rows.size()){m_pinContext=true;m_pinContextNode=pin.node;m_pinContextName=pin.name;m_pinContextType=pin.type;m_pinContextOutput=pin.output;m_pinContextX=std::clamp(x,0.f,kWidth-260.f);m_pinContextY=std::clamp(y,0.f,kHeight-150.f);m_pan=false;m_left=left;return;}
                    const auto& nodes=m_document.graphs[m_graph].nodes;
                    for(size_t i=nodes.size();i>0;--i){const auto p=nodeLayoutPosition(i-1);const float nx=kLeft+m_x+p.x*m_zoom,ny=kTop+m_y+p.y*m_zoom;if(!in(x,y,nx,ny,nx+m_rows[i-1].width*m_zoom,ny+m_rows[i-1].height*m_zoom))continue;m_selection=i-1;if(std::find(m_selectedNodes.begin(),m_selectedNodes.end(),i-1)==m_selectedNodes.end())m_selectedNodes={i-1};m_nodeContext=true;m_nodeContextX=std::clamp(x,0.f,kWidth-270.f);m_nodeContextY=std::clamp(y,0.f,kHeight-320.f);m_nodeClickTime=-1;break;}
                    if(!m_nodeContext){openPinMenu(x,y);input.setTyping(true);}
                }
                m_pan=false;m_left=left;return;
            }
        }
        if (pan && m_pan && (!right||m_rightMoved||raw.mouseButtons[2])) { m_x += x-m_lastX; m_y += y-m_lastY; }
        m_pan = pan && (over || m_pan);
        m_lastX=x; m_lastY=y; m_left=left;
        const float wheel = input.wheel();
        if (over && wheel != 0)
        {
            const float previous = m_zoom;
            m_zoom = std::clamp(m_zoom * std::pow(1.12f, std::clamp(wheel,-8.0f,8.0f)),0.35f,2.0f);
            m_x = x-kLeft-(x-kLeft-m_x)*m_zoom/previous;
            m_y = y-kTop-(y-kTop-m_y)*m_zoom/previous;
        }
        else if (!graphLeftHidden() && in(x,y,0,kNavTop,kLeft,kNavTop+kRows*31) && wheel != 0)
        {
            if(m_graphTree)
            {
                const auto count=navigationRows().size();
                m_navigationFirst=std::min(m_navigationFirst,count>kRows?count-kRows:0);
                if(wheel<0&&m_navigationFirst+kRows<count)++m_navigationFirst;
                if(wheel>0&&m_navigationFirst)--m_navigationFirst;
            }
            else
            {
                if (wheel < 0 && m_first+kRows < m_document.graphs.size()) ++m_first;
                if (wheel > 0 && m_first) --m_first;
            }
        }
        if (input.repeated(Action::Left)) m_x += 24;
        if (input.repeated(Action::Right)) m_x -= 24;
        if (input.repeated(Action::Up)) m_y += 24;
        if (input.repeated(Action::Down)) m_y -= 24;
        if (!control && !held(Key::Shift) && input.pressed(Action::Alternate)) selectGraph((m_graph+1)%m_document.graphs.size());
    }

    void BlueprintWorkspace::drawEntryText(Canvas& c,const char* value,float x,float y,Color ink,bool focused,const char* placeholder,Align align,float available)
    {
        const bool empty=!value||!*value;
        const char* shown=empty&&placeholder?placeholder:empty?"":value;
        if(focused&&!empty&&available>0&&align==Align::Left)
        {
            while(*shown&&c.measure(*m_font,shown).x>available-4.f)
            {++shown;while((static_cast<unsigned char>(*shown)&0xc0)==0x80)++shown;}
        }
        c.text(*m_font,shown,x,y,empty&&placeholder?muted:ink,align);
        if(focused&&available>0&&align==Align::Left)c.rect(x,y+19,available,1,accent);
        if(!focused||!m_caretVisible)return;
        const float width=c.measure(*m_font,shown).x;
        const float start=align==Align::Center?x-width*0.5f:align==Align::Right?x-width:x;
        const float caret=start+(empty?0.f:width);
        c.rect(caret+1,y+1,2,17,{0.94f,0.95f,1.f,1});
    }
    void BlueprintWorkspace::draw(Canvas& c)
    {
        if (!active()) return;
        resizeWorkspace(c);
        c.design(kWidth,kHeight);
        if(m_forestWorld){drawForestPreview(c);return;}
        if(m_tileActive){drawTileEditor(c);return;}
        if(m_actorEditor){drawActorEditor(c);if(!m_visualInput&&!m_actorCollisionMenu)drawClassDock(c);drawStudioMenu(c);drawClassEdit(c);return;}
        c.rect(0,0,kWidth,kHeight,studioCanvas);
        c.gradient(0,0,kWidth,kTop,studioChrome,studioPanel);
        c.rect(0,34,kWidth,1,studioBorder);
        if(m_focus==8)
        {
            c.text(*m_font,"New behaviour:",400,9,accent);
            c.roundRect(566,5,300,28,3,studioRaised);
            c.clip(570,5,292,28);drawEntryText(c,m_edit.c_str(),574,9,text,true,"Type name...");c.noClip();
        }
        const auto widgetOwner=m_graph<m_document.graphs.size()?m_document.widgetGraphAssets()[m_graph]:std::string{};
        const auto* widgetPage=widgetOwner.empty()?nullptr:m_document.visualAsset(widgetOwner);
        const std::string titleText=(widgetPage?"Widget / "+widgetPage->title:(m_document.name.empty()?"No document open":m_document.name))+(m_document.dirty()?" *":"");
        if(!m_actorTabId.empty()&&m_document.visualAsset(m_actorTabId))
        {studioButton(c,12,39,233,30,studioRaised);c.text(*m_font,"Actor viewport",128,44,text,Align::Center);}
        else {c.clip(12,38,232,34);c.text(*m_font,shorten(titleText,29).c_str(),18,43,accent);c.noClip();}
        drawWorkspaceModes(c);
        const auto button=[&](float x,float width,const char* label,bool enabled){
            const bool play=x==504;const Color ink=enabled?(play?Color{0.45f,0.90f,0.59f,1}:text):Color{0.42f,0.44f,0.47f,1};
            const bool hover=enabled&&!modalOpen()&&in(m_studioPointerX,m_studioPointerY,x,39,x+width,69);
            const Color fill=enabled?(play?Color{0.085f,0.25f,0.16f,1}:studioRaised):studioChrome;
            studioButton(c,x,39,width,30,hover?studioShade(fill,1.28f):fill,hover?accent:enabled&&play?Color{0.19f,0.65f,0.39f,1}:studioBorder);
            const float a=x+12,b=54;
            if(play){c.line(a-3,b-6,a+6,b,2,ink);c.line(a+6,b,a-3,b+6,2,ink);c.line(a-3,b+6,a-3,b-6,2,ink);}
            else if(x==748){c.rect(a-5,b-6,12,12,ink);c.rect(a-2,b-5,7,4,studioRaised);c.rect(a-2,b+1,6,4,studioRaised);}
            else if(x==864||x==954||x==1134)
            {
                const float dir=x==954?1.f:-1.f;
                c.line(a-dir*5,b,a+dir*5,b,2,ink);c.line(a+dir*5,b,a,b-5,2,ink);c.line(a+dir*5,b,a,b+5,2,ink);
            }
            else if(x==1044){c.roundLine(a-5,b-5,11,11,1,1,ink);c.rect(a-1,b-1,3,3,ink);}
            else {c.line(a,b+4,a,b-6,2,ink);c.line(a,b-6,a-4,b-2,2,ink);c.line(a,b-6,a+4,b-2,2,ink);c.line(a-5,b+6,a+5,b+6,2,ink);}
            c.clip(x+22,39,width-25,30);c.text(*m_font,label,x+width*0.5f+9,44,enabled?text:muted,Align::Center);c.noClip();
        };
        drawWorkspaceAction(c,504,100,"Play test",true,!m_document.graphs.empty());
        button(610,132,"Export project",!m_document.graphs.empty());
        const bool compileCurrent=m_compileRevision==m_document.revision();
        const char* compileLabel=compileCurrent?(m_compileSucceeded?"Compiled":"Error (1)"):"Compile *";
        studioButton(c,748,39,110,30,studioRaised,compileCurrent?(m_compileSucceeded?Color{0.2f,0.65f,0.39f,1}:Color{0.85f,0.32f,0.35f,1}):studioBorder);
        c.text(*m_font,compileLabel,803,44,compileCurrent?(m_compileSucceeded?Color{0.45f,0.90f,0.59f,1}:Color{0.95f,0.45f,0.48f,1}):text,Align::Center);
        button(864,84,"Undo",m_document.canUndo());
        button(954,84,"Redo",m_document.canRedo());button(1044,84,"Fit",!m_document.graphs.empty());button(1134,132,"Return",true);
        if(kWidth>1500)
        {
            studioButton(c,1400,39,100,30,studioRaised);c.text(*m_font,"Panels",1450,45,text,Align::Center);
            const auto label=std::to_string(static_cast<int>(std::round(m_zoom*100)))+"% zoom";
            c.text(*m_font,label.c_str(),1286,46,muted);
            if(!m_document.graphs.empty()&&m_graph<m_document.graphs.size())
            {
                const auto& g=m_document.graphs[m_graph];
                const auto stats=std::to_string(g.nodes.size())+" nodes / "+std::to_string(g.links.size())+" links";
                c.text(*m_font,stats.c_str(),kWidth-16,46,muted,Align::Right);
            }
        }
        if(!graphLeftHidden()){c.rect(0,kTop,kLeft,kBottom-kTop,studioPanel);c.rect(kLeft-2,kTop,4,kBottom-kTop,studioBorder);}
        if(!graphRightHidden()){c.rect(kRight,kTop,kWidth-kRight,kBottom-kTop,studioPanel);c.rect(kRight-2,kTop,4,kBottom-kTop,studioBorder);}
        c.clip(graphAreaLeft(),graphAreaTop(),graphAreaRight()-graphAreaLeft(),std::max(1.f,tabTop()-graphAreaTop()));
        const float step=32*m_zoom,areaLeft=graphAreaLeft(),areaRight=graphAreaRight();
        c.rect(areaLeft,graphAreaTop(),areaRight-areaLeft,std::max(1.f,tabTop()-graphAreaTop()),studioCanvas);
        const auto grid=[&](float spacing,Color ink)
        {
            for(float gx=areaLeft+std::fmod(kLeft+m_x-areaLeft,spacing);gx<areaRight;gx+=spacing)
                c.line(gx,kTop,gx,kBottom,1,ink);
            for(float gy=kTop+std::fmod(m_y,spacing);gy<kBottom;gy+=spacing)
                c.line(areaLeft,gy,areaRight,gy,1,ink);
        };
        if(step>=10)grid(step,appearanceTheme?studioPanel:Color{0.085f,0.115f,0.16f,1});
        grid(step*4,appearanceTheme?studioRaised:Color{0.13f,0.17f,0.23f,1});
        if (m_document.graphs.empty())
        {
            c.text(*m_font,"Drop a Blueprint JSON or supported .as source file",630,330,text,Align::Center);
            c.text(*m_font,"The original file is never modified.",630,360,muted,Align::Center);
        }
        else
        {
            const auto& graph=m_document.graphs[m_graph];
            const auto& rows=m_rows;
            std::vector<bool> related;
            if(m_hideUnrelated&&!m_playing&&!m_device.tracing()&&!m_device.paused()&&!m_pinDrag&&!m_quickDrag&&!m_marquee&&m_moveWire==static_cast<size_t>(-1))
            {
                auto seeds=m_selectedNodes;
                if(m_selection<graph.nodes.size())seeds.push_back(m_selection);
                if(std::any_of(seeds.begin(),seeds.end(),[&](size_t i){return i<graph.nodes.size();}))
                    related=blueprintRelatedNodes(graph,seeds);
            }
            const auto dimmed=[&](size_t i)
            {
                return i<related.size()&&!related[i]&&!graph.nodes[i].watch&&
                    !(m_diagnostic.graph==m_graph&&m_diagnostic.node==i)&&i!=m_pending;
            };
            const auto nodeX=[&](size_t i){return nodeLayoutPosition(i).x;};
            const auto nodeY=[&](size_t i){return nodeLayoutPosition(i).y;};
#if !defined(_WIN32)
            // Opt-in X11 regression diagnostics: actual draw coordinates, not a simulated UI.
            if(std::getenv("NX_BLUEPRINT_TEST_GEOMETRY"))
            {
                std::string geometry;
                for(size_t i=0;i<graph.nodes.size();++i)
                {
                    geometry+=" "+std::to_string(i)+":"+std::to_string(kLeft+m_x+nodeX(i)*m_zoom)+","+
                        std::to_string(kTop+m_y+nodeY(i)*m_zoom)+","+std::to_string(rows[i].width*m_zoom)+","+std::to_string(m_zoom);
                }
                const auto trace=std::to_string(m_graph)+geometry;
                if(trace!=m_testGraphGeometry){m_testGraphGeometry=trace;NX_INFO("BP_GEOMETRY %s",trace.c_str());}
            }
#endif
            for(size_t i=0;i<graph.comments.size();++i)
            {
                float cx,cy,cw,ch;if(!commentBounds(i,cx,cy,cw,ch))continue;
                if(cx+cw<areaLeft||cx>areaRight||cy+ch<kTop||cy>kBottom)continue;
                const Color ink=rgbColour(graph.comments[i].colour,{0.25f,0.37f,0.42f,1});
                c.rect(cx,cy,cw,ch,{ink.r,ink.g,ink.b,0.25f});c.roundLine(cx,cy,cw,ch,5,1.5f,ink);
                c.rect(cx,cy,cw,26*m_zoom,ink);const float grip=std::max(5.f,8.f*m_zoom);c.rect(cx+cw-grip,cy+ch-grip,grip,grip,ink);c.rect(cx,cy+ch-grip,grip,grip,ink);c.push();c.clip(cx+4,cy,cw-8,26*m_zoom);c.text(*m_font,graph.comments[i].title.c_str(),cx+8,cy+4,text);c.pop();
            }
            for(size_t wire=0;wire<graph.links.size();++wire)
            {
                const auto& l=graph.links[wire];const auto& pins=m_wirePins[wire];const auto points=wireRoute(wire);
                Color color=pinColor(rows[l.from].outputTypes[pins.output]);
                if(m_highlightWire<graph.links.size()&&wire!=m_highlightWire)color.a*=0.18f;
                if(wire==m_moveWire)color.a*=0.20f;
                if(wire!=m_highlightWire&&(dimmed(l.from)||dimmed(l.to)))color.a*=0.28f;
                float pulse=0;
                if(liveTraceView()&&rows[l.from].outputTypes[pins.output]=="exec")for(size_t i=1;i<m_traceHits.size();++i){const auto& a=m_traceHits[i-1];const auto& b=m_traceHits[i];if(a.run==b.run&&a.location.graph==m_graph&&b.location.graph==m_graph&&a.location.node==l.from&&b.location.node==l.to)pulse=std::max(pulse,static_cast<float>(std::clamp(1.0-(m_liveTraceClock-b.time)/0.8,0.0,1.0)));}
                if(pulse>0)color={color.r+(1-color.r)*pulse,color.g+(0.72f-color.g)*pulse,color.b+(0.22f-color.b)*pulse,1};
                if(tracePaused()&&rows[l.from].outputTypes[pins.output]=="exec")
                    for(size_t i=1;i<m_traceHits.size()&&i<=m_traceSelected;++i)
                    {
                        const auto& a=m_traceHits[i-1];const auto& b=m_traceHits[i];
                        if((!m_traceRunFiltered||b.run==m_traceRunFilter)&&(!m_traceActorEntity||(a.epoch==m_traceActorEpoch&&a.entity==m_traceActorEntity&&b.epoch==m_traceActorEpoch&&b.entity==m_traceActorEntity))&&a.run==b.run&&a.location.graph==m_graph&&b.location.graph==m_graph&&a.location.node==l.from&&b.location.node==l.to){color={1.f,0.72f,0.22f,1.f};break;}
                    }
                for(size_t j=1;j<points.size();++j)
                {
                    const auto& a=points[j-1];const auto& b=points[j];
                    if(std::max(a.x,b.x)<areaLeft||std::min(a.x,b.x)>areaRight||std::max(a.y,b.y)<kTop||std::min(a.y,b.y)>kBottom)continue;
                    const bool exec=rows[l.from].outputTypes[pins.output]=="exec";
                    const float thickness=(wire==m_highlightWire?3.5f:(exec?2.5f:2.f)+2*pulse)*static_cast<float>(appearanceWireWidth);
                    if(m_zoom>=0.55f&&(wire==m_highlightWire||pulse>0||graph.links.size()<=128))
                        c.line(a.x,a.y,b.x,b.y,thickness+4,{color.r,color.g,color.b,color.a*0.16f});
                    c.line(a.x,a.y,b.x,b.y,thickness,color);
                }
                if(points.size()>1){const auto& a=points[points.size()/2-1];const auto& b=points[points.size()/2];const float dx=b.x-a.x,dy=b.y-a.y,len=std::hypot(dx,dy);if(len>1){const float xx=(a.x+b.x)*.5f,yy=(a.y+b.y)*.5f,ux=dx/len,uy=dy/len;c.line(xx,yy,xx-6*ux+4*uy,yy-6*uy-4*ux,1.8f,color);c.line(xx,yy,xx-6*ux-4*uy,yy-6*uy+4*ux,1.8f,color);}}
                for(size_t j=0;j<l.route.size();++j){const auto p=routeLayoutPosition(wire,j);c.circle(kLeft+m_x+p.x*m_zoom,kTop+m_y+p.y*m_zoom,6,color);}
            }
            if(m_moveWire<graph.links.size()){const auto points=wireRoute(m_moveWire);if(!points.empty()){const auto& fixed=m_moveWireOutput?points.back():points.front();c.line(fixed.x,fixed.y,m_moveWireX,m_moveWireY,2,accent);}}
            if(m_pending<graph.nodes.size())
            {
                const auto n=nodeLayoutPosition(m_pending);const auto& pins=m_pendingOutput?rows[m_pending].outputs:rows[m_pending].inputs;
                const auto pin=std::find(pins.begin(),pins.end(),m_pendingPin);
                if(pin!=pins.end())
                {
                    const float px=kLeft+m_x+(n.x+(m_pendingOutput?rows[m_pending].width:0))*m_zoom,py=kTop+m_y+(n.y+pinY(static_cast<size_t>(pin-pins.begin())))*m_zoom;
                    c.ring(px,py,9,2,accent);
                    if(m_pinDrag||m_pinMenu)
                    {
                        const auto ink=pinColor((m_pendingOutput?rows[m_pending].outputTypes:rows[m_pending].inputTypes)[static_cast<size_t>(pin-pins.begin())]);
                        const std::vector<BlueprintDocument::Point> anchors=m_pendingOutput?std::vector<BlueprintDocument::Point>{{px,py},{m_pinX,m_pinY}}:std::vector<BlueprintDocument::Point>{{m_pinX,m_pinY},{px,py}};
                        const auto path=blueprintGraphWire(anchors,m_wireStyle,m_zoom,std::min(py,m_pinY),std::max(py,m_pinY),nullptr);
                        for(size_t j=1;j<path.size();++j)c.line(path[j-1].x,path[j-1].y,path[j].x,path[j].y,2.f*static_cast<float>(appearanceWireWidth),ink);
                    }
                }
            }
            std::vector<std::vector<bool>> wiredInputs(rows.size()),wiredOutputs(rows.size());
            for(size_t i=0;i<rows.size();++i){wiredInputs[i].resize(rows[i].inputs.size(),false);wiredOutputs[i].resize(rows[i].outputs.size(),false);}
            for(size_t i=0;i<graph.links.size()&&i<m_wirePins.size();++i)
            {
                const auto to=graph.links[i].to;const auto pin=m_wirePins[i].input;
                if(to<wiredInputs.size()&&pin<wiredInputs[to].size())wiredInputs[to][pin]=true;
                const auto from=graph.links[i].from;const auto output=m_wirePins[i].output;
                if(from<wiredOutputs.size()&&output<wiredOutputs[from].size())wiredOutputs[from][output]=true;
            }
            for(size_t i=0;i<graph.nodes.size();++i)
            {
                const auto& n=graph.nodes[i];
                const float x=kLeft+m_x+nodeX(i)*m_zoom,y=kTop+m_y+nodeY(i)*m_zoom,w=rows[i].width*m_zoom,h=rows[i].height*m_zoom;
                if(x+w<areaLeft||x>areaRight||y+h<kTop||y>kBottom) continue;
                const auto* spec=blueprintSpec(n.kind);
                const bool event=n.kind=="entry"||n.kind.rfind("event:",0)==0;
                const bool pure=spec&&spec->pure;
                const Color header=rgbColour(n.colour,studioCategory(n.kind,spec));
                const float radius=std::max(3.f,7*m_zoom);
                c.roundRect(x+3*m_zoom,y+4*m_zoom,w,h,radius,{0,0,0,0.35f});
                c.roundRect(x,y,w,h,radius,studioNodeBody);
                const float headerHeight=std::max(11.f,24*m_zoom);
                c.roundRect(x,y,w,headerHeight,radius,studioShade(header,0.65f));
                c.gradient(x+radius,y+1,std::max(1.f,w-2*radius),std::max(1.f,headerHeight-2),studioShade(header,0.95f),studioShade(header,0.54f));
                c.rect(x+3*m_zoom,y+headerHeight-1,std::max(1.f,w-6*m_zoom),1,studioShade(header,0.8f));
                c.roundLine(x,y,w,h,radius,1.3f,header);
                const Color headerInk=appearanceTheme?studioAppearance::readable(studioShade(header,0.75f)):text;
                const float ix=x+10*m_zoom,iy=y+12*m_zoom;
                if(event){c.line(ix-4*m_zoom,iy,ix+4*m_zoom,iy,1.5f*m_zoom,headerInk);c.line(ix,iy-4*m_zoom,ix,iy+4*m_zoom,1.5f*m_zoom,headerInk);}
                else if(pure)c.circle(ix,iy,3*m_zoom,headerInk);
                else {c.line(ix-3*m_zoom,iy-4*m_zoom,ix+3*m_zoom,iy,1.5f*m_zoom,headerInk);c.line(ix+3*m_zoom,iy,ix-3*m_zoom,iy+4*m_zoom,1.5f*m_zoom,headerInk);}
                if(n.watch)c.circle(x+w-12*m_zoom,y+12*m_zoom,5*m_zoom,{1,0.72f,0.22f,1});
                if(liveTraceView()){float pulse=0;for(const auto& hit:m_traceHits)if(hit.location.graph==m_graph&&hit.location.node==i)pulse=std::max(pulse,static_cast<float>(std::clamp(1.0-(m_liveTraceClock-hit.time)/0.8,0.0,1.0)));if(pulse>0)c.roundLine(x,y,w,h,5,2+pulse,{1,0.72f,0.22f,pulse});}
                if(m_device.tracing())
                {
                    float recent=0;for(const auto& hit:m_remoteGraphHits)if(m_remoteActorFilter.matches(hit.epoch,hit.entity)&&hit.location.graph==m_graph&&hit.location.node==i)recent=std::max(recent,static_cast<float>(std::clamp(1.0-(m_remoteNow-hit.time)/0.8,0.0,1.0)));
                    if(recent>0)c.roundLine(x,y,w,h,5,2+recent,{0.20f,0.85f,0.78f,recent});
                }
                if(m_device.paused()&&m_remotePaused.graph==m_graph&&m_remotePaused.node==i)c.roundLine(x,y,w,h,5,3,{0.20f,0.85f,0.78f,1});
                else if(tracePaused()&&m_traceLocation.graph==m_graph&&m_traceLocation.node==i)c.roundLine(x,y,w,h,5,3,{1,0.72f,0.22f,1});
                else if(m_diagnostic.graph==m_graph&&m_diagnostic.node==i)c.roundLine(x,y,w,h,5,3,{0.98f,0.35f,0.38f,1});
                else if(i==m_selection||std::find(m_selectedNodes.begin(),m_selectedNodes.end(),i)!=m_selectedNodes.end())c.roundLine(x,y,w,h,5,2,accent);
                // Draw only the visible rows of tall nodes.
                const size_t first=static_cast<size_t>(std::max(0.0f,std::floor(((kTop-y)/m_zoom-kPinStart)/kPinStep)-1));
                const size_t last=static_cast<size_t>(std::max(0.0f,std::ceil(((kBottom-y)/m_zoom-kPinStart)/kPinStep)+2));
                const auto drawPin=[&](float px,float py,const std::string& type,bool connected)
                {
                    const Color ink=pinColor(type);const float r=5*m_zoom;
                    if(type=="exec")
                    {
                        if(connected)c.triangle({px-r,py-r},{px+r,py},{px-r,py+r},ink,ink,ink);
                        c.line(px-r,py-r,px+r,py,1.7f*m_zoom,ink);c.line(px+r,py,px-r,py+r,1.7f*m_zoom,ink);
                        c.line(px-r,py+r,px-r,py-r,1.7f*m_zoom,ink);
                    }
                    else
                    {
                        const unsigned group=pinGroup(type);
                        if((appearanceShapes||appearanceVision)&&group==0)c.rect(px-r,py-r,2*r,2*r,ink);
                        else if((appearanceShapes||appearanceVision)&&group==3)
                        {
                            c.triangle({px,py-r},{px+r,py},{px,py+r},ink,ink,ink);
                            c.triangle({px,py-r},{px,py+r},{px-r,py},ink,ink,ink);
                        }
                        else if((appearanceShapes||appearanceVision)&&group==4)c.triangle({px,py-r},{px+r,py+r},{px-r,py+r},ink,ink,ink);
                        else c.circle(px,py,r,ink);
                        if(!connected)c.circle(px,py,2.7f*m_zoom,studioNodeBody);
                        if((appearanceShapes||appearanceVision)&&group==1)c.line(px-r,py,px+r,py,1.2f*m_zoom,studioNodeBody);
                    }
                };
                for(size_t p=first;p<std::min(last,rows[i].inputs.size());++p)
                    drawPin(x,y+pinY(p)*m_zoom,rows[i].inputTypes[p],wiredInputs[i][p]);
                for(size_t p=first;p<std::min(last,rows[i].outputs.size());++p)
                    drawPin(x+w,y+pinY(p)*m_zoom,rows[i].outputTypes[p],wiredOutputs[i][p]);
                const auto graphText=[&](const std::string& label,float tx,float ty,float width,float height,float scale,Color ink,Align align=Align::Left)
                {
                    if(width<=0||height<=0)return;
                    c.push();c.clip(tx,ty,width,height);
                    c.translate(align==Align::Right?tx+width:tx,ty+(height-c.measure(*m_font,label.c_str()).y*scale)*0.5f);
                    c.scale(scale,scale);c.text(*m_font,label.c_str(),0,0,ink,align);c.pop();
                };
                const auto drawInline=[&](const std::string& type,const std::string& value,float fx,float py,float fw,bool editing)
                {
                    const auto labels=blueprintInputComponentLabels(type);
                    std::vector<std::string> parts;
                    if(editing&&!m_inputComponents.empty())parts=m_inputComponents;
                    else if(!labels.empty()&&!blueprintInputComponents(type,value,parts)){parts.assign(labels.size(),"0");if(type=="Color"||type=="Quat")parts[3]="1";}
                    const auto field=[&](float bx,float bw,const std::string& label,const std::string& part,bool active)
                    {
                        c.roundRect(bx,py-9*m_zoom,bw,18*m_zoom,3,active?Color{0.23f,0.37f,0.49f,1}:studioField);
                        const float inset=(label.empty()?4.f:17.f)*m_zoom;
                        if(!label.empty()){const Color axis=label=="X"||label=="R"?Color{0.95f,0.45f,0.45f,1}:label=="Y"||label=="G"?Color{0.44f,0.85f,0.47f,1}:label=="Z"||label=="B"?Color{0.42f,0.68f,1.f,1}:muted;graphText(label,bx+3*m_zoom,py-9*m_zoom,13*m_zoom,18*m_zoom,m_zoom,axis);}
                        if(active&&m_inlineSelectAll)c.rect(bx+inset,py-8*m_zoom,std::max(0.f,bw-inset-2*m_zoom),16*m_zoom,{0.18f,0.43f,0.70f,1});
                        graphText(part.empty()&&!active?"Edit":part,bx+inset,py-9*m_zoom,bw-inset-3*m_zoom,18*m_zoom,m_zoom,text);
                        if(active&&m_caretVisible){const float at=bx+inset+c.measure(*m_font,part.substr(0,m_inlineCaret).c_str()).x*m_zoom;if(at<bx+bw-2*m_zoom)c.rect(at,py-7*m_zoom,std::max(1.f,m_zoom),14*m_zoom,accent);}
                    };
                    if(type=="bool"){const float side=14*m_zoom;c.roundRect(fx,py-side*.5f,side,side,2,studioField);if(value=="true")c.rect(fx+3*m_zoom,py-side*.5f+3*m_zoom,side-6*m_zoom,side-6*m_zoom,accent);graphText(value=="true"?"True":"False",fx+side+4*m_zoom,py-9*m_zoom,fw-side-4*m_zoom,18*m_zoom,m_zoom,text);}
                    else if(!parts.empty()&&parts.size()==labels.size()){const float cell=fw/static_cast<float>(parts.size());for(size_t k=0;k<parts.size();++k)field(fx+cell*static_cast<float>(k),cell-2*m_zoom,labels[k],parts[k],editing&&k==m_inputComponent);}
                    else field(fx,fw,"",value,editing);
                };
                const float titleScale=std::max(0.5f,m_zoom);
                const float titleInset=std::max(12.f,20*m_zoom),titleRight=n.watch?std::max(9.f,20*m_zoom):4.f*m_zoom;
                graphText(rows[i].title,x+titleInset,y,w-titleInset-titleRight,headerHeight,titleScale,headerInk);
                if(!n.comment.empty()){const float cy=y+h-24*m_zoom;c.rect(x+4*m_zoom,cy,w-8*m_zoom,20*m_zoom,{0.28f,0.24f,0.13f,1});graphText(n.comment,x+9*m_zoom,cy,w-18*m_zoom,20*m_zoom,m_zoom,text);}
                {
                    // Field geometry is visible at every zoom, independent of selection.
                    const float pad=13*m_zoom;
                    if(first==0&&n.kind.rfind("literal:",0)==0&&rows[i].inputs.empty()&&!rows[i].outputs.empty())
                    {
                        const float fx=x+pad,py=y+pinY(0)*m_zoom,fw=rows[i].literalFieldW*m_zoom;
                        const bool editing=m_focus==19&&m_selection==i;
                        if(fw>12*m_zoom)drawInline(rows[i].outputTypes.front(),editing?m_edit:n.ref,fx,py,fw,editing);
                    }
                    for(size_t p=first;p<std::min(last,rows[i].inputs.size());++p)
                    {
                        const auto& pin=rows[i].inputs[p];const bool wired=wiredInputs[i][p];
                        const float py=y+pinY(p)*m_zoom;
                        const float right=p<rows[i].outputs.size()?(c.measure(*m_font,rows[i].outputs[p].c_str()).x+25)*m_zoom:0;
                        if(!wired&&rows[i].fieldW[p]>12.f)
                        {
                            const float fx=x+rows[i].fieldX[p]*m_zoom,fw=rows[i].fieldW[p]*m_zoom;
                            if(fw>12*m_zoom)
                            {
                                const bool editing=m_focus==16&&i==m_selection&&m_editPin==pin;
                                graphText(pin,x+pad,py-10*m_zoom,fx-x-pad-4*m_zoom,20*m_zoom,m_zoom,muted);
                                drawInline(rows[i].inputTypes[p],editing?m_edit:rows[i].fieldValue[p],fx,py,fw,editing);
                                continue;
                            }
                        }
                        const auto* live=right==0&&wired?remotePinValue(m_graph,i,pin,false):nullptr;
                        graphText(live?pin+" <- "+*live:pin,x+pad,py-10*m_zoom,w-2*pad-right,20*m_zoom,m_zoom,live?Color{0.20f,0.85f,0.78f,1}:muted);
                    }
                    for(size_t p=first;p<std::min(last,rows[i].outputs.size());++p)
                    {
                        const auto* live=remotePinValue(m_graph,i,rows[i].outputs[p],true);
                        const std::string label=live?rows[i].outputs[p]+" = "+*live:rows[i].outputs[p];
                        const float leftWidth=p<rows[i].inputs.size()?(c.measure(*m_font,rows[i].inputs[p].c_str()).x+18)*m_zoom:0;
                        const float width=std::min(w-2*pad-leftWidth,(c.measure(*m_font,label.c_str()).x+4)*m_zoom);
                        graphText(label,x+w-pad-width,y+pinY(p)*m_zoom-10*m_zoom,width,20*m_zoom,m_zoom,live?Color{0.20f,0.85f,0.78f,1}:muted,Align::Right);
                    }
                }
                // A theme-colored translucent veil retains layout and hit testing.
                // Diagnostic/watch nodes and live debugging always stay readable.
                if(dimmed(i))c.roundRect(x,y,w,h,radius,{studioCanvas.r,studioCanvas.g,studioCanvas.b,0.66f});
            }
        }
        if(m_marquee){const float x=std::min(m_marqueeX,m_marqueeEndX),y=std::min(m_marqueeY,m_marqueeEndY),w=std::abs(m_marqueeEndX-m_marqueeX),h=std::abs(m_marqueeEndY-m_marqueeY);c.rect(x,y,w,h,{0.25f,0.55f,0.85f,0.15f});c.roundLine(x,y,w,h,1,1,accent);}
        c.noClip();
        if(!graphLeftHidden())
        {
        studioSection(c,0,kTop,kLeft,28);c.text(*m_font,"COMPONENTS",10,kTop+5,accent);c.roundRect(kLeft-76,kTop+2,72,24,4,studioAction);c.text(*m_font,"Assets",kLeft-40,kTop+5,text,Align::Center);
        const auto components=componentNavigation();const auto componentFirst=std::min(m_componentNavFirst,components.size()>m_componentRows?components.size()-m_componentRows:0);
        for(size_t i=0;i<m_componentRows&&componentFirst+i<components.size();++i){const auto& item=components[componentFirst+i];const float yy=kTop+30.f+29.f*static_cast<float>(i);const float indent=10.f+12.f*static_cast<float>(std::min(item.depth,5u));c.rect(5,yy,kLeft-10,26,{0.20f,0.23f,0.27f,1});c.roundLine(indent,yy+7,10,10,2,1,accent);c.clip(indent+16,yy,kLeft-indent-21,26);c.text(*m_font,item.label.c_str(),indent+16,yy+5,text);c.noClip();}
        if(components.empty())c.text(*m_font,"No associated actor components",10,kTop+42,muted);
        c.rect(0,kNavTop-33,kLeft,4,studioBorder);
        studioSection(c,0,kNavTop-30,kLeft,28);c.text(*m_font,widgetPage?"MY WIDGET":"MY BLUEPRINT",10,kNavTop-24,accent);c.roundRect(kLeft-82,kNavTop-28,78,24,4,studioAction);c.text(*m_font,"Scenes",kLeft-43,kNavTop-24,text,Align::Center);
        const auto navigation=navigationRows();
        const size_t navFirst=m_graphTree?std::min(m_navigationFirst,navigation.size()>kRows?navigation.size()-kRows:0):m_first;
        for(size_t row=0;row<kRows&&navFirst+row<navigation.size();++row)
        {
            const auto& item=navigation[navFirst+row];const auto i=item.graph;const float y=kNavTop+static_cast<float>(row)*31;
            const float indent=10+12.f*item.depth;
            if(i==m_graph){c.rect(4,y+2,kLeft-8,28,{0.18f,0.30f,0.43f,1});c.rect(4,y+2,3,28,accent);}
            c.clip(5,y,kLeft-10,31);
            if(i>=m_document.graphs.size())
            {
                c.rect(5,y+2,kLeft-10,28,studioRaised);
                const bool closed=std::find(m_navigationCollapsed.begin(),m_navigationCollapsed.end(),item.key)!=m_navigationCollapsed.end();
                if(closed){c.line(indent,y+11,indent+5,y+15,1,muted);c.line(indent+5,y+15,indent,y+19,1,muted);}
                else {c.line(indent,y+12,indent+4,y+17,1,muted);c.line(indent+4,y+17,indent+8,y+12,1,muted);}
                c.text(*m_font,item.label.c_str(),indent+15,y+6,item.depth?muted:text);
            }
            else
            {
                const auto& g=m_document.graphs[i];
                const Color ink=g.kind=="event"?Color{0.86f,0.37f,0.42f,1}:g.inlineMacro?Color{0.67f,0.48f,0.82f,1}:accent;
                c.roundLine(indent,y+10,10,10,2,1,ink);
                c.text(*m_font,shorten(m_graphTree?item.label:g.owner+" / "+(g.sharedLibrary?"[L] ":"")+(g.inlineMacro?"[M] ":"")+(g.dataRole.empty()?"":"["+g.dataRole+"] ")+g.name,32).c_str(),indent+17,y+6,text);
            }
            c.noClip();
        }
        c.rect(0,kVariableTop-29,kLeft,4,studioBorder);
        c.text(*m_font,widgetPage?"WIDGET VARIABLES":"VARIABLES",10,kVariableTop-20,accent);
        c.roundRect(kLeft-77,kVariableTop-24,73,22,3,{0.24f,0.24f,0.26f,1});
        c.text(*m_font,m_graphTree?"Groups":"List",kLeft-40,kVariableTop-23,text,Align::Center);
        const auto quickRows=variableRows();
        const auto quickFirst=std::min(m_quickVariableFirst,quickRows.size()>kVariableRows?quickRows.size()-kVariableRows:0);
        for(size_t i=0;i<kVariableRows&&quickFirst+i<quickRows.size();++i)
        {
            const auto& r=quickRows[quickFirst+i];const float y=kVariableTop+31*static_cast<float>(i);
            c.rect(5,y+2,kLeft-10,28,studioRaised);c.circle(14,y+16,4,pinColor(r.field.type));
            c.clip(24,y,kLeft-30,31);c.text(*m_font,shorten(std::string(r.global?"Global / ":"")+r.field.name+" : "+r.field.type,28).c_str(),24,y+6,text);c.noClip();
        }
        if(quickRows.empty())c.text(*m_font,"Create variables below.",12,kVariableTop+8,muted);
        const char* actions[]={"Variables","+ Screen","- Screen","+ Function","- Function","New BP"};
        for(unsigned i=0;i<6;++i){const float cell=kLeft/3.f,xx=cell*static_cast<float>(i%3),yy=kBottom-(i<3?66.f:34.f);c.roundRect(xx+2,yy,cell-4,30,4,i==2||i==4?Color{0.32f,0.19f,0.23f,1}:studioAction);c.clip(xx+3,yy,cell-6,30);c.text(*m_font,actions[i],xx+cell/2,yy+6,text,Align::Center);c.noClip();}
        }
        if(classDockVisible())drawClassDock(c);
        else if(!graphRightHidden())
        {
        studioSection(c,kRight+2,kTop,kWidth-kRight-2,32);c.text(*m_font,"NODE LIBRARY",kRight+12,kTop+10,accent);
        c.roundRect(kRight+8,kTop+38,kWidth-kRight-16,30,4,m_focus==1?Color{0.24f,0.35f,0.48f,1}:studioField);
        c.clip(kRight+12,kTop+38,kWidth-kRight-24,30);
        drawEntryText(c,m_query.c_str(),kRight+14,kTop+43,text,m_focus==1,"Search nodes...",Align::Left,kWidth-kRight-28);c.noClip();
        const bool back=m_query.empty()&&!m_paletteGroup.empty();
        const size_t visible=kPaletteRows-(back?1u:0u),maxFirst=m_paletteRows.size()>visible?m_paletteRows.size()-visible:0;
        const float listTop=kTop+80+(back?26.f:0.f),listHeight=26.f*static_cast<float>(visible);
        if(back){c.rect(kRight+8,kTop+80,kWidth-kRight-16,24,{0.22f,0.30f,0.39f,1});c.text(*m_font,"< All categories",kRight+14,kTop+82,accent);}
        for(size_t row=0;row<visible&&m_paletteFirst+row<m_paletteRows.size();++row)
        {
            const auto& item=m_paletteRows[m_paletteFirst+row];const float y=listTop+26*static_cast<float>(row);
            const bool hover=!modalOpen()&&in(m_studioPointerX,m_studioPointerY,kRight+8,y,kWidth-(maxFirst?28:8),y+24);
            c.roundRect(kRight+8,y,kWidth-kRight-(maxFirst?28:16),24,4,hover?studioSelected:item.spec?studioChrome:studioRaised);
            const Color mark=item.spec?studioCategory(item.spec->id,item.spec):accent;
            c.roundRect(kRight+14,y+5,12,12,3,studioShade(mark,0.65f));c.roundLine(kRight+14,y+5,12,12,3,1,mark);
            c.clip(kRight+31,y,kWidth-kRight-(maxFirst?53:41),24);
            c.text(*m_font,item.label.c_str(),kRight+32,y+2,item.spec?text:accent);c.noClip();
        }
        if(maxFirst){const float thumb=std::max(18.f,listHeight*static_cast<float>(visible)/static_cast<float>(m_paletteRows.size()));c.roundRect(kWidth-18,listTop,10,listHeight,3,studioPanel);c.roundRect(kWidth-18,listTop+(listHeight-thumb)*static_cast<float>(std::min(m_paletteFirst,maxFirst))/static_cast<float>(maxFirst),10,thumb,3,{0.40f,0.53f,0.66f,1});}
        const auto summary=m_query.empty()?(m_paletteGroup.empty()?"Choose a category":m_paletteGroup):std::to_string(m_palette.size())+" search results";
        c.clip(kRight+12,kTop+346+kPaletteExtra,kWidth-kRight-24,26);
        c.text(*m_font,summary.c_str(),kRight+12,kTop+346+kPaletteExtra,muted);c.noClip();
        c.rect(kRight,kTop+372+kPaletteExtra,kWidth-kRight,4,studioBorder);
        studioSection(c,kRight+2,kTop+377+kPaletteExtra,kWidth-kRight-2,25);c.text(*m_font,"DETAILS",kRight+12,kTop+378+kPaletteExtra,accent);
        if(!m_document.graphs.empty()&&m_selection<m_document.graphs[m_graph].nodes.size())
        {
            const auto& n=m_document.graphs[m_graph].nodes[m_selection];
            const auto* spec=blueprintSpec(n.kind);
            studioButton(c,kRight+8,kTop+405+kPaletteExtra,kWidth-kRight-16,43,studioChrome,studioShade(studioCategory(n.kind,spec),0.65f));
            const float detailY=kTop+405+kPaletteExtra;
            const auto nodeTitle=title(n);
            c.rect(kRight+10,detailY+5,3,32,studioCategory(n.kind,spec));
            c.clip(kRight+18,detailY+2,kWidth-kRight-30,20);
            c.text(*m_font,nodeTitle.c_str(),kRight+20,detailY+3,text);c.noClip();
            const auto& pins=m_rows[m_selection];
            const auto info=(spec?spec->category:"Node")+" / "+std::to_string(pins.inputs.size())+" in, "+std::to_string(pins.outputs.size())+" out";
            c.clip(kRight+18,detailY+22,kWidth-kRight-30,20);c.text(*m_font,info.c_str(),kRight+20,detailY+23,muted);c.noClip();
            if(n.kind.rfind("literal:",0)==0||n.kind.rfind("var:",0)==0||n.kind.rfind("global:",0)==0||n.kind.rfind("capture:",0)==0||blueprintNamedCall(n.kind)||blueprintBehaviourReference(n.kind)||n.kind.rfind("data:",0)==0||n.kind.rfind("typed:",0)==0)
            {
                c.roundRect(kRight+8,kTop+456+kPaletteExtra,kWidth-kRight-16,30,4,(m_focus==2||m_focus==3)?Color{0.24f,0.35f,0.48f,1}:studioField);
                c.clip(kRight+12,kTop+456+kPaletteExtra,kWidth-kRight-24,30);
                drawEntryText(c,((m_focus==2||m_focus==3)?m_edit:n.ref).c_str(),kRight+14,kTop+461+kPaletteExtra,text,m_focus==2||m_focus==3);c.noClip();
                c.text(*m_font,"Click to edit, Enter = Apply",kRight+12,kTop+490+kPaletteExtra,muted);
            }
            if(blueprintPhysicsJoint(n.kind))
            {c.roundRect(kRight+8,kTop+456+kPaletteExtra,kWidth-kRight-16,30,4,studioAction);c.text(*m_font,"Configure joint",(kWidth+kRight)*0.5f,kTop+461+kPaletteExtra,text,Align::Center);}
            if(n.kind=="camera:sequence"){c.roundRect(kRight+8,kTop+456+kPaletteExtra,kWidth-kRight-16,30,4,studioAction);c.text(*m_font,"Open Sequencer",(kWidth+kRight)*0.5f,kTop+461+kPaletteExtra,text,Align::Center);}
            else if(n.kind=="curve:cubic")
            {c.roundRect(kRight+8,kTop+456+kPaletteExtra,kWidth-kRight-16,30,4,studioAction);c.text(*m_font,"Edit curve", (kWidth+kRight)*0.5f,kTop+461+kPaletteExtra,text,Align::Center);}
            if(m_selection<m_document.graphs[m_graph].nodes.size())
            {c.roundRect(kRight+8,kTop+520+kPaletteExtra,kWidth-kRight-16,32,5,studioAction);c.text(*m_font,"Edit Node", (kWidth+kRight)*0.5f,kTop+526+kPaletteExtra,text,Align::Center);}
            c.roundRect(kRight+8,kBottom-40,kWidth-kRight-16,32,5,{0.38f,0.19f,0.23f,1});
            c.text(*m_font,"Delete selected", (kWidth+kRight)*0.5f,kBottom-34,text,Align::Center);
        }
        }
        c.rect(0,kBottom,kWidth,kHeight-kBottom,studioChrome);c.rect(0,kBottom,kWidth,1,studioBorder);
        c.circle(13,kBottom+14,4,m_document.dirty()?Color{1,0.72f,0.22f,1}:Color{0.24f,0.85f,0.48f,1});
        c.clip(23,kBottom+2,kWidth*0.55f,24);c.text(*m_font,shorten(m_status,110).c_str(),23,kBottom+6,text);c.noClip();
        c.clip(kWidth*0.56f,kBottom+2,kWidth*0.43f,24);c.text(*m_font,(debugTargetSummary()+" / "+m_document.target().label()).c_str(),kWidth-12,kBottom+6,m_document.target().highResolutionWarning()||m_document.target().ram==256?Color{1.f,0.72f,0.22f,1.f}:muted,Align::Right);c.noClip();
        if(!m_recoveryWarning.empty())
            c.text(*m_font,shorten(m_recoveryWarning,105).c_str(),12,kBottom+26,{1.f,0.72f,0.22f,1.f});
        else
        {
            if(m_device.ready())drawRemoteControls(c);
            else
            {
                c.clip(12,kBottom+24,900,22);
                c.text(*m_font,"Drag empty space: select | Shift+drag: snap | Q: align | Double-click wire: reroute",12,kBottom+26,muted);
                c.noClip();
            }
            const char* state=!m_document.dirty()?"Saved / clean":recoveryProtected()?"Recovery protected":"Recovery pending";
            c.text(*m_font,state,kWidth-12,kBottom+26,recoveryProtected()?muted:Color{1.f,0.72f,0.22f,1.f},Align::Right);
        }
        drawGraphMap(c);
        if(m_contentFloating){drawGraphTabs(c);drawContentDrawer(c);}else{drawContentDrawer(c);drawGraphTabs(c);}
        if(m_layoutMenu)
        {
            c.roundRect(300,35,250,630,5,studioChrome);
            const char* labels[]={"Arrange graph","Align selected left","Align selected top","Comment selection","Collapse to function","Rename function","Duplicate function","Open selected function","Back to caller",m_document.graphs[m_graph].inlineMacro?"Convert to function":"Convert to inline macro",m_document.graphs[m_graph].sharedLibrary?"Make library graph local":"Publish to project library","Export project library",m_uiScale==0?"UI scale: Auto":m_uiScale==1?"UI scale: 100%":m_uiScale==2?"UI scale: 125%":"UI scale: 150%","Reset editor layout",m_minimap?"Hide graph overview":"Show graph overview",m_graphHideLeft?"Show navigator":"Hide navigator",m_graphHideRight?"Show node library":"Hide node library","Export project ZIP",m_wireStyle==0?"Wire style: Curved":m_wireStyle==1?"Wire style: Orthogonal":"Wire style: Straight",m_confirmDelete?"Confirm node deletion: On":"Confirm node deletion: Off","Floating panels (Ctrl+Shift+P)"};
            const auto& activeGraph=m_document.graphs[m_graph];
            const bool hasSelection=m_selection<activeGraph.nodes.size()||!m_selectedNodes.empty();
            for(size_t i=0;i<21;++i)
            {
                const bool enabled=i==0||i>=11||(i<=2&&m_selectedNodes.size()>=2)||((i==3||i==4)&&hasSelection)||((i==5||i==6)&&activeGraph.kind=="function")||
                    (i==7&&m_selection<activeGraph.nodes.size()&&(activeGraph.nodes[m_selection].kind=="call:function"||activeGraph.nodes[m_selection].kind=="call:library"))||(i==8&&!m_graphBack.empty())||((i==9||i==10)&&activeGraph.kind=="function");
                const float yy=35+30*static_cast<float>(i);c.rect(304,yy+2,242,26,enabled?studioAction:studioRaised);c.text(*m_font,labels[i],312,yy+5,enabled?text:muted);
            }
        }
        if(!m_pinHover.empty()&&!m_pinContext&&!m_pinMenu&&!modalOpen())
        {
            const float ww=std::min(450.f,c.measure(*m_font,m_pinHover.c_str()).x+16),xx=std::clamp(m_pinHoverX+12,0.f,kWidth-ww),yy=std::clamp(m_pinHoverY+12,0.f,kHeight-26);
            c.roundRect(xx,yy,ww,26,4,{0.12f,0.16f,0.22f,0.98f});c.clip(xx+6,yy,ww-12,26);c.text(*m_font,m_pinHover.c_str(),xx+8,yy+4,text);c.noClip();
        }
        if(m_pinContext)
        {
            const float x=m_pinContextX,y=m_pinContextY;c.roundRect(x,y,260,150,6,studioChrome);
            c.clip(x+6,y,248,28);c.text(*m_font,(m_pinContextName+" : "+m_pinContextType).c_str(),x+8,y+5,accent);c.noClip();
            const char* labels[]={"Break links","Reset input to default","Add compatible node","Promote to variable"};
            for(unsigned n=0;n<4;++n){const float yy=y+30+30.f*static_cast<float>(n);c.rect(x+4,yy+2,252,26,studioRaised);c.text(*m_font,labels[n],x+10,yy+5,text);}
        }
        if(m_nodeContext&&m_selection<m_rows.size())
        {
            const float x=m_nodeContextX,y=m_nodeContextY;c.roundRect(x,y,270,320,6,studioChrome);c.clip(x+8,y,254,32);c.text(*m_font,m_rows[m_selection].title.c_str(),x+10,y+7,accent);c.noClip();
            const auto& nodeTitle=m_rows[m_selection].title;
            const std::string labels[]={"Edit "+nodeTitle,"Rename "+nodeTitle,"Delete "+nodeTitle,"Disconnect","Change Colour","Add comment","Collapse to graph","Expand collapsed graph","Breakpoint condition"};
            for(unsigned i=0;i<9;++i){const float yy=y+32.f+32.f*static_cast<float>(i);c.rect(x+4,yy+2,262,28,i==2?Color{0.38f,0.19f,0.23f,1}:studioRaised);c.clip(x+10,yy+2,250,28);c.text(*m_font,labels[i].c_str(),x+12,yy+6,text);c.noClip();}
        }
        if(m_pinMenu)
        {
            const float x=m_pinMenuX,y=m_pinMenuY;
            c.roundRect(x,y,300,320,6,studioChrome);
            c.clip(x+6,y,288,28);c.text(*m_font,(m_pinType.empty()?"ADD NODE":"COMPATIBLE / "+m_pinType).c_str(),x+8,y+5,accent);c.noClip();
            c.rect(x+6,y+28,288,30,{0.24f,0.35f,0.48f,1});c.clip(x+8,y+28,284,30);drawEntryText(c,m_pinQuery.c_str(),x+10,y+33,text,true,"Search nodes...");c.noClip();
            for(size_t i=0;i<8&&m_paletteFirst+i<m_contextResults.size();++i)
            {const float ry=y+64+30*static_cast<float>(i);c.rect(x+6,ry,288,28,studioRaised);c.clip(x+8,ry,284,28);c.text(*m_font,m_contextResults[m_paletteFirst+i].title.c_str(),x+10,ry+5,text);c.noClip();}
            if(m_contextResults.empty())c.text(*m_font,"No compatible results.",x+10,y+75,muted);
            c.clip(x+6,y+304,288,16);c.text(*m_font,(std::to_string(m_contextResults.size())+" results | Enter to add").c_str(),x+8,y+304,muted);c.noClip();
        }
        if(m_quickDrag)
        {
            const float x=std::clamp(m_quickX+12,0.f,kWidth-210),y=std::clamp(m_quickY+12,0.f,kHeight-32);
            c.roundRect(x,y,210,32,4,studioAction);c.clip(x+6,y,198,32);c.text(*m_font,m_quickVariable.field.name.c_str(),x+8,y+7,text);c.noClip();
        }
        if(m_quickMenu)
        {
            const float x=m_quickMenuX,y=m_quickMenuY;
            c.roundRect(x,y,210,90,5,studioChrome);
            c.clip(x+6,y,198,28);c.text(*m_font,m_quickVariable.field.name.c_str(),x+8,y+5,accent);c.noClip();
            c.rect(x+4,y+28,202,29,studioAction);c.text(*m_font,"Get variable",x+10,y+34,text);
            c.rect(x+4,y+58,202,29,studioAction);c.text(*m_font,blueprintArrayElement(m_quickVariable.field.type).empty()?"Set variable":"Use array operations",x+10,y+64,blueprintArrayElement(m_quickVariable.field.type).empty()?text:muted);
        }
        if(modalOpen())
        {
            c.rect(0,0,kWidth,kHeight,{0,0,0,0.70f});
            c.push();c.translate(modalX(),modalY());
            if(m_assetBrowser&&m_audioEditor)drawTone(c);
            else if(m_assetBrowser&&m_assetLibrary)drawVisualLibrary(c);
            else if(m_assetBrowser)
            {
                c.roundRect(260,100,760,525,9,studioChrome);
                c.roundRect(280,116,100,34,4,studioAction);c.text(*m_font,"Audio",330,123,text,Align::Center);
                c.roundRect(384,116,140,34,4,studioAction);c.text(*m_font,"Content",454,123,text,Align::Center);
                c.roundRect(534,116,160,34,4,studioAction);c.text(*m_font,"Scene editor",614,123,text,Align::Center);
                c.roundRect(704,116,146,34,4,{0.22f,0.31f,0.43f,1});c.text(*m_font,"Refresh",777,123,text,Align::Center);
                c.roundRect(860,116,140,34,4,{0.22f,0.31f,0.43f,1});c.text(*m_font,"Close",930,123,text,Align::Center);
                const auto scope=m_sharedMedia?"own/"+m_document.assetRoot+"/_global":"own/"+m_document.assetRoot+"/"+assetScreen()+"/asset";
                c.clip(280,155,520,30);c.text(*m_font,scope.c_str(),280,160,muted);c.noClip();
                c.roundRect(810,155,190,30,4,studioAction);
                c.text(*m_font,m_sharedMedia?"Shared / shared:":"Screen / asset:",905,160,text,Align::Center);
                for(size_t i=0;i<10&&m_assetFirst+i<m_assetFiles.size();++i)
                {
                    const float y=190+36*static_cast<float>(i);
                    c.rect(280,y,720,33,studioRaised);
                    c.clip(286,y,708,33);c.text(*m_font,(std::string(m_sharedMedia?"shared:":"asset:")+m_assetFiles[m_assetFirst+i]).c_str(),290,y+8,text);c.noClip();
                }
                if(m_assetFiles.empty())c.text(*m_font,"Drop a file here to import it.",640,330,muted,Align::Center);
                c.text(*m_font,m_sharedMedia?"Drop files to share across screens; click to show shared: reference.":"Click a sound or preset to edit; drop files to import.",640,565,muted,Align::Center);
                c.clip(280,591,720,26);c.text(*m_font,m_status.c_str(),280,595,text);c.noClip();
            }
            else if(m_browsing)
            {
                c.rect(0,0,1280,720,studioCanvas);
                c.rect(0,0,1280,94,{0.10f,0.12f,0.15f,1});
                c.rect(28,24,5,43,accent);
                c.text(*m_font,"Nexgen Redux Blueprint Studio",45,22,text);
                c.text(*m_font,"Project library",45,51,muted);
                studioButton(c,360,23,66,26,Color{0.28f,0.18f,0.47f,1},Color{0.57f,0.39f,0.86f,1});c.text(*m_font,"BETA",393,28,text,Align::Center);
                const auto projectButton=[&](float x,float y,float width,const char* label,bool selected=false)
                {c.roundRect(x,y,width,34,4,selected?Color{0.19f,0.36f,0.56f,1}:Color{0.19f,0.23f,0.30f,1});c.text(*m_font,label,x+width/2,y+7,text,Align::Center);};
                const char* pages[]={"My projects","New project","Import & recover","Redux references"};
                for(unsigned i=0;i<3;++i)
                {
                    const float y=166+48.f*i;
                    c.roundRect(28,y,222,40,5,m_projectPage==i?Color{0.19f,0.30f,0.43f,1}:Color{0.11f,0.13f,0.16f,1});
                    if(i==1){c.line(47,y+13,47,y+27,2,accent);c.line(40,y+20,54,y+20,2,accent);}
                    else if(i==0){c.roundRect(39,y+14,16,12,2,accent);c.rect(40,y+10,8,5,accent);}
                    else {c.line(47,y+10,47,y+24,2,accent);c.line(41,y+18,47,y+24,2,accent);c.line(47,y+24,53,y+18,2,accent);c.line(39,y+29,55,y+29,2,accent);}
                    c.text(*m_font,pages[i],65,y+10,text);
                }
                c.roundRect(28,318,222,42,5,m_projectPage==3?Color{0.19f,0.30f,0.43f,1}:Color{0.11f,0.13f,0.16f,1});
                c.text(*m_font,m_referenceExpanded? "v" : ">",39,329,accent);
                c.roundRect(56,332,16,12,2,accent);c.rect(57,328,8,5,accent);
                c.text(*m_font,"Nexgen Redux",80,328,text);
                c.text(*m_font,(std::to_string(m_references.size())+" permanent references").c_str(),40,365,muted);
                c.text(*m_font,pages[m_projectPage],280,122,text);
                c.line(264,112,264,612,1,{0.20f,0.23f,0.27f,1});
                if(!m_filePath.empty())projectButton(550,116,100,"Save");
                if(!m_filePath.empty()||m_document.dirty())projectButton(660,116,190,"Save copy");
                projectButton(860,116,140,"Editor");projectButton(1010,116,225,"Close Studio");
                if(m_projectPage==1)
                {
                    const char* names[]={"Blank","First person","Third person","Cinematic","Flight","Rolling ball","Health HUD","Bouncing sphere","Redux Tiles"};
                    const char* descriptions[]={"Start from scratch","Character and camera","Chase camera","Camera sequence","Aerial controls","Physics ball","Segmented UI","Physics and collision","Editable native tilemap"};
                    for(unsigned i=0;i<9;++i)
                    {
                        const float x=280+320.f*(i%3),y=166+114.f*(i/3);
                        const bool selected=m_projectCreate==i+1;
                        const bool hover=in(m_studioPointerX-modalX(),m_studioPointerY-modalY(),x,y,x+300,y+102);
                        studioButton(c,x,y,300,102,selected||hover?studioSelected:studioPanel,selected||hover?accent:studioBorder);
                        studioTemplateThumbnail(c,i,x+174,y+14,116,74);
                        if(selected)c.roundLine(x,y,300,102,6,2,accent);
                        c.clip(x+12,y+8,158,88);
                        c.text(*m_font,names[i],x+14,y+17,text);
                        c.paragraph(*m_font,descriptions[i],x+14,y+45,150,muted);c.noClip();
                    }
                    c.roundRect(610,502,180,35,5,m_projectCreate==10?Color{0.18f,0.29f,0.41f,1}:studioPanel);
                    c.roundLine(610,502,180,35,5,1,m_projectCreate==10?accent:Color{0.22f,0.25f,0.29f,1});
                    studioTemplateThumbnail(c,9,735,506,46,26);c.text(*m_font,"Digger",624,510,text);
                    c.roundRect(800,502,165,35,5,m_projectCreate==13?Color{0.18f,0.29f,0.41f,1}:studioPanel);
                    c.roundLine(800,502,165,35,5,1,m_projectCreate==13?accent:Color{0.22f,0.25f,0.29f,1});
                    studioTemplateThumbnail(c,12,911,506,46,26);c.text(*m_font,"Terrain Lab",809,510,text);
                    c.roundRect(980,502,255,35,5,m_projectCreate==11?Color{0.18f,0.29f,0.41f,1}:studioPanel);
                    c.roundLine(980,502,255,35,5,1,m_projectCreate==11?accent:Color{0.22f,0.25f,0.29f,1});
                    studioTemplateThumbnail(c,10,1180,506,46,26);c.text(*m_font,"Lighting Lab",994,510,text);
                    c.roundRect(280,502,315,35,5,m_projectCreate==12?Color{0.18f,0.29f,0.41f,1}:studioPanel);
                    c.roundLine(280,502,315,35,5,1,m_projectCreate==12?accent:Color{0.22f,0.25f,0.29f,1});
                    studioTemplateThumbnail(c,11,540,506,46,26);c.text(*m_font,"Physics Playground",294,510,text);
                    if(m_projectCreate)
                    {
                        c.roundRect(280,544,685,46,5,{0.15f,0.20f,0.27f,1});
                        c.clip(292,544,661,46);drawEntryText(c,m_projectName.c_str(),292,557,text,true,"Enter name...",Align::Left,660);c.noClip();
                        c.roundRect(980,544,255,46,5,{0.19f,0.36f,0.56f,1});c.text(*m_font,"Create project",1107.5f,557,text,Align::Center);
                    }
                    else c.text(*m_font,"Choose a template to begin. Thumbnails are starter illustrations.",280,548,muted);
                }
                else if(m_projectPage==3)
                {
                    c.roundRect(28,400,222,36,4,{0.15f,0.20f,0.27f,1});
                    c.clip(36,400,206,36);drawEntryText(c,m_referenceQuery.c_str(),36,408,text,m_referenceSearch,"Search references...",Align::Left,206);c.noClip();
                    const auto rows=visibleReferences();
                    c.text(*m_font,(std::to_string(rows.size())+" matching screens").c_str(),36,445,muted);
                    if(rows.empty())c.text(*m_font,"No matching references",760,295,muted,Align::Center);
                    for(size_t i=0;i<12&&m_referenceFirst+i<rows.size();++i)
                    {
                        const auto row=rows[m_referenceFirst+i];const auto& entry=m_references[row];const float y=166+36*static_cast<float>(i);
                        c.roundRect(280,y,955,33,4,studioPanel);
                        c.roundLine(294,y+13,13,11,2,1,muted);c.roundLine(297,y+7,7,8,3,1,muted);
                        c.clip(320,y,445,33);c.text(*m_font,entry.title.c_str(),320,y+8,text);c.noClip();
                        c.clip(770,y,210,33);c.text(*m_font,entry.category.c_str(),770,y+8,muted);c.noClip();
                        c.clip(985,y,entry.id=="forest"?120.f:240.f,33);c.text(*m_font,m_referenceStates[row].c_str(),990,y+8,entry.id=="tiles"?accent:muted);c.noClip();
                        if(entry.id=="forest"){studioButton(c,1110,y+2,120,29,studioAction);c.text(*m_font,"Preview forest",1170,y+7,text,Align::Center);}
                    }
                    c.text(*m_font,"Scroll for more. Locked originals; each successful open creates a private copy.",280,602,muted);
                }
                else
                {
                    const auto files=visibleProjectFiles();
                    for(size_t i=0;i<12&&m_fileFirst+i<files.size();++i)
                    {
                        const float y=166+36*static_cast<float>(i);
                        const auto& file=files[m_fileFirst+i];
                        c.roundRect(280,y,955,33,4,(!m_filePath.empty()&&"own/"+file==m_filePath)?Color{0.20f,0.34f,0.47f,1}:studioPanel);
                        const bool managed=managedProjectFile(file);
                        const std::string label=managed?projectDisplayName(file):(deletedProjectArchiveName(file)?"Deleted project / ":blueprintPackageName(file)?"Package / ":recoveryArchiveName(file)?"Recovery / ":standaloneSourceName(file)?"Source / ":projectFolderName(file)?"Folder / ":"")+file;
                        c.roundRect(291,y+10,17,13,2,muted);c.rect(292,y+7,8,4,muted);
                        c.clip(320,y,850,33);c.text(*m_font,label.c_str(),320,y+8,text);c.noClip();
                        if(managed){c.roundRect(1180,y+2,50,29,4,{0.20f,0.23f,0.27f,1});c.line(1197,y+10,1213,y+10,2,muted);c.line(1201,y+7,1209,y+7,2,muted);c.rect(1200,y+13,10,10,muted);}
                    }
                    if(files.empty())
                    {
                        c.text(*m_font,m_projectPage==0?"No projects yet":"No imports or recovery files",760,295,text,Align::Center);
                        if(m_projectPage==0){c.roundRect(610,330,300,44,5,{0.19f,0.36f,0.56f,1});c.text(*m_font,"Create a project",760,343,text,Align::Center);}
                        else c.text(*m_font,"Drop a project, ZIP or AngelScript file here.",760,330,muted,Align::Center);
                    }
                }
                c.rect(0,625,1280,95,{0.13f,0.16f,0.21f,1});
                c.text(*m_font,("Active: "+m_document.name+(m_document.dirty()?"  /  Unsaved changes":"")+" / "+m_document.target().label()).c_str(),28,638,accent);
                c.clip(28,665,1220,40);c.text(*m_font,m_status.c_str(),28,673,text);c.noClip();
                if(!m_projectDelete.empty())
                {
                    c.rect(0,0,1280,720,{0,0,0,0.70f});c.roundRect(400,258,480,204,8,{0.16f,0.18f,0.21f,1});
                    c.text(*m_font,"Delete project?",420,278,text);
                    c.clip(420,309,440,28);c.text(*m_font,projectDisplayName(m_projectDelete).c_str(),420,312,accent);c.noClip();
                    c.text(*m_font,"A recoverable backup and media will be retained.",420,350,muted);
                    projectButton(510,398,160,"Cancel");c.roundRect(690,398,160,40,4,{0.52f,0.22f,0.24f,1});c.text(*m_font,"Delete",770,409,text,Align::Center);
                }
            }
            else if(m_focus==31)
            {
                c.roundRect(330,250,620,210,8,{0.16f,0.18f,0.22f,1});c.text(*m_font,"BREAKPOINT CONDITION",350,265,accent);
                c.text(*m_font,"VM boolean local/member/global, !name, or blank.",350,300,text);
                c.rect(350,332,580,38,{0.24f,0.35f,0.48f,1});c.clip(356,332,568,38);drawEntryText(c,m_edit.c_str(),360,340,text,true);c.noClip();
                c.text(*m_font,"Cancel",710,413,text,Align::Center);c.roundRect(790,400,140,40,4,{0.19f,0.4f,0.3f,1});c.text(*m_font,"Apply",860,411,text,Align::Center);
            }
            else if(m_focus==26)
            {
                c.roundRect(330,250,620,210,8,{0.16f,0.18f,0.22f,1});c.text(*m_font,"PROMOTE PIN TO VARIABLE",350,265,accent);
                c.text(*m_font,(m_pinContextName+" : "+m_pinContextType).c_str(),350,300,text);c.rect(350,332,580,38,{0.24f,0.35f,0.48f,1});drawEntryText(c,m_edit.c_str(),360,340,text,true);
                c.text(*m_font,"Cancel",710,413,text,Align::Center);c.roundRect(790,400,140,40,4,{0.19f,0.4f,0.3f,1});c.text(*m_font,"Create",860,411,text,Align::Center);
            }
            else if(m_focus==25)
            {
                c.roundRect(330,250,620,215,8,{0.16f,0.18f,0.22f,1});
                c.text(*m_font,m_deleteSelection.size()==1?"Delete selected node?":"Delete selected nodes?",350,266,accent);
                const auto question=m_deleteSelection.size()==1?std::string("Are you sure you wish to delete this node?"):"Delete "+std::to_string(m_deleteSelection.size())+" selected nodes?";
                c.text(*m_font,question.c_str(),350,303,text);c.text(*m_font,"Connected wires will also be removed. Undo restores them.",350,328,muted);
                c.roundRect(350,359,20,20,3,{0.25f,0.30f,0.36f,1});if(m_skipDeleteConfirmation)c.rect(354,363,12,12,accent);
                c.text(*m_font,"Don't ask me again",380,360,text);
                c.roundRect(660,405,130,40,4,{0.22f,0.31f,0.43f,1});c.text(*m_font,"Cancel",725,415,text,Align::Center);
                c.roundRect(800,405,130,40,4,{0.48f,0.21f,0.25f,1});c.text(*m_font,"Delete",865,415,text,Align::Center);
            }
            else if(m_focus==30)drawRemotePreview(c);
            else if(m_focus==29)drawRemoteActors(c);
            else if(m_focus==28)drawXboxDeploy(c);
            else if(m_focus==27)drawDeviceManager(c);
            else if(m_focus==24)drawBuildManager(c);
            else if(m_focus==23)drawInputActions(c);
            else if(m_focus==22)drawSceneBrowser(c);
            else if(m_focus==21){const float zoom=sequenceEditorScale();c.push();c.translate(640,360);c.scale(zoom,zoom);c.translate(-640,-360);drawSequenceEditor(c);c.pop();}
            else if(m_focus==20){c.roundRect(220,100,840,520,8,{0.16f,0.18f,0.22f,1});c.text(*m_font,"FIND IN BLUEPRINT",240,115,accent);c.roundRect(240,145,800,36,4,{0.24f,0.35f,0.48f,1});drawEntryText(c,m_findText.c_str(),250,152,text,true,"Search nodes, functions, comments and values...");const auto results=findResults();for(size_t i=0;i<10&&m_findFirst+i<results.size();++i){const float yy=190.f+38.f*static_cast<float>(i);c.rect(240,yy,800,34,{0.22f,0.25f,0.3f,1});c.clip(250,yy,780,34);c.text(*m_font,results[m_findFirst+i].label.c_str(),250,yy+7,text);c.noClip();}c.text(*m_font,(std::to_string(results.size())+" results | Enter = Open | Escape = Close").c_str(),240,585,muted);}
            else if(m_focus==18)drawJointEditor(c);
            else if(m_focus==17)
            {
                c.roundRect(210,100,860,520,9,studioChrome);
                c.text(*m_font,"CUBIC BEZIER / CONTROL POINTS",235,119,accent);
                c.text(*m_font,"Drag endpoints or handles. The path uses Redux's native Curve.",235,141,muted);
                c.rect(240,165,800,370,{0.10f,0.12f,0.15f,1});
                c.push();c.clip(240,165,800,370);
                for(int i=0;i<=20;++i)c.line(240.f+40.f*static_cast<float>(i),165,240.f+40.f*static_cast<float>(i),535,1,{0.18f,0.21f,0.25f,1});
                for(int i=0;i<=9;++i)c.line(240,170.f+40.f*static_cast<float>(i),1040,170.f+40.f*static_cast<float>(i),1,{0.18f,0.21f,0.25f,1});
                Curve preview;Vec2 controlPoints[4];
                for(int i=0;i<4;++i){controlPoints[i]={640+(m_curveX[i]-m_curveCenterX)*m_curveScale,350+(m_curveY[i]-m_curveCenterY)*m_curveScale};preview.add(controlPoints[i]);}
                for(int i=1;i<4;++i)c.line(controlPoints[i-1].x,controlPoints[i-1].y,controlPoints[i].x,controlPoints[i].y,1.5f,muted);
                Vec2 samples[65];if(preview.count()==4){const auto count=preview.points(65,samples);if(count>1)c.polyline(samples,count,3,accent);}
                for(int i=0;i<4;++i)
                {
                    const auto p=controlPoints[i];c.circle(p.x,p.y,7,(i==0||i==3)?Color{0.28f,0.85f,0.6f,1}:accent);c.ring(p.x,p.y,9,1.5f,text);
                    char label[80];snprintf(label,sizeof(label),"P%d (%.2f, %.2f)",i,m_curveX[i],m_curveY[i]);
                    c.text(*m_font,label,p.x+12,p.y-20,text);
                }
                c.pop();
                c.clip(235,558,560,38);c.text(*m_font,m_status.c_str(),235,565,muted);c.noClip();
                c.roundRect(810,555,120,40,4,{0.19f,0.4f,0.3f,1});c.text(*m_font,"Apply",870,565,text,Align::Center);
                c.roundRect(940,555,110,40,4,{0.22f,0.31f,0.43f,1});c.text(*m_font,"Cancel",995,565,text,Align::Center);c.text(*m_font,"Enter = Apply | Escape = Cancel",235,598,muted);
            }
            else if(m_focus==10)
            {
                c.roundRect(150,100,980,525,9,studioChrome);
                const auto owner=m_document.graphs[m_graph].owner;
                const auto rows=variableRows();
                auto variableButton=[&](float x,float y,float w,const char* label,bool enabled=true)
                {c.roundRect(x,y,w,34,4,enabled?studioAction:Color{0.16f,0.20f,0.26f,1});c.text(*m_font,label,x+w*0.5f,y+7,enabled?text:muted,Align::Center);};
                const auto* widget=m_document.visualAsset(m_document.widgetGraphAssets()[m_graph]);
                c.text(*m_font,(widget?"WIDGET VARIABLES / "+widget->title:"VARIABLES / "+owner).c_str(),170,122,accent);
                variableButton(974,116,136,"Close");variableButton(170,156,200,widget?"+ Widget variable":"+ Instance field");
                if(widget)variableButton(380,156,240,widget->independentScript?"Script: Independent":"Script: Screen (legacy)");
                else variableButton(380,156,240,"+ Module variable",!m_document.moduleForOwner(owner).empty());
                for(size_t i=0;i<10&&m_variableFirst+i<rows.size();++i)
                {
                    const auto& r=rows[m_variableFirst+i];const float y=190+36*static_cast<float>(i);
                    const bool selected=r.global==m_variableGlobal&&r.field.name==m_variableOld;
                    c.rect(170,y,450,33,selected?studioAction:studioRaised);
                    const auto label=std::string(r.global?"Global / ":"Field / ")+r.field.name+" : "+r.field.type+(r.inherited?" (inherited)":r.explicitField?"":" (inferred)")+(r.field.exposed?" [spawn]":"");
                    c.clip(178,y,434,33);c.text(*m_font,label.c_str(),180,y+7,text);c.noClip();
                }
                if(rows.empty())c.text(*m_font,"No declared variables yet.",180,208,muted);
                c.text(*m_font,(std::to_string(rows.size())+" variables | wheel to scroll").c_str(),170,556,muted);
                c.text(*m_font,widget?"WIDGET INSTANCE VARIABLE":m_variableGlobal?"MODULE VARIABLE":"INSTANCE FIELD",650,192,accent);
                const auto field=[&](float y,const std::string& value,bool focused)
                {c.roundRect(650,y,450,36,4,focused?Color{0.24f,0.35f,0.48f,1}:studioRaised);c.clip(658,y,434,36);drawEntryText(c,value.c_str(),660,y+8,text,focused);c.noClip();};
                field(222,m_variableName.empty()?"Name":m_variableName,m_variableInput==1);
                field(266,"Type: "+m_variableType+"  v",m_variableTypes);
                variableButton(650,322,450,m_variableInitialized?"Initial value: enabled":"Initial value: default",blueprintFieldDefaultType(m_variableType));
                if(m_variableInitialized)field(370,m_variableValue.empty()?"":m_variableValue,m_variableInput==2);
                else c.text(*m_font,"Uses the native default for this type.",650,380,muted);
                const char* defaultHelp=m_variableType=="Font@"?"Font: engine:freesans.sfn|22":blueprintAssetDefaultType(m_variableType)?"Asset: asset:, shared:, global: or engine: path":!blueprintArrayElement(m_variableType).empty()?"Array: size:120 or JSON list [1,2,3]":"Strings without quotes; vectors use commas.";
                c.text(*m_font,defaultHelp,650,420,muted);
                variableButton(650,464,210,"Apply");variableButton(870,464,230,"Delete",!m_variableOld.empty());
                if(owner.rfind("behaviour:",0)==0&&!m_variableGlobal)
                {
                    const auto selectedField=std::find_if(rows.begin(),rows.end(),[&](const VariableRow& row){return !row.global&&row.field.name==m_variableOld;});
                    const bool selected=selectedField!=rows.end(),exposed=selected&&selectedField->field.exposed;
                    variableButton(650,510,450,exposed?"Expose on spawn: enabled":"Expose on spawn: disabled",
                        selected&&selectedField->explicitField&&!selectedField->inheritedExposure&&blueprintLiteralType(selectedField->field.type));
                }
                if(m_variableTypes)
                {
                    const auto types=variableTypeChoices();
                    for(size_t i=0;i<24&&m_variableTypeFirst+i<types.size();++i)
                    {const float yy=302+28*static_cast<float>(i%8),xx=650+150*static_cast<float>(i/8);c.rect(xx,yy,150,28,{0.24f,0.35f,0.48f,1});c.clip(xx+2,yy,146,28);c.text(*m_font,shorten(types[m_variableTypeFirst+i],19).c_str(),xx+5,yy+3,text);c.noClip();}
                }
                c.clip(170,576,940,25);c.text(*m_font,m_status.c_str(),170,576,text);c.noClip();
                c.text(*m_font,"Enter = Apply | Escape closes",640,601,muted,Align::Center);
            }
            else if(m_focus==15)
            {
                c.roundRect(160,68,980,584,8,studioChrome);
                const auto& selected=m_document.graphs[m_graph].nodes[m_selection];
                c.push();c.clip(180,82,470,34);c.text(*m_font,("EDIT NODE / "+title(selected)).c_str(),180,88,accent);c.pop();
                c.text(*m_font,"Colour",680,90,muted);c.roundRect(760,82,344,32,4,rgbColour(m_inspectorColour,{0.20f,0.34f,0.48f,1}));c.text(*m_font,m_inspectorColour?blueprintRGBHex(m_inspectorColour).c_str():"Default / Choose colour",932,88,text,Align::Center);
                c.text(*m_font,"Input / type",190,130,muted);c.text(*m_font,"Value",430,130,muted);c.text(*m_font,"State",920,130,muted);
                for(size_t i=m_inspectorFirst;i<std::min(m_inspectorFirst+9,m_inspectorRows.size());++i)
                {
                    const auto& row=m_inspectorRows[i];const float yy=156+44*static_cast<float>(i-m_inspectorFirst);
                    c.rect(180,yy,920,40,{0.15f,0.20f,0.27f,1});
                    c.push();c.clip(190,yy,225,40);c.text(*m_font,row.name.c_str(),190,yy+2,text);c.text(*m_font,row.type.c_str(),190,yy+20,muted);c.pop();
                    if(row.editable)c.roundRect(425,yy+4,480,32,4,i==m_inspectorRow?Color{0.26f,0.42f,0.59f,1}:Color{0.22f,0.28f,0.35f,1});
                    c.push();c.clip(430,yy,474,40);drawEntryText(c,(row.editable?m_inspectorDraft[i]:row.value).c_str(),435,yy+11,text,row.editable&&i==m_inspectorRow,i==0?"Default title":i==1?"Add comment...":nullptr,Align::Left,467);c.pop();
                    c.text(*m_font,m_inspectorChanged[i]?"Modified":row.origin.c_str(),920,yy+10,muted);
                }
                if(m_inspectorRows.empty())c.text(*m_font,"This node has no editable literal inputs.",190,175,muted);
                c.clip(180,556,920,40);c.paragraph(*m_font,m_status.c_str(),180,558,920,muted);c.noClip();
                c.text(*m_font,"Enter = Apply | Escape = Cancel",180,615,muted);
                c.roundRect(650,603,190,37,4,{0.38f,0.19f,0.23f,1});c.text(*m_font,"Delete Node",745,611,text,Align::Center);
                c.roundRect(850,603,130,37,4,{0.19f,0.4f,0.3f,1});c.text(*m_font,"Apply",915,611,text,Align::Center);
                c.roundRect(990,603,130,37,4,{0.22f,0.31f,0.43f,1});c.text(*m_font,"Cancel",1055,611,text,Align::Center);
            }
            else if(m_focus>=12&&m_focus<=14)
            {
                c.roundRect(260,230,760,220,8,studioChrome);c.text(*m_font,m_focus==12?(m_extractCollapsed?"COLLAPSE TO GRAPH":"COLLAPSE TO FUNCTION"):m_focus==13?"RENAME FUNCTION":"DUPLICATE FUNCTION",280,250,accent);
                c.rect(280,290,720,36,{0.24f,0.35f,0.48f,1});c.clip(286,290,708,36);drawEntryText(c,m_edit.c_str(),290,297,text,true);c.noClip();
                c.paragraph(*m_font,m_status.c_str(),280,340,720,muted);c.text(*m_font,"Enter = Apply | Escape = Cancel",280,409,muted);c.roundRect(720,400,120,36,4,{0.19f,0.4f,0.3f,1});c.text(*m_font,"Apply",780,407,text,Align::Center);c.roundRect(850,400,130,36,4,{0.22f,0.31f,0.43f,1});c.text(*m_font,"Cancel",915,407,text,Align::Center);
            }
            else if(m_focus==11)
            {
                c.roundRect(260,230,760,220,8,studioChrome);c.text(*m_font,"COMMENT TITLE",280,250,accent);c.roundRect(820,244,180,36,4,rgbColour(m_commentColour,{0.25f,0.37f,0.42f,1}));c.text(*m_font,"Change Colour",910,252,text,Align::Center);
                c.rect(280,290,720,36,{0.24f,0.35f,0.48f,1});c.clip(286,290,708,36);drawEntryText(c,m_edit.c_str(),290,297,text,true);c.noClip();
                c.paragraph(*m_font,m_status.c_str(),280,340,720,muted);c.text(*m_font,"Enter = Apply | Escape = Cancel",280,409,muted);c.roundRect(720,400,120,36,4,{0.19f,0.4f,0.3f,1});c.text(*m_font,"Apply",780,407,text,Align::Center);c.roundRect(850,400,130,36,4,{0.22f,0.31f,0.43f,1});c.text(*m_font,"Cancel",915,407,text,Align::Center);
            }
            else if(m_focus==9)
            {
                c.roundRect(200,226,880,240,9,studioChrome);
                c.text(*m_font,"FUNCTION SIGNATURE",220,245,accent);
                c.roundRect(220,285,840,36,4,{0.24f,0.35f,0.48f,1});
                c.clip(224,285,832,36);drawEntryText(c,m_edit.c_str(),230,293,text,true);c.noClip();
                c.paragraph(*m_font,"Format: float(amount:float, count:int) | void() for no return. Up to 8 parameters.",220,330,840,muted);
                c.paragraph(*m_font,m_status.c_str(),220,375,840,muted);
                c.text(*m_font,"Enter = Apply | Escape = Cancel",220,429,muted);c.roundRect(720,420,120,36,4,{0.19f,0.4f,0.3f,1});c.text(*m_font,"Apply",780,427,text,Align::Center);c.roundRect(850,420,130,36,4,{0.22f,0.31f,0.43f,1});c.text(*m_font,"Cancel",915,427,text,Align::Center);
            }
            else if(m_focus==6)
            {
                c.roundRect(340,226,600,224,9,studioChrome);
                c.text(*m_font,("INPUT: "+m_editPin+" ("+m_editType+")").c_str(),360,245,accent);
                if(m_inputEnum)studioCombo(c,*m_font,360,285,560,m_edit.empty()?"Select value...":m_edit);
                else if(m_inputComponents.empty())
                {
                    c.roundRect(360,285,560,36,4,{0.24f,0.35f,0.48f,1});
                    c.clip(364,285,552,36);drawEntryText(c,m_edit.c_str(),370,293,text,true,nullptr,Align::Left,544);c.noClip();
                }
                else
                {
                    const auto labels=blueprintInputComponentLabels(m_editType);const float width=560.f/static_cast<float>(labels.size());
                    for(size_t i=0;i<labels.size();++i)
                    {
                        const float xx=360+width*static_cast<float>(i);
                        c.text(*m_font,labels[i].c_str(),xx+6,282,muted);
                        c.roundRect(xx+2,303,width-4,34,4,i==m_inputComponent?Color{0.26f,0.42f,0.59f,1}:Color{0.17f,0.23f,0.31f,1});
                        c.push();c.clip(xx+5,303,width-10,34);drawEntryText(c,m_inputComponents[i].c_str(),xx+8,310,text,i==m_inputComponent,nullptr,Align::Left,width-15);c.pop();
                    }
                }
                c.paragraph(*m_font,m_status.c_str(),360,345,560,muted);
                c.roundRect(360,391,180,39,4,{0.22f,0.31f,0.43f,1});c.text(*m_font,"Reset value",450,400,text,Align::Center);
                if(m_editType=="Color"){c.roundRect(550,391,90,39,4,{0.22f,0.31f,0.43f,1});c.text(*m_font,"RGB / Hex",595,400,text,Align::Center);}
                c.roundRect(650,391,130,39,4,{0.19f,0.4f,0.3f,1});c.text(*m_font,"Apply",715,400,text,Align::Center);
                c.roundRect(790,391,130,39,4,{0.22f,0.31f,0.43f,1});c.text(*m_font,"Cancel",855,400,text,Align::Center);
                c.text(*m_font,"Enter = Apply | Escape = Cancel",360,431,muted);
                if(m_inputEnum&&m_inputEnumMenu)
                {
                    const size_t visible=std::min<size_t>(5,m_inputChoices.size());
                    for(size_t i=m_inputChoiceFirst;i<std::min(m_inputChoiceFirst+visible,m_inputChoices.size());++i)
                    {
                        const float yy=309+comboRowHeight*static_cast<float>(i-m_inputChoiceFirst);
                        studioComboOption(c,*m_font,360,yy,560,m_inputChoices[i],m_edit==m_inputChoices[i],
                            in(m_studioPointerX-modalX(),m_studioPointerY-modalY(),360,yy,920,yy+comboRowHeight));
                    }
                }
                else if(!m_inputEnum&&!m_inputChoices.empty())
                {
                    c.roundRect(340,450,600,178,8,studioChrome);c.text(*m_font,blueprintEnumChoices(m_editType).empty()?"Known named entities (scroll to choose)":"Enum values (scroll to choose)",360,451,accent);
                    for(size_t i=m_inputChoiceFirst;i<std::min(m_inputChoiceFirst+5,m_inputChoices.size());++i)
                    {
                        const float yy=472+28*static_cast<float>(i-m_inputChoiceFirst);
                        studioComboOption(c,*m_font,360,yy,560,m_inputChoices[i],m_edit==m_inputChoices[i],
                            in(m_studioPointerX-modalX(),m_studioPointerY-modalY(),360,yy,920,yy+comboRowHeight));
                    }
                }
            }
            else
            {
                c.roundRect(340,240,600,205,9,studioChrome);
                c.text(*m_font,"SAVE BLUEPRINT AS",360,260,accent);
                c.roundRect(360,300,560,36,4,{0.24f,0.35f,0.48f,1});
                c.clip(364,300,552,36);drawEntryText(c,m_edit.c_str(),370,308,text,true,"Type a new name...");c.noClip();
                c.paragraph(*m_font,m_status.c_str(),360,351,560,muted);
                c.text(*m_font,"Enter = Apply | Escape = Cancel",360,409,muted);c.roundRect(720,400,120,36,4,{0.19f,0.4f,0.3f,1});c.text(*m_font,"Apply",780,407,text,Align::Center);c.roundRect(850,400,70,36,4,{0.22f,0.31f,0.43f,1});c.text(*m_font,"Cancel",885,407,text,Align::Center);
            }
            if(m_rgbOpen)drawRGB(c);
            c.pop();
            if(visualTabOpen()){drawGraphTabs(c);if(m_visualWorkspace){c.rect(0,38,kWidth,32,studioChrome);drawWorkspaceModes(c);drawWorkspaceAction(c,504,100,"Play test",true);drawWorkspaceAction(c,610,132,"Export project",false);if(m_widgetDesigner){drawWorkspaceAction(c,8,116,"Link to screen",false);drawWorkspaceAction(c,130,116,"New widget",false);}}}
        }
        drawStudioMenu(c);
        drawClassEdit(c);
        drawOutput(c);
        if(!m_notice.empty())
        {
            c.rect(0,0,kWidth,kHeight,{0,0,0,0.62f});c.push();c.translate(modalX(),modalY());
            c.roundRect(300,220,680,250,8,{0.16f,0.18f,0.22f,1});c.text(*m_font,"BLUEPRINT STUDIO",325,243,accent);
            c.paragraph(*m_font,m_notice.c_str(),325,285,630,text);c.roundRect(780,405,170,38,4,studioAction);c.text(*m_font,"OK",865,414,text,Align::Center);c.pop();
        }
    }
}

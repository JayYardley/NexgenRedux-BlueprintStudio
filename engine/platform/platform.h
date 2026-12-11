#pragma once

#include "base/memory.h"
#include "base/types.h"

#include <string>
#include <vector>
#include <utility>
#include <stdio.h>
#include <string.h>

namespace nx
{
    struct WindowDesc
    {
        const char* title = "Nexgen Redux";
        u32 width = 1280;
        u32 height = 720;
        bool hidden = false;
    };

    // A whole file. The byte after the end is always 0, so text can be used as a string.
    struct FileData : NonCopyable
    {
        u8* data = nullptr;
        size_t size = 0;

        ~FileData() { memFree(data); }

        void clear()
        {
            memFree(data);
            data = nullptr;
            size = 0;
        }

        // Takes ownership of size + 1 bytes from memAlloc.
        void take(u8* bytes, size_t length)
        {
            memFree(data);
            data = bytes;
            size = length;
            data[size] = 0;
        }
    };

    enum class Key : u8
    {
        None,
        A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
        Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
        Up, Down, Left, Right, Space, Enter, Escape, Tab, Backspace, Shift, Control, Alt, Delete,
        Count
    };

    enum class Button : u8
    {
        Up, Down, Left, Right, Start, Back, LeftStick, RightStick,
        A, B, X, Y,
        LeftShoulder, RightShoulder,  // White and Black on the original Xbox
        Count
    };

    constexpr u32 kMaxPads = 4;

    struct Gamepad
    {
        bool connected = false;
        u32 buttons = 0;                               // one bit per Button
        float leftX = 0, leftY = 0, rightX = 0, rightY = 0;  // -1 to 1, y up, dead zone removed
        float leftTrigger = 0, rightTrigger = 0;       // 0 to 1

        bool down(Button b) const { return (buttons & (1u << static_cast<u32>(b))) != 0; }
    };

    // What is held right now.
    struct InputState
    {
        bool keys[static_cast<size_t>(Key::Count)] = {};
        float mouseX = 0, mouseY = 0;  // pixels from the top left
        float wheel = 0;               // turned since the start: up is more
        float wheelX = 0;              // tilted, or a pad swiped, since the start: right is more
        float turnX = 0, turnY = 0;    // how far the mouse has moved since the start, in pixels, even where the pointer can't
        static constexpr u32 kMouseButtons = 5;
        bool mouseButtons[kMouseButtons] = {};  // left, right, middle, back, forward

        // A key or button pressed and let go between two frames is still seen held for the one frame. Platforms call
        // press() and pressButton() as presses and releases come, and settle() before taking each frame's events.
        bool keyFresh[static_cast<size_t>(Key::Count)] = {}, keyLetGo[static_cast<size_t>(Key::Count)] = {};
        bool buttonFresh[kMouseButtons] = {}, buttonLetGo[kMouseButtons] = {};

        void press(Key key, bool down)
        {
            const size_t k = static_cast<size_t>(key);
            if (key == Key::None || k >= static_cast<size_t>(Key::Count))
            {
                return;
            }
            if (down)
            {
                // A key repeating while held isn't a new press.
                keyFresh[k] = !keys[k] || keyFresh[k];
                keyLetGo[k] = false;
                keys[k] = true;
            }
            else if (keyFresh[k])
            {
                keyLetGo[k] = true;   // held for the one frame
            }
            else
            {
                keys[k] = false;
            }
        }

        void pressButton(u32 button, bool down)
        {
            if (button >= kMouseButtons)
            {
                return;
            }
            if (down)
            {
                buttonFresh[button] = !mouseButtons[button] || buttonFresh[button];
                buttonLetGo[button] = false;
                mouseButtons[button] = true;
            }
            else if (buttonFresh[button])
            {
                buttonLetGo[button] = true;
            }
            else
            {
                mouseButtons[button] = false;
            }
        }

        // What was let go in the frame it was pressed in has now been seen held, once.
        void settle()
        {
            for (size_t k = 0; k < static_cast<size_t>(Key::Count); k++)
            {
                keys[k] = keys[k] && !keyLetGo[k];
            }
            for (u32 b = 0; b < kMouseButtons; b++)
            {
                mouseButtons[b] = mouseButtons[b] && !buttonLetGo[b];
            }
            memset(keyFresh, 0, sizeof(keyFresh));
            memset(keyLetGo, 0, sizeof(keyLetGo));
            memset(buttonFresh, 0, sizeof(buttonFresh));
            memset(buttonLetGo, 0, sizeof(buttonLetGo));
            // Touches the same: one lifted in the frame it came in has been seen once, and goes.
            for (u32 i = 0; i < touchCount;)
            {
                if (touches[i].letGo)
                {
                    removeTouch(i);
                    continue;
                }
                touches[i].fresh = false;
                i++;
            }
        }

        // Everything let go at once, as when the window loses focus.
        void releaseAll()
        {
            memset(keys, 0, sizeof(keys));
            memset(mouseButtons, 0, sizeof(mouseButtons));
            memset(keyFresh, 0, sizeof(keyFresh));
            memset(keyLetGo, 0, sizeof(keyLetGo));
            memset(buttonFresh, 0, sizeof(buttonFresh));
            memset(buttonLetGo, 0, sizeof(buttonLetGo));
        }

        bool hasMouse = false;
        // The button held on the original Xbox's DVD remote: its code, 0 for none.
        u32 remote = 0;
        Gamepad pads[kMaxPads];
        // What each pad is, as the system or the pad database says: "Xbox controller", "PS4 Controller". Empty if not known.
        char padNames[kMaxPads][48] = {};
        void namePad(u32 pad, const char* name)
        {
            if (pad < kMaxPads)
            {
                snprintf(padNames[pad], sizeof(padNames[pad]), "%s", name ? name : "");
            }
        }
        // Fingers on a touch screen now, in the order they came: each keeps its id while it stays down.
        struct Touch
        {
            u32 id = 0;
            float x = 0, y = 0;   // pixels from the top left
            bool fresh = false;   // come in since the last settle()
            bool letGo = false;   // lifted in the frame it came in: kept for that frame, as a quick key press is
        };
        static constexpr u32 kTouches = 10;
        Touch touches[kTouches];
        u32 touchCount = 0;

        void touch(u32 id, float x, float y, bool down)
        {
            for (u32 i = 0; i < touchCount; i++)
            {
                if (touches[i].id == id)
                {
                    if (down)
                    {
                        touches[i].x = x;
                        touches[i].y = y;
                        touches[i].letGo = false;
                    }
                    else if (touches[i].fresh)
                    {
                        touches[i].letGo = true;   // a tap quicker than a frame: down until the frame has seen it
                    }
                    else
                    {
                        removeTouch(i);
                    }
                    return;
                }
            }
            if (down && touchCount < kTouches)
            {
                touches[touchCount++] = { id, x, y, true, false };
            }
        }
        void removeTouch(u32 i)
        {
            for (u32 k = i + 1; k < touchCount; k++)
            {
                touches[k - 1] = touches[k];
            }
            touchCount--;
        }
        // What a keyboard types, after layouts and Shift: the latest, round and round. Backspace is 8, Enter 13.
        static constexpr u32 kTyped = 32;
        u32 typed[kTyped] = {};
        u32 typedCount = 0;            // ever

        void type(u32 code)
        {
            typed[typedCount % kTyped] = code;
            typedCount++;
        }
    };

    // Sticks rarely rest at exactly zero: ignores the middle and stretches the rest to 0..1.
    inline float removeDeadZone(float value)
    {
        constexpr float dead = 0.24f;
        const float size = value < 0 ? -value : value;
        if (size < dead)
        {
            return 0;
        }
        const float scaled = (size - dead) / (1.0f - dead);
        const float limited = scaled > 1 ? 1 : scaled;
        return value < 0 ? -limited : limited;
    }

    // Everything the engine needs from an operating system or console.
    // Names of files that players bring are small letters, digits, dots, dashes and lines.
    inline char plainLetter(char c)
    {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-' ? c : '_';
    }

    // The generic drop receiver must never replace Studio's managed or recovery files.
    // Stage reserved names under a distinct, portable import name.
    inline bool protectedBlueprintDrop(const std::string& name)
    {
        return name.rfind("blueprint-project-",0)==0||name.rfind("blueprint-recovery",0)==0||
            (name.size()>=8&&name.compare(name.size()-8,8,".bp.json")==0);
    }
    inline std::string blueprintDropName(const std::string& name,unsigned attempt)
    {
        std::string staged=name;
        if(name.rfind("blueprint-project-",0)==0||name.rfind("blueprint-recovery",0)==0)staged="import-"+name;
        if(!attempt)return staged;
        size_t extension=staged.rfind('.');
        if(staged.size()>=8&&staged.compare(staged.size()-8,8,".bp.json")==0)extension=staged.size()-8;
        if(extension==std::string::npos)extension=staged.size();
        staged.insert(extension,"-"+std::to_string(attempt+1));
        return staged;
    }

    // The pointer's look over the window.
    enum class PointerShape : u8 { Arrow, Hand, Text, Crosshair, Wait, Move, ResizeAcross, ResizeUpDown, NotAllowed, Count };

    // How Windows 11 draws a window's frame. Colours are 0xRRGGBB, or kSystem for the system's own.
    struct TitleBar
    {
        static constexpr u32 kSystem = 0xFFFFFFFFu;
        static constexpr u32 kNone = 0xFFFFFFFEu;   // a border that isn't drawn
        enum class Corners : u8 { System, Square, Round, SmallRound };
        enum class Backdrop : u8 { System, None, Mica, Acrylic, Tabbed };

        int dark = -1;                 // -1 as the system's apps are, 0 light, 1 dark
        u32 back = kSystem, text = kSystem, border = kSystem;
        Corners corners = Corners::System;
        Backdrop backdrop = Backdrop::System;
    };

    // Data-only native tool colours, in 0xRRGGBB. Backends own their OS resources;
    // appearance changes do not replace the panel's selection or editing state.
    struct StudioPanelPalette
    {
        u32 background=0x16181Cu,text=0xE8EDF2u,muted=0xA8B0BDu,accent=0x7DBDFFu;
        u32 field=0x13161Au,raised=0x282C32u,border=0x414852u;
        u32 action=0x29405Eu,selected=0x304A6Eu;
        bool dark=true;
        bool operator==(const StudioPanelPalette&) const = default;
    };

    // A modeless desktop tool shares the workspace's single remote connection.
    enum class StudioDebugAction : u8 { None, Connect, Disconnect, PauseResume, StepOver, StepInto, StepOut, Trace, Sync, Locate, Follow, Preview, Actors, LiveUpdate, Deploy, SaveWatches, Scan, BuildTitle, UpdateTitle, LaunchTitle, CancelScan, SetAddress, Close, ScanFtp };
    struct StudioDebugView
    {
        std::string address,watchNames,summary,scanStatus;
        bool scanning=false;
        std::vector<std::string> deployFields{},deployScreens{};
        std::string deployContext{},deployStatus{},deployStart{};
        bool deployBusy=false,deployReady=false,deployUpdate=false,deployLaunch=false;
        bool active=false,ready=false,paused=false,trace=false,traceSupported=false,follow=false,sourceIdentity=false,preview=false,actors=false,liveUpdate=false,canNavigate=false,watches=false;
        StudioPanelPalette palette{};
    };
    inline bool studioDebugActionEnabled(StudioDebugAction action,const StudioDebugView& view)
    {
        const bool paused=view.ready&&view.paused;
        switch(action)
        {
            case StudioDebugAction::Connect:case StudioDebugAction::Scan:return !view.active&&!view.scanning;
            case StudioDebugAction::CancelScan:return view.scanning;
            case StudioDebugAction::ScanFtp:return !view.active&&!view.scanning&&!view.deployBusy&&view.canNavigate;
            case StudioDebugAction::SetAddress:return !view.active&&!view.scanning;
            case StudioDebugAction::Close:return true;
            case StudioDebugAction::Disconnect:return view.active;
            case StudioDebugAction::PauseResume:return view.ready;
            case StudioDebugAction::StepOver:case StudioDebugAction::StepInto:case StudioDebugAction::StepOut:return paused;
            case StudioDebugAction::Trace:return view.ready&&view.traceSupported;
            case StudioDebugAction::Sync:return view.ready&&view.sourceIdentity;
            case StudioDebugAction::Locate:return paused&&view.canNavigate;
            case StudioDebugAction::Follow:return view.ready;
            case StudioDebugAction::Preview:return view.ready&&view.preview&&view.canNavigate;
            case StudioDebugAction::Actors:return view.ready&&view.actors&&view.canNavigate;
            case StudioDebugAction::LiveUpdate:return view.liveUpdate&&view.canNavigate;
            case StudioDebugAction::Deploy:return view.canNavigate;
            case StudioDebugAction::SaveWatches:return view.watches;
            case StudioDebugAction::BuildTitle:return view.canNavigate&&!view.deployBusy&&!view.scanning&&view.deployReady;
            case StudioDebugAction::UpdateTitle:return view.canNavigate&&!view.deployBusy&&!view.scanning&&view.deployUpdate;
            case StudioDebugAction::LaunchTitle:return view.canNavigate&&!view.deployBusy&&view.deployLaunch;
            default:return false;
        }
    }
    struct StudioDebugCommand
    {
        StudioDebugAction action=StudioDebugAction::None;
        std::string text;
        std::vector<std::string> fields{};
        std::string context{},screen{};
    };
    // Native floating tools use stable document keys, not pointers or a second project.
    enum class StudioPanel : u8 { Windows, Graphs, Components, Variables, Nodes, Details, Content, WidgetHierarchy, WidgetPalette, WidgetDetails, SceneOutliner, SequenceKeys, SceneDetails, ActorComponents, ActorDetails, WidgetAnimation, EditorSettings, Lighting, ClassDefaults, ClassSettings, Events, Count };
    struct StudioPanelChoice
    {
        std::string label,value;
        bool operator==(const StudioPanelChoice&) const = default;
    };
    struct StudioPanelRow
    {
        std::string key,label,value;
        bool editable=false;
        // Optional typed draft metadata. Existing platforms may still edit the
        // canonical text value. The workspace remains the validation authority.
        std::vector<std::string> axes{},components{};
        std::vector<StudioPanelChoice> choices{};
        bool operator==(const StudioPanelRow&) const = default;
    };
    inline bool studioPanelHasComponents(const StudioPanelRow& row)
    {return row.editable&&!row.axes.empty()&&row.axes.size()<=4&&row.axes.size()==row.components.size()&&row.choices.empty();}
    inline bool studioPanelJoinComponents(const StudioPanelRow& row,const std::vector<std::string>& components,std::string& result)
    {
        if(!studioPanelHasComponents(row)||components.size()!=row.axes.size())return false;
        std::string joined;
        for(const auto& component:components)
        {
            if(component.empty()||component.find(',')!=std::string::npos)return false;
            if(!joined.empty())joined+=',';
            joined+=component;
        }
        result=std::move(joined);return true;
    }
    inline std::string studioPanelChoiceLabel(const StudioPanelRow& row,const std::string& value)
    {
        for(const auto& choice:row.choices)if(choice.value==value)return choice.label;
        return value.empty()?"Select value...":value;
    }
    struct StudioPanelView
    {
        std::string title,context,help,action;
        std::vector<StudioPanelRow> rows;
        bool enabled=false;
        StudioPanelPalette palette{};
    };
    // The native settings panels share the same limits and slider mapping.
    struct StudioPanelRange
    {
        double low=0,high=0;
        bool curved=false;
        bool enabled() const {return high>low;}
        double value(double fraction) const
        {
            fraction=fraction<0?0:fraction>1?1:fraction;
            if(curved)fraction=fraction*fraction*fraction;
            const double result=low+(high-low)*fraction;
            return curved?result:static_cast<double>(static_cast<int>(result+0.5));
        }
        double position(double current) const
        {
            double fraction=(current-low)/(high-low);
            fraction=fraction<0?0:fraction>1?1:fraction;
            if(!curved)return fraction;
            double a=0,b=1;
            for(unsigned i=0;i<20;++i){const double mid=(a+b)*0.5;if(mid*mid*mid<fraction)a=mid;else b=mid;}
            return (a+b)*0.5;
        }
    };
    inline StudioPanelRange studioPanelRange(const StudioPanelView& view,const StudioPanelRow* row)
    {
        if(!view.enabled||!row||!row->editable)return {};
        if(view.context=="preview-lighting"||view.context.rfind("preview-lighting/",0)==0)
        {
            if(row->key=="raySamples")return {1,16,false};
            if(row->key=="raySun")return {0,20,false};
            if(row->key=="rayLight"||row->key=="rayRadius")return {0,10,false};
            if(row->key=="aoRadius")return {0.05,10,false};
            if(row->key=="ssrStrength"||row->key=="aoStrength"||row->key=="exposure")return {0,1,false};
            if(row->key=="exposureRange"||row->key=="scene:exposureRange")return {1,8,false};
            if(row->key=="scene:reflections"||row->key=="scene:ao"||row->key=="scene:exposure"||row->key=="scene:shadows"||row->key=="scene:bakeBounce")return {0,1,false};
            if(row->key=="scene:aoRadius")return {0.05,10,false};
            if(row->key=="scene:sun"||row->key=="scene:ambient")return {0,4,false};
            if(row->key=="scene:shadowDistance")return {1,500,false};
            return {};
        }
        if(view.context!="editor-settings")return {};
        if(row->key=="fov")return {30,100,false};
        if(row->key=="speed")return {0.1,2000,true};
        if(row->key=="interval")return {0,3600,true};
        if(row->key=="density")return {0,3,false};
        if(row->key=="wires")return {0,2,false};
        if(row->key=="appearanceWireWidth")return {1,3,false};
        return {};
    }
    // Editor preference defaults are shared by the native panels and command handler.
    inline const char* studioSettingDefault(const std::string& key)
    {
        if(key=="appearanceTheme"||key=="appearanceVision"||key=="density"||key=="wires"||key=="plane")return "0";
        if(key=="appearanceAccent")return "Default";
        if(key=="appearanceWireWidth")return "1";
        if(key=="fov")return "55";
        if(key=="speed")return "12";
        if(key=="interval")return "2";
        if(key=="freeLook"||key=="sky"||key=="grid"||key=="selectedCollision"||key=="yaw"||key=="confirm")return "On";
        if(key=="appearanceShapes"||key=="pitch"||key=="projectAutosave")return "Off";
        return nullptr;
    }
    inline std::vector<std::string> studioSettingChoices(const std::string& key)
    {
        if(key=="appearanceTheme")return {"Dark","Light","Neutral grey","Xbox green","High contrast"};
        if(key=="appearanceVision")return {"Standard","Protanopia-friendly","Deuteranopia-friendly","Tritanopia-friendly"};
        if(key=="appearanceWireWidth")return {"Normal","Bold","Heavy"};
        if(key=="density")return {"Auto","100%","125%","150%"};
        if(key=="wires")return {"Curved","Orthogonal","Straight"};
        return {};
    }
    inline std::string studioSettingDisplay(const StudioPanelRow& row)
    {
        const auto choices=studioSettingChoices(row.key);
        if(row.key=="density"||row.key=="wires"||row.key=="appearanceWireWidth")
        {
            for(size_t i=0;i<choices.size();++i)
                if(row.value==std::to_string(i+(row.key=="appearanceWireWidth"?1u:0u)))return choices[i];
        }
        return row.value;
    }
    enum class StudioPanelAction : u8 { None, Close, Activate, Apply, Reset };
    struct StudioPanelCommand
    {
        StudioPanelAction action=StudioPanelAction::None;
        std::string context,key,value;
    };
    inline bool studioPanelCommandMatches(const StudioPanelCommand& command,const StudioPanelView& view)
    {
        if(!view.enabled||command.context!=view.context||
            (command.action!=StudioPanelAction::Apply&&command.action!=StudioPanelAction::Activate&&command.action!=StudioPanelAction::Reset))return false;
        for(const auto& row:view.rows)
            if(row.key==command.key)
            {
                if(command.action==StudioPanelAction::Reset)return view.context=="editor-settings"&&studioSettingDefault(row.key)!=nullptr;
                if(command.action!=StudioPanelAction::Apply)return !view.action.empty();
                if(!row.editable)return false;
                if(row.choices.empty())return true;
                for(const auto& choice:row.choices)if(choice.value==command.value)return true;
                return false;
            }
        return false;
    }
    class Platform
    {
    public:
        virtual ~Platform() = default;

        // Does nothing where there is only the one screen.
        virtual bool openWindow(const WindowDesc& desc) = 0;
        virtual void* nativeWindow() = 0;

        // Handles pending events and reads the input devices. False once asked to close.
        virtual bool pumpEvents() = 0;
        virtual const InputState& input() const = 0;

        // High-resolution time since start-up.
        virtual double seconds() = 0;
        virtual void sleep(double seconds) = 0;

        // Path is UTF-8, relative to the media folder, and uses '/'. May be called from any thread.
        virtual bool readFile(const char* path, FileData& out, MemTag tag) = 0;

        // Changes when the file does; 0 if it can't be told (consoles). May be called from any thread.
        virtual u64 fileTime(const char* path) = 0;

        // Small files that the player keeps: settings and scores. Names are plain, like "settings".
        virtual bool loadSave(const char* name, FileData& out) = 0;
        // Over a file in the media, while developing. False where it can't be.
        virtual bool writeFile(const char*, const void*, size_t) { return false; }
        // Development exports: exclusively create a directory under own/, with validated relative components.
        virtual bool createOwnFolder(const char*) { return false; }
        // Desktop-only, no shell; secret delivered through child stdin.
        virtual bool blueprintOwnPath(const char*,std::string&) { return false; }
        // Move one managed project manifest to a non-overwriting archive in own/.
        virtual bool archiveBlueprintProject(const char*,const char*) { return false; }
        virtual bool startBlueprintProcess(const std::string&,const std::vector<std::string>&,const std::string&) { return false; }
        // -2 absent, -1 running, otherwise exit code.
        virtual int pollBlueprintProcess() { return -2; }
        virtual bool openStudioDebugger(const StudioDebugView&) { return false; }
        virtual StudioDebugCommand updateStudioDebugger(const StudioDebugView&) { return {}; }
        virtual void closeStudioDebugger() {}
        virtual bool openStudioPanel(StudioPanel,const StudioPanelView&) {return false;}
        virtual StudioPanelCommand updateStudioPanel(StudioPanel,const StudioPanelView&) {return {};}
        virtual void closeStudioPanel(StudioPanel) {}
        virtual void closeStudioPanels() {}
        // Exclusive desktop authoring lease for the current own/ directory.
        // Released by the OS if the process exits unexpectedly.
        virtual bool acquireBlueprintLease() { return false; }
        virtual void releaseBlueprintLease() {}
        virtual bool writeSave(const char* name, const void* data, size_t size) = 0;
        virtual void removeSave(const char* name) = 0;
        // Somewhere else for them, so that a trial leaves the player's own alone. False if there is no such place.
        virtual bool setSaveFolder(const char*) { return false; }
        // When one was last written, in seconds since 1970; 0 if there is none, or it can't be told.
        virtual u64 saveTime(const char*) { return 0; }

        // A Windows or Xbox file time, in seconds since 1970.
        static u64 secondsOfFileTime(u64 time) { return time > 116444736000000000ull ? (time - 116444736000000000ull) / 10000000u : 0; }
        // Whether a name in the saves' folder is a save that begins so; if it is, the save's name.
        static bool isSave(const char* file, const char* prefix, std::string& name)
        {
            const size_t length = strlen(file), start = strlen(prefix);
            if (length < start + 4 || strncmp(file, prefix, start) != 0 || strcmp(file + length - 4, ".sav") != 0)
            {
                return false;
            }
            name.assign(file, length - 4);
            return true;
        }

        // Calls back with the name of each folder, or each file, directly inside one.
        using FolderCallback = void (*)(const char* name, void* user);
        virtual void list(const char* path, bool folders, FolderCallback callback, void* user) = 0;
        void listFolders(const char* path, FolderCallback callback, void* user) { list(path, true, callback, user); }
        // The names of the saves that begin so, as loadSave() takes them.
        virtual void listSaves(const char*, FolderCallback, void*) {}

        // Files that the player brought: in the folder "own", which is beside the saves, or in the media on the
        // original Xbox. Those that have just been dropped on the window are put there, and are told of once.
        virtual bool takeDropped(std::string&) { return false; }

        // The pointer is hidden and kept in the window, for looking about with the mouse. Let go when the window is left.
        virtual void lockMouse(bool) {}
        // The pointer put somewhere, in pixels from the window's top left. False where it can't be.
        virtual bool movePointer(float, float) { return false; }
        // The window's own picture, in the task bar and on its title: RGBA, rows from the top.
        virtual bool setIcon(const u8*, u32, u32) { return false; }
        // Where the window's top left is on the desktop, and moving it there.
        virtual bool windowPlace(int&, int&) { return false; }
        virtual bool setWindowPlace(int, int) { return false; }
        // Whether a window there, so big, would be seen: on a display that is still there. True where it can't be told.
        virtual bool onScreen(int, int, u32, u32) const { return true; }
        // The smallest the player may make it, in pixels: 0 for no less than the system's own.
        virtual bool setMinimumSize(u32, u32) { return false; }
        virtual bool setMaximised(bool) { return false; }
        virtual bool maximised() const { return false; }
        // How many times a second the display the window is on is drawn; 0 where it can't be said.
        virtual float refreshRate() { return 0; }
        // The system's own dialog for a file, waited for. To open: the file is brought in as the player's own, and its name
        // there given back ("own:name"). To save: where it goes is kept for writeChosen, and its name given back. Empty
        // if nothing was chosen, or there is no such dialog. kinds is the endings it may have, as "png;jpg".
        virtual std::string chooseFile(const char*, const char*, bool, const char*) { return {}; }
        // Writes the whole of a file where the player last chose to save one. False if they haven't.
        virtual bool writeChosen(const void*, size_t) { return false; }
        // The system's own dialog for a folder, waited for: each file directly in it is brought in as the player's own, as
        // chooseFile brings one, and their names given back ("own:name"). None if nothing was chosen.
        virtual std::vector<std::string> chooseFolder(const char*) { return {}; }
        // A web address, file or folder opened by what the system opens it with, where the machine layer (machines.h)
        // has none: Android and the web. False where it can't be.
        virtual bool openOutside(const char*) { return false; }
        // The machine's battery, 0 to 100, and whether it is charging, where the machine layer has none: -1 without one,
        // or where it can't be told (yet: the web is told a moment after it is first asked).
        virtual int battery(bool& charging) { charging = false; return -1; }
        // A notice from the system, outside the game's window.
        virtual bool notify(const char*, const char*) { return false; }
        // Keeps the screen on and the machine awake meanwhile, as a film or a long wait wants.
        virtual void keepAwake(bool) {}
        // Which way round a phone or tablet is held for the game: 0 either, as the player lets it turn; 1 on its side
        // (landscape); 2 upright (portrait); each either way up. False where the screen doesn't turn.
        virtual bool setOrientation(int) { return false; }
        // Whether the microphone may be listened to. Where the player must say so first (Android), it asks them, once,
        // and is false until they have.
        virtual bool mayListen() { return true; }
        // Words said aloud by the system's own voice, over any said before; and stopped.
        virtual bool say(const char*) { return false; }
        virtual void stopSaying() {}
        // How full a pad's battery is, 0 to 100; -1 if it has none, or it can't be told.
        virtual int padBattery(u32) const { return -1; }
        // Saves to another of the console's storage devices, as the player chose: a 360's device. False where it can't.
        virtual bool moveSaves(u32) { return false; }
        // What a pad is, as the system says: on the original Xbox its subtype (1 a controller, 0x10 a wheel, 0x20 an
        // arcade stick, 0x30 a flight stick, 0x50 a light gun, 0x80 a dance pad...). -1 where it can't be told.
        virtual int padKind(u32) const { return -1; }
        // Where a light gun's shots fall, put right: its middle and its top left, as the system takes them.
        virtual bool calibrateLightGun(u32, int, int, int, int) { return false; }
        // A pad's motors, 0 to 1: the heavy, slow one and the light, quick one. They run until told otherwise.
        virtual void rumble(u32, float, float) {}
        // The motors in a pad's triggers, 0 to 1, left and right, as an Xbox One pad has them. Where there are none, nothing.
        virtual void rumbleTriggers(u32, float, float) {}
        // The system's own keyboard on the screen, while something is typed into without a pad: what is typed on it
        // comes as typing from keys does. Where there is none, or it isn't wanted, nothing.
        virtual void showKeyboard(bool) {}
        // How much of the window, in pixels from its bottom, that keyboard covers now: 0 where it covers none.
        virtual float keyboardCover() { return 0; }
        // A short click felt under the thumb, as a control on the screen is pressed, where there is a motor for it.
        virtual void click() {}
        // Called when the system is about to put the app to sleep (true), and when it has woken it (false), from inside
        // pumpEvents: the app is frozen as soon as it returns, so what must be kept is written then. Where the system
        // never does, it is never called.
        using SleepHandler = void (*)(void* user, bool asleep);
        virtual void onSleep(SleepHandler, void*) {}
        // Whether the engine draws the mouse pointer, where nothing else does, and it is to be seen now.
        virtual bool drawsPointer() const { return false; }
        // A phone or tablet: played by touch, seldom with a pad or keys.
        virtual bool handheld() const { return false; }

        // Physical memory in bytes; 0 if unknown.
        virtual u64 totalMemory() = 0;
        virtual u64 freeMemory() = 0;

        virtual const char* name() const = 0;

        // The window, on a desktop. Elsewhere there is only the one screen: false, and nothing happens.
        virtual bool setFullscreen(bool) { return false; }
        virtual bool fullscreen() const { return false; }
        virtual void setTitle(const char*) {}
        // Windows 11's frame: dark or light, colours, corners and backdrop. False where it can't be, wholly or in part
        // (Windows 10 has only dark and light, and other systems none of it).
        virtual bool setTitleBar(const TitleBar&) { return false; }
        // Temporary editor chrome, independent of script-owned frame settings.
        virtual void setEditorChrome(bool) {}
        // Its inside, in pixels, while it isn't full-screen.
        virtual bool setWindowSize(u32, u32) { return false; }
        virtual void setPointer(PointerShape) {}
        // A picture as the pointer, RGBA, top row first, pointing with hotX, hotY; nullptr for the shapes again. False
        // where the system can't show one: the engine draws it then, with the system's own hidden.
        virtual bool setPointerPicture(const u8*, u32, u32, u32, u32) { return false; }
        virtual void hidePointer(bool) {}
        virtual bool focused() const { return true; }
        // Whether the window can be seen at all: not while it is minimised, or on UWP hidden before it is put to sleep.
        virtual bool visible() const { return true; }
        // The displays there are, each's size in pixels, and the one the window is most on. A console's is its screen.
        virtual u32 displayCount() { return 1; }
        virtual bool displaySize(u32, u32&, u32&) { return false; }
        virtual u32 currentDisplay() { return 0; }
        // How many pixels the system draws for one of a plain display's: 1 at 96 dots an inch, 2 on a Retina display.
        virtual float dpiScale() { return 1; }
        // Whether the player has just asked to close the window, with its close button: told once. The app then quits,
        // unless a screen keeps it open. Where that can't be stopped, pumpEvents() is false instead.
        virtual bool takeClose() { return false; }
        // Waits for it to be answered: true for OK or yes. False at once where there are none.
        virtual bool showMessage(const char*, const char*, bool) { return false; }
        // The system's own clipboard; false where there is none, and the engine keeps one of its own.
        virtual bool clipboard(std::string&) { return false; }
        virtual bool setClipboard(const char*) { return false; }
        // Language and region as the system is set: "en-GB", or "en" where there is no region. Empty if unknown.
        virtual std::string locale() { return std::string(); }
        // Threads that can run at once.
        virtual u32 processors() { return 1; }
        // The time of day where the machine is, as it is set. False if it can't be told.
        virtual bool localTime(u32&, u32&, u32&) { return false; }
    };

    // nullptr on failure, after logging why. Release with nx::destroy.
    Platform* createPlatform();
}

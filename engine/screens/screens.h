#pragma once

#include "bindings/bindings.h"

class asIScriptObject;
class asIScriptFunction;

#include <string>
#include <vector>

namespace nx
{
    // A screen that can be opened: a folder with a screen.json and a main.as.
    struct ScreenInfo
    {
        char id[48] = {};
        char title[64] = {};
        char description[160] = {};
        char category[32] = {};
        char demo[400] = {};  // what to press when it is shown off by itself
        float seconds = 0;    // and for how long, if it needs more than the others
        int order = 0;
    };

    // The stack of open screens. Each has its own script module and its own hold on assets, and closing
    // one lets go of everything it had. The engine's menu can always be reached, and a script error
    // stops only the screen it happened in.
    class Screens : NonCopyable
    {
    public:
        ~Screens() { shutdown(); }

        // Folder holds one folder per screen. The first screen opened is the home screen.
        bool init(Services& services, const char* folder, const char* home);
        void shutdown();

        // Requests; carried out by applyChanges().
        void push(const char* id);
        void pop();
        void replace(const char* id);
        void home();
        void restart();

        // Restarts the current screen if its script file has changed. For development.
        void reloadChanged();
        // In-memory development override for one active screen. Disk is unchanged.
        std::string liveFingerprint() const;
        bool applyLiveSource(const std::string& screen,const std::string& expected,const std::string& code,std::string& error);

        // One fixed step, then any changes it asked for.
        void update(float dt);
        void draw();

        u32 depth() const { return m_depth; }
        const char* current() const { return m_depth ? m_stack[m_depth - 1].info.id : ""; }
        u32 liveWorldEpoch()const{return m_depth?m_stack[m_depth-1].group:0;}
        World* liveWorld()const{return m_depth?m_stack[m_depth-1].world:nullptr;}
        bool menuOpen() const { return m_menuOpen; }
        bool loading() const { return m_depth && m_stack[m_depth - 1].loading; }
        bool failed() const { return m_depth && m_stack[m_depth - 1].failed; }
        const char* error() const { return m_depth ? m_stack[m_depth - 1].error : ""; }
        // The script's object of the screen on top, or nullptr.
        asIScriptObject* object() const { return m_depth ? m_stack[m_depth - 1].object : nullptr; }
        bool quitRequested() const { return m_quit; }
        // Off where closing the app makes no sense.
        void setCanQuit(bool can) { m_canQuit = can; }
        // Native desktop host may supply an optional development-tool action.
        void setBlueprintLauncher(bool (*launch)()) { m_blueprintLauncher = launch; }
#ifdef NX_DESKTOP_BLUEPRINT
        void setBlueprintProjectLauncher(bool (*launch)()) { m_blueprintProjectLauncher=launch; }
#endif
        // A deferred native workspace launch can fail after the menu has closed.
        void blueprintLaunchFailed() { setMenu(true); m_blueprintError = true; }
        // The desktop workspace takes input while the home screen stays paused.
        void setDevelopmentPaused(bool paused) { setMenu(paused); }

#ifdef NX_DESKTOP_BLUEPRINT
        // Desktop authoring only: transient screen, no files staged or replaced.
        struct PreviewScreen { ScreenInfo info; std::string source; std::string manifest{}; };
        bool startPreview(const std::string& source, std::string& error);
        bool startProjectPreview(const std::vector<PreviewScreen>& screens,const std::string& start,std::string& error,const std::string& assetRoot="");
        bool startSceneEditor(const std::string& assetRoot,const std::string& screen,std::string& error);
        bool validateBlueprintSource(const std::string& source,std::string& error);
        void stopPreview();
        bool previewing() const { return m_previewSave != nullptr; }
        bool resolvePreviewGlobal(const char* name,char* out,size_t size) const;
#endif

        u32 count() const;
        const ScreenInfo* info(u32 index) const;

    private:
        static constexpr u32 kMaxDepth = 8;
        static constexpr u32 kMaxScreens = 128;

        enum class Change : u8 { None, Push, Pop, Replace, Home, Restart };

        struct Entry
        {
            ScreenInfo info;
            char module[32] = {};
            asIScriptObject* object = nullptr;
            asIScriptFunction* update = nullptr;
            asIScriptFunction* draw = nullptr;
            bool failed = false;
            bool loading = false;  // waiting for its assets
            bool updated = false;  // once, before it is drawn: where its camera is may be set there
            float loadingFor = 0;
            u32 group = 0;         // of its sounds and coroutines
            u64 scriptTime = 0;
            World* world = nullptr;
            Ui* ui = nullptr;
            char error[256] = {};
        };

        void request(Change change, const char* id);
        void applyChanges();
        bool open(const ScreenInfo& info);
        void close(bool callExit);
        bool load(Entry& entry);
        void unload(Entry& entry, bool callExit);
        void callOptional(Entry& entry, const char* declaration);
        void fail(Entry& entry);
        void enter(const Entry& entry);
        void setMenu(bool open);
        void arrive(Entry& entry);
        bool include(FileData& source, const char* file, std::string& error, u32 depth);
        static const char* shown(const Entry& entry);
        void addInfo(const char* folderName);
        const ScreenInfo* findInfo(const char* id) const;
        u32 menuItems(const char** items) const;
        void updateMenu();
        // engine/menu.as draws the menu, the loading screen and the error screen; a game may give its own.
        void loadMenu();
        void drawMenu(const Entry& entry, u32 kind);
        void drawPlain(const Entry& entry, u32 kind, const char** items, u32 count);

        Services* m_services = nullptr;
        char m_folder[64] = {};
        ScreenInfo m_infos[kMaxScreens];
        u32 m_count = 0;

        Entry m_stack[kMaxDepth];
        u32 m_depth = 0;
        u32 m_nextModule = 0;

        Change m_change = Change::None;
        char m_changeId[48] = {};

        Asset* m_font = nullptr;  // for when engine/menu.as is missing or broken
        asIScriptFunction* m_drawPause = nullptr;
        asIScriptFunction* m_drawLoading = nullptr;
        asIScriptFunction* m_drawError = nullptr;
        u64 m_menuTime = 0;
        bool m_menuOpen = false;
        u32 m_menuChoice = 0;
        bool m_canQuit = true;
        bool m_quit = false;
        bool (*m_blueprintLauncher)() = nullptr;
#ifdef NX_DESKTOP_BLUEPRINT
        bool (*m_blueprintProjectLauncher)() = nullptr;
#endif
        bool m_blueprintError = false;
        std::vector<std::string> m_included;
        std::string m_liveScreen,m_liveSource;
#ifdef NX_DESKTOP_BLUEPRINT
        bool startPreviewSession(const std::vector<PreviewScreen>& screens,const std::string& start,std::string& error,const std::string& assetRoot,bool sceneEditor);
        std::vector<PreviewScreen> m_previewScreens;
        std::string m_previewRoot;
        bool m_previewNavigation=false;
        Save* m_previewSave = nullptr;
        Save* m_previewSettings = nullptr;
        Save* m_originalSave = nullptr;
        u32 m_previewRandom = 0;
        bool m_previewDevelopment = false;
#endif
    };
}

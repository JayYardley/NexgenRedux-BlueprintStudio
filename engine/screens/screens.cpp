#include "screens/screens.h"
#include "script/source_fingerprint.h"
#include "base/utf8.h"
#include "ui/ui.h"
#include "base/json_tree.h"
#include "base/log.h"
#include "bindings/bindings.h"
#include "screens/playlist.h"
#include "video/video.h"
#include "script/script_host.h"
#include "save/save.h"
#include <algorithm>
#include <utility>
#ifdef NX_DESKTOP_BLUEPRINT
#include "base/json_tree.h"
#include <cmath>
#include <limits>
#endif

#include <stdio.h>
#include <string.h>

namespace nx
{
    namespace
    {
        const char kResume[] = "Resume";
        const char kRestart[] = "Restart";
        const char kRetry[] = "Try again";
        const char kHome[] = "Main menu";
        const char kQuit[] = "Quit";
        const char kBlueprint[] = "Blueprint Studio";
    }

    // Whether a list of machines, as a screen.json gives it, has this one: windows, linux, macos, uwp, xboxone, xbox360, web,
    // xboxog, or desktop for the first three.
    bool Screens::madeFor(const char* list, const char* platform)
    {
        const char* mine = strcmp(platform, "Windows") == 0 ? "windows" : strcmp(platform, "Linux") == 0 ? "linux" : strcmp(platform, "macOS") == 0 ? "macos"
                         : strcmp(platform, "Original Xbox") == 0 ? "xboxog" : strcmp(platform, "Xbox 360") == 0 ? "xbox360" : strcmp(platform, "Xbox") == 0 ? "xboxone"
                         : strcmp(platform, "Windows UWP") == 0 ? "uwp" : strcmp(platform, "Web") == 0 ? "web" : platform;
        const bool desktop = strcmp(mine, "windows") == 0 || strcmp(mine, "linux") == 0 || strcmp(mine, "macos") == 0;
        char word[24];
        for (const char* c = list; *c;)
        {
            while (*c == ',' || *c == ' ')
            {
                c++;
            }
            size_t n = 0;
            while (*c && *c != ',' && *c != ' ' && n + 1 < sizeof(word))
            {
                word[n++] = *c++;
            }
            word[n] = 0;
            if (n && (strcmp(word, mine) == 0 || (desktop && strcmp(word, "desktop") == 0)))
            {
                return true;
            }
            while (*c && *c != ',' && *c != ' ')
            {
                c++;
            }
        }
        return false;
    }

    bool Screens::init(Services& services, const char* folder, const char* home)
    {
        m_services = &services;
        services.screens = this;
        snprintf(m_folder, sizeof(m_folder), "%s", folder);
        services.platform->listFolders(folder, [](const char* name, void* self) { static_cast<Screens*>(self)->addInfo(name); }, this);

        // Insertion sort: the order in screen.json, then by title.
        for (u32 i = 1; i < m_count; i++)
        {
            const ScreenInfo info = m_infos[i];
            u32 j = i;
            while (j > 0 && (m_infos[j - 1].order > info.order || (m_infos[j - 1].order == info.order && strcmp(m_infos[j - 1].title, info.title) > 0)))
            {
                m_infos[j] = m_infos[j - 1];
                j--;
            }
            m_infos[j] = info;
        }

        services.canvas->design(1280, 720);
        m_font = services.assets->font("engine/freesans.sfn", 24);
        loadMenu();

        const ScreenInfo* first = findInfo(home);
        if (first == nullptr)
        {
            NX_ERROR("no screen called %s in %s", home, folder);
            return false;
        }
        return open(*first);
    }

    Screens::~Screens()
    {
        shutdown();
        for (char*& demo : m_demos)
        {
            memFree(demo);
            demo = nullptr;
        }
    }

    void Screens::shutdown()
    {
        m_liveScreen.clear();std::string().swap(m_liveSource);
        if (m_services == nullptr)
        {
            return;
        }
#ifdef NX_DESKTOP_BLUEPRINT
        stopPreview();
#endif
        while (m_depth)
        {
            close(true);
        }
        m_services->host->discard("menu");
        m_services->assets->release(m_font);
        m_menuOpen = false;
        m_menuChoice = 0;
        m_services = nullptr;
    }

    void Screens::addInfo(const char* folderName)
    {
        // What the game's screens share, as shared:..., is not a screen.
        if (strcmp(folderName, "shared") == 0)
        {
            return;
        }
        if (m_count == kMaxScreens || strlen(folderName) >= sizeof(ScreenInfo::id))
        {
            NX_WARN("screen left out: %s", folderName);
            return;
        }
        char path[192];
        snprintf(path, sizeof(path), "%s/%s/screen.json", m_folder, folderName);
        FileData file;
        ScreenInfo info;
        JsonTree tree;
        // What was read whole is kept even if the file goes wrong further on.
        if (m_services->platform->readFile(path, file, MemTag::General))
        {
            tree.parse(reinterpret_cast<const char*>(file.data), file.size);
        }
        const JsonTree::Value top = tree.root();
        if (!top["title"].isString())
        {
            NX_WARN("%s needs a title", path);
            return;
        }
        snprintf(info.title, sizeof(info.title), "%s", top["title"].text());
        // Made only for some machines, as "xboxog" or "windows, linux, macos": elsewhere it isn't offered, unless every
        // screen is wanted, as a tour that tests them all does.
        char platforms[96];
        snprintf(platforms, sizeof(platforms), "%s", top["platforms"].text());
        if (platforms[0] && !m_services->everyScreen && !madeFor(platforms, m_services->platform->name()))
        {
            return;
        }
        snprintf(info.id, sizeof(info.id), "%s", folderName);
        snprintf(info.description, sizeof(info.description), "%s", top["description"].text());
        snprintf(info.category, sizeof(info.category), "%s", top["category"].text());
        snprintf(info.needs, sizeof(info.needs), "%s", top["needs"].text());
        char demo[kMostDemo];
        snprintf(demo, sizeof(demo), "%s", top["demo"].text());
        if (demo[0])
        {
            const size_t length = strlen(demo) + 1;
            m_demos[m_count] = static_cast<char*>(memAlloc(length, MemTag::General));
            if (m_demos[m_count])
            {
                memcpy(m_demos[m_count], demo, length);
                info.demo = m_demos[m_count];
            }
        }
        info.seconds = top["seconds"].number(0);
        info.order = static_cast<int>(top["order"].isNumber() ? top["order"].exact() : 1000);
        m_infos[m_count++] = info;
    }

    u32 Screens::count() const
    {
#ifdef NX_DESKTOP_BLUEPRINT
        if(previewing())return static_cast<u32>(m_previewScreens.size());
#endif
#ifdef NX_DESKTOP_BLUEPRINT
        if(m_blueprintProjectLauncher&&strcmp(m_folder,"showcase")==0)return m_count+1;
#endif
        return m_count;
    }
    const ScreenInfo* Screens::info(u32 index) const
    {
#ifdef NX_DESKTOP_BLUEPRINT
        if(previewing())return index<m_previewScreens.size()?&m_previewScreens[index].info:nullptr;
#endif
#ifdef NX_DESKTOP_BLUEPRINT
        if(m_blueprintProjectLauncher&&strcmp(m_folder,"showcase")==0)
        {
            // The pinned showcase groups tiles by category and deliberately puts
            // "This machine" first. Studio is a desktop-only development tool.
            static const ScreenInfo projects={"blueprint-projects","Blueprint Studio","Create games from templates, browse and manage projects.","This machine"};
            if(index==0)return &projects;
            --index;
        }
#endif
        return index<m_count?&m_infos[index]:nullptr;
    }
    const ScreenInfo* Screens::findInfo(const char* id) const
    {
#ifdef NX_DESKTOP_BLUEPRINT
        if(previewing())
        {
            for(const auto& screen:m_previewScreens)if(strcmp(screen.info.id,id)==0)return &screen.info;
            return nullptr;
        }
#endif
        for (u32 i = 0; i < m_count; i++)
        {
            if (strcmp(m_infos[i].id, id) == 0)
            {
                return &m_infos[i];
            }
        }
        return nullptr;
    }

#ifdef NX_DESKTOP_BLUEPRINT
    bool Screens::resolvePreviewGlobal(const char* name,char* out,size_t size) const
    {
        if(!previewing()||m_services->sceneEditorAssets||m_previewRoot.rfind("own/",0)!=0||!name||!*name)return false;
        // Only portable relative paths may resolve inside the private project tree.
        const std::string relative=name;
        if(relative.size()>90||relative.front()=='/'||relative.back()=='/'||relative.find("..")!=std::string::npos||relative.find("//")!=std::string::npos||
            relative.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-/ .")!=std::string::npos||relative.find(' ')!=std::string::npos)return false;
        for(size_t at=0;at<relative.size();)
        {
            if(relative[at]=='.')return false;
            const auto slash=relative.find('/',at);if(slash==std::string::npos)break;at=slash+1;
        }
        const int length=snprintf(out,size,"%s/_global/%s",m_previewRoot.c_str(),name);
        return length>0&&static_cast<size_t>(length)<size&&m_services->platform->fileTime(out)!=0;
    }
    bool Screens::startPreview(const std::string& source, std::string& error)
    {
        PreviewScreen screen;
        snprintf(screen.info.id,sizeof(screen.info.id),"__blueprint_preview");
        snprintf(screen.info.title,sizeof(screen.info.title),"Blueprint play test");
        screen.source=source;
        const bool valid=startProjectPreview({screen},screen.info.id,error);
        if(valid){m_previewNavigation=false;m_change=Change::None;}
        return valid;
    }

    bool Screens::startProjectPreview(const std::vector<PreviewScreen>& screens,const std::string& start,std::string& error,const std::string& assetRoot)
    {
        return startPreviewSession(screens,start,error,assetRoot,false);
    }

    bool Screens::validateBlueprintSource(const std::string& code,std::string& error)
    {
        if(!m_services||previewing()||code.empty()||code.size()>1024*1024)
        {error="No valid Blueprint source to validate.";return false;}
        auto& host=*m_services->host;
        auto* bytes=static_cast<u8*>(memAlloc(code.size()+1,MemTag::Script));
        if(!bytes){error="Cannot allocate validation source.";return false;}
        memcpy(bytes,code.data(),code.size());
        FileData source;source.take(bytes,code.size());
        m_included.clear();host.clearSections();
        if(!include(source,"blueprint.as",error,0)){host.clearSections();m_included.clear();return false;}
        const char* module="bp_native_validation";
        const bool compiled=host.compile(module,"blueprint.as",reinterpret_cast<const char*>(source.data),source.size);
        const bool valid=compiled&&host.findClass(module,"Screen");
        if(!valid)error=compiled?"Generated script needs a Screen class.":host.lastError();
        else error.clear();
        host.discard(module);host.clearSections();m_included.clear();return valid;
    }

    bool Screens::startSceneEditor(const std::string& assetRoot,const std::string& screen,std::string& error)
    {
        if(!m_services||assetRoot.empty()||screen.empty()||screen.size()>40||
            (screen!="Screen"&&screen.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")!=std::string::npos))
        {error="Select a valid project screen.";return false;}
        // Use the exact original editor shipped with this engine's pinned media, not a forked script.
        FileData source;
        if(!m_services->platform->readFile("showcase/editor/main.as",source,MemTag::Script)||!source.size||source.size>1024*1024)
        {error="The installed Redux scene editor is missing or invalid.";return false;}
        PreviewScreen item;
        snprintf(item.info.id,sizeof(item.info.id),"%s",screen.c_str());
        snprintf(item.info.title,sizeof(item.info.title),"Scene editor");
        item.source.assign(reinterpret_cast<const char*>(source.data),source.size);
        return startPreviewSession({item},screen,error,assetRoot,true);
    }

    namespace
    {
        // Match the installed screen menu field limits, without rewriting the original JSON.
        bool previewManifest(Screens::PreviewScreen& screen,std::string& error)
        {
            if(screen.manifest.empty())
            {
                // Retain any metadata supplied by standalone callers, without borrowing their storage.
                if(screen.info.demo)screen.demoText=screen.info.demo;
                return true;
            }
            JsonTree tree;
            const auto& source=screen.manifest;
            if(source.size()>64*1024||source.find('\0')!=std::string::npos||
                !tree.parse(source.data(),source.size())||!tree.root().isObject()||
                !tree.root()["title"].isString()||!tree.root()["title"].text()[0])
            {error=std::string(screen.info.id)+": invalid preview screen.json.";return false;}
            const auto root=tree.root();
            auto copy=[](char* dest,size_t capacity,const char* value)
            {
                size_t n=std::min(strlen(value),capacity-1);
                // Do not leave the first bytes of a truncated UTF-8 codepoint.
                while(n&&(static_cast<unsigned char>(value[n])&0xc0)==0x80)--n;
                memcpy(dest,value,n);dest[n]=0;
            };
            auto& info=screen.info;
            copy(info.title,sizeof(info.title),root["title"].text());
            copy(info.description,sizeof(info.description),root["description"].text());
            copy(info.category,sizeof(info.category),root["category"].text());
            // ScreenInfo now borrows its demo pointer. Own the decoded text in
            // the preview entry and bind the pointer only after sorting/moving.
            const auto demo=root["demo"];
            const char* value=demo.isString()?demo.text():"";
            size_t n=std::min(strlen(value),Screens::kMostDemo-1);
            while(n&&(static_cast<unsigned char>(value[n])&0xc0)==0x80)--n;
            screen.demoText.assign(value,n);
            const auto seconds=root["seconds"],order=root["order"];
            const double duration=seconds.isNumber()?seconds.exact():0.0;
            const double priority=order.isNumber()?order.exact():1000.0;
            info.seconds=std::isfinite(duration)&&duration>=0&&duration<=std::numeric_limits<float>::max()?static_cast<float>(duration):0.f;
            info.order=std::isfinite(priority)&&priority>=std::numeric_limits<int>::min()&&priority<=std::numeric_limits<int>::max()?static_cast<int>(priority):1000;
            return true;
        }
    }
    bool Screens::startPreviewSession(const std::vector<PreviewScreen>& screens,const std::string& start,std::string& error,const std::string& assetRoot,bool sceneEditor)
    {
        const auto selected=std::find_if(screens.begin(),screens.end(),[&](const PreviewScreen& s){return start==s.info.id;});
        if (!m_services || m_depth != 1 || !m_menuOpen || previewing() || screens.empty() ||
            screens.size()>kMaxScreens || selected==screens.end())
        {
            error = "Preview requires the home screen and a valid generated script.";
            return false;
        }
        if(!assetRoot.empty()&&(assetRoot.size()<=4||assetRoot.size()>32||assetRoot.rfind("bpa-",0)!=0||
            assetRoot[4]<'0'||assetRoot[4]>'9'||assetRoot.back()<'0'||assetRoot.back()>'9'||assetRoot.find_first_not_of("0123456789-",4)!=std::string::npos))
        {error="Invalid preview asset root.";return false;}
        for(size_t i=0;i<screens.size();++i)
        {
            const auto& p=screens[i];
            if(!p.info.id[0]||p.source.empty()||p.source.size()>1024*1024)
            {error="Invalid preview screen.";return false;}
            for(size_t j=0;j<i;++j)if(strcmp(p.info.id,screens[j].info.id)==0)
            {error="Duplicate preview screen ID.";return false;}
        }
        auto prepared=screens;
        bool hasManifest=false;
        for(auto& p:prepared)
        {
            hasManifest=hasManifest||!p.manifest.empty();
            if(!previewManifest(p,error))return false;
        }
        if(hasManifest)std::stable_sort(prepared.begin(),prepared.end(),[](const PreviewScreen& a,const PreviewScreen& b)
        {
            return a.info.order!=b.info.order?a.info.order<b.info.order:strcmp(a.info.title,b.info.title)<0;
        });
        m_previewSave = create<Save>(MemTag::General);
        m_previewSettings = create<Save>(MemTag::General);
        if (!m_previewSave || !m_previewSettings)
        {
            destroy(m_previewSave);destroy(m_previewSettings);m_previewSave=m_previewSettings=nullptr;
            error = "Not enough memory for preview."; return false;
        }
        m_previewSave->setReadOnly(); // No platform or filename: entirely transient.
        m_originalSave = m_services->save;
        m_services->save = m_previewSettings;
        saveSettings(*m_services); // Snapshot settings without writing to the real save.
        m_previewRandom = m_services->random;
        m_previewDevelopment = m_services->development;
        m_previewScreens=std::move(prepared);m_previewNavigation=!sceneEditor;
        for(auto& screen:m_previewScreens)screen.info.demo=screen.demoText.c_str();
        m_previewRoot=assetRoot.empty()?"__blueprint_preview":"own/"+assetRoot;
        m_services->save = m_previewSave;
        m_services->development = sceneEditor;
        m_services->sceneEditorAssets = sceneEditor;
        m_services->previewAssets = true;
        m_change = Change::None;
        // Home must already be paused by the workspace. Do not run its suspend/resume
        // callbacks against the temporary save or generated module.
        m_services->audio->pauseGroup(m_stack[0].group, true);
        m_menuOpen = false;
        const auto* startInfo=findInfo(start.c_str());
        if (!startInfo || !open(*startInfo))
        {
            error = this->error();
            stopPreview();
            return false;
        }
        m_services->input->consume();
        error.clear();
        return true;
    }

    void Screens::stopPreview()
    {
        if (!previewing()) return;
        // Never close or resume the original home while preview state is active.
        while (m_depth > 1) close(true);
        m_change = Change::None;
        m_services->save = m_previewSettings;
        loadSettings(*m_services);
        destroy(m_previewSettings);m_previewSettings=nullptr;
        m_services->save = m_originalSave;
        m_originalSave = nullptr;
        m_services->random = m_previewRandom;
        m_services->development = m_previewDevelopment;
        m_services->previewAssets = false;
        m_services->sceneEditorAssets = false;
        destroy(m_previewSave);
        m_previewSave = nullptr;
        m_previewScreens.clear();m_previewRoot.clear();m_previewNavigation=false;
        if (m_depth) enter(m_stack[m_depth-1]);
        m_menuOpen = false;
        setMenu(true); // The workspace is visible again; keep the home screen paused.
        m_services->input->consume();
    }
#endif

    // --- Requests ---

    void Screens::request(Change change, const char* id)
    {
#ifdef NX_DESKTOP_BLUEPRINT
        if (previewing())
        {
            if(!m_previewNavigation)return;
            if((change==Change::Push||change==Change::Replace)&&!findInfo(id))
            {NX_WARN("Screen %s is not in this preview project",id);return;}
            if((change==Change::Pop&&m_depth<=2)||change==Change::Home)
            {
                if(change==Change::Pop)return;
                // Home within the preview means its root, not the original Redux home.
            }
        }
#endif
        m_change = change;
        snprintf(m_changeId, sizeof(m_changeId), "%s", id);
    }

    void Screens::push(const char* id) { request(Change::Push, id); }
    void Screens::pop() { request(Change::Pop, ""); }
    void Screens::replace(const char* id) { request(Change::Replace, id); }
    void Screens::home() { request(Change::Home, ""); }
    void Screens::restart() { request(Change::Restart, ""); }

    void Screens::applyChanges()
    {
        const Change change = m_change;
        if (change == Change::None)
        {
            return;
        }
        m_change = Change::None;
        setMenu(false);
        m_services->input->consume();

#ifdef NX_DESKTOP_BLUEPRINT
        if(!previewing()&&change==Change::Push&&m_blueprintProjectLauncher&&strcmp(m_folder,"showcase")==0&&strcmp(m_changeId,"blueprint-projects")==0)
        {
            NX_INFO("Blueprint Studio: showcase project launcher requested");
            if(!m_blueprintProjectLauncher())blueprintLaunchFailed();
            return;
        }
#endif
        const ScreenInfo* next = nullptr;
        if (change == Change::Push || change == Change::Replace)
        {
            next = findInfo(m_changeId);
            if (next == nullptr)
            {
                NX_ERROR("no screen called %s", m_changeId);
                return;
            }
        }
        u32 floor=1;
#ifdef NX_DESKTOP_BLUEPRINT
        if(previewing())floor=2;
#endif
        switch (change)
        {
        case Change::Push:
            if (m_depth == kMaxDepth)
            {
                NX_ERROR("too many screens open");
                return;
            }
            callOptional(m_stack[m_depth - 1], "void onSuspend()");
            m_services->audio->pauseGroup(m_stack[m_depth - 1].group, true);
            open(*next);
            break;
        case Change::Pop:
            if (m_depth > floor)
            {
                close(true);
                m_services->audio->pauseGroup(m_stack[m_depth - 1].group, false);
                callOptional(m_stack[m_depth - 1], "void onResume()");
            }
            break;
        case Change::Replace:
            close(true);
            open(*next);
            break;
        case Change::Home:
            if (m_depth > floor)
            {
                while (m_depth > floor)
                {
                    close(true);
                }
                m_services->audio->pauseGroup(m_stack[floor-1].group, false);
                callOptional(m_stack[floor-1], "void onResume()");
            }
            break;
        case Change::Restart:
            if (m_depth)
            {
                Entry& entry = m_stack[m_depth - 1];
                unload(entry, true);
                load(entry);
            }
            break;
        case Change::None:
            break;
        }
        saveSettings(*m_services);
        m_services->save->flush();
        // Anything asked for while closing was meant for a screen that is gone.
        m_change = change == Change::Push || change == Change::Replace || change == Change::Restart ? m_change : Change::None;
    }

    bool Screens::open(const ScreenInfo& info)
    {
        // The on-screen pad as it starts, for the new screen; the one under it keeps its own choice for its return.
        TouchPad& pad = m_services->input->touchPad();
        if (m_depth)
        {
            m_stack[m_depth - 1].touchPad = pad.layout();
        }
        pad.setLayout(pad.startLayout());
        m_services->input->stopRumble();
        m_services->audio->clearEffects(0);
        Entry& entry = m_stack[m_depth++];
        entry = Entry();
        entry.info = info;
        return load(entry);
    }

    void Screens::close(bool callExit)
    {
        m_services->input->stopRumble();
        m_services->audio->clearEffects(0);
        unload(m_stack[m_depth - 1], callExit);
        m_depth--;
        TouchPad& pad = m_services->input->touchPad();
        pad.setLayout(m_depth ? m_stack[m_depth - 1].touchPad : pad.startLayout());
    }

    bool Screens::load(Entry& entry)
    {
        ScriptHost& host = *m_services->host;
        entry.failed = false;
        entry.updated = false;
        entry.error[0] = 0;
        entry.loading = false;
        entry.loadingFor = 0;
        entry.group = ++m_nextModule;
        snprintf(entry.module, sizeof(entry.module), "screen%u", static_cast<unsigned>(entry.group));
        const bool small = m_services->platform->totalMemory() && m_services->platform->totalMemory() <= 128u * 1024 * 1024;
        entry.world = create<World>(MemTag::Scene, *m_services->assets, *m_services->host, entry.module, small ? 4096u : 16384u, small ? 1500u : 8000u);
        if (entry.world)
        {
            entry.world->space().init(m_services->solids, m_services->audio);
        }
        char folder[160];
        const char* root=m_folder;
#ifdef NX_DESKTOP_BLUEPRINT
        if(previewing())root=m_previewRoot.c_str();
#endif
        snprintf(folder, sizeof(folder), "%s/%s", root, entry.info.id);
#ifdef NX_DESKTOP_BLUEPRINT
        // The original editor UI theme belongs to the installed tool; scene and media paths belong to the project.
        if(previewing()&&m_services->sceneEditorAssets)snprintf(folder,sizeof(folder),"showcase/editor");
#endif
        entry.ui = create<Ui>(MemTag::UI, *m_services->canvas, *m_services->assets, *m_services->audio, *m_services->input, host, *m_services->platform, folder);
        enter(entry);
#ifdef NX_DESKTOP_BLUEPRINT
        if (previewing() && (!entry.world || !entry.ui))
        {entry.failed=true;snprintf(entry.error,sizeof(entry.error),"Cannot allocate preview world or UI");return false;}
#endif

        char path[192];
        snprintf(path, sizeof(path), "%s/main.as", m_services->folder);
        FileData source;
        entry.scriptTime = m_services->platform->fileTime(path);
#ifdef NX_DESKTOP_BLUEPRINT
        if(previewing()&&m_services->sceneEditorAssets)snprintf(path,sizeof(path),"showcase/editor/main.as");
#endif
#ifdef NX_DESKTOP_BLUEPRINT
        if (previewing())
        {
            const auto found=std::find_if(m_previewScreens.begin(),m_previewScreens.end(),[&](const PreviewScreen& p){return strcmp(p.info.id,entry.info.id)==0;});
            if(found==m_previewScreens.end()){entry.failed=true;snprintf(entry.error,sizeof(entry.error),"Missing preview source");return false;}
            const auto& code=found->source;
            auto* bytes=static_cast<u8*>(memAlloc(code.size()+1,MemTag::Script));
            if(!bytes){entry.failed=true;snprintf(entry.error,sizeof(entry.error),"Cannot allocate preview source");return false;}
            memcpy(bytes,code.data(),code.size());bytes[code.size()]=0;
            source.take(bytes,code.size());
        }
        else
#endif
        if(entry.info.id==m_liveScreen&&!m_liveSource.empty())
        {
            auto* bytes=static_cast<u8*>(memAlloc(m_liveSource.size()+1,MemTag::Script));
            if(!bytes){entry.failed=true;snprintf(entry.error,sizeof(entry.error),"Cannot allocate live source.");return false;}
            memcpy(bytes,m_liveSource.data(),m_liveSource.size());bytes[m_liveSource.size()]=0;
            source.take(bytes,m_liveSource.size());
        }
        else if (!m_services->platform->readFile(path, source, MemTag::Script))
        {
            entry.failed = true;
            snprintf(entry.error, sizeof(entry.error), "cannot read %s", path);
            return false;
        }
        // `#include "engine:scene.as"`: other files, which the screen shares. The line itself is made blank.
        const auto originalFingerprint=scriptFingerprint(reinterpret_cast<const char*>(source.data),source.size);
        std::string included;
        m_included.clear();host.clearSections();
        if (!include(source, shown(entry), included, 0))
        {
            host.clearSections();   // what it did include isn't left for the next to be compiled
            entry.failed = true;
            snprintf(entry.error, sizeof(entry.error), "%s", included.c_str());
            host.clearSections();m_included.clear();
            return false;
        }
        // Its path is in every error message, so leave out the part that is always the same.
        char shown[96];
        snprintf(shown, sizeof(shown), "%s/main.as", entry.info.id);
        host.setSource(shown, path);
        if (!host.compile(entry.module, shown, reinterpret_cast<const char*>(source.data), source.size,originalFingerprint))
        {
            entry.failed = true;
            snprintf(entry.error, sizeof(entry.error), "%s", host.lastError());
            return false;
        }
        asITypeInfo* type = host.findClass(entry.module, "Screen");
        if (type == nullptr)
        {
            entry.failed = true;
            snprintf(entry.error, sizeof(entry.error), "%s needs a class that implements Screen", shown);
            return false;
        }
        entry.object = host.create(type);
        if (entry.object == nullptr)
        {
            fail(entry);
            return false;
        }
        entry.update = type->GetMethodByDecl("void update(float)");
        entry.draw = type->GetMethodByDecl("void draw(Canvas@)");
        // Its fields have asked for its assets by now: it enters when they are all here.
        entry.loading = true;
        arrive(entry);
        return !entry.failed;
    }

    const char* Screens::shown(const Entry& entry)
    {
        static char text[96];
        snprintf(text, sizeof(text), "%s/main.as", entry.info.id);
        return text;
    }

    bool Screens::include(FileData& source, const char* file, std::string& error, u32 depth)
    {
        char* text = reinterpret_cast<char*>(source.data);
        for (size_t at = 0; at < source.size;)
        {
            size_t end = at;
            while (end < source.size && text[end] != '\n')
            {
                end++;
            }
            size_t i = at;
            while (i < end && (text[i] == ' ' || text[i] == '\t'))
            {
                i++;
            }
            if (end - i > 10 && strncmp(text + i, "#include", 8) == 0)
            {
                const char* open = static_cast<const char*>(memchr(text + i, '"', end - i));
                const char* close = open ? static_cast<const char*>(memchr(open + 1, '"', static_cast<size_t>(text + end - open - 1))) : nullptr;
                const std::string name = close ? std::string(open + 1, close) : std::string();
                char path[192];
                FileData other;
                const bool known = !name.empty() && name.find("..") == std::string::npos && name.compare(0, 4, "http") != 0 && resolveAsset(*m_services, name.c_str(), path, sizeof(path));
                if (depth > 4 || !known || !m_services->platform->readFile(path, other, MemTag::Script))
                {
                    error = std::string(file) + ": cannot include \"" + name + "\"";
                    return false;
                }
                // The same file twice is once.
                bool had = false;
                for (const std::string& h : m_included)
                {
                    had = had || h == path;
                }
                if (!had)
                {
                    m_included.push_back(path);
                    if (!include(other, path, error, depth + 1))
                    {
                        return false;
                    }
                    m_services->host->addSection(path, reinterpret_cast<const char*>(other.data), other.size);
                }
                memset(text + at, ' ', end - at);
            }
            at = end + 1;
        }
        return true;
    }

    void Screens::arrive(Entry& entry)
    {
        if (entry.loading && m_services->assets->pending() == 0)
        {
            entry.loading = false;
            callOptional(entry, "void onEnter()");
        }
    }

    void Screens::setMenu(bool open)
    {
        if (open != m_menuOpen && m_depth)
        {
            if (open)
            {
                m_services->input->stopRumble();
            }
            m_services->audio->pauseGroup(m_stack[m_depth - 1].group, open);
        }
        m_menuOpen = open;
        if (!open) m_blueprintError = false;
        m_menuPressed = -1;
    }

    std::string Screens::liveFingerprint() const
    {
        if(!m_services||!m_services->development||!m_depth||strcmp(m_folder,"showcase")!=0)return {};
#ifdef NX_DESKTOP_BLUEPRINT
        if(previewing())return {};
#endif
        const auto& entry=m_stack[m_depth-1];
        if(entry.loading||entry.failed||!entry.object)return {};
        return m_services->host->compiledFingerprint(entry.module,shown(entry));
    }
    bool Screens::applyLiveSource(const std::string& screen,const std::string& expected,const std::string& code,std::string& error)
    {
        if(!m_services||!m_services->development||!m_depth||screen!=current()||expected.empty()||
            liveFingerprint()!=expected||code.empty()||code.size()>128*1024||m_change!=Change::None)
        {error="Active screen or source changed; refresh Live Link.";return false;}
        if(m_services->platform->totalMemory()&&m_services->platform->totalMemory()<=128u*1024*1024&&
            m_services->platform->freeMemory()<8u*1024*1024)
        {error="Live compile requires at least 8 MiB free RAM; use deployment instead.";return false;}
        auto& entry=m_stack[m_depth-1];auto& host=*m_services->host;
        enter(entry);
        FileData source;auto* bytes=static_cast<u8*>(memAlloc(code.size()+1,MemTag::Script));
        if(!bytes){error="Cannot allocate validation source.";return false;}
        memcpy(bytes,code.data(),code.size());bytes[code.size()]=0;source.take(bytes,code.size());
        m_included.clear();host.clearSections();
        if(!include(source,shown(entry),error,0)){host.clearSections();m_included.clear();return false;}
        const char* validation="studio_live_validation";
        const bool compiled=host.compile(validation,shown(entry),reinterpret_cast<const char*>(source.data),source.size,{},false);
        const bool valid=compiled&&host.findClass(validation,"Screen");
        if(!valid)error=compiled?"Updated source must implement Screen.":host.lastError();
        host.discard(validation);host.clearSections();m_included.clear();source.clear();
        if(!valid)return false;
        // The old module remains intact until the preflight succeeds.
        auto previousScreen=std::move(m_liveScreen);auto previousSource=std::move(m_liveSource);
        m_liveScreen=screen;m_liveSource=code;
        setMenu(false);m_services->input->consume();
        unload(entry,true);m_change=Change::None;
        if(load(entry))
        {
            ++m_services->reloads;error.clear();return true;
        }
        error=entry.error;
        unload(entry,false);m_change=Change::None;
        m_liveScreen=std::move(previousScreen);m_liveSource=std::move(previousSource);
        if(!load(entry))error+="; rollback could not reload the previous screen.";
        else error+="; previous source restored.";
        return false;
    }
    void Screens::reloadChanged()
    {
#ifdef NX_DESKTOP_BLUEPRINT
        if (previewing()) return;
#endif
        char menuPath[192];
        const u64 menuTime = resolveAsset(*m_services, "engine:menu.as", menuPath, sizeof(menuPath)) ? m_services->platform->fileTime(menuPath) : 0;
        if(menuTime && menuTime != m_menuTime)loadMenu();
        if (m_depth == 0 || m_stack[m_depth - 1].loading)
        {
            return;
        }
        Entry& entry = m_stack[m_depth - 1];
        char path[192];
        snprintf(path, sizeof(path), "%s/%s/main.as", m_folder, entry.info.id);
        const u64 time = m_services->platform->fileTime(path);
        if ((time && time != entry.scriptTime) || (entry.world && entry.world->changed()) || (entry.ui && entry.ui->changed()))
        {
            NX_INFO("reloading %s", path);
            m_services->reloads++;
            restart();
            applyChanges();
        }
    }

    void Screens::unload(Entry& entry, bool callExit)
    {
        if (callExit && !entry.loading)
        {
            callOptional(entry, "void onExit()");
        }
        m_services->coroutines->stop(entry.group);
        m_services->canvas->setEffect({}, nullptr, 0);
        forgetDrawingEffects();
        m_services->platform->lockMouse(false);
        m_services->input->setWantsPointer(false);
        m_services->audio->stopGroup(entry.group, 0.15f);
        // Before its module goes: the behaviours are from there.
        destroy(entry.world);
        entry.world = nullptr;
        destroy(entry.ui);
        entry.ui = nullptr;
        ScriptHost& host = *m_services->host;
        host.release(entry.object);
        entry.object = nullptr;
        entry.update = entry.draw = nullptr;
        host.discard(entry.module);
        // Frees reference cycles too, and with them whatever assets they held.
        host.collectAll();
    }

    void Screens::enter(const Entry& entry)
    {
        const char* root=m_folder;
#ifdef NX_DESKTOP_BLUEPRINT
        if(previewing())root=m_previewRoot.c_str();
#endif
        snprintf(m_services->folder, sizeof(m_services->folder), "%s/%s", root, entry.info.id);
        m_services->world = entry.world;
        m_services->ui = entry.ui;
        m_services->audio->setGroup(entry.group);
        m_services->coroutines->setGroup(entry.group);
    }

    void Screens::callOptional(Entry& entry, const char* declaration)
    {
        if (entry.failed || entry.object == nullptr)
        {
            return;
        }
        if (asIScriptFunction* method = entry.object->GetObjectType()->GetMethodByDecl(declaration))
        {
            enter(entry);
            if (!m_services->host->callMethod(entry.object, method))
            {
                fail(entry);
            }
        }
    }

    bool Screens::callWith(Entry& entry, const char* declaration, const ScriptHost::Argument* arguments, u32 count, bool* answer)
    {
        if (entry.failed || entry.object == nullptr)
        {
            return false;
        }
        asIScriptFunction* method = entry.object->GetObjectType()->GetMethodByDecl(declaration);
        if (method == nullptr)
        {
            return false;
        }
        enter(entry);
        if (!m_services->host->callMethodWith(entry.object, method, arguments, count, answer))
        {
            fail(entry);
            return false;
        }
        return true;
    }

    void Screens::deliver(Entry& entry)
    {
        using Arg = ScriptHost::Argument;
        u32 width = 0, height = 0;
        if (m_services->device)
        {
            m_services->device->size(width, height);
        }
        if ((width != m_width || height != m_height) && m_width != 0)
        {
            const Arg size[] = { Arg(static_cast<int>(width)), Arg(static_cast<int>(height)) };
            callWith(entry, "void onResize(uint, uint)", size, 2);
        }
        m_width = width;
        m_height = height;
        const bool focused = m_services->platform ? m_services->platform->focused() : true;
        if (focused != m_focused)
        {
            const Arg now[] = { Arg(focused) };
            callWith(entry, "void onFocus(bool)", now, 1);
            m_focused = focused;
        }
        Input& input = *m_services->input;
        // Gamepads plugged in and taken out.
        for (u32 p = 0; p < kMaxPads && !entry.failed; p++)
        {
            const bool connected = input.raw().pads[p].connected;
            if (connected != m_pads[p])
            {
                m_pads[p] = connected;
                const Arg pad[] = { Arg(static_cast<int>(p)), Arg(connected) };
                callWith(entry, "void onPad(uint, bool)", pad, 2);
            }
        }
        // Keys, by name: down only while nobody is typing, up whenever a key told of as down is let go.
        const InputState& raw = input.raw();
        for (u32 k = 0; k < static_cast<u32>(Key::Count) && !entry.failed; k++)
        {
            const bool down = raw.keys[k] && (m_keys[k] || !input.typing());
            if (down != m_keys[k])
            {
                m_keys[k] = down;
                std::string name = Input::keyName(static_cast<Key>(k));
                const Arg key[] = { Arg(static_cast<void*>(&name)), Arg(down) };
                callWith(entry, "void onKey(const string &in, bool)", key, 2);
            }
        }
        // What was typed, as UTF-8, without Backspace, Enter and the like.
        std::string text;
        for (u32 i = 0; i < input.typedCount(); i++)
        {
            const u32 c = input.typed(i);
            if (c < 32 || c == 127 || (c >= 0xD800 && c < 0xE000) || c > 0x10FFFF)
            {
                continue;
            }
            char bytes[4];
            text.append(bytes, utf8Put(bytes, c));
        }
        if (!text.empty() && !entry.failed)
        {
            const Arg typed[] = { Arg(static_cast<void*>(&text)) };
            callWith(entry, "void onText(const string &in)", typed, 1);
        }
        // Posted events: those posted while these run wait for the next update.
        std::vector<std::pair<std::string, std::string>> events;
        events.swap(m_events);
        for (auto& e : events)
        {
            if (entry.failed)
            {
                break;
            }
            const Arg both[] = { Arg(static_cast<void*>(&e.first)), Arg(static_cast<void*>(&e.second)) };
            callWith(entry, "void onEvent(const string &in, const string &in)", both, 2);
        }
    }

    void Screens::post(const char* name, const char* value)
    {
        if (m_events.size() < 256)
        {
            m_events.emplace_back(name, value);
        }
    }

    bool Screens::quit()
    {
        if (!m_canQuit)
        {
            return false;
        }
        m_quit = true;
        return true;
    }

    bool Screens::closeAsked()
    {
        if (m_depth == 0)
        {
            return true;
        }
        Entry& entry = m_stack[m_depth - 1];
        if (entry.loading || m_menuOpen)
        {
            return true;
        }
        bool keep = false;
        callWith(entry, "bool onQuit()", nullptr, 0, &keep);
        return !keep || entry.failed;
    }

    void Screens::fail(Entry& entry)
    {
        entry.failed = true;
        snprintf(entry.error, sizeof(entry.error), "%s", m_services->host->lastError());
        m_services->input->consume();
        m_menuChoice = 0;
        m_services->coroutines->stop(entry.group);
        m_services->audio->stopGroup(entry.group, 0.1f);
    }

    // --- Running ---

    void Screens::sleep(bool asleep)
    {
        if (m_depth > 0 && !m_stack[m_depth - 1].failed)
        {
            callOptional(m_stack[m_depth - 1], asleep ? "void onSleep()" : "void onWake()");
        }
    }

    void Screens::update(float dt)
    {
        if (m_depth == 0)
        {
            return;
        }
        Entry& entry = m_stack[m_depth - 1];
        Input& input = *m_services->input;
        if (m_menuOpen || entry.failed)
        {
#ifdef NX_DESKTOP_BLUEPRINT
            if(previewing()&&entry.failed)return;
#endif
            updateMenu();
        }
        else if (input.pressed(Action::Menu))
        {
            setMenu(true);
            m_menuChoice = 0;
            input.consume();
        }
        else if (entry.loading)
        {
            entry.loadingFor += dt;
            arrive(entry);
        }
        else
        {
            deliver(entry);
            enter(entry);
            // First, so that what it does with a press isn't done again by the screen.
            if (!entry.failed && entry.ui && !entry.ui->update(dt))
            {
                fail(entry);
            }
            if (!entry.failed && entry.update && !m_services->host->callMethod(entry.object, entry.update, dt))
            {
                fail(entry);
            }
            entry.updated = true;
            if (!entry.failed && entry.world && !entry.world->update(dt))
            {
                fail(entry);
            }
            if (!entry.failed && !m_services->coroutines->update(entry.group, dt))
            {
                fail(entry);
            }
            Video::updateGroup(entry.group, dt);
            Playlist::updateGroup(entry.group, dt);
        }
        applyChanges();
    }

    void Screens::draw()
    {
        if (m_depth == 0)
        {
            return;
        }
        Entry& entry = m_stack[m_depth - 1];
        Canvas& canvas = *m_services->canvas;
        if ((entry.loading || !entry.updated) && !entry.failed)
        {
            // Not until it has been updated once: before then a 3D screen's camera is wherever it began.
            drawMenu(entry, 1);
        }
        else if (!entry.failed && entry.draw)
        {
            enter(entry);
            if (!m_services->host->callMethod(entry.object, entry.draw, static_cast<void*>(&canvas)))
            {
                fail(entry);
            }
        }
        if (entry.failed)
        {
            drawMenu(entry, 2);
        }
        else if (m_menuOpen)
        {
            drawMenu(entry, 0);
        }
    }

    // --- The engine's own menu ---

    u32 Screens::menuItems(const char** items) const
    {
        u32 count = 0;
        const bool broken = m_stack[m_depth - 1].failed;
        if (!broken)
        {
            items[count++] = kResume;
        }
        items[count++] = broken ? kRetry : kRestart;
        if (m_depth > 1)
        {
            items[count++] = kHome;
        }
        if (!broken && m_depth == 1 && m_blueprintLauncher)
        {
            items[count++] = kBlueprint;
        }
        if (m_canQuit && m_depth == 1)
        {
            items[count++] = kQuit;
        }
        return count;
    }

    void Screens::updateMenu()
    {
        Input& input = *m_services->input;
        const char* items[4];
        const u32 count = menuItems(items);
        m_menuChoice = m_menuChoice < count ? m_menuChoice : 0;
        if (input.repeated(Action::Down))
        {
            m_menuChoice = (m_menuChoice + 1) % count;
        }
        if (input.repeated(Action::Up))
        {
            m_menuChoice = (m_menuChoice + count - 1) % count;
        }
        const bool broken = m_stack[m_depth - 1].failed;
        // A mouse that moves over an item lights it; one pressed and let go on the same item, or a finger, chooses it.
        bool picked = false;
        const InputState& raw = input.raw();
        if (raw.hasMouse)
        {
            const int under = menuItemAt(broken, count, raw.mouseX, raw.mouseY);
            if (under >= 0 && (raw.mouseX != m_menuMouseX || raw.mouseY != m_menuMouseY))
            {
                m_menuChoice = static_cast<u32>(under);
            }
            m_menuMouseX = raw.mouseX;
            m_menuMouseY = raw.mouseY;
            if (input.mousePressed(0))
            {
                m_menuPressed = under;
            }
            else if (input.mouseReleased(0))
            {
                picked = under >= 0 && under == m_menuPressed;
                m_menuChoice = picked ? static_cast<u32>(under) : m_menuChoice;
                if (picked)
                {
                    input.touchPad().click();
                }
                m_menuPressed = -1;
            }
        }
        if (!broken && (input.pressed(Action::Menu) || input.pressed(Action::Cancel)))
        {
            setMenu(false);
            input.consume();
        }
        else if (picked || input.pressed(Action::Accept))
        {
            const char* item = items[m_menuChoice];
            input.consume();
            if (item == kBlueprint)
            {
                m_blueprintError = !m_blueprintLauncher();
                if (!m_blueprintError) setMenu(false);
                return;
            }
            setMenu(false);
            if (item == kRestart || item == kRetry)
            {
                restart();
            }
            else if (item == kHome)
            {
                home();
            }
            else if (item == kQuit)
            {
                m_quit = true;
            }
        }
    }

    int Screens::menuItemAt(bool broken, u32 count, float x, float y)
    {
        // The menus are drawn 720 high, as wide as the screen's shape.
        const Canvas& canvas = *m_services->canvas;
        const float scale = 720 / canvas.pixelHeight(), width = canvas.pixelWidth() * scale;
        x *= scale;
        y *= scale;
        asIScriptFunction* function = broken ? m_errorItemAt : m_pauseItemAt;
        if (function)
        {
            int at = -1;
            const ScriptHost::Argument arguments[] = { width, static_cast<int>(count), x, y };
            if (m_services->host->callWith(function, arguments, 4, &at))
            {
                return at >= 0 && static_cast<u32>(at) < count ? at : -1;
            }
        }
        // As drawPlain draws them.
        for (u32 i = 0; i < count; i++)
        {
            const float top = 440 + static_cast<float>(i) * 44;
            if (x >= 60 && x < 460 && y >= top - 6 && y < top + 38)
            {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    void Screens::loadMenu()
    {
        ScriptHost& host = *m_services->host;
        host.discard("menu");
        m_drawPause = m_drawLoading = m_drawError = m_pauseItemAt = m_errorItemAt = nullptr;
        char path[192];
        FileData source;
        std::string error;
        m_included.clear();host.clearSections();
        if (!resolveAsset(*m_services, "engine:menu.as", path, sizeof(path)) || !m_services->platform->readFile(path, source, MemTag::Script))
        {
            NX_WARN("no engine/menu.as: the menus are plain text");
            return;
        }
        m_menuTime = m_services->platform->fileTime(path);
        if (!include(source, "engine/menu.as", error, 0))
        {
            host.clearSections();m_included.clear();
            NX_ERROR("%s. The menus are plain text", error.c_str());
            return;
        }
        host.setSource("engine/menu.as", path);
        if (!host.compile("menu", "engine/menu.as", reinterpret_cast<const char*>(source.data), source.size))
        {
            NX_ERROR("%s. The menus are plain text", host.lastError());
            return;
        }
        m_drawPause = host.find("menu", "void drawPause(Canvas@, const string &in, const array<string> &in, int)");
        m_drawLoading = host.find("menu", "void drawLoading(Canvas@, const string &in, float)");
        m_drawError = host.find("menu", "void drawError(Canvas@, const string &in, const string &in, const array<string> &in, int)");
        m_pauseItemAt = host.find("menu", "int pauseItemAt(float, uint, float, float)");
        m_errorItemAt = host.find("menu", "int errorItemAt(float, uint, float, float)");
    }

    // kind: 0 the menu, 1 loading, 2 the error screen.
    void Screens::drawMenu(const Entry& entry, u32 kind)
    {
        const char* items[4];
        const u32 count = kind == 1 ? 0 : menuItems(items);
        asIScriptFunction*& function = kind == 0 ? m_drawPause : kind == 1 ? m_drawLoading : m_drawError;
        if (function == nullptr)
        {
            drawPlain(entry, kind, items, count);
            if(kind==0&&m_blueprintError)m_services->canvas->text(*m_font,"Studio could not open. Check the log and installation.",80,380,{1,0.65f,0.65f,1});
            return;
        }
        ScriptHost& host = *m_services->host;
        void* canvas = m_services->canvas;
        std::string title = entry.info.title;
        std::string error = entry.error;
        void* list = makeStringArray(host.engine(), items, count);
        const int chosen = static_cast<int>(m_menuChoice);
        const ScriptHost::Argument pause[] = { canvas, &title, list, chosen };
        const ScriptHost::Argument loading[] = { canvas, &title, entry.loadingFor };
        const ScriptHost::Argument failed[] = { canvas, &title, &error, list, chosen };
        const bool ok = kind == 0 ? host.callWith(function, pause, 4) : kind == 1 ? host.callWith(function, loading, 3) : host.callWith(function, failed, 5);
        releaseArray(list);
        if(ok&&kind==0&&m_blueprintError)m_services->canvas->text(*m_font,"Studio could not open. Check the log and installation.",80,380,{1,0.65f,0.65f,1});
        if (!ok)
        {
            // Once: a broken menu must not leave anyone stuck, so from now on it is plain text.
            NX_ERROR("%s. The menus are plain text", host.lastError());
            function = nullptr;
            drawPlain(entry, kind, items, count);
        }
    }

    // Without engine/menu.as: words only, on a dark ground.
    void Screens::drawPlain(const Entry& entry, u32 kind, const char** items, u32 count)
    {
        Canvas& c = *m_services->canvas;
        c.designHeight(720);
        if (kind == 1)
        {
            return;
        }
        c.rect(0, 0, c.width(), 720, kind == 2 ? Color{ 0.16f, 0.04f, 0.06f, 1 } : Color{ 0, 0, 0, 0.75f });
        c.text(*m_font, kind == 2 ? "This screen stopped" : entry.info.title, 80, 130, { 1, 1, 1, 1 });
        if (kind == 2)
        {
            c.paragraph(*m_font, entry.error, 80, 180, c.width() - 160, { 1, 0.9f, 0.85f, 1 });
        }
        for (u32 i = 0; i < count; i++)
        {
            c.text(*m_font, items[i], 80, 440 + static_cast<float>(i) * 44, i == m_menuChoice ? Color{ 1, 0.85f, 0.3f, 1 } : Color{ 0.7f, 0.7f, 0.7f, 1 });
        }
    }
}

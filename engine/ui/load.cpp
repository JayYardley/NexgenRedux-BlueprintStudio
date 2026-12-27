#include "assets/asset_scope.h"
#include "ui/ui.h"
#include "ui/design_geometry.h"
#include "ui/slot_anchor.h"
#include "ui/navigation_rule.h"
#include "base/log.h"

#include <angelscript.h>

#include <stdio.h>
#include <cmath>
#include <cstdlib>
#include <string.h>

// Pages, themes and words from files. A name that means nothing is an error with its line.
namespace nx
{
    using Json = JsonTree::Value;

    namespace
    {
        const struct { const char* name; WidgetKind kind; } kKinds[] = {
            { "column", WidgetKind::Column }, { "sizeBox", WidgetKind::Column }, { "scaleBox", WidgetKind::Column }, { "row", WidgetKind::Row }, { "grid", WidgetKind::Grid }, { "stack", WidgetKind::Stack }, { "scroll", WidgetKind::Scroll },
            { "label", WidgetKind::Label }, { "paragraph", WidgetKind::Label }, { "image", WidgetKind::Image }, { "button", WidgetKind::Button }, { "toggle", WidgetKind::Toggle },
            { "slider", WidgetKind::Slider }, { "progress", WidgetKind::Progress }, { "choice", WidgetKind::Choice }, { "field", WidgetKind::Field }, { "list", WidgetKind::List },
            { "tabs", WidgetKind::Tabs }, { "space", WidgetKind::Space }, { "line", WidgetKind::Line }, { "custom", WidgetKind::Custom },
        };

        bool readPlace(Json v, UiPlace& out)
        {
            static const char* const names[] = { "start", "center", "end", "stretch", "spread" };
            for (u32 i = 0; i < 5; i++)
            {
                if (strcmp(v.text(), names[i]) == 0)
                {
                    out = static_cast<UiPlace>(i);
                    return true;
                }
            }
            return false;
        }
    }

    bool Ui::fail(const char* file, u32 line, const char* what, const char* name)
    {
        snprintf(m_error, sizeof(m_error), "%s:%u: %s %s", file, static_cast<unsigned>(line), name, what);
        return false;
    }

    bool Ui::watch(const char* path)
    {
        for (u32 i = 0; i < m_watchedCount; i++)
        {
            if (strcmp(m_watched[i].path, path) == 0)
            {
                m_watched[i].time = m_platform.fileTime(path);
                return true;
            }
        }
        if (m_watchedCount < sizeof(m_watched) / sizeof(m_watched[0]))
        {
            Watched& w = m_watched[m_watchedCount++];
            snprintf(w.path, sizeof(w.path), "%s", path);
            w.time = m_platform.fileTime(path);
        }
        return true;
    }

    bool Ui::changed()
    {
        for (u32 i = 0; i < m_watchedCount; i++)
        {
            const u64 time = m_platform.fileTime(m_watched[i].path);
            if (time && time != m_watched[i].time)
            {
                return true;
            }
        }
        return false;
    }

    bool Ui::readFile(const char* name, FileData& out, char (&path)[192])
    {
        m_error[0] = 0;
        if (!Theme::path(m_folder, name, path, sizeof(path)) || strncmp(path, "http", 4) == 0)
        {
            snprintf(m_error, sizeof(m_error), "file names start with asset:, shared: or engine: (%s)", name);
            return false;
        }
        watch(path);
        if (!m_platform.readFile(path, out, MemTag::UI))
        {
            snprintf(m_error, sizeof(m_error), "cannot read %s", path);
            return false;
        }
        return true;
    }

    // The game's own theme, under every screen's: shared/theme.json in its folder, if it has one.
    void Ui::readGameTheme()
    {
        char shared[96], path[192];
        const int sharedLength=sharedAssetPath(m_folder,"",shared,sizeof(shared));
        if(sharedLength<=0||static_cast<size_t>(sharedLength)>=sizeof(shared)){m_theme.setBase("","");return;}
        shared[sharedLength-1]=0;
        snprintf(path, sizeof(path), "%s/theme.json", shared);
        // Looked for first: a game may well have none.
        bool there = false;
        m_platform.list(shared, false, [](const char* name, void* user) { *static_cast<bool*>(user) = *static_cast<bool*>(user) || strcmp(name, "theme.json") == 0; }, &there);
        FileData file;
        if (there && m_platform.readFile(path, file, MemTag::UI))
        {
            watch(path);
            m_theme.setBase(std::string(reinterpret_cast<const char*>(file.data), file.size), path);
        }
        else
        {
            m_theme.setBase("", "");
        }
    }

    bool Ui::loadTheme(const char* name)
    {
        FileData file;
        char path[192];
        bool ok = true;
        m_themeReady = true;
        readGameTheme();
        if (*name == 0)
        {
            ok = m_theme.load(m_assets, nullptr, 0, "", m_folder);
        }
        else if (!readFile(name, file, path))
        {
            return false;
        }
        else
        {
            ok = m_theme.load(m_assets, reinterpret_cast<const char*>(file.data), file.size, path, m_folder);
            if (!ok)
            {
                snprintf(m_error, sizeof(m_error), "%s", m_theme.error());
            }
        }
        for (Widget* w = m_all; w; w = w->nextAll)
        {
            restyle(*w);
        }
        return ok;
    }

    bool Ui::loadThemeSource(const char* data,size_t size)
    {
        m_error[0]=0;m_themeReady=true;
        const bool ok=m_theme.load(m_assets,data,size,"inline UI theme",m_folder);
        if(!ok)snprintf(m_error,sizeof(m_error),"%s",m_theme.error());
        for(Widget* widget=m_all;widget;widget=widget->nextAll)restyle(*widget);
        return ok;
    }
    bool Ui::words(const char* name)
    {
        FileData file;
        char path[192];
        JsonTree tree;
        if (!readFile(name, file, path))
        {
            return false;
        }
        if (!tree.parse(reinterpret_cast<const char*>(file.data), file.size))
        {
            return fail(path, tree.errorLine(), tree.error(), "");
        }
        m_words.clear();
        for (Json v = tree.root().first(); v.exists(); v = v.next())
        {
            if (!v.isString())
            {
                return fail(path, v.line(), "must be text", v.key());
            }
            m_words.push_back({ v.key(), v.text() });
        }
        m_dirty = true;
        return true;
    }

    bool Ui::load(const char* name, Widget& into, asIScriptObject* screen)
    {
        FileData file;
        char path[192];
        if (!readFile(name, file, path))
        {
            return false;
        }
        return loadPage(reinterpret_cast<const char*>(file.data),file.size,into,screen,path);
    }

    bool Ui::loadPage(const char* data,size_t size,Widget& into,asIScriptObject* screen,const char* path,bool designOnly)
    {
        m_error[0]=0;
        JsonTree tree;
        if (!data || !tree.parse(data,size))
        {
            return fail(path,tree.errorLine(),tree.error(),"");
        }
        const auto previous=into.children.count();
        const auto rollback=[&]()
        {
            while(into.children.count()>previous)into.children[into.children.count()-1]->remove();
            return false;
        };
        Json root=tree.root();
        unsigned resolution=uiDesignResolutionCount;
        if(root.isObject()&&root["designResolution"].exists())
        {
            const auto value=root["designResolution"];
            const double n=value.exact();
            if(&into!=m_root||!value.isNumber()||!std::isfinite(n)||n<0||n>=uiDesignResolutionCount||std::floor(n)!=n||
                !root["page"].isArray()||(!designOnly&&m_designResolution<uiDesignResolutionCount&&m_designResolution!=static_cast<unsigned>(n)))
                return fail(path,root.line(),"invalid or conflicting design resolution","page");
            resolution=static_cast<unsigned>(n);
            root=root["page"];
        }
        if(!root.isArray())
        {
            if(!build(root,into,path,screen,designOnly))return rollback();
        }
        else for(Json v=root.first();v.exists();v=v.next())
            if(!build(v,into,path,screen,designOnly))return rollback();
        if(!designOnly)
        {
            if(resolution<uiDesignResolutionCount)m_designResolution=resolution;
            for(u32 i=previous;i<into.children.count();++i)
            {
                auto* instance=into.children[i];instance->instanceRoot=true;
                beginLifecycle(*instance);
            }
        }
        return true;
    }

    Widget* Ui::build(Json v, Widget& into, const char* file, asIScriptObject* screen,bool designOnly,asIScriptObject* receiver)
    {
        u32 which = 0;
        constexpr u32 kCount = sizeof(kKinds) / sizeof(kKinds[0]);
        while (which < kCount && !v[kKinds[which].name].exists())
        {
            which++;
        }
        if (!v.isObject() || which == kCount)
        {
            fail(file, v.line(), "what kind of widget it is must be said: \"column\", \"button\" and so on", "");
            return nullptr;
        }
        const WidgetKind kind = kKinds[which].kind;
        const Json main = v[kKinds[which].name];
        Widget* w = kind == WidgetKind::Tabs ? into.addTabs() : into.add(kind, v["style"].text());
        if (w == nullptr)
        {
            return nullptr;
        }
        w->release();   // its parent has it
        if(!receiver||v["instanceRoot"].flag())receiver=screen;
        const auto scriptClass=v["scriptClass"];
        if(scriptClass.exists())
        {
            const std::string name=scriptClass.text();
            if(!scriptClass.isString()||name.rfind("BP_Widget_",0)!=0||!v["instanceRoot"].flag())
            {fail(file,v.line(),"invalid independent widget script class",name.c_str());return nullptr;}
            if(!designOnly)
            {
                auto* module=screen?screen->GetObjectType()->GetModule():nullptr;
                auto* type=module?module->GetTypeInfoByName(name.c_str()):nullptr;
                if(!type||!(type->GetFlags()&asOBJ_SCRIPT_OBJECT))
                {fail(file,v.line(),"missing independent widget script class",name.c_str());return nullptr;}
                w->scriptInstance=static_cast<asIScriptObject*>(m_host.engine()->CreateScriptObject(type));
                if(!w->scriptInstance){fail(file,v.line(),"could not create widget script instance",name.c_str());return nullptr;}
                receiver=w->scriptInstance;
            }
        }
        if(strcmp(kKinds[which].name,"scaleBox")==0)w->scaleMode=UiScaleMode::Fit;
        w->sizeBox=strcmp(kKinds[which].name,"sizeBox")==0||w->scaleMode!=UiScaleMode::None;
        if(w->sizeBox&&(!main.isArray()||main.count()>1))
        {fail(file,v.line(),"requires an array of zero or one child",kKinds[which].name);return nullptr;}
        w->wrap = strcmp(kKinds[which].name, "paragraph") == 0;
        w->gap = kind <= WidgetKind::Scroll && !v["style"].exists() ? 12.0f : -1.0f;
        if(w->sizeBox){w->gap=0;for(float& pad:w->padding)pad=0;}
        if (kind == WidgetKind::Tabs)
        {
            for (Json t = main.first(); t.exists(); t = t.next())
            {
                Widget* page = w->addTab(t["title"].text());
                page->release();
                for (Json c = t["page"].first(); c.exists(); c = c.next())
                {
                    if (build(c, *page, file, screen, designOnly,receiver) == nullptr)
                    {
                        return nullptr;
                    }
                }
            }
        }
        else if (kind <= WidgetKind::Scroll || (kind == WidgetKind::Button && main.isArray()))
        {
            for (Json c = main.first(); c.exists(); c = c.next())
            {
                if (build(c, *w, file, screen, designOnly,receiver) == nullptr)
                {
                    return nullptr;
                }
            }
        }
        else if (kind == WidgetKind::Image)
        {
            char path[192];
            if (!Theme::path(m_folder, main.text(), path, sizeof(path)))
            {
                fail(file, main.line(), "isn't the name of an image", main.text());
                return nullptr;
            }
            w->setImage(m_assets.texture(path), m_assets);
        }
        else if (kind == WidgetKind::Choice)
        {
            for (Json c = main.first(); c.exists(); c = c.next())
            {
                w->items.push_back(c.text());
            }
        }
        else if (kind == WidgetKind::Space)
        {
            w->width = w->height = main.number();
            w->grow = main.isNumber() ? 0.0f : 1.0f;
        }
        else if (kind == WidgetKind::Slider || kind == WidgetKind::Progress)
        {
            w->value = main.number();
        }
        else if (kind == WidgetKind::List)
        {
            w->rowHeight = main.number(56);
        }
        else if (main.isString())
        {
            w->setText(main.text());
        }

        for (Json p = v.first(); p.exists(); p = p.next())
        {
            const char* key = p.key();
            const struct { const char* name; float* number; } numbers[] = {
                { "translateX", &w->translateX }, { "translateY", &w->translateY }, { "width", &w->width }, { "height", &w->height }, { "minWidth", &w->minWidth }, { "maxWidth", &w->maxWidth }, { "minHeight", &w->minHeight }, { "maxHeight", &w->maxHeight }, { "grow", &w->grow }, { "gap", &w->gap },
                { "columnWidth", &w->columnWidth }, { "value", &w->value }, { "low", &w->low }, { "high", &w->high }, { "step", &w->step }, { "rowHeight", &w->rowHeight },
            };
            const struct { const char* name; bool* flag; } flags[] = { { "studioLayout", &w->studioLayout }, { "visible", &w->visible }, { "enabled", &w->enabled }, { "checked", &w->checked }, { "wrap", &w->wrap }, { "secret", &w->secret }, { "numeric", &w->numeric }, { "instanceRoot", &w->instanceRoot } };
            const struct { const char* name; UiPlace* place; } places[] = { { "align", &w->align }, { "justify", &w->justify }, { "self", &w->self } };
            const struct { const char* name; UiEvent event; } events[] = { { "click", UiEvent::Click }, { "change", UiEvent::Change }, { "focus", UiEvent::Focus }, { "done", UiEvent::Done }, { "draw", UiEvent::Draw }, { "makeRow", UiEvent::Row }, { "construct", UiEvent::Construct }, { "destruct", UiEvent::Destruct } };
            bool known = strcmp(key, kKinds[which].name) == 0 || strcmp(key, "style") == 0 || strcmp(key,"scriptClass")==0;
            for (const auto& n : numbers)
            {
                if (strcmp(key, n.name) == 0)
                {
                    *n.number = p.number();
                    known = true;
                }
            }
            for (const auto& f : flags)
            {
                if (strcmp(key, f.name) == 0)
                {
                    *f.flag = p.flag();
                    known = true;
                }
            }
            for (const auto& x : places)
            {
                if (strcmp(key, x.name) == 0)
                {
                    known = true;
                    if (!readPlace(p, *x.place))
                    {
                        fail(file, p.line(), "isn't start, center, end, stretch or spread", p.text());
                        return nullptr;
                    }
                }
            }
            for (const auto& e : events)
            {
                if (strcmp(key, e.name) == 0)
                {
                    known = true;
                    if(designOnly)continue; // Never bind or execute a game method in the designer.
                    char declaration[96];
                    snprintf(declaration, sizeof(declaration), e.event == UiEvent::Draw ? "void %s(Canvas@, Widget@)" : e.event == UiEvent::Row ? "void %s(Widget@, int)" : "void %s(Widget@)", p.text());
                    asIScriptFunction* method = receiver ? receiver->GetObjectType()->GetMethodByDecl(declaration) : nullptr;
                    asIScriptFunction* bound = method ? m_host.engine()->CreateDelegate(method, receiver) : nullptr;
                    if (bound == nullptr)
                    {
                        fail(file, p.line(), "isn't a method of the screen that takes what it should", p.text());
                        return nullptr;
                    }
                    w->setEvent(e.event, bound);
                }
            }
            if (kind == WidgetKind::Progress)
            {
                const struct { const char* name; Asset* UiMeter::* slot; } pictures[] = { { "backImage", &UiMeter::back }, { "fillImage", &UiMeter::fill }, { "shineImage", &UiMeter::shine }, { "frameImage", &UiMeter::frame }, { "maskImage", &UiMeter::mask } };
                for (const auto& picture : pictures)
                {
                    if (strcmp(key, picture.name) != 0) continue;
                    known = true;
                    char path[192];
                    if (!Theme::path(m_folder, p.text(), path, sizeof(path)))
                    {
                        fail(file, p.line(), "isn't the name of an image", p.text());
                        return nullptr;
                    }
                    Asset*& slot = w->textured().*picture.slot;
                    if (slot) m_assets.release(slot);
                    slot = m_assets.texture(path);
                }
                if (strcmp(key, "fillMode") == 0)
                {
                    known = true;
                    if (!w->textured().setFill(p.text())) { fail(file, p.line(), "isn't right, left, up, down, center, radial or radialBack", p.text()); return nullptr; }
                }
                if (strcmp(key, "shineBlend") == 0)
                {
                    known = true;
                    if (!w->textured().setShineBlend(p.text())) { fail(file, p.line(), "isn't add, alpha, multiply, screen, lighten or darken", p.text()); return nullptr; }
                }
                if (strcmp(key, "lowColor") == 0 || strcmp(key, "trailColor") == 0)
                {
                    known = true;
                    UiMeter& m = w->textured();
                    const bool low = key[0] == 'l';
                    if (!m_theme.readColor(p, low ? m.low : m.trail, file)) return nullptr;
                    (low ? m.hasLow : m.hasTrail) = true;
                }
                if (strcmp(key, "lowAt") == 0) { w->textured().lowAt = p.number(); known = true; }
                if (strcmp(key, "shineSpeed") == 0) { w->textured().shineSpeed = p.number(); known = true; }
                if (strcmp(key, "segments") == 0) { w->textured().segments = static_cast<int>(p.number()); known = true; }
            }
            if (strcmp(key, "fontFile") == 0) { snprintf(w->lettering().font, sizeof(w->lettering().font), "%s", p.text()); known = true; }
            if (strcmp(key, "fontSize") == 0) { w->lettering().size = static_cast<u32>(p.number() < 4 ? 4 : p.number() > 160 ? 160 : p.number()); known = true; }
            if (strcmp(key, "bold") == 0) { w->lettering().bold = p.flag(); known = true; }
            if (strcmp(key, "italic") == 0) { w->lettering().italic = p.flag(); known = true; }
            if (strcmp(key, "underline") == 0) { w->lettering().underline = p.flag(); known = true; }
            if (strcmp(key, "fontQuality") == 0)
            {
                known = true;
                if (!w->lettering().setQuality(p.text())) { fail(file, p.line(), "isn't normal or crisp", p.text()); return nullptr; }
            }
            if (strcmp(key, "shadowColor") == 0 || strcmp(key, "outlineColor") == 0)
            {
                known = true;
                UiTextLook& t = w->lettering();
                if (!m_theme.readColor(p, key[0] == 's' ? t.shadow : t.outline, file)) return nullptr;
            }
            if (strcmp(key, "renderSize") == 0) { w->lettering().render = static_cast<u32>(p.number() < 0 ? 0 : p.number() > 190 ? 190 : p.number()); known = true; }
            if (strcmp(key, "supersample") == 0) { w->lettering().samples = static_cast<u32>(p.number() < 0 ? 0 : p.number() > 4 ? 4 : p.number()); known = true; }
            if (strcmp(key, "shadowX") == 0) { w->lettering().shadowX = p.number(); known = true; }
            if (strcmp(key, "shadowY") == 0) { w->lettering().shadowY = p.number(); known = true; }
            if (strcmp(key, "outlineWidth") == 0) { w->lettering().outlineWidth = p.number(); known = true; }
            // Blueprint Studio turns these into script when it compiles; nothing to do here.
            if (strcmp(key, "bindTo") == 0 || strcmp(key, "bindMax") == 0) known = true;
            if (strcmp(key, "screenRules") == 0)
            {
                known = true;
                w->screenRules = p.text();
            }
            if(strcmp(key,"widgetLocals")==0)
            {
                if(!p.isArray()||p.count()>32){fail(file,p.line(),"invalid widget local declarations",key);return nullptr;}
                if(!designOnly)for(auto field=p.first();field.exists();field=field.next())
                {
                    const std::string name=field["name"].text(),type=field["type"].text(),value=field["value"].text();
                    const auto localType=type=="int"?Widget::LocalType::Int:type=="float"?Widget::LocalType::Float:type=="bool"?Widget::LocalType::Bool:Widget::LocalType::Text;
                    if(!field["name"].isString()||!field["type"].isString()||!field["value"].isString()||
                        (type!="int"&&type!="float"&&type!="bool"&&type!="string")||value.size()>256||w->localState(name,localType))
                    {fail(file,field.line(),"invalid widget local declaration",name.c_str());return nullptr;}
                    auto* slot=w->writableLocalState(name,localType);
                    if(!slot){fail(file,field.line(),"invalid widget local name or type",name.c_str());return nullptr;}
                    if(type=="string")slot->text=value;
                    else if(type=="bool")
                    {
                        if(value!="true"&&value!="false"){fail(file,field.line(),"invalid Boolean default",name.c_str());return nullptr;}
                        slot->number=value=="true"?1:0;
                    }
                    else
                    {
                        char* end=nullptr;const double n=std::strtod(value.c_str(),&end);
                        if(value.empty()||!end||*end||!std::isfinite(n)||(type=="int"&&(std::floor(n)!=n||n<-2147483648.0||n>2147483647.0))||(type=="float"&&std::abs(n)>3.402823466e38))
                        {fail(file,field.line(),"invalid numeric default",name.c_str());return nullptr;}
                        slot->number=n;
                    }
                }
            }
            else if (strcmp(key, "id") == 0) w->id = p.text();
            else if (strcmp(key, "text") == 0) w->setText(p.text());
            else if (strcmp(key, "hint") == 0) w->hint = p.text();
            else if (strcmp(key, "icon") == 0)
            {
                char where[192];
                if (!Theme::path(m_folder, p.text(), where, sizeof(where)))
                {
                    fail(file, p.line(), "isn't the name of an image", p.text());
                    return nullptr;
                }
                w->setImage(m_assets.texture(where), m_assets);
            }
            else if (strcmp(key, "chosen") == 0)
            {
                w->chosen = static_cast<int>(p.number());
                if (kind == WidgetKind::Tabs)
                {
                    setTab(*w, w->chosen);
                }
            }
            else if (strcmp(key, "count") == 0) w->count = static_cast<u32>(p.number());
            else if (strcmp(key, "columns") == 0) w->columns = static_cast<u32>(p.number());
            else if (strcmp(key, "limit") == 0) w->limit = static_cast<u32>(p.number());
            else if (strcmp(key, "tag") == 0) w->tag = static_cast<int>(p.number());
            else if(strcmp(key,"scaleMode")==0)
            {
                if(!p.isString()||!w->setScaleMode(p.text()))
                {fail(file,p.line(),"requires a Scale Box and fit or down-only","scaleMode");return nullptr;}
            }
            else if (strcmp(key, "gridSlot") == 0)
            {
                if(into.kind!=WidgetKind::Grid||!p.isArray()||p.count()!=4)
                {fail(file,p.line(),"requires a Grid parent and row,column,rowSpan,columnSpan","gridSlot");return nullptr;}
                int parts[4]={};
                for(unsigned i=0;i<4;++i)
                {
                    const auto n=p[i];
                    if(!n.isNumber()||!std::isfinite(n.exact())||n.exact()<0||n.exact()>256||std::floor(n.exact())!=n.exact())
                    {fail(file,p.line(),"requires integer slot coordinates","gridSlot");return nullptr;}
                    parts[i]=static_cast<int>(n.exact());
                }
                const GridSlot slot{parts[0],parts[1],parts[2],parts[3]};
                if(!slot.valid()){fail(file,p.line(),"outside bounded grid","gridSlot");return nullptr;}
                w->gridSlot=slot;
            }
            else if (strcmp(key, "anchor") == 0)
            {
                const int anchor=uiSlotAnchorIndex(p.text());
                if(into.kind!=WidgetKind::Stack||anchor<0)
                {fail(file,p.line(),"requires a stack parent and a valid anchor",p.text());return nullptr;}
                w->anchor=anchor;
            }
            else if (strcmp(key, "offset") == 0)
            {
                if(into.kind!=WidgetKind::Stack||!p.isArray()||p.count()!=2||!p[0u].isNumber()||!p[1u].isNumber()||
                    !std::isfinite(p[0u].exact())||!std::isfinite(p[1u].exact())||std::abs(p[0u].exact())>100000||std::abs(p[1u].exact())>100000)
                {fail(file,p.line(),"requires a stack parent and two finite offsets","offset");return nullptr;}
                w->offsetX=p[0u].number();w->offsetY=p[1u].number();
            }
            else if(uiNavigationIndex(key)>=0)
            {
                if(!p.isString()||!w->setNavigation(key,p.text()))
                {fail(file,p.line(),"invalid directional focus target",key);return nullptr;}
            }
            else if(strcmp(key,"animation")==0)
            {
                const auto d=p["duration"],loop=p["loop"],autoPlay=p["autoPlay"];
                if(!p.isObject()||!d.isNumber()||!(d.exact()>=0.01&&d.exact()<=60)||(loop.exists()&&loop.type()!=JsonTree::Type::Bool)||(autoPlay.exists()&&autoPlay.type()!=JsonTree::Type::Bool))
                {fail(file,p.line(),"invalid animation duration or loop","animation");return nullptr;}
                w->animationDuration=d.number();w->animationLoop=loop.flag();w->animationDirection=!autoPlay.exists()||autoPlay.flag()?1:0;
                const char* tracks[]={"x","y","scale","opacity","rotation"};
                const double low[]={-10000,-10000,0.05,0,-3600},high[]={10000,10000,4,1,3600};
                for(unsigned i=0;i<5;++i)
                {
                    const auto keys=p[tracks[i]];if(!keys.exists())continue;
                    if(!keys.isArray()||keys.count()>64){fail(file,p.line(),"invalid key track",tracks[i]);return nullptr;}
                    double last=-1;
                    for(auto k=keys.first();k.exists();k=k.next())
                    {
                        if(!k.isArray()||k.count()!=2||!k[0u].isNumber()||!k[1u].isNumber()||
                            !(k[0u].exact()>last&&k[0u].exact()>=0&&k[0u].exact()<=d.exact())||
                            !(k[1u].exact()>=low[i]&&k[1u].exact()<=high[i]))
                        {fail(file,k.line(),"invalid or unsorted key",tracks[i]);return nullptr;}
                        last=k[0u].exact();w->animationKeys[i].push_back({k[0u].number(),k[1u].number()});
                    }
                    if(!w->animationKeys[i].empty())w->animationValues[i]=w->animationKeys[i].front().value;
                }
            }
            else if (strcmp(key, "padding") == 0)
            {
                for (u32 i = 0; i < 4; i++)
                {
                    w->padding[i] = p.isArray() ? p[p.count() == 4 ? i : i % 2].number() : p.number();
                }
            }
            else if (!known)
            {
                fail(file, p.line(), "isn't part of a widget", key);
                return nullptr;
            }
        }
        if(v["offset"].exists()&&w->anchor<0){fail(file,v.line(),"requires an anchor","offset");return nullptr;}
        if (w->textLook && !applyFont(*w)) NX_WARN("%s: a widget's own font can't be loaded; it uses its style's", file);
        touch();
        return w;
    }
}

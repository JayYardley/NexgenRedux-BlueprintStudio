#pragma once
#include "platform/platform.h"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <algorithm>
#include <utility>
#include <cstdlib>
#undef None

namespace nx
{
    // Separate connection: tool events never leak into the game/graph input queue.
    // The workspace still owns every edit and validates the document context.
    class StudioX11Panel
    {
    public:
        ~StudioX11Panel(){destroy();}
        bool open(const StudioPanelView& view)
        {
            if(m_display){XRaiseWindow(m_display,m_window);return true;}
            m_display=XOpenDisplay(nullptr);if(!m_display)return false;
            const int screen=DefaultScreen(m_display);
            m_window=XCreateSimpleWindow(m_display,RootWindow(m_display,screen),80,80,520,560,0,BlackPixel(m_display,screen),WhitePixel(m_display,screen));
            if(!m_window){destroy();return false;}
            m_gc=XCreateGC(m_display,m_window,0,nullptr);
            if(!m_gc){destroy();return false;}
            m_close=XInternAtom(m_display,"WM_DELETE_WINDOW",False);
            XSetWMProtocols(m_display,m_window,&m_close,1);
            XStoreName(m_display,m_window,view.title.c_str());
            XSizeHints hints={};hints.flags=PMinSize;hints.min_width=360;hints.min_height=280;XSetWMNormalHints(m_display,m_window,&hints);
            XSelectInput(m_display,m_window,ExposureMask|StructureNotifyMask|ButtonPressMask|ButtonReleaseMask|PointerMotionMask|KeyPressMask);
            applyPalette(view.palette);
            m_view=view;m_width=520;m_height=560;m_first=0;m_focus=0;rebuild();
            XMapRaised(m_display,m_window);XFlush(m_display);return true;
        }
        StudioPanelCommand update(const StudioPanelView& view,double now)
        {
            if(!m_display)return {};
            if(m_view.context!=view.context){m_key.clear();m_value.clear();m_first=0;m_focus=0;}
            const bool changed=m_view.context!=view.context||m_view.rows!=view.rows||m_view.enabled!=view.enabled||m_view.help!=view.help||m_view.action!=view.action;
            const bool recolor=m_view.palette!=view.palette;
            if(recolor)applyPalette(view.palette);
            m_view=view;
            if(changed)rebuild();
            StudioPanelCommand command;
            bool paint=changed||recolor;
            while(XPending(m_display))
            {
                XEvent event;XNextEvent(m_display,&event);paint=true;
                if(event.type==ClientMessage&&static_cast<Atom>(event.xclient.data.l[0])==m_close)
                {destroy();return {StudioPanelAction::Close,{},{},{}};}
                if(event.type==DestroyNotify){m_window=0;destroy();return {StudioPanelAction::Close,{},{},{}};}
                if(event.type==ConfigureNotify){m_width=event.xconfigure.width;m_height=event.xconfigure.height;clampFirst();}
                if(event.type==ButtonPress)
                {
                    const int x=event.xbutton.x,y=event.xbutton.y;
                    if(event.xbutton.button==4||event.xbutton.button==5)
                    {if(event.xbutton.button==4){if(m_first)--m_first;}else if(m_first+capacity()<m_rows.size())++m_first;continue;}
                    if(event.xbutton.button!=1)continue;
                    if(y>=42&&y<68){m_focus=1;continue;}
                    if(y>=76&&y<m_height-75)
                    {const auto i=m_first+static_cast<size_t>((y-76)/22);if(i<m_rows.size()){const auto& row=m_view.rows[m_rows[i]];m_key=row.key;m_value=row.value;m_focus=0;
                        if(m_view.context=="editor-settings"&&x>=m_width-66&&studioSettingDefault(row.key)){command=submit(StudioPanelAction::Reset);if(command.action!=StudioPanelAction::None)break;}
                    }continue;}
                    if(y>=m_height-67&&y<m_height-41)
                    {
                        if(x>=m_width/2&&range().enabled()){m_sliderDragging=true;m_focus=0;command=slide(x);}
                        else m_focus=2;
                        if(command.action!=StudioPanelAction::None)break;
                        continue;
                    }
                    if(y>=m_height-35){if(x>=2*m_width/3){destroy();return {StudioPanelAction::Close,{},{},{}};}
                        command=submit(x<m_width/3?StudioPanelAction::Activate:StudioPanelAction::Apply);}
                }
                if(event.type==MotionNotify&&m_sliderDragging)command=slide(event.xmotion.x);
                if(event.type==ButtonRelease&&event.xbutton.button==1&&m_sliderDragging){m_sliderDragging=false;command=slide(event.xbutton.x);}
                if(event.type==KeyPress)
                {
                    char bytes[64]={};KeySym key=0;const int n=XLookupString(&event.xkey,bytes,sizeof(bytes),&key,nullptr);
                    if(key==XK_Escape){m_focus=0;continue;}
                    if(key==XK_Return||key==XK_KP_Enter){if(m_focus==2)command=submit(StudioPanelAction::Apply);else if(m_focus==0)command=submit(StudioPanelAction::Activate);continue;}
                    if(m_focus==0)continue;
                    auto& buffer=m_focus==1?m_search:m_value;
                    if(key==XK_BackSpace){if(!buffer.empty())buffer.pop_back();}
                    else if(n>0&&buffer.size()+static_cast<size_t>(n)<=4096)
                        for(int i=0;i<n;++i)if(static_cast<unsigned char>(bytes[i])>=32&&static_cast<unsigned char>(bytes[i])<127)buffer+=bytes[i];
                    if(m_focus==1){m_first=0;rebuild();}
                }
                if(command.action!=StudioPanelAction::None)break;
            }
            // Use the platform's existing monotonic clock, keeping the engine header policy intact.
            const bool caret=now-static_cast<double>(static_cast<u64>(now))<0.55;
            if(m_focus&&caret!=m_caret){m_caret=caret;paint=true;}
            if(paint)draw();
            return command;
        }
        void destroy()
        {
            if(m_display){if(m_gc)XFreeGC(m_display,m_gc);if(m_window)XDestroyWindow(m_display,m_window);releaseColors();XCloseDisplay(m_display);}
            m_display=nullptr;m_window=0;m_gc=nullptr;m_view={};m_rows.clear();m_key.clear();m_search.clear();m_value.clear();m_first=0;m_sliderDragging=false;
        }
    private:
        void releaseColors()
        {
            if(m_colorCount)XFreeColors(m_display,DefaultColormap(m_display,DefaultScreen(m_display)),m_colors,static_cast<int>(m_colorCount),0);
            m_colorCount=0;
        }
        void applyPalette(const StudioPanelPalette& palette)
        {
            releaseColors();
            const int screen=DefaultScreen(m_display);
            const auto colour=[&](u32 rgb,unsigned long fallback)
            {
                XColor value={};value.red=static_cast<unsigned short>(((rgb>>16)&255u)*257u);
                value.green=static_cast<unsigned short>(((rgb>>8)&255u)*257u);value.blue=static_cast<unsigned short>((rgb&255u)*257u);
                value.flags=DoRed|DoGreen|DoBlue;
                if(!XAllocColor(m_display,DefaultColormap(m_display,screen),&value))return fallback;
                m_colors[m_colorCount++]=value.pixel;return value.pixel;
            };
            m_bg=colour(palette.background,BlackPixel(m_display,screen));m_fg=colour(palette.text,WhitePixel(m_display,screen));
            m_field=colour(palette.field,m_bg);m_border=colour(palette.border,m_fg);
            m_active=colour(palette.accent,m_fg);m_muted=colour(palette.muted,m_fg);
            m_selected=colour(palette.selected,m_field);m_raised=colour(palette.raised,m_field);
            XSetWindowBackground(m_display,m_window,m_bg);
        }
        static std::string lower(std::string s){for(char& c:s)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');return s;}
        size_t capacity() const{return static_cast<size_t>(std::max(1,(m_height-151)/22));}
        void clampFirst(){m_first=std::min(m_first,m_rows.size()>capacity()?m_rows.size()-capacity():size_t(0));}
        void rebuild()
        {
            m_rows.clear();const auto query=lower(m_search);bool selected=false;
            for(size_t i=0;i<m_view.rows.size();++i){const auto& row=m_view.rows[i];if(lower(row.label+" "+row.value).find(query)==std::string::npos)continue;m_rows.push_back(i);if(row.key==m_key){selected=true;if(m_focus!=2)m_value=row.value;}}
            if(!selected){m_key.clear();m_value.clear();}
            clampFirst();
        }
        StudioPanelRange range()const
        {
            for(const auto& row:m_view.rows)if(row.key==m_key)return studioPanelRange(m_view,&row);
            return {};
        }
        StudioPanelCommand slide(int x)
        {
            const auto limits=range();if(!limits.enabled())return {};
            const int left=m_width/2+10,right=m_width-22;
            m_value=std::to_string(limits.value(static_cast<double>(x-left)/std::max(1,right-left)));
            return submit(StudioPanelAction::Apply);
        }
        StudioPanelCommand submit(StudioPanelAction action)const
        {
            StudioPanelCommand cmd{action,m_view.context,m_key,action==StudioPanelAction::Apply?m_value:std::string{}};
            return studioPanelCommandMatches(cmd,m_view)?cmd:StudioPanelCommand{};
        }
        void draw()
        {
            XSetForeground(m_display,m_gc,m_bg);XFillRectangle(m_display,m_window,m_gc,0,0,static_cast<unsigned>(m_width),static_cast<unsigned>(m_height));
            auto label=[&](int x,int y,const std::string& value,bool secondary=false)
            {
                XSetForeground(m_display,m_gc,secondary?m_muted:m_fg);
                const auto limit=static_cast<size_t>(std::max(0,(m_width-x-4)/6));
                const auto text=value.substr(0,limit);XDrawString(m_display,m_window,m_gc,x,y,text.c_str(),static_cast<int>(text.size()));
            };
            auto field=[&](int y,const std::string& value,bool active)
            {
                XSetForeground(m_display,m_gc,m_field);XFillRectangle(m_display,m_window,m_gc,6,y,static_cast<unsigned>(m_width-12),25);
                XSetForeground(m_display,m_gc,active?m_active:m_border);XDrawRectangle(m_display,m_window,m_gc,6,y,static_cast<unsigned>(m_width-13),24);
                label(12,y+17,value+(active&&m_caret?" |":""));
            };
            label(8,17,m_view.title);label(8,35,m_view.enabled?m_view.help:"Panel unavailable in the current editor context");
            field(42,m_search.empty()?"Search this panel...":m_search,m_focus==1);
            for(size_t i=0;i<capacity()&&m_first+i<m_rows.size();++i)
            {
                const auto& row=m_view.rows[m_rows[m_first+i]];const int y=76+22*static_cast<int>(i);
                const bool selected=row.key==m_key;
                XSetForeground(m_display,m_gc,selected?m_selected:i%2?m_field:m_bg);XFillRectangle(m_display,m_window,m_gc,6,y,static_cast<unsigned>(m_width-12),21);
                if(m_view.context=="editor-settings")
                {
                    const int split=m_width*53/100;
                    label(12,y+15,row.label.substr(0,static_cast<size_t>(std::max(0,(split-16)/6))));
                    label(split,y+15,studioSettingDisplay(row).substr(0,static_cast<size_t>(std::max(0,(m_width-split-70)/6))));
                    if(studioSettingDefault(row.key)){XSetForeground(m_display,m_gc,m_border);XDrawRectangle(m_display,m_window,m_gc,m_width-65,y+1,57,18);label(m_width-58,y+15,"Reset");}
                }
                else label(12,y+15,row.label+(row.value.empty()?"":" = "+row.value));
            }
            const auto limits=range();
            if(!limits.enabled())field(m_height-67,m_key.empty()?"Select an item":m_value,m_focus==2);
            else
            {
                const int y=m_height-67,left=m_width/2+10,right=m_width-22,mid=y+13;
                XSetForeground(m_display,m_gc,m_field);XFillRectangle(m_display,m_window,m_gc,6,y,static_cast<unsigned>(m_width/2-14),25);
                XSetForeground(m_display,m_gc,m_focus==2?m_active:m_border);XDrawRectangle(m_display,m_window,m_gc,6,y,static_cast<unsigned>(m_width/2-15),24);
                const auto shown=m_value.substr(0,static_cast<size_t>(std::max(0,(m_width/2-24)/6)));
                label(12,y+17,shown+(m_focus==2&&m_caret?" |":""));
                const int at=left+static_cast<int>(limits.position(std::strtod(m_value.c_str(),nullptr))*(right-left));
                XSetForeground(m_display,m_gc,m_border);XFillRectangle(m_display,m_window,m_gc,left,mid-2,static_cast<unsigned>(right-left),4);
                XSetForeground(m_display,m_gc,m_active);XFillRectangle(m_display,m_window,m_gc,left,mid-2,static_cast<unsigned>(std::max(0,at-left)),4);
                XSetForeground(m_display,m_gc,m_fg);XFillArc(m_display,m_window,m_gc,at-6,mid-6,12,12,0,360*64);
            }
            for(int i=0;i<3;++i){const int bx=i*m_width/3+4;XSetForeground(m_display,m_gc,m_raised);XFillRectangle(m_display,m_window,m_gc,bx,m_height-34,static_cast<unsigned>(m_width/3-8),28);XSetForeground(m_display,m_gc,m_border);XDrawRectangle(m_display,m_window,m_gc,bx,m_height-34,static_cast<unsigned>(m_width/3-8),28);}
            label(12,m_height-15,m_view.action.empty()?"Open":m_view.action);label(m_width/3+10,m_height-15,"Apply value");label(2*m_width/3+8,m_height-15,"Dock / close");
            XFlush(m_display);
        }
        Display* m_display=nullptr;Window m_window=0;GC m_gc=nullptr;Atom m_close=0;
        unsigned long m_bg=0,m_fg=0,m_field=0,m_border=0,m_active=0,m_muted=0,m_selected=0,m_raised=0;
        unsigned long m_colors[8]={};unsigned m_colorCount=0;
        bool m_caret=true,m_sliderDragging=false;
        int m_width=520,m_height=560,m_focus=0;
        size_t m_first=0;
        StudioPanelView m_view;std::vector<size_t> m_rows;
        std::string m_key,m_search,m_value;
    };
}

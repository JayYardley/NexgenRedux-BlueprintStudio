#pragma once
#include "platform/platform.h"
#include <windows.h>
#include <utility>

namespace nx
{
    // Native top-level window, no separate engine, GPU device, socket or message loop.
    class StudioDebugWindow
    {
    public:
        ~StudioDebugWindow(){close();}
        bool open(HWND owner,const StudioDebugView& view)
        {
            if(!m_window)
            {
                WNDCLASSEXW wc={};wc.cbSize=sizeof(wc);wc.hInstance=GetModuleHandleW(nullptr);
                wc.lpfnWndProc=procedure;wc.lpszClassName=L"NexgenStudioDebugger";
                wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));wc.hbrBackground=GetSysColorBrush(COLOR_BTNFACE);
                if(!RegisterClassExW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
                m_window=CreateWindowExW(WS_EX_CONTROLPARENT,L"NexgenStudioDebugger",L"Blueprint Studio - Xbox Debugger",
                    WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,820,690,owner,nullptr,wc.hInstance,this);
                if(!m_window)return false;
                m_address=child(L"EDIT",wide(view.address).c_str(),WS_TABSTOP|ES_AUTOHSCROLL,0,WS_EX_CLIENTEDGE);
                m_watch=child(L"EDIT",wide(view.watchNames).c_str(),WS_TABSTOP|ES_AUTOHSCROLL,0,WS_EX_CLIENTEDGE);
                SendMessageW(m_address,EM_SETLIMITTEXT,15,0);SendMessageW(m_watch,EM_SETLIMITTEXT,1164,0);
                m_intro=child(L"STATIC",L"1. Launch your Xbox development game.  2. Auto-scan or enter IP.  3. Connect.",0);
                m_watchLabel=child(L"STATIC",L"Optional: enter variable names from the paused list below, separated by commas.",0);
                m_summary=child(L"EDIT",L"",WS_TABSTOP|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|WS_VSCROLL,0,WS_EX_CLIENTEDGE);
                const wchar_t* names[]={L"Connect to Xbox",L"Disconnect",L"Pause game",L"Next statement",L"Enter function",L"Finish function",L"Highlight running nodes",L"Send breakpoints",L"Show paused node",L"Follow pauses",L"Xbox screen preview",L"Inspect live actors",L"Apply script changes",L"Install game",L"Save variable list"};
                for(unsigned i=0;i<15;++i)m_buttons[i]=child(L"BUTTON",names[i],WS_TABSTOP|BS_PUSHBUTTON,100+static_cast<int>(i));
                m_moreButton=child(L"BUTTON",L"More tools...",WS_TABSTOP|BS_PUSHBUTTON,115);
                m_scanButton=child(L"BUTTON",L"Auto-scan Xbox",WS_TABSTOP|BS_PUSHBUTTON,116);
                m_statusLabel=child(L"STATIC",L"",0);
                if(!m_address||!m_watch||!m_summary||!m_moreButton||!m_scanButton||!m_statusLabel||!m_buttons[14])
                {close();return false;}
                layout();
            }
            m_pending={};update(view);
            ShowWindow(m_window,SW_SHOWNORMAL);SetForegroundWindow(m_window);
            if(!view.active)SetFocus(m_address);
            return true;
        }
        StudioDebugCommand update(const StudioDebugView& view)
        {
            StudioDebugCommand command=std::move(m_pending);m_pending={};
            if(!m_window||!IsWindowVisible(m_window))return command;
            EnableWindow(m_address,!view.active&&!view.scanning);
            if(m_lastAddress!=view.address||view.active){if(GetFocus()!=m_address||view.active){setText(m_address,wide(view.address));m_lastAddress=view.address;}}
            EnableWindow(m_scanButton,studioDebugActionEnabled(StudioDebugAction::Scan,view));
            setText(m_scanButton,view.scanning?L"Scanning...":L"Auto-scan Xbox");
            for(unsigned i=0;i<15;++i)EnableWindow(m_buttons[i],studioDebugActionEnabled(static_cast<StudioDebugAction>(i+1),view));
            setText(m_statusLabel,view.ready?(view.paused?L"PAUSED: resume or step through the game.":L"CONNECTED: the Xbox game is running."):view.active?L"CONNECTING...":view.scanning?L"SCANNING: looking for Xbox on the LAN...":L"NOT CONNECTED: auto-scan or enter the Xbox IP.");
            setText(m_buttons[2],view.paused?L"Resume game":L"Pause game");
            setText(m_buttons[6],view.trace?L"Stop highlighting nodes":L"Highlight running nodes");
            setText(m_buttons[9],view.follow?L"Follow pauses: on":L"Follow pauses: off");
            if(m_lastWatch!=view.watchNames)
            {
                // Do not overwrite a draft while its field is focused.
                if(GetFocus()!=m_watch){setText(m_watch,wide(view.watchNames));m_lastWatch=view.watchNames;}
            }
            const auto tick=GetTickCount64();
            if(m_lastSummary!=view.summary&&tick-m_lastSummaryTick>=250&&GetFocus()!=m_summary)
            {
                const auto first=SendMessageW(m_summary,EM_GETFIRSTVISIBLELINE,0,0);
                setText(m_summary,wide(view.summary));
                const auto now=SendMessageW(m_summary,EM_GETFIRSTVISIBLELINE,0,0);
                SendMessageW(m_summary,EM_LINESCROLL,0,first-now);
                m_lastSummary=view.summary;m_lastSummaryTick=tick;
            }
            return command;
        }
        void close()
        {
            if(m_window){DestroyWindow(m_window);m_window=nullptr;}
            m_pending={};m_lastSummary.clear();m_lastWatch.clear();m_lastAddress.clear();m_lastSummaryTick=0;
            m_address=m_watch=m_intro=m_watchLabel=m_summary=m_moreButton=m_scanButton=m_statusLabel=nullptr;
            for(auto& button:m_buttons)button=nullptr;
        }
        bool dialogMessage(MSG& msg)
        {
            return m_window&&IsWindowVisible(m_window)&&(msg.hwnd==m_window||IsChild(m_window,msg.hwnd))&&IsDialogMessageW(m_window,&msg);
        }
    private:
        static std::wstring wide(const std::string& s)
        {
            if(s.empty())return {};
            const int count=MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,nullptr,0);
            if(count<=0)return {};
            std::wstring out(static_cast<size_t>(count),L'\0');
            if(!MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,out.data(),count))return {};
            out.pop_back();return out;
        }
        static std::string readAscii(HWND window)
        {
            wchar_t value[1165]={};GetWindowTextW(window,value,1165);
            std::string out;for(const wchar_t* at=value;*at;++at)if(*at>=32&&*at<127)out+=static_cast<char>(*at);
            return out;
        }
        static void setText(HWND window,const std::wstring& value)
        {
            const int count=GetWindowTextLengthW(window);
            std::wstring old(static_cast<size_t>(count)+1,L'\0');GetWindowTextW(window,old.data(),count+1);old.resize(static_cast<size_t>(count));
            if(old!=value)SetWindowTextW(window,value.c_str());
        }
        HWND child(const wchar_t* kind,const wchar_t* title,DWORD style,int id=0,DWORD ex=0)
        {
            HWND control=CreateWindowExW(ex,kind,title,WS_CHILD|WS_VISIBLE|style,0,0,10,10,m_window,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
            SendMessageW(control,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);return control;
        }
        void layout()
        {
            if(!m_summary||!m_buttons[14])return;
            RECT r={};GetClientRect(m_window,&r);
            const int width=static_cast<int>(r.right),height=static_cast<int>(r.bottom),gap=8,margin=12;
            const int col=(width-2*margin-2*gap)/3;
            MoveWindow(m_intro,margin,12,width-2*margin,24,TRUE);
            const int connectCol=(width-2*margin-3*gap)/4;
            MoveWindow(m_address,margin,42,connectCol,30,TRUE);
            MoveWindow(m_scanButton,margin+connectCol+gap,42,connectCol,30,TRUE);
            MoveWindow(m_buttons[0],margin+2*(connectCol+gap),42,connectCol,30,TRUE);
            MoveWindow(m_buttons[1],margin+3*(connectCol+gap),42,connectCol,30,TRUE);
            MoveWindow(m_statusLabel,margin,82,width-2*margin,22,TRUE);
            for(unsigned i=2;i<10;++i)
            {
                const int index=static_cast<int>(i)-2;
                MoveWindow(m_buttons[i],margin+(index%3)*(col+gap),106+(index/3)*38,col,30,TRUE);
            }
            MoveWindow(m_moreButton,margin+2*(col+gap),182,col,30,TRUE);
            for(unsigned i=10;i<14;++i)
            {
                const int index=static_cast<int>(i)-10;
                ShowWindow(m_buttons[i],m_more?SW_SHOW:SW_HIDE);
                if(m_more)MoveWindow(m_buttons[i],margin+(index%3)*(col+gap),220+(index/3)*38,col,30,TRUE);
            }
            const int watchY=m_more?302:226;
            MoveWindow(m_watchLabel,margin,watchY,width-2*margin,22,TRUE);
            MoveWindow(m_watch,margin,watchY+25,2*col+gap,30,TRUE);
            MoveWindow(m_buttons[14],margin+2*(col+gap),watchY+25,col,30,TRUE);
            MoveWindow(m_summary,margin,watchY+67,width-2*margin,height>watchY+79?height-watchY-79:10,TRUE);
        }
        static LRESULT CALLBACK procedure(HWND window,UINT message,WPARAM wParam,LPARAM lParam)
        {
            if(message==WM_NCCREATE)
            {
                const auto* create=reinterpret_cast<const CREATESTRUCTW*>(lParam);
                SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
            }
            auto* self=reinterpret_cast<StudioDebugWindow*>(GetWindowLongPtrW(window,GWLP_USERDATA));
            if(self)
            {
                if(message==WM_CLOSE){self->m_pending={};ShowWindow(window,SW_HIDE);return 0;}
                if(message==WM_SIZE){self->layout();return 0;}
                if(message==WM_GETMINMAXINFO)
                {
                    auto* bounds=reinterpret_cast<MINMAXINFO*>(lParam);bounds->ptMinTrackSize.x=680;bounds->ptMinTrackSize.y=480;return 0;
                }
                if(message==WM_COMMAND&&HIWORD(wParam)==BN_CLICKED&&LOWORD(wParam)==116)
                {self->m_pending.action=StudioDebugAction::Scan;return 0;}
                if(message==WM_COMMAND&&HIWORD(wParam)==BN_CLICKED&&LOWORD(wParam)==115)
                {
                    self->m_more=!self->m_more;
                    setText(self->m_moreButton,self->m_more?L"Fewer tools":L"More tools...");
                    self->layout();return 0;
                }
                if(message==WM_COMMAND&&HIWORD(wParam)==BN_CLICKED&&LOWORD(wParam)>=100&&LOWORD(wParam)<115)
                {
                    const auto action=static_cast<StudioDebugAction>(LOWORD(wParam)-99);
                    self->m_pending.action=action;
                    self->m_pending.text=action==StudioDebugAction::Connect?readAscii(self->m_address):action==StudioDebugAction::SaveWatches?readAscii(self->m_watch):std::string{};
                    return 0;
                }
            }
            return DefWindowProcW(window,message,wParam,lParam);
        }
        HWND m_window=nullptr,m_address=nullptr,m_watch=nullptr,m_intro=nullptr,m_watchLabel=nullptr,m_summary=nullptr,m_moreButton=nullptr,m_scanButton=nullptr,m_statusLabel=nullptr,m_buttons[15]={};
        bool m_more=false;
        ULONGLONG m_lastSummaryTick=0;
        StudioDebugCommand m_pending;
        std::string m_lastSummary,m_lastWatch,m_lastAddress;
    };
}

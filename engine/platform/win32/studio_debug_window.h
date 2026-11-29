#pragma once
#include "platform/platform.h"
#include <windows.h>
#include <utility>
#include <shobjidl.h>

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
                wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));wc.hbrBackground=nullptr;
                if(!RegisterClassExW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
                m_window=CreateWindowExW(WS_EX_CONTROLPARENT,L"NexgenStudioDebugger",L"Blueprint Studio - Xbox Debugger",
                    WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,820,690,owner,nullptr,wc.hInstance,this);
                if(!m_window)return false;
                m_background=CreateSolidBrush(RGB(24,24,27));m_editBrush=CreateSolidBrush(RGB(38,41,48));
                using DwmAttribute=HRESULT(WINAPI*)(HWND,DWORD,LPCVOID,DWORD);
                if(HMODULE dwm=LoadLibraryW(L"dwmapi.dll"))
                {
                    if(auto attribute=reinterpret_cast<DwmAttribute>(reinterpret_cast<void*>(GetProcAddress(dwm,"DwmSetWindowAttribute"))))
                    {
                        const BOOL dark=TRUE;const DWORD corner=3;
                        const COLORREF caption=RGB(24,24,27),foreground=RGB(230,235,245),border=RGB(48,52,62);
                        attribute(m_window,20,&dark,sizeof(dark));attribute(m_window,33,&corner,sizeof(corner));
                        attribute(m_window,35,&caption,sizeof(caption));attribute(m_window,36,&foreground,sizeof(foreground));attribute(m_window,34,&border,sizeof(border));
                    }
                    FreeLibrary(dwm);
                }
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
                m_mode=child(L"BUTTON",L"Build / install",WS_TABSTOP|BS_PUSHBUTTON,117);
                m_deployHeading=child(L"STATIC",L"BUILD & DEPLOY  /  Choose local files; leave FTP address blank for local output.",0);
                const wchar_t* labels[]={L"Python executable",L"Deployment helper (.py)",L"Xbox runtime folder",L"Redux cooker executable",L"Xbox FTP IPv4",L"FTP username",L"Remote Games folder",L"FTP password"};
                for(int row=0;row<8;++row)
                {
                    m_deployLabels[row]=child(L"STATIC",labels[row],0);
                    m_deployEdits[row]=child(L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL|(row==7?ES_PASSWORD:0),200+row,WS_EX_CLIENTEDGE);
                    SendMessageW(m_deployEdits[row],EM_SETLIMITTEXT,row<4?4096:256,0);
                    if(row<4)m_browse[row]=child(L"BUTTON",L"Browse...",WS_TABSTOP|BS_PUSHBUTTON,210+row);
                }
                m_startLabel=child(L"STATIC",L"Start screen",0);
                m_screens=child(L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,220);
                const wchar_t* actions[]={L"Build / install new",L"Update installation",L"Launch verified title"};
                for(int n=0;n<3;++n)m_deployButtons[n]=child(L"BUTTON",actions[n],WS_TABSTOP|BS_PUSHBUTTON,221+n);
                m_deploySummary=child(L"EDIT",L"",WS_TABSTOP|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|WS_VSCROLL,0,WS_EX_CLIENTEDGE);
                if(!m_mode||!m_deploySummary||!m_screens||!m_deployEdits[7]||!m_deployButtons[2]){close();return false;}
                layout();
            }
            m_pending={};update(view);
            ShowWindow(m_window,SW_SHOWNORMAL);SetForegroundWindow(m_window);
            if(!view.active&&!m_deployMode)SetFocus(m_address);
            return true;
        }
        StudioDebugCommand update(const StudioDebugView& view)
        {
            StudioDebugCommand command=std::move(m_pending);m_pending={};
            if(!m_window)return command;
            updateDeploy(view);
            EnableWindow(m_address,!view.active&&!view.scanning);
            if(m_lastAddress!=view.address||view.active){if(GetFocus()!=m_address||view.active){setText(m_address,wide(view.address));m_lastAddress=view.address;}}
            m_scanning=view.scanning;
            EnableWindow(m_scanButton,studioDebugActionEnabled(view.scanning?StudioDebugAction::CancelScan:StudioDebugAction::Scan,view));
            setText(m_scanButton,view.scanning?L"Cancel scan":L"Auto-scan Xbox");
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
            if(m_background)DeleteObject(m_background);if(m_editBrush)DeleteObject(m_editBrush);
            m_background=m_editBrush=nullptr;m_deployMode=false;m_deployContext.clear();m_screenNames.clear();m_mode=m_deploySummary=nullptr;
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
        static std::string readUtf8(HWND window)
        {
            const int len=GetWindowTextLengthW(window);
            std::wstring value(static_cast<size_t>(len)+1,L'\0');GetWindowTextW(window,value.data(),len+1);
            const int count=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.c_str(),-1,nullptr,0,nullptr,nullptr);
            if(count<=0)return {};
            std::string out(static_cast<size_t>(count),'\0');
            if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.c_str(),-1,out.data(),count,nullptr,nullptr))return {};
            out.pop_back();return out;
        }
        void browse(int row)
        {
            const HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);
            if(FAILED(init))return;
            IFileOpenDialog* picker=nullptr;
            if(SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&picker))))
            {
                FILEOPENDIALOGOPTIONS flags=0;
                if(SUCCEEDED(picker->GetOptions(&flags)))
                    picker->SetOptions(flags|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|(row==2?FOS_PICKFOLDERS:FOS_FILEMUSTEXIST));
                if(row!=2)
                {
                    const COMDLG_FILTERSPEC filters[]={{row==1?L"Python helper":L"Executable",row==1?L"*.py":L"*.exe"},{L"All files",L"*.*"}};
                    picker->SetFileTypes(2,filters);
                }
                if(SUCCEEDED(picker->Show(m_window)))
                {
                    IShellItem* item=nullptr;
                    if(SUCCEEDED(picker->GetResult(&item)))
                    {
                        PWSTR path=nullptr;
                        if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))){SetWindowTextW(m_deployEdits[row],path);CoTaskMemFree(path);}
                        item->Release();
                    }
                }
                picker->Release();
            }
            CoUninitialize();
        }
        void updateDeploy(const StudioDebugView& view)
        {
            const bool changed=m_deployContext!=view.deployContext;
            if(changed)
            {
                m_deployContext=view.deployContext;
                for(size_t row=0;row<7;++row)setText(m_deployEdits[row],row<view.deployFields.size()?wide(view.deployFields[row]):L"");
                setText(m_deployEdits[7],L"");
            }
            if(changed||m_screenNames!=view.deployScreens)
            {
                const auto old=SendMessageW(m_screens,CB_GETCURSEL,0,0);
                const std::string chosen=!changed&&old>=0&&static_cast<size_t>(old)<m_screenNames.size()?m_screenNames[static_cast<size_t>(old)]:view.deployStart;
                m_screenNames=view.deployScreens;SendMessageW(m_screens,CB_RESETCONTENT,0,0);
                int selected=0;
                for(size_t n=0;n<m_screenNames.size();++n)
                {
                    SendMessageW(m_screens,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(wide(m_screenNames[n]).c_str()));
                    if(m_screenNames[n]==chosen)selected=static_cast<int>(n);
                }
                if(!m_screenNames.empty())SendMessageW(m_screens,CB_SETCURSEL,selected,0);
            }
            for(auto edit:m_deployEdits)EnableWindow(edit,!view.deployBusy&&view.canNavigate);
            for(auto button:m_browse)EnableWindow(button,!view.deployBusy&&view.canNavigate);
            EnableWindow(m_screens,!view.deployBusy&&view.canNavigate);
            const StudioDebugAction actions[]={StudioDebugAction::BuildTitle,StudioDebugAction::UpdateTitle,StudioDebugAction::LaunchTitle};
            for(int n=0;n<3;++n)EnableWindow(m_deployButtons[n],studioDebugActionEnabled(actions[n],view));
            setText(m_deploySummary,wide(view.deployStatus.empty()?"Select the runtime, cooker and helper. FTP is optional; disconnect before installing.":view.deployStatus));
        }
        void deployCommand(int index)
        {
            m_pending={};m_pending.context=m_deployContext;
            m_pending.action=index==0?StudioDebugAction::BuildTitle:index==1?StudioDebugAction::UpdateTitle:StudioDebugAction::LaunchTitle;
            if(index==2)return;
            const auto selected=SendMessageW(m_screens,CB_GETCURSEL,0,0);
            if(selected<0||static_cast<size_t>(selected)>=m_screenNames.size()){m_pending={};return;}
            m_pending.screen=m_screenNames[static_cast<size_t>(selected)];
            for(auto edit:m_deployEdits)m_pending.fields.push_back(readUtf8(edit));
            SetWindowTextW(m_deployEdits[7],L"");
        }
        static void setText(HWND window,const std::wstring& value)
        {
            const int count=GetWindowTextLengthW(window);
            std::wstring old(static_cast<size_t>(count)+1,L'\0');GetWindowTextW(window,old.data(),count+1);old.resize(static_cast<size_t>(count));
            if(old!=value)SetWindowTextW(window,value.c_str());
        }
        HWND child(const wchar_t* kind,const wchar_t* title,DWORD style,int id=0,DWORD ex=0)
        {
            if(lstrcmpW(kind,L"BUTTON")==0)style=(style&~static_cast<DWORD>(BS_TYPEMASK))|BS_OWNERDRAW;
            HWND control=CreateWindowExW(ex,kind,title,WS_CHILD|WS_VISIBLE|style,0,0,10,10,m_window,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
            SendMessageW(control,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);return control;
        }
        void layout()
        {
            if(!m_summary||!m_buttons[14]||!m_deploySummary)return;
            RECT r={};GetClientRect(m_window,&r);
            const int width=static_cast<int>(r.right),height=static_cast<int>(r.bottom),gap=8,margin=12;
            const int col=(width-2*margin-2*gap)/3;
            MoveWindow(m_mode,width-160,8,148,28,TRUE);
            setText(m_mode,m_deployMode?L"Back to debugger":L"Build / install");
            const int debugShow=m_deployMode?SW_HIDE:SW_SHOW,deployShow=m_deployMode?SW_SHOW:SW_HIDE;
            for(HWND control:{m_intro,m_address,m_scanButton,m_statusLabel,m_watchLabel,m_watch,m_summary,m_moreButton})ShowWindow(control,debugShow);
            for(auto button:m_buttons)ShowWindow(button,debugShow);
            for(HWND control:{m_deployHeading,m_startLabel,m_screens,m_deploySummary})ShowWindow(control,deployShow);
            for(auto label:m_deployLabels)ShowWindow(label,deployShow);
            for(auto edit:m_deployEdits)ShowWindow(edit,deployShow);
            for(auto button:m_browse)ShowWindow(button,deployShow);
            for(auto button:m_deployButtons)ShowWindow(button,deployShow);
            if(m_deployMode)
            {
                MoveWindow(m_deployHeading,margin,45,width-2*margin,26,TRUE);
                for(int row=0;row<8;++row)
                {
                    const int y=76+36*row;
                    MoveWindow(m_deployLabels[row],margin,y+5,168,25,TRUE);
                    MoveWindow(m_deployEdits[row],184,y,width-196-(row<4?100:0),29,TRUE);
                    if(row<4)MoveWindow(m_browse[row],width-100,y,88,29,TRUE);
                }
                MoveWindow(m_startLabel,margin,369,168,25,TRUE);
                MoveWindow(m_screens,184,364,width-196,200,TRUE);
                for(int n=0;n<3;++n)MoveWindow(m_deployButtons[n],margin+n*(col+gap),405,col,32,TRUE);
                MoveWindow(m_deploySummary,margin,449,width-2*margin,height>461?height-461:10,TRUE);
                InvalidateRect(m_window,nullptr,TRUE);return;
            }
            MoveWindow(m_intro,margin,12,width-178,24,TRUE);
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
                if(message==WM_CLOSE){self->m_pending={};if(self->m_deployEdits[7])SetWindowTextW(self->m_deployEdits[7],L"");ShowWindow(window,SW_HIDE);return 0;}
                if(message==WM_ERASEBKGND&&self->m_background)
                {
                    RECT rect={};GetClientRect(window,&rect);FillRect(reinterpret_cast<HDC>(wParam),&rect,self->m_background);return 1;
                }
                if(message==WM_CTLCOLORSTATIC||message==WM_CTLCOLOREDIT||message==WM_CTLCOLORLISTBOX)
                {
                    const HWND control=reinterpret_cast<HWND>(lParam);
                    const bool edit=message!=WM_CTLCOLORSTATIC||control==self->m_summary||control==self->m_deploySummary;
                    const HDC dc=reinterpret_cast<HDC>(wParam);SetTextColor(dc,RGB(225,230,240));SetBkColor(dc,edit?RGB(38,41,48):RGB(24,24,27));
                    if(self->m_background&&self->m_editBrush)return reinterpret_cast<LRESULT>(edit?self->m_editBrush:self->m_background);
                }
                if(message==WM_DRAWITEM)
                {
                    const auto* item=reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
                    if(item->CtlType==ODT_BUTTON)
                    {
                        const bool disabled=(item->itemState&ODS_DISABLED)!=0,pressed=(item->itemState&ODS_SELECTED)!=0;
                        HBRUSH brush=CreateSolidBrush(disabled?RGB(41,43,49):pressed?RGB(45,79,112):RGB(57,66,82));
                        FillRect(item->hDC,&item->rcItem,brush);DeleteObject(brush);
                        SetBkMode(item->hDC,TRANSPARENT);SetTextColor(item->hDC,disabled?RGB(130,136,148):RGB(240,244,252));
                        wchar_t label[160]={};GetWindowTextW(item->hwndItem,label,160);RECT rect=item->rcItem;
                        DrawTextW(item->hDC,label,-1,&rect,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_END_ELLIPSIS);
                        if(item->itemState&ODS_FOCUS)DrawFocusRect(item->hDC,&rect);
                        return TRUE;
                    }
                }
                if(message==WM_SIZE){self->layout();return 0;}
                if(message==WM_GETMINMAXINFO)
                {
                    auto* bounds=reinterpret_cast<MINMAXINFO*>(lParam);bounds->ptMinTrackSize.x=680;bounds->ptMinTrackSize.y=580;return 0;
                }
                if(message==WM_COMMAND&&HIWORD(wParam)==BN_CLICKED&&LOWORD(wParam)==116)
                {self->m_pending={};self->m_pending.action=self->m_scanning?StudioDebugAction::CancelScan:StudioDebugAction::Scan;self->m_pending.text=readAscii(self->m_address);return 0;}
                if(message==WM_COMMAND&&HIWORD(wParam)==BN_CLICKED)
                {
                    const int id=LOWORD(wParam);
                    if(id==117||id==113){self->m_deployMode=id==113||!self->m_deployMode;self->layout();return 0;}
                    if(id>=210&&id<=213){self->browse(id-210);return 0;}
                    if(id>=221&&id<=223){self->deployCommand(id-221);return 0;}
                }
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
        HWND m_mode=nullptr,m_deployHeading=nullptr,m_startLabel=nullptr,m_screens=nullptr,m_deploySummary=nullptr;
        HWND m_deployLabels[8]={},m_deployEdits[8]={},m_browse[4]={},m_deployButtons[3]={};
        HBRUSH m_background=nullptr,m_editBrush=nullptr;
        std::string m_deployContext;std::vector<std::string> m_screenNames;
        bool m_more=false,m_deployMode=false,m_scanning=false;
        ULONGLONG m_lastSummaryTick=0;
        StudioDebugCommand m_pending;
        std::string m_lastSummary,m_lastWatch,m_lastAddress;
    };
}

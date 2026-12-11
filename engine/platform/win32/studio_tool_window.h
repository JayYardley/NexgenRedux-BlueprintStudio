#pragma once
#include "platform/platform.h"
#include "platform/win32/studio_panel_colors.h"
#include <windows.h>
#include <algorithm>
#include <utility>
#include <cstdlib>

namespace nx
{
    // Each tool has an independent resizable modeless HWND. All mutations go through
    // the workspace's existing document API on its main thread.
    class StudioToolWindow
    {
    public:
        ~StudioToolWindow(){destroy();}
        bool open(HWND owner,const StudioPanelView& view)
        {
            m_settings=view.context=="editor-settings";
            if(!m_window)
            {
                WNDCLASSEXW wc={};wc.cbSize=sizeof(wc);wc.hInstance=GetModuleHandleW(nullptr);
                wc.lpfnWndProc=procedure;wc.lpszClassName=L"NexgenStudioToolPanel";
                wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));wc.hbrBackground=GetSysColorBrush(COLOR_BTNFACE);
                if(!RegisterClassExW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
                m_window=CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,wide(view.title).c_str(),
                    (m_settings?(WS_POPUP|WS_THICKFRAME|WS_SYSMENU):(WS_OVERLAPPEDWINDOW))|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,m_settings?760:460,m_settings?720:550,owner,nullptr,wc.hInstance,this);
                if(!m_window)return false;
                applyPalette(view.palette);
                m_help=child(L"STATIC",L"",0,1);
                m_search=child(L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL,2,m_settings?0:WS_EX_CLIENTEDGE);
                SendMessageW(m_search,0x1501,TRUE,reinterpret_cast<LPARAM>(L"Search this panel...")); // EM_SETCUEBANNER (not declared by older SDKs)
                m_list=child(L"LISTBOX",L"",WS_TABSTOP|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|
                    (m_settings?0:WS_VSCROLL|WS_HSCROLL),3,m_settings?0:WS_EX_CLIENTEDGE);
                if(m_settings&&m_list)
                {
                    SendMessageW(m_list,LB_SETITEMHEIGHT,0,38);
                    m_listProc=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(m_list,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(settingsListProcedure)));
                }
                m_value=child(L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL,4,m_settings?0:WS_EX_CLIENTEDGE);
                SendMessageW(m_value,EM_SETLIMITTEXT,4096,0);
                if(!m_settings)
                {
                    for(unsigned i=0;i<4;++i)
                    {
                        m_axisLabels[i]=child(L"STATIC",L"",0,static_cast<int>(24+i));
                        m_axes[i]=child(L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL,static_cast<int>(20+i),WS_EX_CLIENTEDGE);
                        SendMessageW(m_axes[i],EM_SETLIMITTEXT,64,0);
                    }
                    m_choice=child(L"BUTTON",L"Choose value",WS_TABSTOP|BS_OWNERDRAW,28);
                }
                m_activate=child(L"BUTTON",L"Open",WS_TABSTOP|BS_OWNERDRAW,5);
                m_apply=child(L"BUTTON",L"Apply value",WS_TABSTOP|BS_OWNERDRAW,6);
                m_dock=child(L"BUTTON",L"Dock back / close",WS_TABSTOP|BS_OWNERDRAW,7);
                if(!m_help||!m_search||!m_list||!m_value||!m_activate||!m_apply||!m_dock){destroy();return false;}
                if(!m_settings)
                {
                    if(!m_choice){destroy();return false;}
                    for(unsigned i=0;i<4;++i)if(!m_axes[i]||!m_axisLabels[i]){destroy();return false;}
                }
                layout();
            }
            m_pending={};m_view={};m_selectedKey.clear();
            ShowWindow(m_window,SW_SHOWNORMAL);update(view);SetForegroundWindow(m_window);SetFocus(m_search);
            return true;
        }
        StudioPanelCommand update(const StudioPanelView& view)
        {
            auto result=std::move(m_pending);m_pending={};
            if(!m_window||!IsWindowVisible(m_window))return result;
            if(m_palette!=view.palette||!m_background||!m_fieldBrush)applyPalette(view.palette);
            const bool changed=m_view.context!=view.context||m_view.rows!=view.rows;
            const bool contextChanged=m_view.context!=view.context;
            if(m_view.help!=view.help)SetWindowTextW(m_help,wide(view.help).c_str());
            if(m_view.action!=view.action)SetWindowTextW(m_activate,wide(view.action).c_str());
            m_view=view;
            if(changed)
            {
                if(contextChanged)m_selectedKey.clear();
                rebuild();
            }
            refreshButtons();
            return result;
        }
        bool dialogMessage(MSG& msg)
        {return m_window&&IsWindowVisible(m_window)&&(msg.hwnd==m_window||IsChild(m_window,msg.hwnd))&&IsDialogMessageW(m_window,&msg);}
        void destroy()
        {
            if(m_window)DestroyWindow(m_window);
            m_window=m_help=m_search=m_list=m_value=m_activate=m_apply=m_dock=m_choice=nullptr;
            for(unsigned i=0;i<4;++i){m_axes[i]=m_axisLabels[i]=nullptr;}
            m_choiceDraft.clear();
            if(m_background)DeleteObject(m_background);if(m_fieldBrush)DeleteObject(m_fieldBrush);
            m_background=m_fieldBrush=nullptr;
            m_pending={};m_view={};m_visible.clear();m_selectedKey.clear();m_lastQuery.clear();m_sliderDragging=false;m_listProc=nullptr;m_scrollDragging=false;m_wheel=0;
        }
    private:
        void applyPalette(const StudioPanelPalette& palette)
        {
            HBRUSH background=CreateSolidBrush(studioNativeColor(palette.background)),field=CreateSolidBrush(studioNativeColor(palette.field));
            if(!background||!field){if(background)DeleteObject(background);if(field)DeleteObject(field);return;}
            if(m_background)DeleteObject(m_background);if(m_fieldBrush)DeleteObject(m_fieldBrush);
            m_background=background;m_fieldBrush=field;m_palette=palette;
            studioNativeCaption(m_window,palette);
            RedrawWindow(m_window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_FRAME);
        }
        static std::wstring wide(const std::string& value)
        {
            if(value.empty())return {};
            const int count=MultiByteToWideChar(CP_UTF8,0,value.c_str(),-1,nullptr,0);
            if(count<=0)return {};
            std::wstring result(static_cast<size_t>(count),L'\0');
            if(!MultiByteToWideChar(CP_UTF8,0,value.c_str(),-1,result.data(),count))return {};
            result.pop_back();return result;
        }
        static std::string read(HWND window)
        {
            const int length=GetWindowTextLengthW(window);
            std::wstring value(static_cast<size_t>(length)+1,L'\0');
            GetWindowTextW(window,value.data(),length+1);
            const int count=WideCharToMultiByte(CP_UTF8,0,value.c_str(),-1,nullptr,0,nullptr,nullptr);
            if(count<=0)return {};
            std::string result(static_cast<size_t>(count),'\0');
            if(!WideCharToMultiByte(CP_UTF8,0,value.c_str(),-1,result.data(),count,nullptr,nullptr))return {};
            result.pop_back();return result;
        }
        static std::string lower(std::string s)
        {for(char& ch:s)if(ch>='A'&&ch<='Z')ch=static_cast<char>(ch-'A'+'a');return s;}
        HWND child(const wchar_t* kind,const wchar_t* label,DWORD style,int id,DWORD ex=0)
        {
            HWND control=CreateWindowExW(ex,kind,label,WS_CHILD|WS_VISIBLE|style,0,0,1,1,m_window,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
            SendMessageW(control,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
            return control;
        }
        const StudioPanelRow* selection() const
        {
            const auto at=SendMessageW(m_list,LB_GETCURSEL,0,0);
            if(at==LB_ERR||static_cast<size_t>(at)>=m_visible.size())return nullptr;
            return &m_view.rows[m_visible[static_cast<size_t>(at)]];
        }
        bool componentEditor(const StudioPanelRow* row) const
        {return !m_settings&&row&&studioPanelHasComponents(*row);}
        bool choiceEditor(const StudioPanelRow* row) const
        {return !m_settings&&row&&row->editable&&!row->choices.empty();}
        bool valueFocused() const
        {
            const HWND focus=GetFocus();
            if(focus==m_value||focus==m_choice)return focus!=nullptr;
            for(const auto axis:m_axes)if(axis&&axis==focus)return true;
            return false;
        }
        void refreshButtons()
        {
            const auto* row=selection();
            const bool editable=m_view.enabled&&row&&row->editable;
            EnableWindow(m_activate,m_view.enabled&&row&&!m_view.action.empty());
            EnableWindow(m_apply,editable);
            EnableWindow(m_value,editable&&!componentEditor(row)&&!choiceEditor(row));
            if(m_choice)EnableWindow(m_choice,editable&&choiceEditor(row));
            for(unsigned i=0;i<4;++i)if(m_axes[i])EnableWindow(m_axes[i],editable&&componentEditor(row)&&i<row->axes.size());
        }
        void showChoiceDraft(const StudioPanelRow& row)
        {
            const auto label=wide(studioPanelChoiceLabel(row,m_choiceDraft))+L"  \x25be";
            SetWindowTextW(m_choice,label.c_str());InvalidateRect(m_choice,nullptr,TRUE);
        }
        void select()
        {
            const auto* row=selection();m_selectedKey=row?row->key:std::string{};
            SetWindowTextW(m_value,row?wide(row->value).c_str():L"");
            if(componentEditor(row))for(unsigned i=0;i<row->axes.size();++i)
            {
                SetWindowTextW(m_axisLabels[i],wide(row->axes[i]).c_str());
                SetWindowTextW(m_axes[i],wide(row->components[i]).c_str());
            }
            m_choiceDraft=row?row->value:std::string{};
            if(choiceEditor(row))showChoiceDraft(*row);
            refreshButtons();layout();
            if(m_settings)InvalidateRect(m_list,nullptr,FALSE);
        }
        void chooseValue()
        {
            const auto* row=selection();if(!m_view.enabled||!choiceEditor(row))return;
            const auto choices=row->choices;
            HMENU menu=CreatePopupMenu();if(!menu)return;
            m_popupChoices.clear();m_popupSelected=studioPanelChoiceLabel(*row,m_choiceDraft);
            for(size_t i=0;i<choices.size();++i)
            {
                m_popupChoices.push_back(choices[i].label);
                AppendMenuW(menu,MF_OWNERDRAW,static_cast<UINT_PTR>(i+1),reinterpret_cast<LPCWSTR>(static_cast<UINT_PTR>(i+1)));
            }
            RECT bounds={};GetWindowRect(m_choice,&bounds);
            const UINT chosen=static_cast<UINT>(TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_LEFTALIGN,bounds.left,bounds.bottom,0,m_window,nullptr));
            DestroyMenu(menu);m_popupChoices.clear();m_popupSelected.clear();
            if(chosen&&chosen<=choices.size())
            {
                m_choiceDraft=choices[chosen-1].value;
                if(const auto* selected=selection();choiceEditor(selected))showChoiceDraft(*selected);
            }
        }
        void rebuild()
        {
            if(!m_list)return;
            const auto oldTop=SendMessageW(m_list,LB_GETTOPINDEX,0,0);
            const auto query=lower(read(m_search));
            const bool queryChanged=m_lastQuery!=query;m_lastQuery=query;
            SendMessageW(m_list,WM_SETREDRAW,FALSE,0);SendMessageW(m_list,LB_RESETCONTENT,0,0);
            m_visible.clear();int selected=-1;
            std::vector<size_t> ordered;
            for(size_t i=0;i<m_view.rows.size();++i)ordered.push_back(i);
            if(m_settings)std::stable_sort(ordered.begin(),ordered.end(),[&](size_t a,size_t b)
                {return settingGroupOrder(m_view.rows[a].key)<settingGroupOrder(m_view.rows[b].key);});
            for(size_t i:ordered)
            {
                const auto& row=m_view.rows[i];const auto label=row.label+(row.value.empty()?"":" = "+row.value);
                if(!query.empty()&&lower(label).find(query)==std::string::npos)continue;
                const auto native=wide(label);
                const auto at=SendMessageW(m_list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(native.c_str()));
                if(at<0)continue;
                m_visible.push_back(i);
                if(row.key==m_selectedKey)selected=static_cast<int>(at);
            }
            if(!m_settings)SendMessageW(m_list,LB_SETHORIZONTALEXTENT,1600,0);
            else if(!queryChanged&&oldTop>=0&&static_cast<size_t>(oldTop)<m_visible.size())SendMessageW(m_list,LB_SETTOPINDEX,static_cast<WPARAM>(oldTop),0);
            SendMessageW(m_list,LB_SETCURSEL,static_cast<WPARAM>(selected),0);
            SendMessageW(m_list,WM_SETREDRAW,TRUE,0);InvalidateRect(m_list,nullptr,TRUE);
            if(!valueFocused()||!selection())select();
        }
        static unsigned settingGroupOrder(const std::string& key)
        {
            if(key.rfind("appearance",0)==0||key=="density"||key=="wires")return 0;
            if(key=="interval"||key=="projectAutosave")return 2;
            if(key=="confirm"||key=="reset")return 3;
            return 1;
        }
        static const char* settingGroup(const std::string& key)
        {
            const char* labels[]={"Appearance / Graph","Viewport / Camera","Autosave / Recovery","General"};
            return labels[settingGroupOrder(key)];
        }
        void drawSetting(const DRAWITEMSTRUCT& item)
        {
            if(item.itemID>=m_visible.size())return;
            const auto& row=m_view.rows[m_visible[item.itemID]];
            RECT r=item.rcItem;
            const int clip=SaveDC(item.hDC);
            IntersectClipRect(item.hDC,r.left,r.top,r.right,r.bottom);
            const bool selected=(item.itemState&ODS_SELECTED)!=0;
            HBRUSH brush=CreateSolidBrush(studioNativeColor(selected?m_palette.selected:m_palette.background));
            FillRect(item.hDC,&r,brush);DeleteObject(brush);
            SetBkMode(item.hDC,TRANSPARENT);
            const LONG split=r.left+(r.right-r.left)*53/100,reset=r.right-66;
            const bool startsGroup=item.itemID==0||settingGroupOrder(m_view.rows[m_visible[item.itemID-1]].key)!=settingGroupOrder(row.key);
            if(startsGroup)
            {
                RECT group={r.left+12,r.top+2,split-8,r.top+15};
                SetTextColor(item.hDC,studioNativeColor(selected?m_palette.text:m_palette.muted));
                const auto category=wide(settingGroup(row.key));
                DrawTextW(item.hDC,category.c_str(),-1,&group,DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
                RECT rule={r.left,r.top,r.right,r.top+1};
                brush=CreateSolidBrush(studioNativeColor(m_palette.border));FillRect(item.hDC,&rule,brush);DeleteObject(brush);
            }
            RECT label={r.left+12,r.top+(startsGroup?16:0),split-8,r.bottom-2};
            SetTextColor(item.hDC,studioNativeColor(m_palette.text));
            const std::string& key=row.key;
            const auto concise=key=="appearanceTheme"?"Theme":key=="appearanceVision"?"Graph colour accessibility":
                key=="appearanceShapes"?"Extra graph pin shapes":key=="appearanceAccent"?"Custom accent (#RRGGBB)":
                key=="appearanceWireWidth"?"Graph wire weight":key=="projectAutosave"?"Autosave named projects":
                key=="interval"?"Autosave interval (seconds)":key=="density"?"UI density":key=="wires"?"Graph wire style":
                key=="freeLook"?"First-person camera":key=="fov"?"Camera field of view":key=="speed"?"Camera speed (units/s)":row.label.c_str();
            auto title=wide(concise);
            DrawTextW(item.hDC,title.c_str(),-1,&label,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
            RECT field={split,r.top+7,reset-6,r.bottom-7};
            const bool toggle=row.value=="On"||row.value=="Off";
            const auto choices=studioSettingChoices(row.key);
            brush=CreateSolidBrush(studioNativeColor(toggle&&row.value=="On"?m_palette.action:m_palette.field));FillRect(item.hDC,&field,brush);DeleteObject(brush);
            brush=CreateSolidBrush(studioNativeColor(m_palette.border));FrameRect(item.hDC,&field,brush);DeleteObject(brush);
            SetTextColor(item.hDC,studioNativeColor(m_view.enabled?m_palette.text:m_palette.muted));
            auto value=wide(row.value.empty()?"Run":studioSettingDisplay(row));
            RECT valueRect={field.left+(toggle?30:8),field.top,field.right-(!choices.empty()?20:4),field.bottom};
            if(toggle)
            {
                RECT check={field.left+8,field.top+5,field.left+22,field.bottom-5};
                brush=CreateSolidBrush(studioNativeColor(m_palette.accent));FrameRect(item.hDC,&check,brush);DeleteObject(brush);
                if(row.value=="On")
                {
                    HPEN pen=CreatePen(PS_SOLID,2,studioNativeColor(m_palette.text));HGDIOBJ old=SelectObject(item.hDC,pen);
                    const LONG mid=(check.top+check.bottom)/2;
                    MoveToEx(item.hDC,check.left+3,mid,nullptr);LineTo(item.hDC,check.left+6,mid+3);LineTo(item.hDC,check.right-2,mid-4);
                    SelectObject(item.hDC,old);DeleteObject(pen);
                }
            }
            DrawTextW(item.hDC,value.c_str(),-1,&valueRect,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
            if(!choices.empty())
            {
                const LONG x=field.right-12,y=(field.top+field.bottom)/2;
                HPEN pen=CreatePen(PS_SOLID,1,studioNativeColor(m_palette.text));HGDIOBJ old=SelectObject(item.hDC,pen);
                MoveToEx(item.hDC,x-4,y-2,nullptr);LineTo(item.hDC,x,y+2);LineTo(item.hDC,x+4,y-2);
                SelectObject(item.hDC,old);DeleteObject(pen);
            }
            if(studioSettingDefault(row.key))
            {
                RECT button={reset,r.top+7,r.right-5,r.bottom-7};
                brush=CreateSolidBrush(studioNativeColor(m_palette.raised));FillRect(item.hDC,&button,brush);DeleteObject(brush);
                DrawTextW(item.hDC,L"Reset",-1,&button,DT_SINGLELINE|DT_VCENTER|DT_CENTER);
            }
            if(item.itemState&ODS_FOCUS)
            {
                RECT focus={r.left+2,r.top+5,r.left+4,r.bottom-5};
                brush=CreateSolidBrush(studioNativeColor(m_palette.accent));FillRect(item.hDC,&focus,brush);DeleteObject(brush);
            }
            RestoreDC(item.hDC,clip);
        }
        void drawRow(const DRAWITEMSTRUCT& item)
        {
            const int saved=SaveDC(item.hDC);
            HBRUSH brush=CreateSolidBrush(studioNativeColor((item.itemState&ODS_SELECTED)?m_palette.selected:m_palette.field));
            FillRect(item.hDC,&item.rcItem,brush);DeleteObject(brush);
            if(item.itemID<m_visible.size())
            {
                const auto& row=m_view.rows[m_visible[item.itemID]];
                const auto label=wide(row.label+(row.value.empty()?"":" = "+row.value));
                RECT r=item.rcItem;r.left+=2;
                SetBkMode(item.hDC,TRANSPARENT);SetTextColor(item.hDC,studioNativeColor(m_palette.text));
                DrawTextW(item.hDC,label.c_str(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
                if(item.itemState&ODS_FOCUS)DrawFocusRect(item.hDC,&item.rcItem);
            }
            RestoreDC(item.hDC,saved);
        }
        int scrollLimit() const
        {
            RECT area={};GetClientRect(m_list,&area);
            const int rows=std::max(1,static_cast<int>(area.bottom)/38);
            return std::max(0,static_cast<int>(m_visible.size())-rows);
        }
        void scrollTo(int top)
        {
            SendMessageW(m_list,LB_SETTOPINDEX,static_cast<WPARAM>(std::clamp(top,0,scrollLimit())),0);
            InvalidateRect(m_list,nullptr,FALSE);
        }
        void scrollAt(int y)
        {
            RECT area={};GetClientRect(m_list,&area);
            scrollTo(static_cast<int>(std::clamp(static_cast<double>(y)/std::max(1L,area.bottom),0.0,1.0)*scrollLimit()+.5));
        }
        void paintSettingsList(HDC output)
        {
            RECT area={};GetClientRect(m_list,&area);
            if(area.right<=0||area.bottom<=0)return;
            HDC memory=CreateCompatibleDC(output);
            HBITMAP bitmap=memory?CreateCompatibleBitmap(output,area.right,area.bottom):nullptr;
            HDC dc=bitmap?memory:output;
            HGDIOBJ oldBitmap=bitmap?SelectObject(memory,bitmap):nullptr;
            HGDIOBJ oldFont=SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
            HBRUSH bg=CreateSolidBrush(studioNativeColor(m_palette.background));FillRect(dc,&area,bg);DeleteObject(bg);
            const int top=std::max(0,static_cast<int>(SendMessageW(m_list,LB_GETTOPINDEX,0,0)));
            const auto current=SendMessageW(m_list,LB_GETCURSEL,0,0);
            const LONG right=area.right-9; // constant inset; never changes with scroll visibility
            for(int i=top,y=0;i<static_cast<int>(m_visible.size())&&y<area.bottom;++i,y+=38)
            {
                DRAWITEMSTRUCT item={};item.CtlType=ODT_LISTBOX;item.itemID=static_cast<UINT>(i);
                item.hDC=dc;item.hwndItem=m_list;item.rcItem={0,y,right,y+38};
                if(current==i)item.itemState=ODS_SELECTED|(GetFocus()==m_list?ODS_FOCUS:0);
                drawSetting(item);
            }
            const int limit=scrollLimit();
            if(limit)
            {
                const LONG thumb=std::max(18L,area.bottom*std::max(1L,area.bottom/38)/static_cast<LONG>(m_visible.size()));
                const LONG y=(area.bottom-thumb)*std::min(top,limit)/limit;
                RECT grip={area.right-5,y,area.right-2,y+thumb};
                HBRUSH brush=CreateSolidBrush(studioNativeColor(m_palette.muted));FillRect(dc,&grip,brush);DeleteObject(brush);
            }
            SelectObject(dc,oldFont);
            if(bitmap){BitBlt(output,0,0,area.right,area.bottom,memory,0,0,SRCCOPY);SelectObject(memory,oldBitmap);DeleteObject(bitmap);}
            if(memory)DeleteDC(memory);
        }
        static LRESULT CALLBACK settingsListProcedure(HWND window,UINT message,WPARAM wParam,LPARAM lParam)
        {
            auto* self=reinterpret_cast<StudioToolWindow*>(GetWindowLongPtrW(GetParent(window),GWLP_USERDATA));
            if(!self||!self->m_listProc)return DefWindowProcW(window,message,wParam,lParam);
            if(message==WM_ERASEBKGND)return 1;
            if(message==WM_PAINT){PAINTSTRUCT paint={};HDC dc=BeginPaint(window,&paint);self->paintSettingsList(dc);EndPaint(window,&paint);return 0;}
            if(message==WM_PRINTCLIENT){self->paintSettingsList(reinterpret_cast<HDC>(wParam));return 0;}
            if(message==WM_MOUSEWHEEL)
            {
                self->m_wheel+=static_cast<short>(HIWORD(wParam));
                const int steps=self->m_wheel/WHEEL_DELTA;self->m_wheel%=WHEEL_DELTA;
                if(steps)self->scrollTo(static_cast<int>(SendMessageW(window,LB_GETTOPINDEX,0,0))-steps*3);
                return 0;
            }
            if(message==WM_MOUSEMOVE&&self->m_scrollDragging){self->scrollAt(static_cast<short>(HIWORD(lParam)));return 0;}
            if(message==WM_LBUTTONUP&&self->m_scrollDragging){self->m_scrollDragging=false;ReleaseCapture();return 0;}
            if(message==WM_CAPTURECHANGED)self->m_scrollDragging=false;
            if(message==WM_LBUTTONDOWN&&self->m_view.enabled)
            {
                RECT area={};GetClientRect(window,&area);
                if(static_cast<short>(LOWORD(lParam))>=area.right-9&&self->scrollLimit())
                {self->m_scrollDragging=true;SetCapture(window);self->scrollAt(static_cast<short>(HIWORD(lParam)));return 0;}
                const LRESULT hit=SendMessageW(window,LB_ITEMFROMPOINT,0,lParam);
                const size_t i=LOWORD(hit);
                if(!HIWORD(hit)&&i<self->m_visible.size())
                {
                    RECT r={};SendMessageW(window,LB_GETITEMRECT,static_cast<WPARAM>(i),reinterpret_cast<LPARAM>(&r));r.right=area.right-9;
                    const int x=static_cast<short>(LOWORD(lParam));
                    const auto& row=self->m_view.rows[self->m_visible[i]];
                    if(x>=r.left+(r.right-r.left)*53/100)
                    {
                        SendMessageW(window,LB_SETCURSEL,static_cast<WPARAM>(i),0);self->select();SetFocus(window);
                        if(x>=r.right-66)
                        {
                            if(studioSettingDefault(row.key))self->m_pending={StudioPanelAction::Reset,self->m_view.context,row.key,{}};
                            return 0;
                        }
                        const auto choices=studioSettingChoices(row.key);
                        if(!choices.empty())
                        {
                            HMENU menu=CreatePopupMenu();
                            if(menu)
                            {
                                self->m_popupChoices=choices;self->m_popupSelected=studioSettingDisplay(row);
                                for(size_t j=0;j<choices.size();++j)
                                    AppendMenuW(menu,MF_OWNERDRAW,static_cast<UINT_PTR>(j+1),reinterpret_cast<LPCWSTR>(static_cast<UINT_PTR>(j+1)));
                                POINT at={r.left+(r.right-r.left)*53/100,r.bottom};ClientToScreen(window,&at);
                                const UINT choice=static_cast<UINT>(TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_LEFTALIGN,at.x,at.y,0,self->m_window,nullptr));
                                DestroyMenu(menu);self->m_popupChoices.clear();self->m_popupSelected.clear();
                                if(choice&&choice<=choices.size())self->m_pending={StudioPanelAction::Apply,self->m_view.context,row.key,std::to_string(choice-1+(row.key=="appearanceWireWidth"?1u:0u))};
                            }
                        }
                        else if(row.value=="On"||row.value=="Off"||!row.editable)self->submit(StudioPanelAction::Activate);
                        else {SetFocus(self->m_value);SendMessageW(self->m_value,EM_SETSEL,0,-1);}
                        return 0;
                    }
                }
            }
            const auto result=CallWindowProcW(self->m_listProc,window,message,wParam,lParam);
            if(message==WM_KEYDOWN||message==WM_LBUTTONDOWN||message==WM_LBUTTONUP||message==WM_SIZE||
               message==WM_SETFOCUS||message==WM_KILLFOCUS||message==LB_SETTOPINDEX||message==LB_SETCURSEL||message==WM_VSCROLL)
                InvalidateRect(window,nullptr,FALSE);
            return result;
        }
        void layout()
        {
            if(!m_dock)return;
            RECT r={};GetClientRect(m_window,&r);
            const int width=static_cast<int>(r.right),height=static_cast<int>(r.bottom),space=width-24,third=space/3;
            const auto move=[](HWND control,int x,int y,int w,int h)
            {
                RECT current={};GetWindowRect(control,&current);
                POINT origin={current.left,current.top};ScreenToClient(GetParent(control),&origin);
                if(origin.x!=x||origin.y!=y||current.right-current.left!=w||current.bottom-current.top!=h)
                    MoveWindow(control,x,y,w,h,TRUE);
            };
            const int header=m_settings?30:0;
            move(m_help,12,10+header,space,43);move(m_search,12,55+header,space,26);
            move(m_list,12,89+header,space,std::max(20,height-180-header));
            const auto* row=selection();
            const bool axes=componentEditor(row),choices=choiceEditor(row);
            const bool slider=studioPanelRange(m_view,row).enabled();
            ShowWindow(m_value,axes||choices?SW_HIDE:SW_SHOWNA);
            move(m_value,12,height-83,slider?space/2-8:space,28);
            if(m_choice){ShowWindow(m_choice,choices?SW_SHOWNA:SW_HIDE);move(m_choice,12,height-83,space,28);}
            for(unsigned i=0;i<4;++i)if(m_axes[i])
            {
                const bool visible=axes&&i<row->axes.size();
                ShowWindow(m_axes[i],visible?SW_SHOWNA:SW_HIDE);ShowWindow(m_axisLabels[i],visible?SW_SHOWNA:SW_HIDE);
                if(visible)
                {
                    const int count=static_cast<int>(row->axes.size());
                    const int start=12+space*static_cast<int>(i)/count,end=12+space*static_cast<int>(i+1)/count;
                    move(m_axisLabels[i],start,height-88,18,28);
                    move(m_axes[i],start+18,height-88,end-start-22,28);
                }
            }
            RECT track={width/2,height-85,width-12,height-52};InvalidateRect(m_window,&track,TRUE);
            move(m_activate,12,height-45,third-4,32);
            move(m_apply,12+third,height-45,third-4,32);
            move(m_dock,12+2*third,height-45,space-2*third,32);
        }
        RECT sliderRect() const
        {
            RECT r={};GetClientRect(m_window,&r);
            return {r.right/2+10,r.bottom-83,r.right-22,r.bottom-55};
        }
        void updateSlider(int x)
        {
            const auto* row=selection();const auto range=studioPanelRange(m_view,row);
            if(!range.enabled())return;
            const auto track=sliderRect();
            const double fraction=static_cast<double>(x-track.left)/std::max(1L,track.right-track.left);
            const auto value=std::to_string(range.value(fraction));
            SetWindowTextW(m_value,wide(value).c_str());
            m_pending={StudioPanelAction::Apply,m_view.context,row->key,value};
            InvalidateRect(m_window,&track,TRUE);
        }
        void paintSlider(HDC dc)
        {
            const auto range=studioPanelRange(m_view,selection());
            if(!range.enabled())return;
            const auto r=sliderRect();const LONG mid=(r.top+r.bottom)/2;
            RECT track={r.left,mid-2,r.right,mid+2};
            HBRUSH brush=CreateSolidBrush(studioNativeColor(m_palette.border));FillRect(dc,&track,brush);DeleteObject(brush);
            const double value=std::strtod(read(m_value).c_str(),nullptr);
            const LONG at=r.left+static_cast<LONG>(range.position(value)*(r.right-r.left));
            RECT fill={r.left,mid-2,at,mid+2};
            brush=CreateSolidBrush(studioNativeColor(m_palette.accent));FillRect(dc,&fill,brush);
            HGDIOBJ oldBrush=SelectObject(dc,brush),oldPen=SelectObject(dc,GetStockObject(NULL_PEN));
            Ellipse(dc,at-7,mid-7,at+7,mid+7);
            SelectObject(dc,oldPen);SelectObject(dc,oldBrush);DeleteObject(brush);
        }
        void submit(StudioPanelAction action)
        {
            const auto* row=selection();
            if(!m_view.enabled||!row||(action==StudioPanelAction::Apply&&!row->editable)||(action==StudioPanelAction::Activate&&m_view.action.empty()))return;
            std::string value;
            if(action==StudioPanelAction::Apply)
            {
                if(componentEditor(row))
                {
                    std::vector<std::string> parts;
                    for(size_t i=0;i<row->axes.size();++i)parts.push_back(read(m_axes[i]));
                    if(!studioPanelJoinComponents(*row,parts,value))
                    {SetWindowTextW(m_help,L"Enter every component before applying.");return;}
                }
                else if(choiceEditor(row))value=m_choiceDraft;
                else value=read(m_value);
            }
            StudioPanelCommand command{action,m_view.context,row->key,std::move(value)};
            if(studioPanelCommandMatches(command,m_view))m_pending=std::move(command);
        }
        void hide(){m_pending={StudioPanelAction::Close,{},{},{}};ShowWindow(m_window,SW_HIDE);}
        static LRESULT CALLBACK procedure(HWND window,UINT message,WPARAM wParam,LPARAM lParam)
        {
            if(message==WM_NCCREATE)
            {
                const auto* create=reinterpret_cast<const CREATESTRUCTW*>(lParam);
                SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
            }
            auto* self=reinterpret_cast<StudioToolWindow*>(GetWindowLongPtrW(window,GWLP_USERDATA));
            if(self)
            {
                if(message==WM_CLOSE){self->hide();return 0;}
                if(self->m_settings)
                {
                    if(message==WM_NCCALCSIZE)return 0;
                    if(message==WM_NCHITTEST)
                    {
                        POINT point={static_cast<short>(LOWORD(lParam)),static_cast<short>(HIWORD(lParam))};ScreenToClient(window,&point);
                        RECT r={};GetClientRect(window,&r);
                        const bool l=point.x<6,t=point.y<6,right=point.x>=r.right-6,b=point.y>=r.bottom-6;
                        if(t&&l)return HTTOPLEFT;if(t&&right)return HTTOPRIGHT;if(b&&l)return HTBOTTOMLEFT;if(b&&right)return HTBOTTOMRIGHT;
                        if(l)return HTLEFT;if(right)return HTRIGHT;if(t)return HTTOP;if(b)return HTBOTTOM;
                        if(point.y<30&&point.x<r.right-42)return HTCAPTION;
                        return HTCLIENT;
                    }
                    if(message==WM_LBUTTONDOWN)
                    {
                        RECT r={};GetClientRect(window,&r);
                        if(static_cast<short>(HIWORD(lParam))<30&&static_cast<short>(LOWORD(lParam))>=r.right-42){self->hide();return 0;}
                    }
                }
                if(message==WM_ERASEBKGND&&self->m_background)
                {RECT rect={};GetClientRect(window,&rect);FillRect(reinterpret_cast<HDC>(wParam),&rect,self->m_background);return 1;}
                if(message==WM_CTLCOLORSTATIC||message==WM_CTLCOLOREDIT||message==WM_CTLCOLORLISTBOX)
                {
                    const HWND control=reinterpret_cast<HWND>(lParam);
                    const bool field=message!=WM_CTLCOLORSTATIC||control==self->m_value||control==self->m_search;
                    const HDC dc=reinterpret_cast<HDC>(wParam);
                    SetTextColor(dc,studioNativeColor(IsWindowEnabled(control)?self->m_palette.text:self->m_palette.muted));
                    SetBkColor(dc,studioNativeColor(field?self->m_palette.field:self->m_palette.background));
                    if(self->m_background&&self->m_fieldBrush)return reinterpret_cast<LRESULT>(field?self->m_fieldBrush:self->m_background);
                }
                if(message==WM_MEASUREITEM)
                {
                    auto* item=reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
                    if(item->CtlType==ODT_MENU){item->itemWidth=210;item->itemHeight=26;return TRUE;}
                    if(item->CtlType==ODT_LISTBOX)
                    {
                        HDC dc=GetDC(window);HGDIOBJ old=SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
                        TEXTMETRICW metrics={};GetTextMetricsW(dc,&metrics);SelectObject(dc,old);ReleaseDC(window,dc);
                        item->itemHeight=self->m_settings?38u:static_cast<UINT>(std::max(1L,metrics.tmHeight));return TRUE;
                    }
                }
                if(message==WM_DRAWITEM)
                {
                    const auto* item=reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
                    if(item->CtlType==ODT_MENU&&item->itemData>0&&item->itemData<=self->m_popupChoices.size())
                    {
                        const auto& value=self->m_popupChoices[static_cast<size_t>(item->itemData-1)];
                        const bool selected=(item->itemState&ODS_SELECTED)!=0;
                        HBRUSH brush=CreateSolidBrush(studioNativeColor(selected?self->m_palette.selected:self->m_palette.background));FillRect(item->hDC,&item->rcItem,brush);DeleteObject(brush);
                        SetBkMode(item->hDC,TRANSPARENT);SetTextColor(item->hDC,studioNativeColor(self->m_palette.text));
                        HGDIOBJ old=SelectObject(item->hDC,GetStockObject(DEFAULT_GUI_FONT));
                        RECT r=item->rcItem;r.left+=10;r.right-=20;
                        const auto label=wide(value);DrawTextW(item->hDC,label.c_str(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
                        if(value==self->m_popupSelected)
                        {
                            const LONG x=item->rcItem.right-12,y=(r.top+r.bottom)/2;
                            HPEN pen=CreatePen(PS_SOLID,2,studioNativeColor(self->m_palette.accent));HGDIOBJ oldPen=SelectObject(item->hDC,pen);
                            MoveToEx(item->hDC,x-5,y,nullptr);LineTo(item->hDC,x-2,y+3);LineTo(item->hDC,x+4,y-4);
                            SelectObject(item->hDC,oldPen);DeleteObject(pen);
                        }
                        SelectObject(item->hDC,old);return TRUE;
                    }
                    if(item->CtlType==ODT_LISTBOX&&self->m_settings){InvalidateRect(self->m_list,nullptr,FALSE);return TRUE;}
                    if(item->CtlType==ODT_LISTBOX){self->drawRow(*item);return TRUE;}
                    if(item->CtlType==ODT_BUTTON)
                    {
                        const bool disabled=(item->itemState&ODS_DISABLED)!=0,pressed=(item->itemState&ODS_SELECTED)!=0;
                        HBRUSH brush=CreateSolidBrush(studioNativeColor(disabled?self->m_palette.background:pressed?self->m_palette.selected:self->m_palette.raised));
                        if(brush){FillRect(item->hDC,&item->rcItem,brush);DeleteObject(brush);}
                        SetBkMode(item->hDC,TRANSPARENT);SetTextColor(item->hDC,studioNativeColor(disabled?self->m_palette.muted:self->m_palette.text));
                        wchar_t label[160]={};GetWindowTextW(item->hwndItem,label,160);RECT rect=item->rcItem;
                        DrawTextW(item->hDC,label,-1,&rect,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_END_ELLIPSIS);
                        if(item->itemState&ODS_FOCUS)DrawFocusRect(item->hDC,&rect);
                        return TRUE;
                    }
                }
                if(message==WM_PAINT)
                {
                    PAINTSTRUCT paint={};HDC dc=BeginPaint(window,&paint);
                    if(self->m_settings)
                    {
                        RECT r={};GetClientRect(window,&r);RECT header={0,0,r.right,30};
                        HBRUSH brush=CreateSolidBrush(studioNativeColor(self->m_palette.raised));FillRect(dc,&header,brush);DeleteObject(brush);
                        HGDIOBJ old=SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));SetBkMode(dc,TRANSPARENT);SetTextColor(dc,studioNativeColor(self->m_palette.text));
                        RECT label={14,0,r.right-48,30};DrawTextW(dc,L"Editor Settings",-1,&label,DT_SINGLELINE|DT_VCENTER);
                        RECT close={r.right-42,0,r.right,30};DrawTextW(dc,L"\x00d7",-1,&close,DT_SINGLELINE|DT_VCENTER|DT_CENTER);
                        SelectObject(dc,old);
                    }
                    self->paintSlider(dc);EndPaint(window,&paint);return 0;
                }
                if(message==WM_LBUTTONDOWN&&studioPanelRange(self->m_view,self->selection()).enabled())
                {
                    const POINT point={static_cast<short>(LOWORD(lParam)),static_cast<short>(HIWORD(lParam))};const auto track=self->sliderRect();
                    if(PtInRect(&track,point)){self->m_sliderDragging=true;SetCapture(window);SetFocus(window);self->updateSlider(point.x);return 0;}
                }
                if(message==WM_MOUSEMOVE&&self->m_sliderDragging){self->updateSlider(static_cast<short>(LOWORD(lParam)));return 0;}
                if(message==WM_LBUTTONUP&&self->m_sliderDragging){self->updateSlider(static_cast<short>(LOWORD(lParam)));self->m_sliderDragging=false;ReleaseCapture();return 0;}
                if(message==WM_CAPTURECHANGED)self->m_sliderDragging=false;
                if(message==WM_SIZE){self->layout();return 0;}
                if(message==WM_GETMINMAXINFO)
                {
                    auto* bounds=reinterpret_cast<MINMAXINFO*>(lParam);bounds->ptMinTrackSize.x=self->m_settings?580:340;bounds->ptMinTrackSize.y=300;return 0;
                }
                if(message==WM_COMMAND)
                {
                    const auto id=LOWORD(wParam),event=HIWORD(wParam);
                    if(id==2&&event==EN_CHANGE){self->rebuild();return 0;}
                    if(id==3&&event==LBN_SELCHANGE){self->select();return 0;}
                    if(id==3&&event==LBN_DBLCLK)
                    {
                        const auto* row=self->selection();
                        if(self->choiceEditor(row))self->chooseValue();
                        else if(self->componentEditor(row))SetFocus(self->m_axes[0]);
                        else self->submit(StudioPanelAction::Activate);
                        return 0;
                    }
                    if(event==BN_CLICKED&&id==28){self->chooseValue();return 0;}
                    if(event==BN_CLICKED&&id==5){self->submit(StudioPanelAction::Activate);return 0;}
                    if(event==BN_CLICKED&&id==6){self->submit(StudioPanelAction::Apply);return 0;}
                    if(event==BN_CLICKED&&id==7){self->hide();return 0;}
                }
            }
            return DefWindowProcW(window,message,wParam,lParam);
        }
        HWND m_window=nullptr,m_help=nullptr,m_search=nullptr,m_list=nullptr,m_value=nullptr,m_activate=nullptr,m_apply=nullptr,m_dock=nullptr,m_choice=nullptr;
        HWND m_axes[4]={},m_axisLabels[4]={};
        std::string m_choiceDraft;
        HBRUSH m_background=nullptr,m_fieldBrush=nullptr;
        StudioPanelPalette m_palette{};
        StudioPanelView m_view;
        StudioPanelCommand m_pending;
        std::vector<size_t> m_visible;
        std::string m_selectedKey,m_lastQuery,m_popupSelected;
        std::vector<std::string> m_popupChoices;
        WNDPROC m_listProc=nullptr;
        bool m_settings=false,m_sliderDragging=false,m_scrollDragging=false;
        int m_wheel=0;
    };
}

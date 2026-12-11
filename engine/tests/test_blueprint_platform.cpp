// Real native filesystem staging (no GUI, no simulated TestPlatform).
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "platform/windows/platform_windows.h"
#include "platform/win32/studio_tool_window.h"
#include "platform/win32/studio_debug_window.h"
using NativePlatform = nx::PlatformWindows;
#else
#include "platform/posix/platform_posix.h"
using NativePlatform = nx::PlatformPosix;
#endif
#include "net/socket.h"
#include "tools/blueprint/studio_ftp_discovery.h"
#include "platform/studio_debug_panel.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <system_error>

namespace fs = std::filesystem;
namespace
{
    class FilePlatform final : public NativePlatform
    {
    public:
        bool init(const fs::path& root)
        {return setFolders(root.c_str(),root.c_str());}
        void drop(const fs::path& file){keepOwn(file.c_str());}
        bool openWindow(const nx::WindowDesc&) override {return false;}
        void* nativeWindow() override {return nullptr;}
        bool pumpEvents() override {return false;}
        const nx::InputState& input() const override {return m_state;}
        nx::u64 totalMemory() override {return 0;}
        nx::u64 freeMemory() override {return 0;}
        const char* name() const override {return "Native filesystem test";}
    private:
        nx::InputState m_state;
    };
    struct Temp
    {
        fs::path path;
        ~Temp(){if(!path.empty()){std::error_code ec;fs::remove_all(path,ec);}}
    };
    bool write(const fs::path& path,const std::string& content)
    {
        std::ofstream out(path,std::ios::binary|std::ios::trunc);
        out.write(content.data(),static_cast<std::streamsize>(content.size()));
        out.close();return !out.fail();
    }
    bool bytes(FilePlatform& p,const std::string& file,const std::string& expected)
    {
        nx::FileData data;
        return p.readFile(("own/"+file).c_str(),data,nx::MemTag::General)&&
            std::string(reinterpret_cast<const char*>(data.data),data.size)==expected;
    }
    bool dropped(FilePlatform& p,const fs::path& source,const std::string& expected)
    {
        p.drop(source);std::string name;
        return p.takeDropped(name)&&name==expected&&!p.takeDropped(name);
    }
}
#define CHECK(condition) do { if(!(condition)){std::cerr<<"Failed at line "<<__LINE__<<": "<<#condition<<"\n";return 1;} } while(false)
int main()
{
    // Adapter subnet math: router LAN, Windows ICS, direct/link-local and
    // non-/24 networks must all use their own directed broadcast.
    CHECK(nx::netSubnetBroadcast(0xc0a8010au,0xffffff00u)==0xc0a801ffu);
    CHECK(nx::netSubnetBroadcast(0xc0a88901u,0xffffff00u)==0xc0a889ffu);
    CHECK(nx::netSubnetBroadcast(0xa9fe1234u,0xffff0000u)==0xa9feffffu);
    CHECK(nx::netSubnetBroadcast(0x0a020305u,0xffffff80u)==0x0a02037fu);
    CHECK(nx::netSubnetBroadcast(0x7f000001u,0xff000000u)==0);
    CHECK(nx::netSubnetBroadcast(0xc0a80101u,0xfffffffeu)==0);
    CHECK(nx::netSubnetBroadcast(0xc0a80101u,0xffffffffu)==0);
    CHECK(nx::netSubnetBroadcast(0xc0a80101u,0xff00ff00u)==0);
    CHECK(nx::netSubnetBroadcast(0xc0a80100u,0xffffff00u)==0);
    CHECK(nx::netSubnetBroadcast(0xc0a801ffu,0xffffff00u)==0);
    // Windows ICS is not the router LAN. Probe the actual adapter's hosts only.
    constexpr nx::BroadcastInterface ics{0xc0a88901u,0xc0a889ffu,0xffffff00u};
    constexpr nx::BroadcastInterface router{0xc0a80802u,0xc0a808ffu,0xffffff00u};
    CHECK(nx::netDiscoveryOnLink(ics,0xc0a88922u)&&!nx::netDiscoveryOnLink(router,0xc0a88922u));
    CHECK(!nx::netDiscoveryOnLink(ics,ics.address)&&!nx::netDiscoveryOnLink(ics,ics.broadcast));
    const auto range=nx::netDiscoveryRange(ics);
    CHECK(range.first==0xc0a88901u&&range.last==0xc0a889feu);
    const auto wide=nx::netDiscoveryRange({0xa9fe1234u,0xa9feffffu,0xffff0000u});
    CHECK(wide.first==0xa9fe1201u&&wide.last==0xa9fe12feu);
    const auto narrow=nx::netDiscoveryRange({0x0a020385u,0x0a0203ffu,0xffffff80u});
    CHECK(narrow.first==0x0a020381u&&narrow.last==0x0a0203feu);
    CHECK(nx::netDiscoveryRange({0xc0a88901u,0xc0a889ffu,0xff00ff00u}).first==0);
    CHECK(nx::studioXboxFtpGreeting("220 Xbox FTP server ready\r\n"));
    CHECK(nx::studioXboxFtpGreeting("220-Welcome to UnleashX\r\n220 Ready\r\n"));
    CHECK(nx::studioXboxFtpGreeting("220 XBMC FTP server ready\r\n"));
    CHECK(!nx::studioXboxFtpGreeting("220 FileZilla Server\r\n"));
    CHECK(!nx::studioXboxFtpGreeting("530 Xbox authentication required\r\n"));
    CHECK(!nx::studioXboxFtpGreeting("220 Xbox"));
    // The same command gating is used by the detached UI and its workspace dispatcher.
    using nx::StudioDebugAction;
    nx::StudioDebugView debug;
    CHECK(nx::studioDebugActionEnabled(StudioDebugAction::Connect,debug));
    CHECK(nx::studioDebugActionEnabled(StudioDebugAction::Scan,debug));
    debug.address="192.168.137.34";
    debug.palette.background=0xF6F6F7u;debug.palette.text=0x1B2029u;debug.palette.accent=0x2159A1u;debug.palette.dark=false;
    const auto debugPanel=nx::studioDebugPanel(debug);
    CHECK(debugPanel.palette==debug.palette);
    const auto key=[](StudioDebugAction action){return std::to_string(static_cast<unsigned>(action));};
    CHECK(nx::studioDebugPanelCommand({nx::StudioPanelAction::Activate,debugPanel.context,key(StudioDebugAction::Connect),""},debug).text==debug.address);
    CHECK(nx::studioDebugPanelCommand({nx::StudioPanelAction::Apply,debugPanel.context,key(StudioDebugAction::SetAddress),"192.168.8.2"},debug).action==StudioDebugAction::SetAddress);
    debug.scanning=true;
    CHECK(nx::studioDebugActionEnabled(StudioDebugAction::CancelScan,debug));
    CHECK(nx::studioDebugPanelCommand({nx::StudioPanelAction::Activate,debugPanel.context,key(StudioDebugAction::CancelScan),""},debug).action==StudioDebugAction::CancelScan);
    CHECK(!nx::studioDebugActionEnabled(StudioDebugAction::Scan,debug));
    CHECK(!nx::studioDebugActionEnabled(StudioDebugAction::Connect,debug));
    debug.scanning=false;
    CHECK(!nx::studioDebugActionEnabled(StudioDebugAction::PauseResume,debug));
    debug.active=true;debug.ready=true;debug.traceSupported=true;
    CHECK(!nx::studioDebugActionEnabled(StudioDebugAction::Scan,debug));
    CHECK(nx::studioDebugActionEnabled(StudioDebugAction::Trace,debug));
    CHECK(!nx::studioDebugActionEnabled(StudioDebugAction::StepInto,debug));
    debug.paused=true;
    CHECK(nx::studioDebugActionEnabled(StudioDebugAction::StepInto,debug));
    CHECK(!nx::studioDebugActionEnabled(StudioDebugAction::Locate,debug));
    debug.canNavigate=true;
    CHECK(!nx::studioDebugActionEnabled(StudioDebugAction::ScanFtp,debug));
    nx::StudioDebugView ftpView;ftpView.canNavigate=true;ftpView.deployReady=true;
    CHECK(nx::studioDebugActionEnabled(StudioDebugAction::ScanFtp,ftpView));
    CHECK(nx::studioDebugActionEnabled(StudioDebugAction::BuildTitle,ftpView));
    ftpView.scanning=true;
    CHECK(!nx::studioDebugActionEnabled(StudioDebugAction::ScanFtp,ftpView)&&!nx::studioDebugActionEnabled(StudioDebugAction::BuildTitle,ftpView));
    ftpView.scanning=false;ftpView.deployBusy=true;
    CHECK(!nx::studioDebugActionEnabled(StudioDebugAction::ScanFtp,ftpView));
    CHECK(nx::studioDebugActionEnabled(StudioDebugAction::Locate,debug));
    CHECK(!nx::studioDebugActionEnabled(StudioDebugAction::Sync,debug));
    debug.sourceIdentity=true;
    CHECK(nx::studioDebugActionEnabled(StudioDebugAction::Sync,debug));
    nx::StudioPanelView panelView;panelView.enabled=true;panelView.context="project-A:graph-1:revision-5";panelView.action="Open";
    panelView.rows.push_back({"input","Input","123",true});panelView.rows.push_back({"wired","Connected input","",false});
    CHECK(nx::studioPanelCommandMatches({nx::StudioPanelAction::Apply,panelView.context,"input","42"},panelView));
    CHECK(!nx::studioPanelCommandMatches({nx::StudioPanelAction::Apply,"old revision","input","42"},panelView));
    CHECK(!nx::studioPanelCommandMatches({nx::StudioPanelAction::Apply,panelView.context,"wired","42"},panelView));
    CHECK(!nx::studioPanelCommandMatches({nx::StudioPanelAction::Activate,panelView.context,"missing",""},panelView));
    panelView.enabled=false;
    CHECK(!nx::studioPanelCommandMatches({nx::StudioPanelAction::Activate,panelView.context,"input",""},panelView));
    nx::StudioPanelView preferences;preferences.context="editor-settings";preferences.enabled=true;preferences.rows={{"fov","Camera field of view","75",true},{"sky","Editor sky","Off",false},{"reset","Reset editor preferences","",false}};
    CHECK(nx::studioPanelCommandMatches({nx::StudioPanelAction::Reset,preferences.context,"fov",""},preferences));
    CHECK(nx::studioPanelCommandMatches({nx::StudioPanelAction::Reset,preferences.context,"sky",""},preferences));
    CHECK(!nx::studioPanelCommandMatches({nx::StudioPanelAction::Reset,preferences.context,"reset",""},preferences));
    CHECK(!nx::studioPanelCommandMatches({nx::StudioPanelAction::Reset,panelView.context,"input",""},panelView));
    CHECK(std::string(nx::studioSettingDefault("fov"))=="55");
    CHECK(std::string(nx::studioSettingDefault("sky"))=="On");
    CHECK(nx::studioSettingChoices("appearanceTheme").size()==5);
    CHECK(nx::studioSettingDisplay({"wires","Graph wires","1",true})=="Orthogonal");
    nx::StudioPanelRow axesRow{"axis","Location","1,2,3",true,{"X","Y","Z"},{"1","2","3"}};
    nx::StudioPanelRow choiceRow{"choice","Solid collision","false",true,{},{},{{"Solid","true"},{"Overlap only","false"}}};
    std::string joined="unchanged";
    CHECK(nx::studioPanelHasComponents(axesRow));
    CHECK(nx::studioPanelJoinComponents(axesRow,{"1","-2.5","3"},joined)&&joined=="1,-2.5,3");
    CHECK(!nx::studioPanelJoinComponents(axesRow,{"1","","3"},joined)&&joined=="1,-2.5,3");
    CHECK(!nx::studioPanelJoinComponents(axesRow,{"1,2","3","4"},joined));
    CHECK(!nx::studioPanelJoinComponents(axesRow,{"1","2"},joined));
    CHECK(nx::studioPanelChoiceLabel(choiceRow,"false")=="Overlap only");
    CHECK(nx::studioPanelChoiceLabel(choiceRow,"")=="Select value...");
    nx::StudioPanelView typedView;typedView.enabled=true;typedView.context="typed:revision-1";typedView.action="Open";typedView.rows={axesRow,choiceRow};
    CHECK(nx::studioPanelCommandMatches({nx::StudioPanelAction::Apply,typedView.context,"choice","true"},typedView));
    CHECK(!nx::studioPanelCommandMatches({nx::StudioPanelAction::Apply,typedView.context,"choice","Solid"},typedView));
    CHECK(!nx::studioPanelCommandMatches({nx::StudioPanelAction::Apply,typedView.context,"choice","yes"},typedView));
#if defined(_WIN32)
    // Real Win32 modeless windows: no second editor, document or renderer.
    nx::StudioToolWindow firstTool,secondTool;
    panelView.enabled=true;panelView.title="Redux panel regression A";
    CHECK(firstTool.open(nullptr,panelView));
    const HWND firstWindow=FindWindowW(L"NexgenStudioToolPanel",L"Redux panel regression A");
    CHECK(firstWindow!=nullptr);
    panelView.title="Redux panel regression B";
    CHECK(secondTool.open(nullptr,panelView));
    const HWND secondWindow=FindWindowW(L"NexgenStudioToolPanel",L"Redux panel regression B");
    CHECK(secondWindow&&secondWindow!=firstWindow&&IsWindowVisible(firstWindow)&&IsWindowVisible(secondWindow));
    CHECK(SetWindowPos(firstWindow,nullptr,60,70,540,460,SWP_NOZORDER|SWP_NOACTIVATE));
    RECT actual={};CHECK(GetWindowRect(firstWindow,&actual)&&actual.right-actual.left==540&&actual.bottom-actual.top==460);
    const HWND items=GetDlgItem(firstWindow,3);
    CHECK(items!=nullptr&&SendMessageW(items,LB_GETCOUNT,0,0)==2);
    const HWND search=GetDlgItem(firstWindow,2);CHECK(search&&SetWindowTextW(search,L"123"));
    CHECK(SendMessageW(items,LB_GETCOUNT,0,0)==1);
    SendMessageW(items,LB_SETCURSEL,0,0);
    SendMessageW(firstWindow,WM_COMMAND,MAKEWPARAM(3,LBN_SELCHANGE),reinterpret_cast<LPARAM>(items));
    const HWND value=GetDlgItem(firstWindow,4);CHECK(value!=nullptr&&SetWindowTextW(value,L"42"));
    const auto rowHeight=SendMessageW(items,LB_GETITEMHEIGHT,0,0);
    panelView.palette=debug.palette;panelView.palette.field=0xFCFCFEu;panelView.palette.raised=0xFEFEFFu;
    panelView.palette.selected=0xBFD5F0u;panelView.palette.action=0xD1DFF2u;panelView.palette.muted=0x575E6Bu;
    CHECK(firstTool.update(panelView).action==nx::StudioPanelAction::None);
    CHECK(RedrawWindow(firstWindow,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW));
    wchar_t draft[16]={},query[16]={};
    CHECK(GetWindowTextW(value,draft,16)==2&&std::wstring(draft)==L"42");
    CHECK(GetWindowTextW(search,query,16)==3&&std::wstring(query)==L"123");
    CHECK(SendMessageW(items,LB_GETCOUNT,0,0)==1&&SendMessageW(items,LB_GETCURSEL,0,0)==0);
    CHECK(SendMessageW(items,LB_GETITEMHEIGHT,0,0)==rowHeight);
    SendMessageW(firstWindow,WM_COMMAND,MAKEWPARAM(6,BN_CLICKED),reinterpret_cast<LPARAM>(GetDlgItem(firstWindow,6)));
    const auto edit=firstTool.update(panelView);
    CHECK(edit.action==nx::StudioPanelAction::Apply&&edit.key=="input"&&edit.value=="42");
    CHECK(SetWindowTextW(search,L""));
    CHECK(firstTool.update(typedView).action==nx::StudioPanelAction::None);
    CHECK(SendMessageW(items,LB_GETCOUNT,0,0)==2);
    SendMessageW(items,LB_SETCURSEL,0,0);
    SendMessageW(firstWindow,WM_COMMAND,MAKEWPARAM(3,LBN_SELCHANGE),reinterpret_cast<LPARAM>(items));
    const HWND axisX=GetDlgItem(firstWindow,20),axisY=GetDlgItem(firstWindow,21),axisZ=GetDlgItem(firstWindow,22);
    CHECK(axisX&&axisY&&axisZ&&IsWindowVisible(axisX)&&IsWindowVisible(axisY)&&IsWindowVisible(axisZ)&&!IsWindowVisible(value));
    CHECK(!IsWindowVisible(GetDlgItem(firstWindow,23))&&SetWindowTextW(axisY,L"-2.5"));
    typedView.palette=panelView.palette;
    CHECK(firstTool.update(typedView).action==nx::StudioPanelAction::None);
    SendMessageW(firstWindow,WM_COMMAND,MAKEWPARAM(6,BN_CLICKED),reinterpret_cast<LPARAM>(GetDlgItem(firstWindow,6)));
    const auto axesEdit=firstTool.update(typedView);
    CHECK(axesEdit.action==nx::StudioPanelAction::Apply&&axesEdit.key=="axis"&&axesEdit.value=="1,-2.5,3");
    CHECK(SetWindowTextW(axisZ,L""));
    SendMessageW(firstWindow,WM_COMMAND,MAKEWPARAM(6,BN_CLICKED),reinterpret_cast<LPARAM>(GetDlgItem(firstWindow,6)));
    CHECK(firstTool.update(typedView).action==nx::StudioPanelAction::None);
    SendMessageW(items,LB_SETCURSEL,1,0);
    SendMessageW(firstWindow,WM_COMMAND,MAKEWPARAM(3,LBN_SELCHANGE),reinterpret_cast<LPARAM>(items));
    const HWND choiceButton=GetDlgItem(firstWindow,28);
    CHECK(choiceButton&&IsWindowVisible(choiceButton)&&!IsWindowVisible(axisX)&&!IsWindowVisible(value));
    wchar_t choiceCaption[64]={};GetWindowTextW(choiceButton,choiceCaption,64);
    CHECK(std::wstring(choiceCaption).find(L"Overlap only")==0);
    SendMessageW(firstWindow,WM_COMMAND,MAKEWPARAM(6,BN_CLICKED),reinterpret_cast<LPARAM>(GetDlgItem(firstWindow,6)));
    const auto choiceEdit=firstTool.update(typedView);
    CHECK(choiceEdit.action==nx::StudioPanelAction::Apply&&choiceEdit.key=="choice"&&choiceEdit.value=="false");
    SendMessageW(firstWindow,WM_CLOSE,0,0);
    CHECK(firstTool.update(typedView).action==nx::StudioPanelAction::Close&&!IsWindowVisible(firstWindow)&&IsWindowVisible(secondWindow));
    firstTool.destroy();secondTool.destroy();
    nx::StudioDebugWindow debugger;
    nx::StudioDebugView deployment;deployment.canNavigate=true;deployment.deployReady=true;
    deployment.deployContext="test/root";deployment.deployFields={"python.exe","runtime","cook.exe","","xbox","/F/1test/Redux"};
    deployment.deployScreens={"main","level"};deployment.deployStart="main";
    CHECK(debugger.open(nullptr,deployment));
    const HWND debugWindow=FindWindowW(L"NexgenStudioDebugger",L"Blueprint Studio - Xbox Debugger");
    CHECK(debugWindow);
    SendMessageW(debugWindow,WM_COMMAND,MAKEWPARAM(117,BN_CLICKED),0);
    CHECK(IsWindowVisible(GetDlgItem(debugWindow,210))&&!IsWindowVisible(GetDlgItem(debugWindow,100)));
    CHECK(IsWindowVisible(GetDlgItem(debugWindow,214)));
    CHECK(!GetDlgItem(debugWindow,213)&&!GetDlgItem(debugWindow,207));
    wchar_t initial[16]={};
    CHECK(GetWindowTextW(GetDlgItem(debugWindow,206),initial,16)==4&&std::wstring(initial)==L"xbox");
    CHECK(GetWindowTextW(GetDlgItem(debugWindow,204),initial,16)==4&&std::wstring(initial)==L"xbox");
    SendMessageW(debugWindow,WM_COMMAND,MAKEWPARAM(214,BN_CLICKED),0);
    CHECK(debugger.update(deployment).action==StudioDebugAction::ScanFtp);
    deployment.scanning=true;debugger.update(deployment);
    CHECK(!IsWindowEnabled(GetDlgItem(debugWindow,221)));
    SendMessageW(debugWindow,WM_COMMAND,MAKEWPARAM(214,BN_CLICKED),0);
    CHECK(debugger.update(deployment).action==StudioDebugAction::CancelScan);
    deployment.scanning=false;deployment.deployFields[3]="192.168.137.213";debugger.update(deployment);
    wchar_t ip[16]={};
    CHECK(GetWindowTextW(GetDlgItem(debugWindow,203),ip,16)>0&&std::wstring(ip)==L"192.168.137.213");
    SetWindowTextW(GetDlgItem(debugWindow,203),L"192.168.137.34");
    SetWindowTextW(GetDlgItem(debugWindow,206),L"test");
    SendMessageW(GetDlgItem(debugWindow,220),CB_SETCURSEL,1,0);
    SendMessageW(debugWindow,WM_COMMAND,MAKEWPARAM(221,BN_CLICKED),0);
    const auto build=debugger.update(deployment);
    CHECK(build.action==StudioDebugAction::BuildTitle&&build.context=="test/root"&&build.screen=="level");
    CHECK(build.fields.size()==7&&build.fields[3]=="192.168.137.34"&&build.fields[5]=="/F/1test/Redux"&&build.fields[6]=="test");
    deployment.deployStatus="Failed: mock failure";debugger.update(deployment);
    CHECK(GetWindowTextW(GetDlgItem(debugWindow,206),initial,16)==4&&std::wstring(initial)==L"test");
    SendMessageW(debugWindow,WM_CLOSE,0,0);
    CHECK(debugger.update(deployment).action==StudioDebugAction::Close&&!IsWindowVisible(debugWindow));
    debugger.close();
#endif
    std::error_code ec;
    const auto base=fs::temp_directory_path(ec);
    CHECK(!ec);
    Temp temp;
    const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
    for(unsigned i=0;i<100;++i)
    {
        auto candidate=base/("nx-blueprint-files-"+std::to_string(stamp)+"-"+std::to_string(i));
        if(fs::create_directory(candidate,ec)){temp.path=std::move(candidate);break;}
        CHECK(!ec);
    }
    CHECK(!temp.path.empty());
    const auto incoming=temp.path/"incoming";
    CHECK(fs::create_directory(incoming,ec)&&!ec);
    FilePlatform p;
    CHECK(p.init(temp.path));
    const std::string old("original\0bytes",14), fresh("new\0bytes",9);
    // Reserved files are protected even before a workspace takes the lease.
    for(const std::string reserved:{"blueprint-recovery.bp.json","blueprint-project-test.bp.json"})
    {
        CHECK(p.writeFile(("own/"+reserved).c_str(),old.data(),old.size()));
        CHECK(write(incoming/reserved,fresh));
        CHECK(dropped(p,incoming/reserved,"import-"+reserved));
        CHECK(bytes(p,reserved,old)&&bytes(p,"import-"+reserved,fresh));
    }
    CHECK(p.acquireBlueprintLease());
    CHECK(!p.acquireBlueprintLease());
    for(const std::string file:{"example.as","texture.png","example.bp.json"})
    {
        CHECK(p.writeFile(("own/"+file).c_str(),old.data(),old.size()));
        CHECK(write(incoming/file,fresh));
        const auto staged=nx::blueprintDropName(file,1);
        CHECK(dropped(p,incoming/file,staged));
        CHECK(bytes(p,file,old)&&bytes(p,staged,fresh));
        CHECK(dropped(p,incoming/file,staged)); // identical second import
        CHECK(!p.fileTime(("own/"+nx::blueprintDropName(file,2)).c_str()));
        CHECK(write(incoming/file,"third"));
        CHECK(dropped(p,incoming/file,nx::blueprintDropName(file,2)));
        CHECK(bytes(p,file,old)&&bytes(p,staged,fresh));
    }
    // Near the native input name limit: numbered name must not truncate.
    const std::string longName=std::string(52,'a')+".bp.json";
    CHECK(p.writeFile(("own/"+longName).c_str(),old.data(),old.size()));
    CHECK(write(incoming/longName,fresh));
    CHECK(dropped(p,incoming/longName,nx::blueprintDropName(longName,1)));
    CHECK(bytes(p,longName,old)&&bytes(p,nx::blueprintDropName(longName,1),fresh));
    p.releaseBlueprintLease();
    CHECK(p.acquireBlueprintLease());
    p.releaseBlueprintLease();
    std::cout<<"Native drop collision and lease filesystem checks passed.\n";
    return 0;
}

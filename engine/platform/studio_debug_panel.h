#pragma once
#include "platform/platform.h"

namespace nx
{
    // Shared model for the Cocoa and X11 modeless debugger. Windows retains its
    // dedicated richer deployment page. No duplicate socket or project state.
    inline StudioPanelView studioDebugPanel(const StudioDebugView& debug)
    {
        StudioPanelView panel;panel.title="Blueprint Studio - Xbox Debugger";panel.context="xbox-debug";panel.enabled=true;panel.action="Run selected action";
        panel.palette=debug.palette;
        panel.help="Select IP and apply value, then Auto-scan or Connect. Launch an updated debug-enabled game on Xbox.";
        const auto add=[&](StudioDebugAction action,const char* label,const std::string& value={},bool editable=false)
        {if(studioDebugActionEnabled(action,debug))panel.rows.push_back({std::to_string(static_cast<unsigned>(action)),label,value,editable});};
        add(StudioDebugAction::SetAddress,"Xbox IPv4 address",debug.address,true);
        add(StudioDebugAction::Scan,"Auto-scan running Xbox game");
        add(StudioDebugAction::ScanFtp,"Auto-scan Xbox dashboard FTP");
        add(StudioDebugAction::CancelScan,"Cancel scan");
        add(StudioDebugAction::Connect,"Connect to Xbox");
        add(StudioDebugAction::Disconnect,"Disconnect");
        add(StudioDebugAction::PauseResume,debug.paused?"Resume game":"Pause game");
        add(StudioDebugAction::StepOver,"Next statement");add(StudioDebugAction::StepInto,"Enter function");add(StudioDebugAction::StepOut,"Finish function");
        add(StudioDebugAction::Trace,debug.trace?"Stop highlighting nodes":"Highlight running nodes");
        add(StudioDebugAction::Sync,"Send breakpoints");add(StudioDebugAction::Locate,"Show paused node");
        add(StudioDebugAction::Follow,debug.follow?"Follow pauses: on":"Follow pauses: off");
        add(StudioDebugAction::Preview,"Xbox screen preview");add(StudioDebugAction::Actors,"Inspect live actors");
        add(StudioDebugAction::LiveUpdate,"Apply script changes");
        add(StudioDebugAction::Deploy,"Build / install (Studio workspace)");
        add(StudioDebugAction::SaveWatches,"Watched variables",debug.watchNames,true);
        size_t at=0,line=0;
        while(at<debug.summary.size()&&line<128)
        {
            const auto end=debug.summary.find('\n',at);auto text=debug.summary.substr(at,end==std::string::npos?end:end-at);
            if(!text.empty()&&text.back()=='\r')text.pop_back();
            if(!text.empty())panel.rows.push_back({"info:"+std::to_string(line++),text,"",false});
            if(end==std::string::npos)break;
            at=end+1;
        }
        return panel;
    }
    inline StudioDebugCommand studioDebugPanelCommand(const StudioPanelCommand& command,const StudioDebugView& debug)
    {
        if(command.action==StudioPanelAction::Close)return {StudioDebugAction::Close,""};
        const auto panel=studioDebugPanel(debug);
        if(!studioPanelCommandMatches(command,panel))return {};
        for(unsigned i=1;i<=static_cast<unsigned>(StudioDebugAction::ScanFtp);++i)
        {
            const auto action=static_cast<StudioDebugAction>(i);
            if(command.key!=std::to_string(i)||!studioDebugActionEnabled(action,debug))continue;
            if(action==StudioDebugAction::SetAddress||action==StudioDebugAction::SaveWatches)
                return command.action==StudioPanelAction::Apply?StudioDebugCommand{action,command.value}:StudioDebugCommand{};
            if(command.action!=StudioPanelAction::Activate)return {};
            return {action,action==StudioDebugAction::Connect||action==StudioDebugAction::Scan||action==StudioDebugAction::ScanFtp?debug.address:""};
        }
        return {};
    }
}

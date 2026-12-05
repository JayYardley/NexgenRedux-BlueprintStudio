#pragma once
#include "tools/blueprint/pose_graph_asset.h"

namespace nx
{
    // Bounded, separate state machine asset schema. Each state contains a full
    // typed pose graph; transition links refer to stable IDs, not array order.
    constexpr unsigned kPoseStates=4,kPoseTransitions=12,kPoseParameters=4;
    enum class PoseTransitionRule { Requested, Phase, AtLeast, Below };
    struct PoseState
    {
        std::string id;
        PoseGraphAsset pose;
        bool loop=true;
        float x=0,y=0;
    };
    struct PoseTransition
    {
        std::string from,to;
        PoseTransitionRule rule=PoseTransitionRule::Requested;
        unsigned parameter=0;
        float threshold=0,seconds=0.2f;
    };
    struct PoseStateMachine
    {
        PoseState states[kPoseStates]{};
        PoseTransition transitions[kPoseTransitions]{};
        unsigned stateCount=0,transitionCount=0;
        std::string entry;
        std::string parameterNames[kPoseParameters]={"P0","P1","P2","P3"};
    };
    inline int poseParameterIndex(const std::string* names,const std::string& name)
    {
        for(unsigned i=0;i<kPoseParameters;++i)if(names[i]==name)return static_cast<int>(i);
        return -1;
    }
    struct PoseTransitionPlan
    {
        unsigned from=0,to=0;
        PoseTransitionRule rule=PoseTransitionRule::Requested;
        unsigned parameter=0;
        float threshold=0,seconds=0;
    };
    struct PoseStatePlan
    {
        PoseGraphDraft poses[kPoseStates]{};
        bool loop[kPoseStates]{};
        PoseTransitionPlan transitions[kPoseTransitions]{};
        unsigned stateCount=0,transitionCount=0,entry=0;
    };
    inline int poseStateIndex(const PoseStateMachine& machine,const std::string& id)
    {
        if(machine.stateCount>kPoseStates)return -1;
        for(unsigned i=0;i<machine.stateCount;++i)if(machine.states[i].id==id)return static_cast<int>(i);
        return -1;
    }
    inline PoseStateMachine defaultPoseStateMachine()
    {
        PoseStateMachine machine;machine.stateCount=1;machine.entry="state-1";
        machine.states[0]={"state-1",defaultPoseAsset(),true,60,120};
        return machine;
    }
    inline bool addPoseState(PoseStateMachine& machine,int& selected)
    {
        if(machine.stateCount>=kPoseStates)return false;
        unsigned serial=1;std::string id;
        do{id="state-"+std::to_string(serial++);}while(poseStateIndex(machine,id)>=0);
        selected=static_cast<int>(machine.stateCount);
        machine.states[machine.stateCount++]={id,defaultPoseAsset(),true,60.f+180.f*static_cast<float>(selected%3),120.f+100.f*static_cast<float>(selected/3)};
        if(machine.entry.empty())machine.entry=id;
        return true;
    }
    inline bool removePoseTransition(PoseStateMachine& machine,unsigned index)
    {
        if(index>=machine.transitionCount)return false;
        for(unsigned i=index;i+1<machine.transitionCount;++i)machine.transitions[i]=std::move(machine.transitions[i+1]);
        machine.transitions[--machine.transitionCount]={};return true;
    }
    inline bool removePoseState(PoseStateMachine& machine,unsigned index)
    {
        if(index>=machine.stateCount||machine.stateCount<=1)return false;
        const auto id=machine.states[index].id;
        for(unsigned i=machine.transitionCount;i>0;--i)
            if(machine.transitions[i-1].from==id||machine.transitions[i-1].to==id)removePoseTransition(machine,i-1);
        for(unsigned i=index;i+1<machine.stateCount;++i)machine.states[i]=std::move(machine.states[i+1]);
        PoseState empty;
        machine.states[--machine.stateCount]=std::move(empty);
        if(machine.entry==id)machine.entry=machine.states[0].id;
        return true;
    }
    inline bool connectPoseStates(PoseStateMachine& machine,unsigned from,unsigned to,int& selected)
    {
        if(from>=machine.stateCount||to>=machine.stateCount||from==to||machine.transitionCount>=kPoseTransitions)return false;
        const auto& a=machine.states[from].id;const auto& b=machine.states[to].id;
        for(unsigned i=0;i<machine.transitionCount;++i)
            if(machine.transitions[i].from==a&&machine.transitions[i].to==b)return false;
        selected=static_cast<int>(machine.transitionCount);
        machine.transitions[machine.transitionCount++]={a,b,PoseTransitionRule::Requested,0,0,0.2f};
        return true;
    }
    inline const char* poseTransitionName(PoseTransitionRule rule)
    {
        switch(rule)
        {
            case PoseTransitionRule::Requested:return "requested";
            case PoseTransitionRule::Phase:return "phase";
            case PoseTransitionRule::AtLeast:return "at-least";
            case PoseTransitionRule::Below:return "below";
        }
        return "";
    }
    inline bool compilePoseStateMachine(const PoseStateMachine& machine,PoseStatePlan& out,std::string& error)
    {
        if(!machine.stateCount||machine.stateCount>kPoseStates||machine.transitionCount>kPoseTransitions)
        {error="State machine exceeds the state or transition budget.";return false;}
        for(unsigned i=0;i<kPoseParameters;++i)
            if(!poseNodeId(machine.parameterNames[i])||poseParameterIndex(machine.parameterNames,machine.parameterNames[i])!=static_cast<int>(i))
            {error="Invalid or duplicate parameter name.";return false;}
        PoseStatePlan next;next.stateCount=machine.stateCount;next.transitionCount=machine.transitionCount;
        for(unsigned i=0;i<machine.stateCount;++i)
        {
            const auto& state=machine.states[i];
            if(!poseNodeId(state.id)||poseStateIndex(machine,state.id)!=static_cast<int>(i)||
               !std::isfinite(state.x)||!std::isfinite(state.y)||std::fabs(state.x)>100000||std::fabs(state.y)>100000)
            {error="Invalid or duplicate state ID or position.";return false;}
            if(!lowerPoseAsset(state.pose,next.poses[i],error)){error=state.id+": "+error;return false;}
            next.loop[i]=state.loop;
        }
        const int entry=poseStateIndex(machine,machine.entry);
        if(entry<0){error="Select an entry state.";return false;}
        next.entry=static_cast<unsigned>(entry);
        for(unsigned i=0;i<machine.transitionCount;++i)
        {
            const auto& t=machine.transitions[i];const int from=poseStateIndex(machine,t.from),to=poseStateIndex(machine,t.to);
            if(from<0||to<0||from==to||!poseTransitionName(t.rule)[0]||t.parameter>=kPoseParameters||
               !std::isfinite(t.threshold)||!std::isfinite(t.seconds)||t.seconds<0||t.seconds>10||
               (t.rule==PoseTransitionRule::Phase&&(t.threshold<0||t.threshold>1)))
            {error="Invalid transition endpoints, rule or blend duration.";return false;}
            for(unsigned j=0;j<i;++j)
                if(machine.transitions[j].from==t.from&&machine.transitions[j].to==t.to)
                {error="Duplicate directed transition.";return false;}
            next.transitions[i]={static_cast<unsigned>(from),static_cast<unsigned>(to),t.rule,t.parameter,t.threshold,t.seconds};
        }
        bool reached[kPoseStates]{};reached[next.entry]=true;
        for(unsigned pass=0;pass<machine.stateCount;++pass)
            for(unsigned i=0;i<next.transitionCount;++i)
                if(reached[next.transitions[i].from])reached[next.transitions[i].to]=true;
        for(unsigned i=0;i<next.stateCount;++i)if(!reached[i])
        {error="Unreachable state: "+machine.states[i].id;return false;}
        out=std::move(next);error.clear();return true;
    }

    // Deliberately a separate versioned format, not a silent reinterpretation
    // of existing version-one Animation Blueprint assets.
    inline bool readPoseStateMachineValue(JsonTree::Value root,PoseStateMachine& out,std::string& error)
    {
        const auto states=root["states"],links=root["transitions"];
        if(!root.isObject()||!root["version"].isNumber()||root["version"].exact()!=1||
           std::string(root["kind"].text())!="pose-state-machine"||!root["entry"].isString()||
           !states.isArray()||!links.isArray()||!states.count()||states.count()>kPoseStates||links.count()>kPoseTransitions)
        {error="Invalid state machine schema.";return false;}
        PoseStateMachine next;next.entry=root["entry"].text();next.stateCount=states.count();next.transitionCount=links.count();
        const auto names=root["parameterNames"];
        if(names.exists())
        {
            if(!names.isArray()||names.count()!=kPoseParameters){error="Invalid parameter names.";return false;}
            for(unsigned i=0;i<kPoseParameters;++i)
            {
                if(!names[i].isString()){error="Invalid parameter name.";return false;}
                next.parameterNames[i]=names[i].text();
            }
        }
        for(unsigned i=0;i<next.stateCount;++i)
        {
            const auto v=states[i];auto& state=next.states[i];
            if(!v.isObject()||!v["id"].isString()||v["loop"].type()!=JsonTree::Type::Bool||!v["x"].isNumber()||!v["y"].isNumber())
            {error="Invalid state fields.";return false;}
            state.id=v["id"].text();state.loop=v["loop"].flag();state.x=v["x"].number();state.y=v["y"].number();
            if(!readPoseAssetValue(v["pose"],state.pose,error))return false;
        }
        for(unsigned i=0;i<next.transitionCount;++i)
        {
            const auto v=links[i];auto& t=next.transitions[i];
            const double parameter=v["parameter"].exact();
            if(!v.isObject()||!v["from"].isString()||!v["to"].isString()||!v["rule"].isString()||
               !v["parameter"].isNumber()||!(parameter>=0&&parameter<kPoseParameters&&std::floor(parameter)==parameter)||
               !v["threshold"].isNumber()||!v["seconds"].isNumber())
            {error="Invalid transition fields.";return false;}
            bool known=false;
            for(const auto rule:{PoseTransitionRule::Requested,PoseTransitionRule::Phase,PoseTransitionRule::AtLeast,PoseTransitionRule::Below})
                if(std::string(v["rule"].text())==poseTransitionName(rule)){t.rule=rule;known=true;break;}
            if(!known){error="Unknown transition rule.";return false;}
            t.from=v["from"].text();t.to=v["to"].text();t.parameter=static_cast<unsigned>(parameter);
            t.threshold=v["threshold"].number();t.seconds=v["seconds"].number();
        }
        PoseStatePlan checked;if(!compilePoseStateMachine(next,checked,error))return false;
        out=std::move(next);return true;
    }
    inline bool readPoseStateMachine(const std::string& source,PoseStateMachine& out,std::string& error)
    {
        JsonTree tree;
        if(source.size()>64*1024||!tree.parse(source.data(),source.size()))
        {error="Invalid state machine JSON.";return false;}
        return readPoseStateMachineValue(tree.root(),out,error);
    }
    inline bool writePoseStateMachine(const PoseStateMachine& machine,std::string& out,std::string& error)
    {
        PoseStatePlan checked;if(!compilePoseStateMachine(machine,checked,error))return false;
        std::string source="{\"version\":1,\"kind\":\"pose-state-machine\",\"entry\":";
        jsonQuote(source,machine.entry);
        bool customNames=false;
        for(unsigned i=0;i<kPoseParameters;++i)if(machine.parameterNames[i]!="P"+std::to_string(i))customNames=true;
        if(customNames)
        {
            source+=",\"parameterNames\":[";
            for(unsigned i=0;i<kPoseParameters;++i){if(i)source+=",";jsonQuote(source,machine.parameterNames[i]);}
            source+="]";
        }
        source+=",\"states\":[";
        for(unsigned i=0;i<machine.stateCount;++i)
        {
            const auto& state=machine.states[i];std::string pose;
            if(!writePoseAsset(state.pose,pose,error))return false;
            if(i)source+=",";
            source+="{\"id\":";jsonQuote(source,state.id);
            source+=",\"loop\":";source+=state.loop?"true":"false";
            source+=",\"x\":"+std::to_string(state.x)+",\"y\":"+std::to_string(state.y)+",\"pose\":"+pose+"}";
        }
        source+="],\"transitions\":[";
        for(unsigned i=0;i<machine.transitionCount;++i)
        {
            const auto& t=machine.transitions[i];if(i)source+=",";
            source+="{\"from\":";jsonQuote(source,t.from);source+=",\"to\":";jsonQuote(source,t.to);
            source+=",\"rule\":";jsonQuote(source,poseTransitionName(t.rule));
            source+=",\"parameter\":"+std::to_string(t.parameter)+",\"threshold\":"+std::to_string(t.threshold)+",\"seconds\":"+std::to_string(t.seconds)+"}";
        }
        source+="]}";
        PoseStateMachine roundtrip;if(!readPoseStateMachine(source,roundtrip,error))return false;
        out=std::move(source);return true;
    }
}

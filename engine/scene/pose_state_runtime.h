#pragma once
#include "scene/pose_graph_runtime.h"
#include "tools/blueprint/pose_state_machine.h"

namespace nx
{
    // Per-actor model-bound state plans, independent instance clocks and a
    // single reusable four-slot evaluation scratch. Shared model data is immutable.
    struct BoundPoseStateMachine
    {
        const ModelData* model=nullptr;
        BoundPoseGraph poses[kPoseStates]{};
        std::string names[kPoseStates];
        std::string parameterNames[kPoseParameters];
        bool loop[kPoseStates]{};
        PoseTransitionPlan transitions[kPoseTransitions]{};
        unsigned stateCount=0,transitionCount=0,entry=0;
    };
    inline bool bindPoseStateMachine(const PoseStateMachine& asset,const ModelData& model,BoundPoseStateMachine& out,std::string& error)
    {
        PoseStatePlan plan;if(!compilePoseStateMachine(asset,plan,error))return false;
        BoundPoseStateMachine next;next.model=&model;next.stateCount=plan.stateCount;next.transitionCount=plan.transitionCount;next.entry=plan.entry;
        for(unsigned i=0;i<plan.stateCount;++i)
        {
            if(!bindPoseGraph(plan.poses[i],model,next.poses[i],error)){error=asset.states[i].id+": "+error;return false;}
            next.loop[i]=plan.loop[i];next.names[i]=asset.states[i].id;
        }
        for(unsigned i=0;i<kPoseParameters;++i)next.parameterNames[i]=asset.parameterNames[i];
        for(unsigned i=0;i<plan.transitionCount;++i)next.transitions[i]=plan.transitions[i];
        out=std::move(next);error.clear();return true;
    }
    struct PoseStatePlayback
    {
        unsigned state=0;
        int outgoing=-1;
        PoseGraphPlayback current,previous;
        float blendElapsed=0,blendSeconds=0;
        float parameters[kPoseParameters]{};
        int requested=-1;
        bool paused=false;
    };
    struct PoseStateInstance
    {
        BoundPoseStateMachine machine;
        PoseStatePlayback playback;
    };
    // Allocated only for actors awaiting their model, not for every Appearance.
    struct PendingPoseState
    {
        PoseStateMachine asset;
        PoseStatePlayback inputs;
        explicit PendingPoseState(const PoseStateMachine& machine):asset(machine){}
    };
    inline bool resetPoseStateMachine(const BoundPoseStateMachine& machine,PoseStatePlayback& out)
    {
        if(!machine.model||!machine.stateCount||machine.stateCount>kPoseStates||machine.entry>=machine.stateCount)return false;
        PoseStatePlayback next;next.state=machine.entry;next.current.loop=machine.loop[next.state];
        out=next;return true;
    }
    inline bool setPoseStateParameter(PoseStatePlayback& state,unsigned parameter,float value)
    {
        if(parameter>=kPoseParameters||!std::isfinite(value))return false;
        state.parameters[parameter]=value;return true;
    }
    // Change the incoming/active state only. Its own bound settings survive
    // state exit/re-entry, while an outgoing crossfade retains its previous target.
    inline bool setPoseStateIKTarget(PoseStateInstance& instance,const std::string& nodeId,const Vec3& target,const Vec3& pole,bool world=false)
    {
        const auto active=instance.playback.state;
        if(active>=instance.machine.stateCount||active>=kPoseStates)return false;
        return setPoseIKTarget(instance.machine.poses[active],nodeId,target,pole,world);
    }
    inline bool requestPoseState(const BoundPoseStateMachine& machine,PoseStatePlayback& state,unsigned target)
    {
        if(target>=machine.stateCount||target>=kPoseStates)return false;
        state.requested=static_cast<int>(target);return true;
    }
    inline bool advancePoseStateMachine(const BoundPoseStateMachine& machine,PoseStatePlayback& state,float seconds)
    {
        if(!machine.model||!machine.stateCount||machine.stateCount>kPoseStates||machine.transitionCount>kPoseTransitions||
           state.state>=machine.stateCount||state.outgoing<-1||
           (state.outgoing>=0&&static_cast<unsigned>(state.outgoing)>=machine.stateCount)||
           !std::isfinite(seconds)||seconds<0)return false;
        if(state.paused||seconds==0)return true;
        // Transactional clock update. At most one transition starts per tick,
        // in authored order; no interruption while a crossfade is active.
        auto next=state;
        if(next.outgoing<0)
        {
            for(unsigned i=0;i<machine.transitionCount;++i)
            {
                const auto& t=machine.transitions[i];
                if(t.from!=next.state)continue;
                bool triggered=false;
                switch(t.rule)
                {
                    case PoseTransitionRule::Requested:triggered=next.requested==static_cast<int>(t.to);break;
                    case PoseTransitionRule::Phase:triggered=next.current.phase>=t.threshold;break;
                    case PoseTransitionRule::AtLeast:triggered=next.parameters[t.parameter]>=t.threshold;break;
                    case PoseTransitionRule::Below:triggered=next.parameters[t.parameter]<t.threshold;break;
                }
                if(!triggered)continue;
                next.outgoing=t.seconds>0?static_cast<int>(next.state):-1;
                next.previous=next.current;next.blendElapsed=0;next.blendSeconds=t.seconds;
                next.state=t.to;next.current=PoseGraphPlayback{};next.current.loop=machine.loop[next.state];
                if(next.requested==static_cast<int>(t.to))next.requested=-1;
                break;
            }
        }
        if(!advancePoseGraph(machine.poses[next.state],next.current,seconds))return false;
        if(next.outgoing>=0)
        {
            if(!std::isfinite(next.blendElapsed)||!std::isfinite(next.blendSeconds)||next.blendSeconds<=0||
               next.blendElapsed<0||next.blendElapsed>=next.blendSeconds)return false;
            if(!advancePoseGraph(machine.poses[static_cast<unsigned>(next.outgoing)],next.previous,seconds))return false;
            if(seconds>=next.blendSeconds-next.blendElapsed){next.outgoing=-1;next.blendElapsed=next.blendSeconds;}
            else next.blendElapsed+=seconds;
        }
        state=next;return true;
    }
    inline bool evaluatePoseStateLocals(const BoundPoseStateMachine& machine,const PoseStatePlayback& state,PoseGraphScratch& scratch,BonePose* output,const Mat4* actorWorld=nullptr)
    {
        if(!machine.model||!output||state.state>=machine.stateCount||state.state>=kPoseStates||
           state.outgoing<-1||(state.outgoing>=0&&static_cast<unsigned>(state.outgoing)>=machine.stateCount))return false;
        const auto count=machine.model->bones.count();
        if(!count||count>kModelBones)return false;
        // Copy outgoing locals into the caller's output before reusing the
        // same scratch for the incoming state. No second four-slot scratch.
        if(state.outgoing>=0)
        {
            if(!std::isfinite(state.blendSeconds)||state.blendSeconds<=0||!std::isfinite(state.blendElapsed)||
               state.blendElapsed<0||state.blendElapsed>state.blendSeconds)return false;
            const auto* before=evaluatePoseGraphLocals(machine.poses[static_cast<unsigned>(state.outgoing)],state.previous.phase,scratch,state.parameters,state.previous.elapsed,state.previous.clipOrigins,nullptr,actorWorld);
            if(!before)return false;
            for(u32 i=0;i<count;++i)output[i]=before[i];
        }
        const auto* now=evaluatePoseGraphLocals(machine.poses[state.state],state.current.phase,scratch,state.parameters,state.current.elapsed,state.current.clipOrigins,nullptr,actorWorld);
        if(!now)return false;
        if(state.outgoing>=0)machine.model->mix(output,now,state.blendElapsed/state.blendSeconds);
        else for(u32 i=0;i<count;++i)output[i]=now[i];
        return true;
    }
}

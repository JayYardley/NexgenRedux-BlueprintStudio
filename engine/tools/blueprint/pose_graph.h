#pragma once
#include <cmath>
#include <string>
#include <utility>

namespace nx
{
    // Authoring metadata deliberately has no scene, asset, script or GPU dependency.
    // Index-based links are a draft format; persisted stable IDs belong to the asset layer.
    enum class PoseGraphKind { Rest, Clip, Blend, LocalToComponent, Output, LayeredBlend, AdditiveBlend, TwoBoneIK };
    inline bool poseGraphTwoInputs(PoseGraphKind kind)
    {return kind==PoseGraphKind::Blend||kind==PoseGraphKind::LayeredBlend||kind==PoseGraphKind::AdditiveBlend;}
    struct PoseIKSettings
    {
        float target[3]{1.f,0.f,0.f};
        float pole[3]{0.f,1.f,0.f};
        float minBend=0,maxBend=180;
        bool valid() const
        {
            for(unsigned i=0;i<3;++i)if(!std::isfinite(target[i])||!std::isfinite(pole[i])||
                std::fabs(target[i])>10000.f||std::fabs(pole[i])>10000.f)return false;
            return std::isfinite(minBend)&&std::isfinite(maxBend)&&minBend>=0&&minBend<=maxBend&&maxBend<=180;
        }
    };
    enum class PoseClipTiming { Synchronized, Loop, Once };
    inline const char* poseClipTimingName(PoseClipTiming timing)
    {
        switch(timing)
        {
            case PoseClipTiming::Synchronized:return "Synchronized";
            case PoseClipTiming::Loop:return "Independent loop";
            case PoseClipTiming::Once:return "Independent once";
        }
        return "Invalid timing";
    }
    enum class PoseGraphSpace { Local, Component };
    constexpr unsigned kPoseGraphNodes=16;
    constexpr unsigned kPoseGraphSlots=4;
    constexpr unsigned kPoseParameters=4;
    struct PoseGraphNode
    {
        PoseGraphKind kind=PoseGraphKind::Rest;
        int a=-1,b=-1;
        std::string clip{};
        float weight=0.5f;
        std::string maskRoot{};
        int weightParameter=-1; // stable state-machine slot; -1 uses authored weight
        PoseClipTiming timing=PoseClipTiming::Synchronized;
        float clipRate=1;
        std::string nodeId{};
        PoseIKSettings ik{};
    };
    struct PoseGraphDraft
    {
        PoseGraphNode nodes[kPoseGraphNodes]{};
        unsigned count=0;
    };
    struct PoseGraphStep
    {
        PoseGraphKind kind=PoseGraphKind::Rest;
        int a=-1,b=-1,dest=-1;
        std::string clip;
        float weight=0.5f;
        std::string maskRoot{};
        int weightParameter=-1; // stable state-machine slot; -1 uses authored weight
        PoseClipTiming timing=PoseClipTiming::Synchronized;
        float clipRate=1;
        std::string nodeId{};
        PoseIKSettings ik{};
    };
    struct PoseGraphPlan
    {
        PoseGraphStep steps[kPoseGraphNodes]{};
        unsigned count=0,slots=0;
    };

    inline PoseGraphSpace poseGraphSpace(PoseGraphKind kind)
    {
        return kind==PoseGraphKind::LocalToComponent||kind==PoseGraphKind::Output?PoseGraphSpace::Component:PoseGraphSpace::Local;
    }

    // Validate the complete graph, then lower to a topological execution plan with
    // last-use slot recycling. Only the terminal conversion writes component matrices.
    // Never replace the caller's previous good plan on a failed edit.
    inline bool compilePoseGraph(const PoseGraphDraft& graph,PoseGraphPlan& out,std::string& error)
    {
        if(!graph.count||graph.count>kPoseGraphNodes){error="Invalid pose graph size.";return false;}
        const int count=static_cast<int>(graph.count);
        int output=-1;
        unsigned uses[kPoseGraphNodes]{};
        for(int i=0;i<count;++i)
        {
            const auto& n=graph.nodes[static_cast<unsigned>(i)];
            const auto link=[&](int source,PoseGraphSpace space)
            {
                if(source<0||source>=count||graph.nodes[static_cast<unsigned>(source)].kind==PoseGraphKind::Output||
                   poseGraphSpace(graph.nodes[static_cast<unsigned>(source)].kind)!=space)return false;
                ++uses[static_cast<unsigned>(source)];return true;
            };
            if(n.weightParameter<-1||n.weightParameter>=static_cast<int>(kPoseParameters)||
               (n.weightParameter>=0&&!poseGraphTwoInputs(n.kind)&&n.kind!=PoseGraphKind::TwoBoneIK))
            {error="Invalid blend weight parameter slot.";return false;}
            if((n.timing!=PoseClipTiming::Synchronized&&n.timing!=PoseClipTiming::Loop&&n.timing!=PoseClipTiming::Once)||
               (n.timing!=PoseClipTiming::Synchronized&&n.kind!=PoseGraphKind::Clip))
            {error="Invalid clip timing mode.";return false;}
            if(!std::isfinite(n.clipRate)||n.clipRate<0.25f||n.clipRate>4||
               (n.clipRate!=1&&(n.kind!=PoseGraphKind::Clip||n.timing==PoseClipTiming::Synchronized)))
            {error="Independent clip rate must be 0.25–4.";return false;}
            if(n.kind!=PoseGraphKind::TwoBoneIK&&(n.ik.minBend!=0||n.ik.maxBend!=180))
            {error="Bend limits require an IK node.";return false;}
            if(!n.nodeId.empty())
                for(int j=0;j<i;++j)if(graph.nodes[static_cast<unsigned>(j)].nodeId==n.nodeId)
                {error="Duplicate runtime pose node ID.";return false;}
            switch(n.kind)
            {
                case PoseGraphKind::Rest:
                    if(n.a!=-1||n.b!=-1){error="Rest pose has no inputs.";return false;}
                    break;
                case PoseGraphKind::Clip:
                    if(n.a!=-1||n.b!=-1||n.clip.empty()||n.clip.size()>64){error="Clip needs a valid name and no pose input.";return false;}
                    for(unsigned char c:n.clip)if(c<32||c==127){error="Invalid clip name.";return false;}
                    break;
                case PoseGraphKind::LayeredBlend:
                    if(n.maskRoot.empty()||n.maskRoot.size()>64){error="Layered blend requires a bone name.";return false;}
                    for(unsigned char c:n.maskRoot)if(c<32||c==127){error="Invalid mask bone name.";return false;}
                    [[fallthrough]];
                case PoseGraphKind::AdditiveBlend:
                case PoseGraphKind::Blend:
                    if(!link(n.a,PoseGraphSpace::Local)||!link(n.b,PoseGraphSpace::Local)||
                       !std::isfinite(n.weight)||n.weight<0||n.weight>1)
                    {error="Blend requires two local poses and a finite weight from 0 to 1.";return false;}
                    break;
                case PoseGraphKind::TwoBoneIK:
                    if(!link(n.a,PoseGraphSpace::Local)||n.b!=-1||n.maskRoot.empty()||n.maskRoot.size()>64||
                       !std::isfinite(n.weight)||n.weight<0||n.weight>1||!n.ik.valid())
                    {error="Two-bone IK requires one local pose, a tip name, finite target/pole, weight from 0 to 1 and ordered bend limits from 0 to 180.";return false;}
                    for(unsigned char ch:n.maskRoot)if(ch<32||ch==127){error="Invalid IK tip name.";return false;}
                    break;
                case PoseGraphKind::LocalToComponent:
                    if(!link(n.a,PoseGraphSpace::Local)||n.b!=-1){error="Conversion requires one local pose.";return false;}
                    break;
                case PoseGraphKind::Output:
                    if(output>=0||!link(n.a,PoseGraphSpace::Component)||n.b!=-1)
                    {error="Exactly one output with a component-space pose is required.";return false;}
                    output=i;break;
                default:error="Unknown pose node.";return false;
            }
        }
        if(output<0){error="Missing output pose.";return false;}
        unsigned marks[kPoseGraphNodes]{};
        int order[kPoseGraphNodes]{};
        unsigned ordered=0;
        const auto visit=[&](auto&& self,int i)->bool
        {
            auto& mark=marks[static_cast<unsigned>(i)];
            if(mark==1)return false;
            if(mark==2)return true;
            mark=1;const auto& n=graph.nodes[static_cast<unsigned>(i)];
            if(n.a>=0&&!self(self,n.a))return false;
            if(n.b>=0&&!self(self,n.b))return false;
            mark=2;order[ordered++]=i;return true;
        };
        if(!visit(visit,output)){error="Pose graph contains a cycle.";return false;}
        if(ordered!=graph.count){error="Disconnected pose nodes must be connected or removed.";return false;}
        PoseGraphPlan plan;
        int slots[kPoseGraphNodes];for(auto& slot:slots)slot=-1;
        bool live[kPoseGraphSlots]{};
        for(unsigned i=0;i<ordered;++i)
        {
            const auto index=static_cast<unsigned>(order[i]);
            const auto& n=graph.nodes[index];
            PoseGraphStep step;step.kind=n.kind;step.clip=n.clip;step.weight=n.weight;step.maskRoot=n.maskRoot;step.weightParameter=n.weightParameter;step.timing=n.timing;step.clipRate=n.clipRate;step.nodeId=n.nodeId;step.ik=n.ik;
            if(n.a>=0)step.a=slots[static_cast<unsigned>(n.a)];
            if(n.b>=0)step.b=slots[static_cast<unsigned>(n.b)];
            // The first input can be overwritten only when all remaining reads are
            // this step (including a blend with the same source on both pins).
            if(poseGraphSpace(n.kind)==PoseGraphSpace::Local)
            {
                if((poseGraphTwoInputs(n.kind)||n.kind==PoseGraphKind::TwoBoneIK)&&uses[static_cast<unsigned>(n.a)]==(n.a==n.b?2u:1u))
                    step.dest=step.a;
                else
                    for(unsigned j=0;j<kPoseGraphSlots;++j)if(!live[j]){step.dest=static_cast<int>(j);break;}
                if(step.dest<0){error="Pose graph exceeds the four-buffer evaluation budget.";return false;}
                const auto dest=static_cast<unsigned>(step.dest);
                live[dest]=true;if(plan.slots<dest+1)plan.slots=dest+1;
                slots[index]=step.dest;
            }
            const auto release=[&](int source)
            {
                if(source<0)return;
                const auto j=static_cast<unsigned>(source);
                if(--uses[j]==0&&slots[j]>=0&&slots[j]!=step.dest)live[static_cast<unsigned>(slots[j])]=false;
            };
            release(n.a);release(n.b);
            plan.steps[plan.count++]=std::move(step);
        }
        out=std::move(plan);error.clear();return true;
    }
}

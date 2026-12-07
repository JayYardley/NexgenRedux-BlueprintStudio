#pragma once
#include "tools/blueprint/pose_graph.h"
#include "base/json_tree.h"
#include "base/json_value.h"

namespace nx
{
    struct PoseAssetNode
    {
        std::string id,a,b;
        PoseGraphKind kind=PoseGraphKind::Rest;
        std::string clip;
        float weight=0.5f,x=0,y=0;
        std::string maskRoot{};
        int weightParameter=-1;
        PoseClipTiming timing=PoseClipTiming::Synchronized;
        float clipRate=1;
        PoseIKSettings ik{};
    };
    struct PoseGraphAsset
    {
        PoseAssetNode nodes[kPoseGraphNodes]{};
        unsigned count=0;
    };
    inline const char* poseKindName(PoseGraphKind kind)
    {
        switch(kind)
        {
            case PoseGraphKind::Rest:return "rest";
            case PoseGraphKind::Clip:return "clip";
            case PoseGraphKind::Blend:return "blend";
            case PoseGraphKind::LayeredBlend:return "layered-blend";
            case PoseGraphKind::AdditiveBlend:return "additive-blend";
            case PoseGraphKind::TwoBoneIK:return "two-bone-ik";
            case PoseGraphKind::LocalToComponent:return "local-to-component";
            case PoseGraphKind::Output:return "output";
        }
        return "";
    }
    inline bool poseNodeId(const std::string& id)
    {
        if(id.empty()||id.size()>48)return false;
        for(unsigned char c:id)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return false;
        return true;
    }
    inline bool lowerPoseAsset(const PoseGraphAsset& asset,PoseGraphDraft& out,std::string& error)
    {
        if(!asset.count||asset.count>kPoseGraphNodes){error="Invalid animation asset node count.";return false;}
        PoseGraphDraft draft;draft.count=asset.count;
        for(unsigned i=0;i<asset.count;++i)
        {
            const auto& n=asset.nodes[i];
            if(!poseNodeId(n.id)||!std::isfinite(n.x)||!std::isfinite(n.y)||std::fabs(n.x)>100000||std::fabs(n.y)>100000)
            {error="Invalid pose node ID or position.";return false;}
            for(unsigned j=0;j<i;++j)if(asset.nodes[j].id==n.id){error="Duplicate pose node ID.";return false;}
            const auto resolve=[&](const std::string& id)
            {
                if(id.empty())return -1;
                for(unsigned j=0;j<asset.count;++j)if(asset.nodes[j].id==id)return static_cast<int>(j);
                return -2;
            };
            const int a=resolve(n.a),b=resolve(n.b);
            if(a==-2||b==-2){error="Missing pose link target.";return false;}
            draft.nodes[i]={n.kind,a,b,n.clip,n.weight,n.maskRoot,n.weightParameter,n.timing,n.clipRate,n.id,n.ik};
        }
        PoseGraphPlan plan;if(!compilePoseGraph(draft,plan,error))return false;
        out=std::move(draft);return true;
    }
    inline bool readPoseAssetValue(JsonTree::Value root,PoseGraphAsset& out,std::string& error)
    {
        if(!root.isObject()||!root["version"].isNumber()||root["version"].exact()!=1||!root["nodes"].isArray())
        {error="Invalid animation asset schema.";return false;}
        const auto nodes=root["nodes"];PoseGraphAsset next;next.count=nodes.count();
        if(!next.count||next.count>kPoseGraphNodes){error="Invalid animation asset node count.";return false;}
        for(unsigned i=0;i<next.count;++i)
        {
            const auto n=nodes[i];auto& dst=next.nodes[i];
            if(!n.isObject()||!n["id"].isString()||!n["kind"].isString()||!n["a"].isString()||!n["b"].isString()||
               !n["clip"].isString()||!n["weight"].isNumber()||!n["x"].isNumber()||!n["y"].isNumber())
            {error="Invalid pose node fields.";return false;}
            bool found=false;
            for(const auto kind:{PoseGraphKind::Rest,PoseGraphKind::Clip,PoseGraphKind::Blend,PoseGraphKind::LocalToComponent,PoseGraphKind::Output,PoseGraphKind::LayeredBlend,PoseGraphKind::AdditiveBlend,PoseGraphKind::TwoBoneIK})
                if(std::string(n["kind"].text())==poseKindName(kind)){dst.kind=kind;found=true;break;}
            if(!found){error="Unknown pose node kind.";return false;}
            dst.id=n["id"].text();dst.a=n["a"].text();dst.b=n["b"].text();dst.clip=n["clip"].text();
            if(n["maskRoot"].exists()&&!n["maskRoot"].isString()){error="Invalid mask root.";return false;}
            if(n["maskRoot"].exists())dst.maskRoot=n["maskRoot"].text();
            const auto target=n["ikTarget"],pole=n["ikPole"],limits=n["ikBendLimits"];
            if(dst.kind==PoseGraphKind::TwoBoneIK)
            {
                if(!target.isArray()||target.count()!=3||!pole.isArray()||pole.count()!=3)
                {error="IK requires target and pole triples.";return false;}
                for(unsigned axis=0;axis<3;++axis)
                {
                    if(!target[axis].isNumber()||!pole[axis].isNumber()){error="Invalid IK coordinate.";return false;}
                    dst.ik.target[axis]=target[axis].number();dst.ik.pole[axis]=pole[axis].number();
                }
                if(limits.exists())
                {
                    if(!limits.isArray()||limits.count()!=2||!limits[0u].isNumber()||!limits[1u].isNumber())
                    {error="Invalid IK bend limits.";return false;}
                    const double minimum=limits[0u].exact(),maximum=limits[1u].exact();
                    if(!(minimum>=0&&minimum<=maximum&&maximum<=180)){error="Invalid IK bend limits.";return false;}
                    dst.ik.minBend=static_cast<float>(minimum);dst.ik.maxBend=static_cast<float>(maximum);
                }
            }
            else if(target.exists()||pole.exists()||limits.exists()){error="IK settings require an IK node.";return false;}
            const auto parameter=n["weightParameter"];
            if(parameter.exists())
            {
                const double index=parameter.exact();
                if(!parameter.isNumber()||!(index>=0&&index<kPoseParameters&&std::floor(index)==index))
                {error="Invalid blend weight parameter.";return false;}
                dst.weightParameter=static_cast<int>(index);
            }
            const auto timing=n["timing"];
            if(timing.exists())
            {
                const double mode=timing.exact();
                if(!timing.isNumber()||!(mode>=0&&mode<=2&&std::floor(mode)==mode)){error="Invalid clip timing.";return false;}
                dst.timing=static_cast<PoseClipTiming>(static_cast<int>(mode));
            }
            if(n["clipRate"].exists())
            {
                if(!n["clipRate"].isNumber()){error="Invalid clip rate.";return false;}
                dst.clipRate=n["clipRate"].number();
            }
            dst.weight=n["weight"].number();dst.x=n["x"].number();dst.y=n["y"].number();
            if(!std::isfinite(dst.weight)||dst.weight<0||dst.weight>1){error="Invalid pose node weight.";return false;}
        }
        PoseGraphDraft draft;if(!lowerPoseAsset(next,draft,error))return false;
        out=std::move(next);return true;
    }
    inline bool readPoseAsset(const std::string& source,PoseGraphAsset& out,std::string& error)
    {
        JsonTree tree;
        if(source.size()>64*1024||!tree.parse(source.data(),source.size())){error="Invalid animation asset JSON.";return false;}
        return readPoseAssetValue(tree.root(),out,error);
    }
    inline bool writePoseAsset(const PoseGraphAsset& asset,std::string& out,std::string& error)
    {
        PoseGraphDraft draft;if(!lowerPoseAsset(asset,draft,error))return false;
        std::string source="{\"version\":1,\"nodes\":[";
        for(unsigned i=0;i<asset.count;++i)
        {
            const auto& n=asset.nodes[i];if(i)source+=",";
            if(!std::isfinite(n.weight)||n.weight<0||n.weight>1){error="Invalid pose node weight.";return false;}
            source+="{\"id\":";jsonQuote(source,n.id);source+=",\"kind\":";jsonQuote(source,poseKindName(n.kind));
            source+=",\"a\":";jsonQuote(source,n.a);source+=",\"b\":";jsonQuote(source,n.b);source+=",\"clip\":";jsonQuote(source,n.clip);
            if(n.kind==PoseGraphKind::LayeredBlend||n.kind==PoseGraphKind::TwoBoneIK){source+=",\"maskRoot\":";jsonQuote(source,n.maskRoot);}
            if(n.kind==PoseGraphKind::TwoBoneIK)
            {
                const auto triple=[](const float (&values)[3]){return "["+std::to_string(values[0])+","+std::to_string(values[1])+","+std::to_string(values[2])+"]";};
                source+=",\"ikTarget\":"+triple(n.ik.target)+",\"ikPole\":"+triple(n.ik.pole);
                if(n.ik.minBend!=0||n.ik.maxBend!=180)
                    source+=",\"ikBendLimits\":["+std::to_string(n.ik.minBend)+","+std::to_string(n.ik.maxBend)+"]";
            }
            if(n.weightParameter>=0)source+=",\"weightParameter\":"+std::to_string(n.weightParameter);
            if(n.timing!=PoseClipTiming::Synchronized)source+=",\"timing\":"+std::to_string(static_cast<int>(n.timing));
            if(n.clipRate!=1)source+=",\"clipRate\":"+std::to_string(n.clipRate);
            source+=",\"weight\":"+std::to_string(n.weight)+",\"x\":"+std::to_string(n.x)+",\"y\":"+std::to_string(n.y)+"}";
        }
        source+="]}";PoseGraphAsset checked;if(!readPoseAsset(source,checked,error))return false;
        out=std::move(source);return true;
    }
    inline int poseAssetIndex(const PoseGraphAsset& asset,const std::string& id)
    {
        if(!id.empty())for(unsigned i=0;i<asset.count;++i)if(asset.nodes[i].id==id)return static_cast<int>(i);
        return -1;
    }
    inline bool addPoseDraftNode(PoseGraphAsset& asset,PoseGraphKind kind,float x,float y,int& selected)
    {
        if(asset.count>=kPoseGraphNodes||kind==PoseGraphKind::Output)return false;
        PoseAssetNode n;unsigned serial=1;
        do{n.id="pose-"+std::to_string(serial++);}while(poseAssetIndex(asset,n.id)>=0);
        n.kind=kind;n.x=x;n.y=y;if(kind==PoseGraphKind::Clip)n.clip="Idle";
        if(kind==PoseGraphKind::TwoBoneIK)n.weight=1.f;
        selected=static_cast<int>(asset.count);asset.nodes[asset.count++]=std::move(n);return true;
    }
    inline bool removePoseDraftNode(PoseGraphAsset& asset,unsigned index)
    {
        if(index>=asset.count||asset.nodes[index].kind==PoseGraphKind::Output)return false;
        const auto id=asset.nodes[index].id;
        for(unsigned i=0;i<asset.count;++i)
        {if(asset.nodes[i].a==id)asset.nodes[i].a.clear();if(asset.nodes[i].b==id)asset.nodes[i].b.clear();}
        for(unsigned i=index;i+1<asset.count;++i)asset.nodes[i]=std::move(asset.nodes[i+1]);
        --asset.count;return true;
    }
    inline bool connectPoseDraft(PoseGraphAsset& asset,unsigned from,unsigned to,bool second)
    {
        if(from>=asset.count||to>=asset.count||from==to)return false;
        const auto& source=asset.nodes[from];auto& target=asset.nodes[to];
        if(source.kind==PoseGraphKind::Output||target.kind==PoseGraphKind::Rest||target.kind==PoseGraphKind::Clip||
           (second&&!poseGraphTwoInputs(target.kind))||poseGraphSpace(source.kind)!=(target.kind==PoseGraphKind::Output?PoseGraphSpace::Component:PoseGraphSpace::Local))return false;
        bool seen[kPoseGraphNodes]{};
        const auto reaches=[&](auto&& self,unsigned at)->bool
        {
            if(at==to)return true;
            if(seen[at])return false;
            seen[at]=true;
            for(const auto* link:{&asset.nodes[at].a,&asset.nodes[at].b})
            {
                const int index=poseAssetIndex(asset,*link);
                if(index>=0&&self(self,static_cast<unsigned>(index)))return true;
            }
            return false;
        };
        if(reaches(reaches,from))return false;
        (second?target.b:target.a)=source.id;return true;
    }
    inline PoseGraphAsset defaultPoseAsset()
    {
        PoseGraphAsset a;a.count=3;
        a.nodes[0]={"rest","","",PoseGraphKind::Rest,"",0.5f,40,120};
        a.nodes[1]={"convert","rest","",PoseGraphKind::LocalToComponent,"",0.5f,300,120};
        a.nodes[2]={"output","convert","",PoseGraphKind::Output,"",0.5f,560,120};
        return a;
    }
}

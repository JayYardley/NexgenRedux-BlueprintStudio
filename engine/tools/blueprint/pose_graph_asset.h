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
            draft.nodes[i]={n.kind,a,b,n.clip,n.weight};
        }
        PoseGraphPlan plan;if(!compilePoseGraph(draft,plan,error))return false;
        out=std::move(draft);return true;
    }
    inline bool readPoseAsset(const std::string& source,PoseGraphAsset& out,std::string& error)
    {
        JsonTree tree;
        if(source.size()>64*1024||!tree.parse(source.data(),source.size())||!tree.root().isObject()||
           !tree.root()["version"].isNumber()||tree.root()["version"].exact()!=1||!tree.root()["nodes"].isArray())
        {error="Invalid animation asset schema.";return false;}
        const auto nodes=tree.root()["nodes"];PoseGraphAsset next;next.count=nodes.count();
        if(!next.count||next.count>kPoseGraphNodes){error="Invalid animation asset node count.";return false;}
        for(unsigned i=0;i<next.count;++i)
        {
            const auto n=nodes[i];auto& dst=next.nodes[i];
            if(!n.isObject()||!n["id"].isString()||!n["kind"].isString()||!n["a"].isString()||!n["b"].isString()||
               !n["clip"].isString()||!n["weight"].isNumber()||!n["x"].isNumber()||!n["y"].isNumber())
            {error="Invalid pose node fields.";return false;}
            bool found=false;
            for(const auto kind:{PoseGraphKind::Rest,PoseGraphKind::Clip,PoseGraphKind::Blend,PoseGraphKind::LocalToComponent,PoseGraphKind::Output})
                if(std::string(n["kind"].text())==poseKindName(kind)){dst.kind=kind;found=true;break;}
            if(!found){error="Unknown pose node kind.";return false;}
            dst.id=n["id"].text();dst.a=n["a"].text();dst.b=n["b"].text();dst.clip=n["clip"].text();
            dst.weight=n["weight"].number();dst.x=n["x"].number();dst.y=n["y"].number();
            if(!std::isfinite(dst.weight)||dst.weight<0||dst.weight>1){error="Invalid pose node weight.";return false;}
        }
        PoseGraphDraft draft;if(!lowerPoseAsset(next,draft,error))return false;
        out=std::move(next);return true;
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
            source+=",\"weight\":"+std::to_string(n.weight)+",\"x\":"+std::to_string(n.x)+",\"y\":"+std::to_string(n.y)+"}";
        }
        source+="]}";PoseGraphAsset checked;if(!readPoseAsset(source,checked,error))return false;
        out=std::move(source);return true;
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

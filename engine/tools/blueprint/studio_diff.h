#pragma once
#include "base/json_tree.h"
#include <map>
#include <string>
#include <vector>
#include <utility>

namespace nx
{
    struct StudioDiffRow
    {
        std::string path,before,after;
        bool layout=false;
        size_t graph=static_cast<size_t>(-1),node=static_cast<size_t>(-1);
    };
    struct StudioDiff
    {
        std::vector<StudioDiffRow> rows;
        size_t omitted=0;
    };
    namespace studioDiffDetail
    {
        using V=JsonTree::Value;
        inline std::string describe(V v)
        {
            if(!v.exists())return "(absent)";
            switch(v.type())
            {
                case JsonTree::Type::String:return std::string(v.text()).substr(0,512);
                case JsonTree::Type::Number:return std::to_string(v.exact());
                case JsonTree::Type::Bool:return v.flag()?"true":"false";
                case JsonTree::Type::Array:return "Array ("+std::to_string(v.count())+")";
                case JsonTree::Type::Object:return "Object ("+std::to_string(v.count())+")";
                default:return "null";
            }
        }
        struct Compare
        {
            StudioDiff result;
            void add(const std::string& path,V a,V b,bool layout,size_t graph,size_t node)
            {
                if(result.rows.size()>=1024){++result.omitted;return;}
                result.rows.push_back({path,describe(a),describe(b),layout,graph,node});
            }
            static std::string key(V v,const std::string& kind)
            {
                if(kind=="graphs")return std::string(v["owner"].text())+" / "+v["name"].text();
                if(kind=="nodes"||kind=="visualAssets")return v["id"].text();
                if(kind=="fields"||kind=="globals"||kind=="widgetFields")return v["name"].text();
                if(kind=="manifests")return v["owner"].text();
                if(kind=="links")return std::string(v["from"].text())+"."+v["output"].text()+" -> "+v["to"].text()+"."+v["input"].text();
                return {};
            }
            void walk(V a,V b,const std::string& path,const std::string& field,bool layout,size_t graph,size_t node)
            {
                if(!a.exists()&&!b.exists())return;
                if((!a.exists()||!b.exists()||a.type()!=b.type())&&!(a.isArray()&&!b.exists())&&!(b.isArray()&&!a.exists()))
                {add(path,a,b,layout,graph,node);return;}
                if(a.isObject())
                {
                    std::map<std::string,std::pair<V,V>> keys;
                    for(auto v=a.first();v.exists();v=v.next())keys[v.key()].first=v;
                    for(auto v=b.first();v.exists();v=v.next())keys[v.key()].second=v;
                    for(const auto& entry:keys)
                    {
                        const auto& k=entry.first;
                        // visualSerial is an allocator counter, not an authored property.
                        if(path.empty()&&k=="visualSerial")continue;
                        const bool visual=layout||(field=="node"&&(k=="x"||k=="y"||k=="colour"||k=="comment"||k=="displayName"))||
                            (field=="link"&&k=="route")||(field=="graph"&&k=="comments");
                        if(k=="source"&&field=="asset"&&entry.second.first.isString()&&entry.second.second.isString())
                        {
                            const std::string left=entry.second.first.text(),right=entry.second.second.text();
                            if(left==right)continue;
                            JsonTree x,y;
                            if(x.parse(left.data(),left.size())&&y.parse(right.data(),right.size()))
                            {walk(x.root(),y.root(),path+"/properties","properties",visual,graph,node);continue;}
                        }
                        walk(entry.second.first,entry.second.second,path.empty()?k:path+"/"+k,k,visual,graph,node);
                    }
                    return;
                }
                if(a.isArray()||b.isArray())
                {
                    const bool nestedSource=path.rfind("visualAssets/",0)==0&&path.find("/properties/")!=std::string::npos;
                    const bool keyed=!nestedSource&&(field=="graphs"||field=="nodes"||field=="links"||field=="visualAssets"||
                        field=="fields"||field=="globals"||field=="widgetFields"||field=="manifests");
                    if(keyed)
                    {
                        struct Pair {V a,b;size_t index=static_cast<size_t>(-1);};
                        std::map<std::string,Pair> items;
                        for(auto v=a.first();v.exists();v=v.next())items[key(v,field)].a=v;
                        size_t i=0;
                        for(auto v=b.first();v.exists();v=v.next(),++i){auto& item=items[key(v,field)];item.b=v;item.index=i;}
                        for(const auto& entry:items)
                        {
                            const auto& p=entry.second;
                            const auto g=field=="graphs"?p.index:graph;
                            const auto n=field=="nodes"?p.index:node;
                            const std::string type=field=="graphs"?"graph":field=="nodes"?"node":field=="links"?"link":field=="visualAssets"?"asset":"item";
                            walk(p.a,p.b,path+"/"+entry.first,type,layout,g,n);
                        }
                    }
                    else
                    {
                        auto x=a.first(),y=b.first();size_t i=0;
                        while(x.exists()||y.exists()){walk(x,y,path+"/"+std::to_string(i++),"item",layout,graph,node);x=x.next();y=y.next();}
                    }
                    return;
                }
                bool equal=true;
                switch(a.type())
                {
                    case JsonTree::Type::String:equal=std::string(a.text())==b.text();break;
                    case JsonTree::Type::Number:equal=a.exact()==b.exact();break;
                    case JsonTree::Type::Bool:equal=a.flag()==b.flag();break;
                    default:break;
                }
                if(!equal)add(path,a,b,layout,graph,node);
            }
        };
    }
    inline bool compareStudioSnapshots(const std::string& before,const std::string& after,StudioDiff& out)
    {
        JsonTree a,b;
        if(!a.parse(before.data(),before.size())||!b.parse(after.data(),after.size())||
            !a.root().isObject()||!b.root().isObject()||!a.root()["graphs"].isArray()||!b.root()["graphs"].isArray())return false;
        studioDiffDetail::Compare compare;
        compare.walk(a.root(),b.root(),"","",false,static_cast<size_t>(-1),static_cast<size_t>(-1));
        out=std::move(compare.result);return true;
    }
}

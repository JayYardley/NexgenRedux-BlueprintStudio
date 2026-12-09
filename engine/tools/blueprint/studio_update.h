#pragma once

#include "base/json_tree.h"
#include <string>

namespace nx
{
    struct StudioBetaVersion
    {
        unsigned part[3]={};
        bool parse(const std::string& text)
        {
            StudioBetaVersion candidate;
            size_t pos=0;
            for(unsigned i=0;i<3;++i)
            {
                const size_t start=pos;
                unsigned value=0;
                while(pos<text.size()&&text[pos]>='0'&&text[pos]<='9')
                {
                    if(pos-start==6)return false;
                    value=value*10u+static_cast<unsigned>(text[pos++]-'0');
                }
                if(pos==start||(pos-start>1&&text[start]=='0'))return false;
                candidate.part[i]=value;
                if(pos==text.size()){*this=candidate;return true;}
                if(text[pos++]!='.'||i==2)return false;
            }
            return false;
        }
        bool operator<(const StudioBetaVersion& other) const
        {
            for(unsigned i=0;i<3;++i)
                if(part[i]!=other.part[i])return part[i]<other.part[i];
            return false;
        }
    };

    // GitHub's latest endpoint excludes prereleases. Inspect recent published
    // release records instead, and compare numeric Studio tags, not dates or
    // the unrelated upstream engine version. Never follow URLs from metadata.
    inline bool newestStudioBeta(const std::string& response,std::string& version)
    {
        version.clear();
        if(response.empty()||response.size()>4u*1024u*1024u)return false;
        JsonTree tree;
        if(!tree.parse(response.data(),response.size())||!tree.root().isArray())return false;
        StudioBetaVersion best;
        constexpr char prefix[]="blueprint-studio-beta.";
        for(auto item=tree.root().first();item.exists();item=item.next())
        {
            if(!item.isObject()||item["draft"].type()!=JsonTree::Type::Bool||item["draft"].flag()||
                item["prerelease"].type()!=JsonTree::Type::Bool||!item["prerelease"].flag())continue;
            const std::string tag=item["tag_name"].text();
            if(tag.compare(0,sizeof(prefix)-1,prefix)!=0)continue;
            const auto suffix=tag.substr(sizeof(prefix)-1);
            StudioBetaVersion candidate;
            if(candidate.parse(suffix)&&(version.empty()||best<candidate))
            {best=candidate;version=suffix;}
        }
        return !version.empty();
    }
}

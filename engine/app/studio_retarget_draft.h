#pragma once
#include "assets/model.h"
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace nx
{
    // Exact ordered names and parent indices, not a claim of equivalent rest poses.
    inline std::string studioRetargetRigKey(const ModelData& model)
    {
        std::string key;
        for(u32 i=0;i<model.bones.count();++i)
        {
            const auto& b=model.bones[i];
            key+=std::to_string(b.parent)+":"+std::to_string(strlen(b.name))+":"+b.name+";";
        }
        return key;
    }
    // Desktop draft only: copy all displayed names and never retain model pointers.
    struct StudioRetargetDraft
    {
        std::vector<std::string> destination,source;
        std::vector<int> overrides;
        std::string targetRig,sourceRig;
        ModelBorrowMapping mapping{};
        bool ready=false;
        void clear(){*this=StudioRetargetDraft{};}
        bool refresh(const ModelData& target,const ModelData& donor)
        {
            ModelBorrowMapping next;
            if(!target.inspectBorrowMapping(donor,next)){clear();return false;}
            std::vector<std::string> a,b;
            for(u32 i=0;i<target.bones.count();++i)a.emplace_back(target.bones[i].name);
            for(u32 i=0;i<donor.bones.count();++i)b.emplace_back(donor.bones[i].name);
            const auto targetKey=studioRetargetRigKey(target),sourceKey=studioRetargetRigKey(donor);
            if(targetKey!=targetRig||sourceKey!=sourceRig||a!=destination||b!=source)
            {
                targetRig=targetKey;sourceRig=sourceKey;
                destination=std::move(a);source=std::move(b);
                overrides.assign(destination.size(),-1);
            }
            if(overrides.size()!=destination.size()){clear();return false;}
            for(int i:overrides)if(i< -1||i>=static_cast<int>(source.size())){clear();return false;}
            std::vector<std::string> pairs;
            std::vector<const char*> pointers;
            for(size_t i=0;i<overrides.size();++i)
                if(overrides[i]>=0)pairs.push_back(destination[i]+"="+source[static_cast<size_t>(overrides[i])]);
            for(const auto& pair:pairs)pointers.push_back(pair.c_str());
            ready=target.inspectBorrowMapping(donor,next,pointers.data(),static_cast<u32>(pointers.size()));
            mapping=ready?next:ModelBorrowMapping{};
            return ready;
        }
        bool set(size_t row,int donor)
        {
            if(!ready||row>=destination.size()||donor< -1||donor>=static_cast<int>(source.size()))return false;
            if(donor>=0)
            {
                const auto& a=destination[row];const auto& b=source[static_cast<size_t>(donor)];
                if(a.empty()||b.empty()||a.find('=')!=std::string::npos||
                   std::count(destination.begin(),destination.end(),a)!=1||
                   std::count(source.begin(),source.end(),b)!=1)return false;
            }
            overrides[row]=donor;return true;
        }
    };
}

#pragma once
#include "assets/model.h"
#include <algorithm>
#include <string>
#include <vector>

namespace nx
{
    // Desktop draft only: copy all displayed names and never retain model pointers.
    struct StudioRetargetDraft
    {
        std::vector<std::string> destination,source;
        std::vector<int> overrides;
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
            if(a!=destination||b!=source)
            {
                destination=std::move(a);source=std::move(b);
                overrides.assign(destination.size(),-1);
            }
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

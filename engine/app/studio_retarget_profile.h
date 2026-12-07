#pragma once
#include "app/studio_retarget_draft.h"
#include "base/json_value.h"
#include "platform/platform.h"
#include "tools/blueprint/native_document.h"
#include <cmath>

namespace nx
{
    inline bool studioRetargetProfileVariant(const std::string& variant)
    {
        if(variant.size()>32)return false;
        for(unsigned char ch:variant)
            if(!((ch>='a'&&ch<='z')||(ch>='0'&&ch<='9')||ch=='-'||ch=='_'))return false;
        return true;
    }
    inline std::string studioRetargetProfileName(const std::string& target,const std::string& source,const std::string& variant={})
    {
        if(!studioRetargetProfileVariant(variant))return {};
        u64 hash=14695981039346656037ull;
        const auto feed=[&](const std::string& bytes)
        {
            for(unsigned char ch:bytes){hash^=ch;hash*=1099511628211ull;}
            hash^=0xffu;hash*=1099511628211ull;
        };
        feed(target);feed(source);
        char name[64];snprintf(name,sizeof(name),"retarget-%016llx.bpretarget.json",static_cast<unsigned long long>(hash));
        std::string result=name;
        if(!variant.empty())result.insert(result.find(".bpretarget.json"),"-"+variant);
        return result;
    }
    // Discover candidate filenames only. File contents must still pass exact rig
    // and variant validation before an explicit load or replacement.
    inline std::vector<std::string> studioRetargetProfileVariants(const std::string& target,const std::string& source,
        const std::vector<std::string>& files)
    {
        const std::string suffix=".bpretarget.json";
        const auto defaultName=studioRetargetProfileName(target,source);
        const auto prefix=defaultName.substr(0,defaultName.size()-suffix.size())+"-";
        std::vector<std::string> names;
        for(const auto& file:files)
        {
            std::string variant;
            if(file!=defaultName)
            {
                if(!file.starts_with(prefix)||!file.ends_with(suffix)||file.size()<=prefix.size()+suffix.size())continue;
                variant=file.substr(prefix.size(),file.size()-prefix.size()-suffix.size());
                if(!studioRetargetProfileVariant(variant))continue;
            }
            names.push_back(variant);
        }
        std::sort(names.begin(),names.end());
        names.erase(std::unique(names.begin(),names.end()),names.end());
        if(names.size()>256)names.resize(256);
        return names;
    }
    inline bool studioWriteRetargetProfile(const ModelData& target,const ModelData& source,
        const StudioRetargetDraft& draft,std::string& bytes,std::string& error,const std::string& variant={})
    {
        if(!studioRetargetProfileVariant(variant)){error="Invalid profile variant name.";return false;}
        auto candidate=draft;
        if(!candidate.refresh(target,source)||candidate.overrides!=draft.overrides||!draft.ready||
           candidate.targetRig!=draft.targetRig||candidate.sourceRig!=draft.sourceRig||candidate.mapping.invalidPairs)
        {error="Invalid or changed retarget mapping.";return false;}
        JsonValue root;root.put("version")->setNumber(1);
        root.put("destination")->setText(candidate.targetRig);root.put("source")->setText(candidate.sourceRig);
        if(!variant.empty())root.put("variant")->setText(variant);
        auto* pairs=root.put("overrides");pairs->setArray();
        for(size_t i=0;i<candidate.overrides.size();++i)
        {
            const int j=candidate.overrides[i];if(j<0)continue;
            if(!candidate.set(i,j)){error="Invalid override endpoint.";return false;}
            auto* pair=pairs->add();
            pair->put("destination")->setText(candidate.destination[i]);
            pair->put("source")->setText(candidate.source[static_cast<size_t>(j)]);
        }
        bytes=root.write(true);error.clear();return true;
    }
    inline bool studioReadRetargetProfile(const ModelData& target,const ModelData& source,
        const std::string& bytes,StudioRetargetDraft& draft,std::string& error,const std::string& variant={})
    {
        if(!studioRetargetProfileVariant(variant)){error="Invalid profile variant name.";return false;}
        JsonTree tree;
        if(bytes.empty()||bytes.size()>64u*1024u||!tree.parse(bytes.data(),bytes.size()))
        {error="Invalid retarget profile file.";return false;}
        const auto root=tree.root(),pairs=root["overrides"];
        StudioRetargetDraft candidate;
        const auto storedVariant=root["variant"];
        if((storedVariant.exists()&&(!storedVariant.isString()||variant!=storedVariant.text()))||
           (!storedVariant.exists()&&!variant.empty()))
        {error="Profile variant does not match.";return false;}
        if(!root.isObject()||!root["version"].isNumber()||root["version"].exact()!=1||
           !root["destination"].isString()||!root["source"].isString()||!pairs.isArray()||pairs.count()>kModelBones||
           !candidate.refresh(target,source)||candidate.targetRig!=root["destination"].text()||
           candidate.sourceRig!=root["source"].text())
        {error="Profile version or skeleton hierarchy does not match.";return false;}
        for(auto pair=pairs.first();pair.exists();pair=pair.next())
        {
            if(!pair.isObject()||!pair["destination"].isString()||!pair["source"].isString())
            {error="Invalid profile pair.";return false;}
            const auto a=std::find(candidate.destination.begin(),candidate.destination.end(),pair["destination"].text());
            const auto b=std::find(candidate.source.begin(),candidate.source.end(),pair["source"].text());
            if(a==candidate.destination.end()||b==candidate.source.end())
            {error="Profile bone not found.";return false;}
            const auto i=static_cast<size_t>(a-candidate.destination.begin());
            if(candidate.overrides[i]>=0||!candidate.set(i,static_cast<int>(b-candidate.source.begin())))
            {error="Duplicate or ambiguous profile override.";return false;}
        }
        if(!candidate.refresh(target,source)||candidate.mapping.invalidPairs)
        {error="Native mapping rejected profile.";return false;}
        draft=std::move(candidate);error.clear();return true;
    }
    inline bool studioRetargetProfileFile(Platform& p,const std::string& root,const ModelData& target,
        const ModelData& source,StudioRetargetDraft& draft,bool save,std::string& error,const std::string& variant={})
    {
        if(!studioRetargetProfileVariant(variant)){error="Invalid profile variant name.";return false;}
        if(!blueprintAssetRoot(root)||!p.fileTime(("own/"+root).c_str())||!draft.ready)
        {error="No editable project or valid mapping.";return false;}
        const auto dir=root+"/_global",path="own/"+dir+"/"+studioRetargetProfileName(draft.targetRig,draft.sourceRig,variant);
        const bool exists=p.fileTime(path.c_str())!=0;
        if(exists)
        {
            FileData file;
            if(!p.readFile(path.c_str(),file,MemTag::General)||!file.size||file.size>64u*1024u)
            {error="Could not read existing profile; left unchanged.";return false;}
            auto candidate=draft;
            if(!studioReadRetargetProfile(target,source,std::string(reinterpret_cast<const char*>(file.data),file.size),candidate,error,variant))return false;
            if(!save){draft=std::move(candidate);return true;}
        }
        else if(!save){error="No saved profile for this skeleton pair.";return false;}
        std::string bytes;
        if(!studioWriteRetargetProfile(target,source,draft,bytes,error,variant))return false;
        if((!p.fileTime(("own/"+dir).c_str())&&!p.createOwnFolder(dir.c_str()))||
           !p.writeFile(path.c_str(),bytes.data(),bytes.size()))
        {error="Profile write failed.";return false;}
        FileData check;
        if(!p.readFile(path.c_str(),check,MemTag::General)||check.size!=bytes.size()||memcmp(check.data,bytes.data(),bytes.size()))
        {error="Profile write verification failed.";return false;}
        error.clear();return true;
    }
}

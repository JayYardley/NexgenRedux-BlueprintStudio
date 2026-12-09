#pragma once

#include "base/json_tree.h"
#include <string>
#include <vector>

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

    inline bool studioDesktopPackage(const std::string& name)
    {
        return name=="Nexgen-windows-x64.zip"||name=="Nexgen-windows-arm64.zip"||
            name=="Nexgen-macos-x64.zip"||name=="Nexgen-macos-arm64.zip"||
            name=="Nexgen-linux-x64.tar.gz";
    }

    inline const char* studioHostPackage()
    {
#if defined(_WIN32) && (defined(_M_ARM64)||defined(__aarch64__))
        return "Nexgen-windows-arm64.zip";
#elif defined(_WIN32) && (defined(_M_X64)||defined(__x86_64__))
        return "Nexgen-windows-x64.zip";
#elif defined(__APPLE__) && defined(__aarch64__)
        return "Nexgen-macos-arm64.zip";
#elif defined(__APPLE__) && defined(__x86_64__)
        return "Nexgen-macos-x64.zip";
#elif defined(__linux__) && defined(__x86_64__) && !defined(__ANDROID__)
        return "Nexgen-linux-x64.tar.gz";
#else
        return "";
#endif
    }

    struct StudioUpdatePackage
    {
        std::string version,name,archiveUrl,manifestUrl;
        u64 archiveBytes=0,manifestBytes=0;
    };

    // Only exact published asset names are accepted. Construct the download
    // address from the validated version, never from an API-supplied URL.
    inline bool studioReleasePackage(const std::string& response,const std::string& version,
        const std::string& name,StudioUpdatePackage& output)
    {
        output={};
        StudioBetaVersion parsed;
        if(!parsed.parse(version)||!studioDesktopPackage(name)||response.empty()||response.size()>4u*1024u*1024u)return false;
        const std::string tag="blueprint-studio-beta."+version;
        JsonTree tree;
        if(!tree.parse(response.data(),response.size())||!tree.root().isArray())return false;
        StudioUpdatePackage candidate;
        bool found=false;
        for(auto item=tree.root().first();item.exists();item=item.next())
        {
            if(!item.isObject()||tag!=item["tag_name"].text())continue;
            if(found||item["draft"].type()!=JsonTree::Type::Bool||item["draft"].flag()||
                item["prerelease"].type()!=JsonTree::Type::Bool||!item["prerelease"].flag())return false;
            found=true;
            if(!item["assets"].isArray())return false;
            for(auto asset=item["assets"].first();asset.exists();asset=asset.next())
            {
                const std::string assetName=asset["name"].text();
                if(assetName!=name&&assetName!="SHA256SUMS.txt")continue;
                const bool archive=assetName==name;
                auto& bytes=archive?candidate.archiveBytes:candidate.manifestBytes;
                const double size=asset["size"].exact();
                const double limit=archive?2147483648.0:65536.0;
                if(bytes||!asset["size"].isNumber()||!(size>=1&&size<=limit)||
                    size!=static_cast<double>(static_cast<u64>(size))||
                    std::string(asset["state"].text())!="uploaded")return false;
                bytes=static_cast<u64>(size);
            }
        }
        if(!found||!candidate.archiveBytes||!candidate.manifestBytes)return false;
        const std::string base="https://github.com/JayYardley/NexgenRedux-BlueprintStudio/releases/download/"+tag+"/";
        candidate.version=version;candidate.name=name;
        candidate.archiveUrl=base+name;candidate.manifestUrl=base+"SHA256SUMS.txt";
        output=candidate;return true;
    }

    // Release publication emits sha256sum records with exact archive basenames.
    // Never derive local paths or commands from untrusted manifest entries.
    inline bool studioPackageDigest(const std::string& manifest,const std::string& package,std::string& digest)
    {
        digest.clear();
        if(!studioDesktopPackage(package))return false;
        if(manifest.empty()||manifest.size()>65536)return false;
        std::vector<std::string> seen;
        std::string match;
        size_t pos=0;
        while(pos<manifest.size())
        {
            const auto end=manifest.find('\n',pos);
            auto line=manifest.substr(pos,end==std::string::npos?std::string::npos:end-pos);
            pos=end==std::string::npos?manifest.size():end+1;
            if(!line.empty()&&line.back()=='\r')line.pop_back();
            if(line.size()<67||line.size()>256||line[64]!=' '||(line[65]!=' '&&line[65]!='*'))return false;
            std::string hash=line.substr(0,64);
            for(char& ch:hash)
            {
                if(ch>='A'&&ch<='F')ch=static_cast<char>(ch-'A'+'a');
                if(!((ch>='0'&&ch<='9')||(ch>='a'&&ch<='f')))return false;
            }
            const auto name=line.substr(66);
            if(name.empty()||name=="."||name=="..")return false;
            for(const char ch:name)
                if(!((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='.'||ch=='_'||ch=='-'))return false;
            for(const auto& previous:seen)if(previous==name)return false;
            seen.push_back(name);
            if(name==package)match=hash;
        }
        if(match.empty())return false;
        digest=match;return true;
    }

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

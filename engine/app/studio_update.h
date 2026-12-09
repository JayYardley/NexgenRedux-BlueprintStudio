#pragma once
#include "base/json_tree.h"
#include <string>

namespace nx::studioUpdate
{
    // Studio versions are independent of Redux's VERSION. Compare integer
    // components, never floating point or lexicographic strings.
    struct Version
    {
        unsigned parts[3]={};
        bool operator<(const Version& other) const
        {
            for(unsigned i=0;i<3;++i)
                if(parts[i]!=other.parts[i])return parts[i]<other.parts[i];
            return false;
        }
        bool operator>(const Version& other) const {return other<*this;}
        bool operator<=(const Version& other) const {return !(other<*this);}
    };
    inline constexpr const char* releases="https://github.com/JayYardley/NexgenRedux-BlueprintStudio/releases";
    inline constexpr const char* api="https://api.github.com/repos/JayYardley/NexgenRedux-BlueprintStudio/releases?per_page=30";
    inline bool parseVersion(const std::string& text,Version& out)
    {
        Version value{};
        size_t pos=0;
        for(size_t i=0;i<3;++i)
        {
            const size_t start=pos;
            while(pos<text.size()&&text[pos]>='0'&&text[pos]<='9')
            {
                if(pos-start>=6)return false;
                value.parts[i]=value.parts[i]*10u+static_cast<unsigned>(text[pos++]-'0');
            }
            if(pos==start||(pos-start>1&&text[start]=='0'))return false;
            if(pos==text.size()){out=value;return true;}
            if(text[pos++]!='.'||pos==text.size())return false;
        }
        return false;
    }
    inline std::string platformPackage()
    {
#if defined(_WIN32)
#if defined(_M_ARM64) || defined(__aarch64__)
        return "Nexgen-windows-arm64.zip";
#elif defined(_M_X64) || defined(__x86_64__)
        return "Nexgen-windows-x64.zip";
#else
        return {};
#endif
#elif defined(__APPLE__)
#if defined(__aarch64__) || defined(__arm64__)
        return "Nexgen-macos-arm64.zip";
#elif defined(__x86_64__)
        return "Nexgen-macos-x64.zip";
#else
        return {};
#endif
#elif defined(__linux__) && defined(__x86_64__)
        return "Nexgen-linux-x64.tar.gz";
#else
        return {};
#endif
    }
    struct Release
    {
        Version version{};
        std::string beta,tag,url;
    };
    struct Result
    {
        Release latest,compatible;
        bool valid=false;
    };
    inline Result select(const std::string& json,const std::string& package)
    {
        Result result;
        if(json.size()>4u*1024u*1024u)return result;
        JsonTree tree;
        if(!tree.parse(json.data(),json.size())||!tree.root().isArray())return result;
        constexpr const char* prefix="blueprint-studio-beta.";
        const std::string base=releases;
        for(auto row=tree.root().first();row;row=row.next())
        {
            if(!row.isObject()||row["draft"].type()!=JsonTree::Type::Bool||row["draft"].flag()||
               row["prerelease"].type()!=JsonTree::Type::Bool||!row["prerelease"].flag())continue;
            const std::string tag=row["tag_name"].text();
            if(tag.rfind(prefix,0)!=0)continue;
            Release candidate;
            candidate.tag=tag;candidate.beta=tag.substr(std::char_traits<char>::length(prefix));
            if(!parseVersion(candidate.beta,candidate.version))continue;
            if(result.latest.tag.empty()||candidate.version>result.latest.version)result.latest=candidate;
            if(package.empty()||!row["assets"].isArray())continue;
            const std::string expected=base+"/download/"+tag+"/"+package;
            // Reject ambiguous asset records, invalid sizes and unexpected
            // URLs. An older compatible published beta remains a valid choice.
            unsigned matches=0;
            bool validAsset=false;
            for(auto asset=row["assets"].first();asset;asset=asset.next())
            {
                if(!asset.isObject()||package!=asset["name"].text())continue;
                ++matches;
                const double bytes=asset["size"].exact();
                validAsset=std::string(asset["state"].text())=="uploaded"&&
                    asset["size"].isNumber()&&bytes>=1&&bytes<=2147483648.0&&
                    bytes==static_cast<double>(static_cast<u64>(bytes))&&
                    expected==asset["browser_download_url"].text();
            }
            if(matches==1&&validAsset)
            {
                candidate.url=expected;
                if(result.compatible.tag.empty()||candidate.version>result.compatible.version)result.compatible=candidate;
            }
        }
        result.valid=true;return result;
    }
}

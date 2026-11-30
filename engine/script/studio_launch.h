#pragma once
#include <string>
namespace nx
{
    inline bool studioLaunchIdentity(const std::string& value)
    {
        if(value.size()!=32)return false;
        for(char ch:value)if(!((ch>='0'&&ch<='9')||(ch>='a'&&ch<='f')))return false;
        return true;
    }
    // Narrow protocol grammar, never a shell or an arbitrary executable path.
    inline std::string studioLaunchPath(const std::string& remote)
    {
        if(remote.size()<4||remote.size()>210||remote[0]!='/'||remote[2]!='/')return {};
        const char drive=remote[1]>='a'&&remote[1]<='z'?static_cast<char>(remote[1]-'a'+'A'):remote[1];
        if(drive!='E'&&drive!='F'&&drive!='G')return {};
        size_t start=3;
        while(start<remote.size())
        {
            const auto end=remote.find('/',start);
            const auto part=remote.substr(start,end==std::string::npos?end:end-start);
            if(part.empty()||part=="."||part==".."||part.size()>42||part.back()=='.'||part.back()==' ')return {};
            for(char ch:part)
                if(static_cast<unsigned char>(ch)<32||static_cast<unsigned char>(ch)>126||std::string("\"+,/:;<=>?[]\\|*").find(ch)!=std::string::npos)return {};
            if(end==std::string::npos)break;
            start=end+1;if(start==remote.size())return {};
        }
        std::string result(1,drive);result+=':';result+=remote.substr(2);
        for(char& ch:result)if(ch=='/')ch='\\';
        return result+"\\default.xbe";
    }
}

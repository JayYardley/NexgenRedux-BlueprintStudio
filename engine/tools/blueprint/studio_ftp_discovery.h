#pragma once
#include <string>

namespace nx
{
    // Dashboard identity is only an unauthenticated hint. Never treat a generic
    // FTP service, error response, or incomplete greeting as an identified Xbox.
    inline bool studioXboxFtpGreeting(std::string greeting)
    {
        const auto end=greeting.find('\n');
        if(end==std::string::npos||greeting.size()<4||greeting.compare(0,3,"220")!=0||
            (greeting[3]!=' '&&greeting[3]!='-'))return false;
        greeting.resize(end);
        for(char& ch:greeting)if(ch>='A'&&ch<='Z')ch=static_cast<char>(ch-'A'+'a');
        for(const char* name:{"xbox","unleashx","evolutionx","avalaunch","xbmc","evox"})
            if(greeting.find(name)!=std::string::npos)return true;
        return false;
    }
}

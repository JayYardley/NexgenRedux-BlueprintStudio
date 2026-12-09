#pragma once

#include "tools/blueprint/studio_update.h"
#include "net/digest.h"

namespace nx
{
    // A staged package must have exactly the advertised byte length and
    // match the unique digest in the official release manifest.
    // A caller must still securely stage and extract the verified archive.
    inline bool verifyStudioPackage(const std::string& manifest,const std::string& package,
        u64 expected,DigestReader reader,void* user)
    {
        constexpr u64 maxPackage=2ull*1024*1024*1024;
        if(expected==0||expected>maxPackage)return false;
        std::string digest;
        if(!studioPackageDigest(manifest,package,digest))return false;
        u8 actual[32];
        if(!sha256Stream(reader,user,expected,actual))return false;
        constexpr char hex[]="0123456789abcdef";
        for(size_t i=0;i<32;++i)
            if(digest[2*i]!=hex[actual[i]>>4]||digest[2*i+1]!=hex[actual[i]&15])return false;
        return true;
    }
}

#include "app/studio_launcher.h"
#include "platform/platform.h"
#include "base/log.h"
#include <string>
#if defined(_WIN32)
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#include <stdlib.h>
#endif
#endif

namespace nx
{
    bool launchBlueprintStudio(Platform& platform, const std::vector<std::string>& args)
    {
        std::string program;
#if defined(_WIN32)
        wchar_t path[32768] = {};
        const DWORD length = GetModuleFileNameW(nullptr,path,static_cast<DWORD>(sizeof(path)/sizeof(path[0])));
        if(!length||length>=static_cast<DWORD>(sizeof(path)/sizeof(path[0])))return false;
        std::wstring sibling(path,length);
        const auto separator=sibling.find_last_of(L"\\/");
        if(separator==std::wstring::npos)return false;
        sibling.resize(separator+1);
        sibling+=L"nexgen-blueprint-studio.exe";
        const DWORD attributes=GetFileAttributesW(sibling.c_str());
        if(attributes==INVALID_FILE_ATTRIBUTES||(attributes&FILE_ATTRIBUTE_DIRECTORY))
        {
            NX_ERROR("Blueprint Studio executable is missing from the Redux installation");
            return false;
        }
        const int chars=static_cast<int>(sibling.size());
        const int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,sibling.data(),chars,nullptr,0,nullptr,nullptr);
        if(bytes<=0)return false;
        program.resize(static_cast<size_t>(bytes));
        if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,sibling.data(),chars,program.data(),bytes,nullptr,nullptr)!=bytes)return false;
#else
        char path[4096] = {};
#if defined(__APPLE__)
        char launchPath[4096] = {};
        uint32_t length=static_cast<uint32_t>(sizeof(launchPath));
        if(_NSGetExecutablePath(launchPath,&length)!=0||!realpath(launchPath,path))return false;
#else
        const auto length=readlink("/proc/self/exe",path,sizeof(path)-1);
        if(length<=0||static_cast<size_t>(length)>=sizeof(path)-1)return false;
        path[length]=0;
#endif
        program=path;
        const auto separator=program.find_last_of('/');
        if(separator==std::string::npos)return false;
        program.resize(separator+1);
        program+="nexgen-blueprint-studio";
        struct stat info{};
        if(stat(program.c_str(),&info)!=0||!S_ISREG(info.st_mode)||access(program.c_str(),X_OK)!=0)
        {
            NX_ERROR("Blueprint Studio executable is missing or not executable in the Redux installation");
            return false;
        }
#endif
        if(!platform.startBlueprintProcess(program,args,""))
        {
            NX_ERROR("Blueprint Studio could not launch (it may already be running)");
            return false;
        }
        return true;
    }
}

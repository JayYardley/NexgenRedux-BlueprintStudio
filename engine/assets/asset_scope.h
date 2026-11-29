#pragma once
#include <stdio.h>
#include <string.h>

namespace nx
{
    // The six resources that upstream moved into media/engine. Old Blueprint documents
    // are immutable on open: recognize their legacy asset names without changing variables.
    inline bool legacyEngineAsset(const char* relative)
    {
        return strcmp(relative,"ai.as")==0 || strcmp(relative,"scene.as")==0 ||
            strcmp(relative,"states.as")==0 || strcmp(relative,"menu.as")==0 ||
            strcmp(relative,"freesans.sfn")==0 || strcmp(relative,"certificates.pem")==0;
    }
    inline bool engineAssetName(const char* name)
    {
        return strncmp(name,"engine:",7)==0 ||
            (strncmp(name,"global:",7)==0 && legacyEngineAsset(name+7));
    }
    inline bool sharedAssetName(const char* name)
    {
        return strncmp(name,"shared:",7)==0 ||
            (strncmp(name,"global:",7)==0 && !legacyEngineAsset(name+7));
    }
    // Blueprint's persisted private root keeps its existing _global directory; the
    // actual game media layout is always <game>/shared. No data is copied on open.
    inline int sharedAssetPath(const char* folder,const char* relative,char* out,size_t size)
    {
#if defined(NX_DESKTOP_BLUEPRINT)
        if(strncmp(folder,"own/bpa-",8)==0)
        {
            const char* end=strchr(folder+4,'/');
            if(end)return snprintf(out,size,"%.*s/_global/%s",static_cast<int>(end-folder),folder,relative);
        }
        if(strncmp(folder,"__blueprint_preview/",20)==0)
            return snprintf(out,size,"showcase/shared/%s",relative);
#endif
        return snprintf(out,size,"%.*s/shared/%s",static_cast<int>(strcspn(folder,"/")),folder,relative);
    }
}

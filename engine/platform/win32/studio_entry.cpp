#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int studioMain(int argc,char** argv);

// The GUI subsystem avoids creating even a transient console/taskbar button.
// Explicit --cmd attaches to the caller or creates a diagnostic console; keep
// inherited pipe/file redirection intact (including the Redux launcher log).
int WINAPI WinMain(HINSTANCE,HINSTANCE,LPSTR,int)
{
    bool console=false;
    for(int i=1;i<__argc;++i)if(strcmp(__argv[i],"--cmd")==0){console=true;break;}
    if(console)
    {
        if(!GetConsoleWindow()&&!AttachConsole(ATTACH_PARENT_PROCESS))AllocConsole();
        const auto reopen=[](FILE* stream,DWORD handle)
        {
            const DWORD type=GetFileType(GetStdHandle(handle));
            if(type==FILE_TYPE_PIPE||type==FILE_TYPE_DISK)return;
#if defined(_MSC_VER)
            FILE* opened=nullptr;freopen_s(&opened,"CONOUT$","w",stream);
#else
            (void)freopen("CONOUT$","w",stream);
#endif
        };
        reopen(stdout,STD_OUTPUT_HANDLE);reopen(stderr,STD_ERROR_HANDLE);
    }
    return studioMain(__argc,__argv);
}

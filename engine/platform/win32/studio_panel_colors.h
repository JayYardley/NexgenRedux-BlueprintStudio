#pragma once
#include "platform/platform.h"
#include <windows.h>

namespace nx
{
    inline COLORREF studioNativeColor(u32 rgb)
    {return RGB((rgb>>16)&255u,(rgb>>8)&255u,rgb&255u);}

    inline void studioNativeCaption(HWND window,const StudioPanelPalette& palette)
    {
        using DwmAttribute=HRESULT(WINAPI*)(HWND,DWORD,LPCVOID,DWORD);
        if(HMODULE dwm=LoadLibraryW(L"dwmapi.dll"))
        {
            if(auto attribute=reinterpret_cast<DwmAttribute>(reinterpret_cast<void*>(GetProcAddress(dwm,"DwmSetWindowAttribute"))))
            {
                const BOOL dark=palette.dark?TRUE:FALSE;const DWORD corner=3;
                const COLORREF caption=studioNativeColor(palette.background),foreground=studioNativeColor(palette.text),border=studioNativeColor(palette.border);
                if(FAILED(attribute(window,20,&dark,sizeof(dark))))attribute(window,19,&dark,sizeof(dark));
                attribute(window,33,&corner,sizeof(corner));attribute(window,35,&caption,sizeof(caption));
                attribute(window,36,&foreground,sizeof(foreground));attribute(window,34,&border,sizeof(border));
            }
            FreeLibrary(dwm);
        }
    }
}

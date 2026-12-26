#pragma once

// Which pictures an original Xbox may be asked for. Plain logic, so it is tested on a computer.
//
// Sources: the console's mode table as documented by nxdk (lib/hal/video.c) - HD and 480p need the HD
// AV pack, the dashboard's matching switch and an NTSC console - and xboxdevwiki "Video Encoder". The
// three encoders (Conexant 1.0-1.3, Focus 1.4-1.5, Xcalibur 1.6) are all driven by the kernel; the
// wiki lists no per-encoder resolution limits, so there are none here.
namespace nx::gpu
{
    struct XboxVideoState
    {
        bool hdPack = false;    // component (HD) AV pack
        bool vgaPack = false;   // VGA box: only 640x480 is offered
        bool pal = false;       // a PAL console
        bool pal60 = false;     // with 60 Hz allowed
        bool allow480p = false, allow720p = false, allow1080i = false;
    };

    inline bool xboxModeAllowed(const XboxVideoState& s, unsigned width, unsigned height, bool progressive)
    {
        const bool pal50 = s.pal && !s.pal60;
        const bool hd = s.hdPack && !s.pal;
        if (width == 640 && height == 480) return !pal50 && (!progressive || (hd && s.allow480p));
        if (s.vgaPack) return false;
        if (width == 720 && height == 480) return !pal50 && (!progressive || (hd && s.allow480p));
        if ((width == 640 || width == 720) && height == 576) return pal50 && !progressive;
        if (width == 1280 && height == 720) return hd && s.allow720p;
        if (width == 1920 && height == 1080) return hd && s.allow1080i && !progressive;
        return false;
    }

    // The size the 3D world may be drawn at before it is stretched to the screen. 0 by 0 is off.
    inline bool xboxRenderSizeAllowed(unsigned width, unsigned height)
    {
        return (!width && !height) || (width >= 320 && width <= 1920 && height >= 240 && height <= 1080);
    }

    // 0 off, 1 2x, 2 Quincunx, 3 4x. At HD only off and 2x, to leave memory for the game.
    inline bool xboxSmoothingAllowed(unsigned height, unsigned smoothing)
    {
        return smoothing <= (height >= 720 ? 1u : 3u);
    }
}

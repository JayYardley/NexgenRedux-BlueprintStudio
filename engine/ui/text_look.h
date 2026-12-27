#pragma once

#include "canvas/canvas.h"

#include <cstring>

namespace nx
{
    // How one widget's text differs from its style: its own font, weight and quality, and what is drawn behind it.
    // Only widgets that set one of these have it.
    struct UiTextLook
    {
        char font[96] = {};        // blank: the style's
        u32 size = 0;              // 0: the style's
        bool bold = false, italic = false, underline = false;
        bool crisp = false;        // hard edges, for pixel fonts
        u32 render = 0;            // glyphs made this many pixels high whatever the size drawn; 0: to match
        u32 samples = 0;           // supersampling, 1 to 4; 0: the engine's setting
        Color shadow{ 0, 0, 0, 0 };    // its alpha is how strong it is
        float shadowX = 2, shadowY = 2;
        Color outline{ 0, 0, 0, 1 };
        float outlineWidth = 0;
        Asset* face = nullptr;     // held; made from the above

        bool setQuality(const char* name)
        {
            if (strcmp(name, "normal") == 0) crisp = false;
            else if (strcmp(name, "crisp") == 0) crisp = true;
            else return false;
            return true;
        }
        bool ownFace() const { return font[0] || size || bold || italic || crisp || render || samples; }
    };
}

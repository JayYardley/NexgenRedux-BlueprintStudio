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
        char quality = 0;          // 0 normal, 's' smooth (made twice the size), 'c' crisp (hard edges)
        Color shadow{ 0, 0, 0, 0 };    // its alpha is how strong it is
        float shadowX = 2, shadowY = 2;
        Color outline{ 0, 0, 0, 1 };
        float outlineWidth = 0;
        Asset* face = nullptr;     // held; made from the above

        bool setQuality(const char* name)
        {
            if (strcmp(name, "normal") == 0) quality = 0;
            else if (strcmp(name, "smooth") == 0) quality = 's';
            else if (strcmp(name, "crisp") == 0) quality = 'c';
            else return false;
            return true;
        }
        bool ownFace() const { return font[0] || size || bold || italic || quality; }
    };
}

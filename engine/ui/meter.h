#pragma once

#include "base/math.h"
#include "canvas/canvas.h"

#include <cstring>

namespace nx
{
    struct Asset;

    // A progress widget drawn from pictures: a back, a fill that shows as much of itself as there is, a shine that
    // drifts over the filled part, and a frame on top. Any of them may be left out.
    struct UiMeter
    {
        enum class Fill : u8 { Right, Left, Up, Down, Center, Radial, RadialBack };

        Asset* back = nullptr;    // held, as are the others
        Asset* fill = nullptr;
        Asset* shine = nullptr;
        Asset* frame = nullptr;
        Asset* mask = nullptr;    // the shape everything inside is cut to; without one, the back's
        Fill mode = Fill::Right;
        gpu::Blend shineBlend = gpu::Blend::Additive;
        Color low{ 1, 1, 1, 1 };     // the fill's tint when nearly empty
        Color trail{ 1, 1, 1, 0.55f };  // what was just lost, draining after it
        bool hasLow = false, hasTrail = false;
        float lowAt = 0.3f;          // the part under which it turns to low
        float shineSpeed = 0.25f;    // widths a second
        int segments = 0;            // notches along a straight meter
        float ghost = -1;            // where the trail has got to

        bool setFill(const char* name)
        {
            static const char* const names[] = { "right", "left", "up", "down", "center", "radial", "radialBack" };
            for (int i = 0; i < 7; ++i)
                if (std::strcmp(name, names[i]) == 0) { mode = static_cast<Fill>(i); return true; }
            return false;
        }
        bool setShineBlend(const char* name)
        {
            static const struct { const char* name; gpu::Blend blend; } all[] = { { "add", gpu::Blend::Additive }, { "alpha", gpu::Blend::Alpha },
                { "multiply", gpu::Blend::Multiply }, { "screen", gpu::Blend::Screen }, { "lighten", gpu::Blend::Lighten }, { "darken", gpu::Blend::Darken } };
            for (const auto& b : all)
                if (std::strcmp(name, b.name) == 0) { shineBlend = b.blend; return true; }
            return false;
        }
    };
}

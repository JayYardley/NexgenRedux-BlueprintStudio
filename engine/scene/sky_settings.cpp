// What a sky is set to: its fields, presets, the written form, the turn of the day and the light it gives.
// Nothing here draws.
#include "scene/sky.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace nx
{
    namespace
    {
        using S = SkySettings;
        constexpr SkyField number(const char* key, const char* label, const char* group, float S::* at, float low, float high) { return { key, label, group, at, nullptr, low, high }; }
        constexpr SkyField colour(const char* key, const char* label, const char* group, gpu::Color S::* at) { return { key, label, group, nullptr, at, 0, 1 }; }
        const SkyField kFields[] = {
            colour("zenith", "Top colour", "Sky", &S::zenith), colour("horizon", "Horizon colour", "Sky", &S::horizon), colour("ground", "Ground colour", "Sky", &S::ground),
            number("horizonSharpness", "Horizon sharpness", "Sky", &S::horizonSharpness, 0.2f, 4), number("hazeAmount", "Haze", "Sky", &S::hazeAmount, 0, 1), colour("haze", "Haze colour", "Sky", &S::haze),
            number("exposure", "Brightness", "Sky", &S::exposure, 0.1f, 2),
            number("sunElevation", "Sun height", "Sun", &S::sunElevation, -30, 90), number("sunAzimuth", "Sun direction", "Sun", &S::sunAzimuth, 0, 360), colour("sunColor", "Sun colour", "Sun", &S::sunColor),
            number("sunSize", "Sun size", "Sun", &S::sunSize, 0, 15), number("sunGlow", "Sun glow", "Sun", &S::sunGlow, 0, 1), number("sunLight", "Sunlight strength", "Sun", &S::sunLight, 0, 3),
            number("moon", "Moon", "Night", &S::moon, 0, 1), number("moonSize", "Moon size", "Night", &S::moonSize, 0.2f, 15), number("stars", "Stars", "Night", &S::stars, 0, 1), number("twinkle", "Twinkle", "Night", &S::twinkle, 0, 1),
            number("cloudCover", "Cover", "Clouds", &S::cloudCover, 0, 1), number("cloudDensity", "Thickness", "Clouds", &S::cloudDensity, 0.05f, 1), number("cloudSoftness", "Softness", "Clouds", &S::cloudSoftness, 0, 1),
            number("cloudScale", "Size", "Clouds", &S::cloudScale, 0.2f, 4), number("cloudHeight", "Height", "Clouds", &S::cloudHeight, 0.05f, 1), number("cloudOpacity", "Opacity", "Clouds", &S::cloudOpacity, 0, 1),
            number("cloudLayers", "Layers", "Clouds", &S::cloudLayers, 1, 2), number("cloudSeed", "Shape number", "Clouds", &S::cloudSeed, 0, 999), colour("cloudColor", "Lit colour", "Clouds", &S::cloudColor), colour("cloudShadow", "Shade colour", "Clouds", &S::cloudShadow),
            number("windDirection", "Wind direction", "Clouds", &S::windDirection, 0, 360), number("windSpeed", "Wind speed", "Clouds", &S::windSpeed, 0, 20),
            number("panoramaOpacity", "Opacity", "Panorama", &S::panoramaOpacity, 0, 1), number("panoramaBrightness", "Brightness", "Panorama", &S::panoramaBrightness, 0, 2), colour("panoramaTint", "Tint", "Panorama", &S::panoramaTint),
            number("panoramaPitch", "Tilt up/down", "Panorama", &S::panoramaPitch, -60, 60), number("panX", "Pan across", "Panorama", &S::panX, -1, 1), number("panY", "Pan up", "Panorama", &S::panY, -1, 1),
            number("rotation", "Rotation", "Motion", &S::rotation, 0, 360), number("rotationSpeed", "Turning speed", "Motion", &S::rotationSpeed, -30, 30),
            number("dayMinutes", "Day length (minutes, 0 off)", "Motion", &S::dayMinutes, 0, 240), number("timeOfDay", "Time of day", "Motion", &S::timeOfDay, 0, 24),
            number("lightWorld", "Light the world (0/1)", "World", &S::lightWorld, 0, 1), number("ambient", "Fill light", "World", &S::ambient, 0, 3), number("fogDistance", "Fog distance (0 off)", "World", &S::fogDistance, 0, 2000),
        };
        const char* const kPresets[] = { "sunny", "noon", "dawn", "dusk", "night", "overcast", "storm", "foggy" };

        gpu::Color rgb(unsigned hex) { return { ((hex >> 16) & 255) / 255.0f, ((hex >> 8) & 255) / 255.0f, (hex & 255) / 255.0f, 1 }; }
        float mix(float a, float b, float t) { return a + (b - a) * t; }
        gpu::Color mix(const gpu::Color& a, const gpu::Color& b, float t) { return { mix(a.r, b.r, t), mix(a.g, b.g, t), mix(a.b, b.b, t), mix(a.a, b.a, t) }; }
        float ramp(float from, float to, float x) { const float t = fminf(fmaxf((x - from) / (to - from), 0), 1); return t * t * (3 - 2 * t); }
        Vec3 toward(float elevation, float azimuth)
        {
            const float e = elevation * 0.0174532925f, a = azimuth * 0.0174532925f;
            return { cosf(e) * sinf(a), sinf(e), cosf(e) * cosf(a) };
        }
    }

    const SkyField* skyFields(u32& count) { count = static_cast<u32>(sizeof(kFields) / sizeof(kFields[0])); return kFields; }
    const SkyField* skyField(const char* key)
    {
        for (const SkyField& f : kFields) if (strcmp(f.key, key) == 0) return &f;
        return nullptr;
    }
    const char* const* skyPresetNames(u32& count) { count = static_cast<u32>(sizeof(kPresets) / sizeof(kPresets[0])); return kPresets; }

    bool skyPreset(SkySettings& s, const char* name)
    {
        S p;
        const auto colours = [&](unsigned zenith, unsigned horizon, unsigned ground, unsigned haze, unsigned sun, unsigned cloud, unsigned shade)
        {
            p.zenith = rgb(zenith); p.horizon = rgb(horizon); p.ground = rgb(ground); p.haze = rgb(haze);
            p.sunColor = rgb(sun); p.cloudColor = rgb(cloud); p.cloudShadow = rgb(shade);
        };
        if (strcmp(name, "sunny") == 0)
        {
            colours(0x2a66c8, 0xaed3f2, 0x6b6a62, 0xdbe6ee, 0xfff2da, 0xffffff, 0x8899bb);
            p.sunElevation = 48; p.cloudCover = 0.32f;
        }
        else if (strcmp(name, "noon") == 0)
        {
            colours(0x1757b8, 0x9fcaf0, 0x75736a, 0xd5e4f0, 0xfffbef, 0xffffff, 0x93a5c4);
            p.sunElevation = 80; p.cloudCover = 0.18f; p.sunLight = 1.2f; p.hazeAmount = 0.15f;
        }
        else if (strcmp(name, "dawn") == 0)
        {
            colours(0x3a5288, 0xf5b58c, 0x3c3438, 0xf8cdb0, 0xffc48a, 0xffd2bc, 0x6b5f86);
            p.sunElevation = 7; p.sunAzimuth = 100; p.sunGlow = 0.85f; p.sunSize = 2.8f; p.hazeAmount = 0.45f; p.sunLight = 0.8f; p.stars = 0.12f; p.cloudCover = 0.4f;
        }
        else if (strcmp(name, "dusk") == 0)
        {
            colours(0x26295e, 0xee7b4c, 0x2a2028, 0xc96a63, 0xff9a52, 0xffa878, 0x4a3560);
            p.ambient = 1.3f; p.sunElevation = 4; p.sunAzimuth = 255; p.sunGlow = 1; p.sunSize = 3.2f; p.hazeAmount = 0.4f; p.sunLight = 0.75f; p.stars = 0.2f; p.cloudCover = 0.45f;
        }
        else if (strcmp(name, "night") == 0)
        {
            colours(0x050a1c, 0x1b2a4a, 0x08090d, 0x223256, 0x9db4e8, 0x39476a, 0x10162a);
            p.sunElevation = -20; p.stars = 1; p.moon = 1; p.sunGlow = 0; p.hazeAmount = 0.2f; p.cloudCover = 0.25f; p.sunLight = 0.6f; p.ambient = 0.8f;
        }
        else if (strcmp(name, "overcast") == 0)
        {
            colours(0x8c959f, 0xb9c0c6, 0x55554f, 0xc4c9cd, 0xdde1e6, 0xd8dce1, 0x747d8a);
            p.sunElevation = 40; p.sunSize = 0; p.sunGlow = 0.1f; p.sunLight = 0.35f; p.cloudCover = 0.95f; p.cloudSoftness = 0.8f; p.cloudDensity = 0.55f; p.ambient = 1.35f; p.hazeAmount = 0.5f;
        }
        else if (strcmp(name, "storm") == 0)
        {
            colours(0x252b36, 0x59616c, 0x25241f, 0x555c66, 0xaab4c4, 0x7c8490, 0x1c212b);
            p.sunElevation = 30; p.sunSize = 0; p.sunGlow = 0; p.sunLight = 0.25f; p.cloudCover = 0.92f; p.cloudDensity = 1; p.cloudSoftness = 0.35f; p.windSpeed = 6; p.hazeAmount = 0.6f;
        }
        else if (strcmp(name, "foggy") == 0)
        {
            colours(0xaab4bc, 0xc6ccd0, 0x8a8d8c, 0xc9ced2, 0xf1ead8, 0xe8ebee, 0xa4adb6);
            p.sunElevation = 25; p.sunSize = 3; p.sunGlow = 0.3f; p.sunLight = 0.4f; p.hazeAmount = 0.95f; p.cloudCover = 0.55f; p.cloudSoftness = 1; p.ambient = 1.25f; p.fogDistance = 80;
        }
        else return false;
        // A picture of the project's own stays through a change of preset.
        p.panorama = s.panorama;
        s = p;
        return true;
    }

    bool skySet(SkySettings& s, const std::string& key, const std::string& value)
    {
        if (key == "preset") return skyPreset(s, value.c_str());
        if (key == "panorama")
        {
            if (value.size() > 160 || value.find_first_of(";\"\\\r\n") != std::string::npos) return false;
            s.panorama = value;
            return true;
        }
        const SkyField* f = skyField(key.c_str());
        if (!f || value.empty()) return false;
        char* end = nullptr;
        if (f->color)
        {
            if (value[0] != '#' || (value.size() != 7 && value.size() != 9)) return false;
            unsigned long n = strtoul(value.c_str() + 1, &end, 16);
            if (*end) return false;
            float alpha = 1;
            if (value.size() == 9) { alpha = (n & 255) / 255.0f; n >>= 8; }
            s.*f->color = rgb(static_cast<unsigned>(n));
            (s.*f->color).a = alpha;
            return true;
        }
        const float n = strtof(value.c_str(), &end);
        if (end == value.c_str() || *end || !(n == n) || n < -1e6f || n > 1e6f) return false;
        s.*f->number = n < f->low ? f->low : n > f->high ? f->high : n;
        return true;
    }

    bool skyParse(SkySettings& s, const std::string& setup, std::string* wrong)
    {
        for (size_t at = 0; at < setup.size();)
        {
            size_t end = setup.find(';', at);
            end = end == std::string::npos ? setup.size() : end;
            const std::string part = setup.substr(at, end - at);
            at = end + 1;
            if (part.empty()) continue;
            const size_t eq = part.find('=');
            if (eq == std::string::npos || !skySet(s, part.substr(0, eq), part.substr(eq + 1)))
            {
                if (wrong) *wrong = part;
                return false;
            }
        }
        return true;
    }

    std::string skyText(const SkySettings& s, const std::string& preset)
    {
        S base;
        skyPreset(base, preset.c_str());
        std::string out = "preset=" + preset;
        char text[64];
        const auto byte = [](float v) { return static_cast<unsigned>(fminf(fmaxf(v, 0), 1) * 255 + 0.5f); };
        for (const SkyField& f : kFields)
        {
            if (f.color)
            {
                const gpu::Color a = s.*f.color, b = base.*f.color;
                if (byte(a.r) == byte(b.r) && byte(a.g) == byte(b.g) && byte(a.b) == byte(b.b)) continue;
                snprintf(text, sizeof(text), ";%s=#%02x%02x%02x", f.key, byte(a.r), byte(a.g), byte(a.b));
            }
            else
            {
                if (fabsf(s.*f.number - base.*f.number) < 1e-5f) continue;
                snprintf(text, sizeof(text), ";%s=%g", f.key, static_cast<double>(s.*f.number));
            }
            out += text;
        }
        if (!s.panorama.empty()) out += ";panorama=" + s.panorama;
        return out;
    }

    SkySettings skyAtTime(const SkySettings& settings, float hours)
    {
        S s = settings;
        hours = fmodf(hours, 24);
        if (hours < 0) hours += 24;
        const struct { float hour; const char* preset; } keys[] = { { 0, "night" }, { 4.5f, "night" }, { 6.5f, "dawn" }, { 9, "sunny" }, { 12, "noon" }, { 16, "sunny" }, { 18.5f, "dusk" }, { 20.5f, "night" }, { 24, "night" } };
        u32 i = 0;
        while (i + 2 < sizeof(keys) / sizeof(keys[0]) && hours >= keys[i + 1].hour) i++;
        S a, b;
        skyPreset(a, keys[i].preset);
        skyPreset(b, keys[i + 1].preset);
        const float t = (hours - keys[i].hour) / (keys[i + 1].hour - keys[i].hour);
        // The day brings the colours and the lights; the weather (cover, wind, haze and so on) stays as set.
        gpu::Color S::* const colours[] = { &S::zenith, &S::horizon, &S::ground, &S::haze, &S::sunColor, &S::cloudColor, &S::cloudShadow };
        for (const auto c : colours) s.*c = mix(a.*c, b.*c, t);
        float S::* const numbers[] = { &S::sunGlow, &S::sunLight, &S::stars, &S::moon };
        for (const auto n : numbers) s.*n = mix(a.*n, b.*n, t);
        s.sunElevation = sinf((hours - 6) / 24 * 6.2831853f) * 70;
        s.sunAzimuth = fmodf(hours / 24 * 360, 360);
        s.timeOfDay = hours;
        return s;
    }

    SkyLight skyLight(const SkySettings& s)
    {
        SkyLight l;
        const float day = ramp(-6, 8, s.sunElevation);
        const float shaded = 1 - 0.55f * ramp(0.55f, 1, s.cloudCover) * s.cloudOpacity;
        const float strength = s.sunLight * day * shaded, moonlight = (1 - day) * s.moon * s.sunLight * shaded;
        l.direction = day > 0.05f ? toward(s.sunElevation < 3 ? 3 : s.sunElevation, s.sunAzimuth) : toward(38, s.sunAzimuth + 160);
        l.sun = { s.sunColor.r * strength + 0.28f * moonlight, s.sunColor.g * strength + 0.34f * moonlight, s.sunColor.b * strength + 0.52f * moonlight, 1 };
        const gpu::Color open = mix(s.zenith, s.horizon, 0.5f);
        const float fill = s.ambient * s.exposure;
        l.above = { open.r * 0.7f * fill + 0.03f, open.g * 0.7f * fill + 0.03f, open.b * 0.7f * fill + 0.035f, 1 };
        l.below = { s.ground.r * 0.55f * fill + 0.02f, s.ground.g * 0.55f * fill + 0.02f, s.ground.b * 0.55f * fill + 0.02f, 1 };
        return l;
    }

    gpu::Color skyColorToward(const SkySettings& s, const Vec3& way)
    {
        const float up = way.y;
        gpu::Color c;
        if (up >= 0)
        {
            const float t = 1 - expf(-3.5f * s.horizonSharpness * powf(up, 1.25f));
            c = mix(s.horizon, s.zenith, t);
        }
        else
        {
            c = mix(s.horizon, s.ground, ramp(0, 0.12f, -up));
        }
        c = mix(c, s.haze, s.hazeAmount * expf(-fabsf(up) * 7));
        // Light gathered round the sun, fading as it sets.
        const float set = ramp(-10, 2, s.sunElevation);
        if (s.sunGlow > 0 && set > 0)
        {
            const float near = fmaxf(0, way.dot(toward(s.sunElevation, s.sunAzimuth)));
            const float glow = (powf(near, 6) * 0.22f + powf(near, 48) * 0.45f) * s.sunGlow * set;
            c.r += s.sunColor.r * glow;
            c.g += s.sunColor.g * glow;
            c.b += s.sunColor.b * glow;
        }
        return { fminf(c.r * s.exposure, 1), fminf(c.g * s.exposure, 1), fminf(c.b * s.exposure, 1), 1 };
    }
}

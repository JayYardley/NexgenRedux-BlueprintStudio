#pragma once

#include "assets/assets.h"
#include "base/grow_array.h"
#include "gpu/gpu.h"
#include "gpu/common.h"
#include "base/math.h"

#include <string>

namespace nx
{
    // A sky made of settings: a gradient with sun, moon and stars, a picture all round (equirectangular), and clouds
    // lit through their depth. Nothing here needs a shader, so it draws the same on every machine, the original Xbox
    // included: the clouds are marched once into a picture that tiles, on the processor.
    struct SkySettings
    {
        // Gradient.
        gpu::Color zenith{ 0.16f, 0.38f, 0.78f, 1 }, horizon{ 0.68f, 0.82f, 0.95f, 1 }, ground{ 0.28f, 0.27f, 0.26f, 1 }, haze{ 0.85f, 0.88f, 0.92f, 1 };
        float horizonSharpness = 1, hazeAmount = 0.25f, exposure = 1;
        // Sun, moon, stars.
        float sunElevation = 45, sunAzimuth = 135, sunSize = 2.2f, sunGlow = 0.6f, sunLight = 1;
        gpu::Color sunColor{ 1, 0.95f, 0.86f, 1 };
        float moon = 0, moonSize = 2.4f, stars = 0, twinkle = 0.5f;
        // Clouds.
        float cloudCover = 0.35f, cloudDensity = 0.6f, cloudSoftness = 0.5f, cloudScale = 1, cloudHeight = 0.3f;
        float cloudLayers = 2, cloudOpacity = 1, cloudSeed = 7, windDirection = 90, windSpeed = 1;
        gpu::Color cloudColor{ 1, 0.98f, 0.96f, 1 }, cloudShadow{ 0.52f, 0.60f, 0.74f, 1 };
        // Picture all round.
        float panoramaOpacity = 1, panoramaBrightness = 1, panoramaPitch = 0, panX = 0, panY = 0;
        gpu::Color panoramaTint{ 1, 1, 1, 1 };
        std::string panorama;   // a texture's name, such as asset:picture/space.png
        // Turning and time.
        float rotation = 0, rotationSpeed = 0, dayMinutes = 0, timeOfDay = 12;
        // What it does to the world.
        float lightWorld = 1, ambient = 1, fogDistance = 0;
    };

    // One thing that can be set, for scripts, saved setups and editors.
    struct SkyField
    {
        const char* key;
        const char* label;
        const char* group;
        float SkySettings::* number;        // or
        gpu::Color SkySettings::* color;
        float low, high;
    };
    const SkyField* skyFields(u32& count);
    const SkyField* skyField(const char* key);

    const char* const* skyPresetNames(u32& count);
    bool skyPreset(SkySettings& settings, const char* name);
    // A setup is "preset=dusk;cloudCover=0.6;zenith=#102040;panorama=asset:picture/a.png", applied left to right
    // over what is there. False at the first part it doesn't know, with that part in wrong.
    bool skySet(SkySettings& settings, const std::string& key, const std::string& value);
    bool skyParse(SkySettings& settings, const std::string& setup, std::string* wrong = nullptr);
    // As a setup: the preset, and whatever differs from it.
    std::string skyText(const SkySettings& settings, const std::string& preset);
    // The settings as they are at its time of day, when dayMinutes turns the day.
    SkySettings skyAtTime(const SkySettings& settings, float hours);

    struct SkyLight
    {
        Vec3 direction{ 0, 1, 0 };
        gpu::Color sun{ 1, 1, 1, 1 }, above{ 0.5f, 0.6f, 0.7f, 1 }, below{ 0.2f, 0.2f, 0.2f, 1 };
    };
    SkyLight skyLight(const SkySettings& settings);
    // The colour of the plain sky (no clouds or picture) looking a way.
    gpu::Color skyColorToward(const SkySettings& settings, const Vec3& way);
    // Clouds as size by size pairs of light and cover, tiling both ways.
    void skyCloudShape(const SkySettings& settings, u32 size, u8* lightAndCover);

    class Sky : NonCopyable
    {
    public:
        bool on = false;
        SkySettings settings;

        void update(float dt) { m_time += dt; }
        // As it is now: the day's turn applied.
        SkySettings now() const;
        void setPicture(Assets& assets, Asset* picture);   // holds it; nullptr for none
        Asset* picture() const { return m_picture; }
        void draw(gpu::Device& device, const Vec3& eye, float farthest);
        // Gives back everything made, and turns the sky off.
        void clear(Assets& assets);

    private:
        void release();
        void drawDome(gpu::Device& device, const SkySettings& s, const Vec3& eye, float radius);
        void drawPicture(gpu::Device& device, const SkySettings& s, const Vec3& eye, float radius);
        void drawStars(gpu::Device& device, const SkySettings& s, const Vec3& eye, float radius);
        void drawDisc(gpu::Device& device, const Vec3& way, float size, const gpu::Color& color, bool moon, const Vec3& eye, float radius);
        void drawClouds(gpu::Device& device, const SkySettings& s, const Vec3& eye, float radius);

        float m_time = 0;
        Asset* m_picture = nullptr;
        gpu::Device* m_device = nullptr;
        gpu::Mesh m_dome, m_pictureMesh, m_stars, m_disc[2], m_clouds[2];
        gpu::Texture m_discPicture, m_moonPicture, m_cloudPicture;
        GrowArray<gpu::MeshVertex, MemTag::Script> m_vertices;
        GrowArray<u8, MemTag::Script> m_shape, m_pixels;
        u32 m_domeKey = 0, m_pictureKey = 0, m_shapeKey = 0, m_colorKey = 0;
    };
}

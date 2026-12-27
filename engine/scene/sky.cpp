#include "scene/sky.h"

#include <math.h>
#include <string.h>

namespace nx
{
    namespace
    {
        constexpr float kPi = 3.14159265f, kRadians = 0.0174532925f;
#if defined(_XBOX) && !defined(_XENON)
        constexpr u32 kCloudSize = 128;
#else
        constexpr u32 kCloudSize = 256;
#endif
        constexpr u32 kStars = 700;

        float ramp(float from, float to, float x) { const float t = fminf(fmaxf((x - from) / (to - from), 0), 1); return t * t * (3 - 2 * t); }
        u8 byte(float v) { return static_cast<u8>(fminf(fmaxf(v, 0), 1) * 255 + 0.5f); }
        u32 scramble(u32 x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
        float chance(u32 x) { return static_cast<float>(scramble(x) & 0xFFFFFF) / 16777215.0f; }

        // Smooth noise that repeats every period cells across and up, so a picture of it tiles.
        float noise(float x, float y, float z, int period, u32 seed)
        {
            const int ix = static_cast<int>(floorf(x)), iy = static_cast<int>(floorf(y)), iz = static_cast<int>(floorf(z));
            float fx = x - static_cast<float>(ix), fy = y - static_cast<float>(iy), fz = z - static_cast<float>(iz);
            fx = fx * fx * (3 - 2 * fx);
            fy = fy * fy * (3 - 2 * fy);
            fz = fz * fz * (3 - 2 * fz);
            const auto at = [&](int a, int b, int c)
            {
                const u32 wx = static_cast<u32>(((a % period) + period) % period), wy = static_cast<u32>(((b % period) + period) % period);
                return chance(wx * 73856093u ^ wy * 19349663u ^ static_cast<u32>(c) * 83492791u ^ seed);
            };
            const auto mix = [](float a, float b, float t) { return a + (b - a) * t; };
            return mix(mix(mix(at(ix, iy, iz), at(ix + 1, iy, iz), fx), mix(at(ix, iy + 1, iz), at(ix + 1, iy + 1, iz), fx), fy),
                       mix(mix(at(ix, iy, iz + 1), at(ix + 1, iy, iz + 1), fx), mix(at(ix, iy + 1, iz + 1), at(ix + 1, iy + 1, iz + 1), fx), fy), fz);
        }

        Vec3 way(float across, float down)   // as skyPlace in the shaders, the other way round
        {
            const float a = across * 2 * kPi, p = down * kPi;
            return { -cosf(a) * sinf(p), cosf(p), -sinf(a) * sinf(p) };
        }

        // A grid of rows by columns, made the first time and moved after.
        void keep(gpu::Device& device, gpu::Mesh& mesh, const GrowArray<gpu::MeshVertex, MemTag::Script>& v, u32 rows, u32 columns)
        {
            if (mesh)
            {
                device.updateMesh(mesh, v.begin(), v.count());
                return;
            }
            GrowArray<u16, MemTag::Script> index;
            for (u32 r = 0; r < rows; r++)
            {
                for (u32 c = 0; c < columns; c++)
                {
                    const u16 a = static_cast<u16>(r * (columns + 1) + c), b = static_cast<u16>(a + columns + 1);
                    index.push(a); index.push(b); index.push(static_cast<u16>(a + 1));
                    index.push(static_cast<u16>(a + 1)); index.push(b); index.push(static_cast<u16>(b + 1));
                }
            }
            mesh = device.createMesh(v.begin(), v.count(), index.begin(), index.count(), true);
        }

        gpu::MeshVertex vertex(const Vec3& p, const gpu::Color& c, float u, float v)
        {
            return { p.x, p.y, p.z, 0, 1, 0, byte(c.r), byte(c.g), byte(c.b), byte(c.a), u, v };
        }

        void put(gpu::Device& device, gpu::Mesh mesh, gpu::Texture texture, const Vec3& eye, float radius, float turn, gpu::Blend blend)
        {
            if (!mesh) return;
            gpu::MeshDraw d;
            d.mesh = mesh;
            d.texture = texture;
            d.repeat = true;
            d.world = compose(eye, Quat(0, sinf(turn * 0.5f), 0, cosf(turn * 0.5f)), Vec3(1, 1, 1) * radius);
            d.cull = gpu::Cull::None;
            d.blend = blend;
            d.depthWrite = d.lit = d.fogged = false;
            device.drawMesh(d);
        }

        u32 key(const SkySettings& s, const char* const* groups, u32 count)
        {
            u32 fields = 0, hash = 2166136261u;
            const SkyField* f = skyFields(fields);
            for (u32 i = 0; i < fields; i++)
            {
                bool wanted = false;
                for (u32 g = 0; g < count; g++) wanted = wanted || strcmp(f[i].group, groups[g]) == 0;
                if (!wanted) continue;
                float v[3] = {};
                if (f[i].color) { const gpu::Color c = s.*f[i].color; v[0] = c.r; v[1] = c.g; v[2] = c.b; }
                else v[0] = s.*f[i].number;
                const u8* bytes = reinterpret_cast<const u8*>(v);
                for (size_t k = 0; k < sizeof(v); k++) hash = (hash ^ bytes[k]) * 16777619u;
            }
            return hash | 1;
        }
    }

    void skyCloudShape(const SkySettings& s, u32 size, u8* out)
    {
        const u32 seed = static_cast<u32>(s.cloudSeed) * 2654435761u;
        const float threshold = 0.73f - 0.27f * s.cloudCover - 0.1f * powf(s.cloudCover, 4), soft = 0.025f + 0.13f * s.cloudSoftness, thick = 3 + 13 * s.cloudDensity;
        constexpr u32 kSteps = 8;
        for (u32 y = 0; y < size; y++)
        {
            for (u32 x = 0; x < size; x++)
            {
                const float u = static_cast<float>(x) / static_cast<float>(size), v = static_cast<float>(y) / static_cast<float>(size);
                // The flat shape first: most of a column is empty or full by it, and it is the finest part.
                const auto field = [&](float au, float av, float z, int octaves)
                {
                    float sum = 0, weight = 0, amount = 0.55f;
                    for (int o = 0, period = 4; o < octaves; o++, period *= 2, amount *= 0.55f)
                    {
                        sum += amount * noise(au * static_cast<float>(period), av * static_cast<float>(period), z * static_cast<float>(period) * 0.4f, period, seed + static_cast<u32>(o) * 1013u);
                        weight += amount;
                    }
                    return sum / weight;
                };
                const float base = field(u, v, 0.5f, 5);
                float density[kSteps] = {};
                if (s.cloudCover > 0 && base > threshold - soft - 0.16f)
                {
                    for (u32 i = 0; i < kSteps; i++)
                    {
                        const float z = (static_cast<float>(i) + 0.5f) / kSteps;
                        // Flat bottomed and rounded on top.
                        const float shape = ramp(0, 0.2f, z) * (1 - ramp(0.45f, 1, z));
                        const float n = base * 0.65f + field(u, v, z * 2.3f, 4) * 0.35f + (shape - 0.75f) * 0.16f;
                        density[i] = ramp(threshold - soft, threshold + soft, n);
                    }
                }
                // A look to one side, for the side the light falls on.
                const float side = s.cloudCover > 0 ? ramp(threshold - soft, threshold + soft, field(u + 0.035f, v + 0.02f, 0.5f, 4)) : 0;
                float through = 1, light = 0, above = 0, lit[kSteps] = {};
                for (u32 i = kSteps; i-- > 0;)
                {
                    lit[i] = 0.12f + 0.88f * expf(-thick * 0.22f * above / kSteps * 3);
                    above += density[i];
                }
                for (u32 i = 0; i < kSteps; i++)
                {
                    const float taken = 1 - expf(-thick * density[i] / kSteps);
                    light += through * taken * lit[i];
                    through *= 1 - taken;
                }
                const float cover = 1 - through;
                float shade = cover > 0.001f ? light / cover : 1;
                shade *= 1 - 0.45f * fmaxf(0, side - density[kSteps / 2]);
                out[(static_cast<size_t>(y) * size + x) * 2] = byte(shade);
                out[(static_cast<size_t>(y) * size + x) * 2 + 1] = byte(cover);
            }
        }
    }

    SkySettings Sky::now() const
    {
        SkySettings s = settings;
        if (s.dayMinutes > 0) s = skyAtTime(s, settings.timeOfDay + m_time / (s.dayMinutes * 60) * 24);
        return s;
    }

    void Sky::setPicture(Assets& assets, Asset* picture)
    {
        if (picture) assets.addRef(picture);
        if (m_picture) assets.release(m_picture);
        m_picture = picture;
    }

    void Sky::release()
    {
        if (m_device)
        {
            for (gpu::Mesh* mesh : { &m_dome, &m_pictureMesh, &m_stars, &m_disc[0], &m_disc[1], &m_clouds[0], &m_clouds[1] })
            {
                if (*mesh) m_device->destroyMesh(*mesh);
                *mesh = {};
            }
            for (gpu::Texture* texture : { &m_discPicture, &m_moonPicture, &m_cloudPicture })
            {
                if (*texture) m_device->destroyTexture(*texture);
                *texture = {};
            }
        }
        m_device = nullptr;
        m_domeKey = m_pictureKey = m_shapeKey = m_colorKey = 0;
    }

    void Sky::clear(Assets& assets)
    {
        release();
        setPicture(assets, nullptr);
        settings = SkySettings();
        on = false;
        m_time = 0;
    }

    void Sky::draw(gpu::Device& device, const Vec3& eye, float farthest)
    {
        if (m_device != &device) release();
        m_device = &device;
        const SkySettings s = now();
        const float radius = farthest * 0.5f;
        drawDome(device, s, eye, radius);
        if (s.stars > 0.01f) drawStars(device, s, eye, radius);
        const auto at = [](float elevation, float azimuth) { return Vec3(cosf(elevation * kRadians) * sinf(azimuth * kRadians), sinf(elevation * kRadians), cosf(elevation * kRadians) * cosf(azimuth * kRadians)); };
        if (s.sunSize > 0 && s.sunElevation > -3) drawDisc(device, at(s.sunElevation, s.sunAzimuth), s.sunSize, s.sunColor, false, eye, radius);
        if (s.moon > 0.01f) drawDisc(device, at(38, s.sunAzimuth + 160), s.moonSize, { 0.9f, 0.93f, 1, s.moon }, true, eye, radius);
        drawPicture(device, s, eye, radius);
        if (s.cloudCover > 0 && s.cloudOpacity > 0) drawClouds(device, s, eye, radius);
    }

    void Sky::drawDome(gpu::Device& device, const SkySettings& s, const Vec3& eye, float radius)
    {
        constexpr u32 kRows = 48, kColumns = 48;
        const char* const groups[] = { "Sky", "Sun" };
        const u32 wanted = key(s, groups, 2);
        if (wanted != m_domeKey || !m_dome)
        {
            m_domeKey = wanted;
            m_vertices.clear();
            for (u32 r = 0; r <= kRows; r++)
            {
                // Rows gather at the horizon, where the colour changes fastest.
                const float t = static_cast<float>(r) / kRows * 2 - 1, up = t * fabsf(t);
                const float y = -up, flat = sqrtf(fmaxf(0, 1 - y * y));
                for (u32 c = 0; c <= kColumns; c++)
                {
                    const float a = static_cast<float>(c) / kColumns * 2 * kPi;
                    const Vec3 d(sinf(a) * flat, y, cosf(a) * flat);
                    m_vertices.push(vertex(d, skyColorToward(s, d), 0, 0));
                }
            }
            keep(device, m_dome, m_vertices, kRows, kColumns);
        }
        put(device, m_dome, {}, eye, radius, 0, gpu::Blend::None);
    }

    void Sky::drawPicture(gpu::Device& device, const SkySettings& s, const Vec3& eye, float radius)
    {
        if (!m_picture || !m_picture->ready || m_picture->failed || s.panoramaOpacity <= 0) return;
        constexpr u32 kRows = 32, kColumns = 48;
        const float turn = (s.rotation + s.rotationSpeed * m_time) * kRadians;
        const float shiftX = fmodf(s.panX * m_time * 0.05f, 1.0f), shiftY = fmodf(s.panY * m_time * 0.05f, 1.0f) + s.panoramaPitch / 180;
        const bool brighter = s.panoramaBrightness > 1.001f;
        const float base = brighter ? 1 : s.panoramaBrightness;
        const auto fill = [&](const gpu::Color& c)
        {
            m_vertices.clear();
            for (u32 r = 0; r <= kRows; r++)
            {
                const float down = static_cast<float>(r) / kRows;
                for (u32 col = 0; col <= kColumns; col++)
                {
                    const float across = static_cast<float>(col) / kColumns;
                    // Not past the top or bottom row of the picture, which would show the other end of it.
                    const float v = s.panY != 0 ? down + shiftY : fminf(fmaxf(down + shiftY, 0.002f), 0.998f);
                    m_vertices.push(vertex(way(across, down), c, across + shiftX, v));
                }
            }
            keep(device, m_pictureMesh, m_vertices, kRows, kColumns);
        };
        const gpu::Color tint = s.panoramaTint;
        fill({ tint.r * base, tint.g * base, tint.b * base, s.panoramaOpacity });
        put(device, m_pictureMesh, m_picture->texture, eye, radius, turn, gpu::Blend::Alpha);
        if (brighter)
        {
            // Added again for what is over 1. The mesh can change only once a frame, so it is tinted as it is drawn.
            gpu::MeshDraw d;
            d.mesh = m_pictureMesh;
            d.texture = m_picture->texture;
            d.repeat = true;
            d.world = compose(eye, Quat(0, sinf(turn * 0.5f), 0, cosf(turn * 0.5f)), Vec3(1, 1, 1) * radius);
            d.cull = gpu::Cull::None;
            d.blend = gpu::Blend::Additive;
            d.color = { 1, 1, 1, s.panoramaBrightness - 1 };
            d.depthWrite = d.lit = d.fogged = false;
            device.drawMesh(d);
        }
    }

    void Sky::drawStars(gpu::Device& device, const SkySettings& s, const Vec3& eye, float radius)
    {
        m_vertices.clear();
        for (u32 i = 0; i < kStars; i++)
        {
            const float y = 0.03f + 0.96f * chance(i * 7 + 1), a = chance(i * 7 + 2) * 2 * kPi, flat = sqrtf(1 - y * y);
            const Vec3 d(sinf(a) * flat, y, cosf(a) * flat);
            const float big = chance(i * 7 + 3), size = 0.0011f + 0.0022f * big * big * big;
            const float blink = 1 - s.twinkle * 0.6f * (0.5f + 0.5f * sinf(m_time * (1.5f + 4 * chance(i * 7 + 4)) + chance(i * 7 + 5) * 6.3f));
            const float bright = s.stars * blink * (0.35f + 0.65f * chance(i * 7 + 6)) * ramp(0.02f, 0.2f, y);
            const Vec3 right = Vec3(d.z, 0, -d.x).normalized() * size, up = d.cross(right).normalized() * size;
            const gpu::Color c{ 0.85f + 0.15f * big, 0.9f, 1, bright };
            for (const Vec3& corner : { d - right - up, d + right - up, d + right + up, d - right + up }) m_vertices.push(vertex(corner, c, 0, 0));
        }
        if (!m_stars)
        {
            GrowArray<u16, MemTag::Script> index;
            for (u32 i = 0; i < kStars; i++)
            {
                const u16 a = static_cast<u16>(i * 4);
                for (const u32 k : { 0u, 1u, 2u, 0u, 2u, 3u }) index.push(static_cast<u16>(a + k));
            }
            m_stars = device.createMesh(m_vertices.begin(), m_vertices.count(), index.begin(), index.count(), true);
        }
        else device.updateMesh(m_stars, m_vertices.begin(), m_vertices.count());
        put(device, m_stars, {}, eye, radius, (s.rotation + s.rotationSpeed * m_time) * kRadians, gpu::Blend::Additive);
    }

    void Sky::drawDisc(gpu::Device& device, const Vec3& toward, float size, const gpu::Color& color, bool moon, const Vec3& eye, float radius)
    {
        gpu::Texture& texture = moon ? m_moonPicture : m_discPicture;
        if (!texture)
        {
            constexpr u32 kSide = 64;
            m_pixels.clear();
            for (u32 y = 0; y < kSide; y++)
            {
                for (u32 x = 0; x < kSide; x++)
                {
                    const float dx = (static_cast<float>(x) + 0.5f) / kSide * 2 - 1, dy = (static_cast<float>(y) + 0.5f) / kSide * 2 - 1;
                    const float from = sqrtf(dx * dx + dy * dy);
                    float shade = 1;
                    if (moon) shade = 0.72f + 0.28f * ramp(0.3f, 0.75f, noise(dx * 2.6f + 4, dy * 2.6f + 4, 0.5f, 64, 99));
                    m_pixels.push(byte(shade)); m_pixels.push(byte(shade)); m_pixels.push(byte(shade));
                    // The sun: a hot middle in a soft glow. The moon: a plain round edge.
                    const float alpha = moon ? 1 - ramp(0.9f, 1, from) : fminf(1 - ramp(0.36f, 0.46f, from) + 0.55f * powf(fmaxf(0, 1 - from), 2), 1);
                    m_pixels.push(byte(alpha));
                }
            }
            texture = device.createTexture(gpu::rgbaTexture(m_pixels.begin(), kSide, kSide));
        }
        const float half = tanf(size * kRadians) * (moon ? 1.0f : 2.4f);
        Vec3 right = Vec3(toward.z, 0, -toward.x);
        right = (right.dot(right) < 1e-6f ? Vec3(1, 0, 0) : right.normalized()) * half;
        const Vec3 up = toward.cross(right);
        m_vertices.clear();
        m_vertices.push(vertex(toward - right + up, color, 0, 0));
        m_vertices.push(vertex(toward + right + up, color, 1, 0));
        m_vertices.push(vertex(toward - right - up, color, 0, 1));
        m_vertices.push(vertex(toward + right - up, color, 1, 1));
        keep(device, m_disc[moon ? 1 : 0], m_vertices, 1, 1);
        put(device, m_disc[moon ? 1 : 0], texture, eye, radius, 0, gpu::Blend::Alpha);
    }

    void Sky::drawClouds(gpu::Device& device, const SkySettings& s, const Vec3& eye, float radius)
    {
        // Marched again only when their shape changes; coloured again when their colours do.
        const float shape[4] = { s.cloudCover, s.cloudDensity, s.cloudSoftness, s.cloudSeed };
        u32 shapeKey = 2166136261u;
        for (size_t i = 0; i < sizeof(shape); i++) shapeKey = (shapeKey ^ reinterpret_cast<const u8*>(shape)[i]) * 16777619u;
        shapeKey |= 1;
        const float colors[6] = { floorf(s.cloudColor.r * 128), floorf(s.cloudColor.g * 128), floorf(s.cloudColor.b * 128), floorf(s.cloudShadow.r * 128), floorf(s.cloudShadow.g * 128), floorf(s.cloudShadow.b * 128) };
        u32 colorKey = shapeKey;
        for (size_t i = 0; i < sizeof(colors); i++) colorKey = (colorKey ^ reinterpret_cast<const u8*>(colors)[i]) * 16777619u;
        colorKey |= 1;
        if (shapeKey != m_shapeKey)
        {
            if (!m_shape.reserve(kCloudSize * kCloudSize * 2)) return;
            m_shape.resize(kCloudSize * kCloudSize * 2);
            skyCloudShape(s, kCloudSize, m_shape.begin());
            m_shapeKey = shapeKey;
            m_colorKey = 0;
        }
        if (colorKey != m_colorKey || !m_cloudPicture)
        {
            if (!m_pixels.reserve(kCloudSize * kCloudSize * 4)) return;
            m_pixels.resize(kCloudSize * kCloudSize * 4);
            for (u32 i = 0; i < kCloudSize * kCloudSize; i++)
            {
                const float light = m_shape[i * 2] / 255.0f;
                u8* out = m_pixels.begin() + i * 4;
                out[0] = byte(s.cloudShadow.r + (s.cloudColor.r - s.cloudShadow.r) * light);
                out[1] = byte(s.cloudShadow.g + (s.cloudColor.g - s.cloudShadow.g) * light);
                out[2] = byte(s.cloudShadow.b + (s.cloudColor.b - s.cloudShadow.b) * light);
                out[3] = m_shape[i * 2 + 1];
            }
            if (m_cloudPicture) device.destroyTexture(m_cloudPicture);
            m_cloudPicture = device.createTexture(gpu::rgbaTexture(m_pixels.begin(), kCloudSize, kCloudSize));
            m_colorKey = colorKey;
        }
        constexpr u32 kRows = 28, kColumns = 48;
        const u32 layers = s.cloudLayers >= 1.5f ? 2u : 1u;
        const float wind = s.windDirection * kRadians;
        // The higher layer first: smaller, fainter and slower across the sky, which gives them depth.
        for (u32 n = layers; n-- > 0;)
        {
            const float higher = static_cast<float>(n);
            const float curve = 0.04f + s.cloudHeight * 0.45f * (1 + higher), scale = 0.22f / s.cloudScale * (1 + higher * 0.9f);
            const float travel = s.windSpeed * m_time * 0.004f * (1 + higher * 0.35f);
            const float shiftX = fmodf(sinf(wind) * travel, 1.0f) + higher * 0.37f, shiftY = fmodf(cosf(wind) * travel, 1.0f) + higher * 0.61f;
            const gpu::Color tint{ s.exposure > 1 ? 1 : s.exposure, s.exposure > 1 ? 1 : s.exposure, s.exposure > 1 ? 1 : s.exposure, s.cloudOpacity * (n ? 0.6f : 1.0f) };
            m_vertices.clear();
            for (u32 r = 0; r <= kRows; r++)
            {
                const float t = static_cast<float>(r) / kRows;
                const float y = 1 - t * t * 1.02f, flat = sqrtf(fmaxf(0, 1 - y * y));
                for (u32 c = 0; c <= kColumns; c++)
                {
                    const float a = static_cast<float>(c) / kColumns * 2 * kPi;
                    const Vec3 d(sinf(a) * flat, y, cosf(a) * flat);
                    const float out = scale / (fmaxf(y, 0) + curve);
                    gpu::Color colour = tint;
                    colour.a *= ramp(0.005f, 0.16f, y);
                    m_vertices.push(vertex(d, colour, d.x * out + shiftX, d.z * out + shiftY));
                }
            }
            keep(device, m_clouds[n], m_vertices, kRows, kColumns);
            put(device, m_clouds[n], m_cloudPicture, eye, radius, 0, gpu::Blend::Alpha);
        }
    }
}

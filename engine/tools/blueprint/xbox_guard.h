#pragma once
#include "native_compile.h"
#include "native_document.h"
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

// Guards for projects that target the original Xbox. Every rule comes from the
// engine's own documentation (docs/Guide.md) or is labelled as a budget. These
// are static checks: passing them does not prove a game runs well on a console.
namespace nx
{
    struct XboxFinding
    {
        enum Severity { Note, Warning, Problem };
        Severity severity = Note;
        std::string where, message;
        BlueprintLocation location{}; // the node to jump to, when there is one
        const char* severityName() const { return severity == Problem ? "PROBLEM" : severity == Warning ? "WARNING" : "NOTE"; }
        std::string text() const { return std::string("Xbox ") + severityName() + " | " + where + ": " + message; }
    };

    // What to say about one node. Returns false when there is nothing to say.
    inline bool xboxNodeAdvice(const std::string& kind, XboxFinding& out)
    {
        struct Rule { const char* prefix; XboxFinding::Severity severity; const char* message; };
        static const Rule rules[] = {
            {"api:Xbox360:", XboxFinding::Warning, "Xbox 360 only; does not work on the original Xbox."},
            {"api:XboxOne:", XboxFinding::Warning, "Xbox One only; does not work on the original Xbox."},
            {"api:Windows:", XboxFinding::Warning, "Windows only; does not work on the original Xbox."},
            {"api:Mac:", XboxFinding::Warning, "macOS only; does not work on the original Xbox."},
            {"api:Linux:", XboxFinding::Warning, "Linux only; does not work on the original Xbox."},
            {"api:Entity:tessellate:", XboxFinding::Warning, "No tessellation on the original Xbox; the model is drawn as it is."},
            {"api:Effect:", XboxFinding::Warning, "The original Xbox has no custom shader effects."},
            {"api:Entity:effect:", XboxFinding::Warning, "The original Xbox has no custom shader effects."},
            {"api:Canvas:effect:", XboxFinding::Warning, "The original Xbox has no custom shader effects."},
            {"api:Assets:Assets::effect:", XboxFinding::Warning, "The original Xbox has no custom shader effects."},
            {"effect:", XboxFinding::Warning, "The original Xbox has no custom shader effects."},
            {"api:Space:Space::set_rayTracing:", XboxFinding::Warning, "No ray tracing on the original Xbox."},
            {"api:Space:Space::set_rayOcclusion:", XboxFinding::Warning, "No ray traced occlusion on the original Xbox."},
            {"api:Xbox:Xbox::setSmoothing:", XboxFinding::Note, "Smoothing costs memory and fill rate, and turns screen effects off while it is on."},
            {"api:Xbox:Xbox::setRenderSize:", XboxFinding::Note, "A render size needs memory for a second picture (about 4.5 MB at 1024x576) and can't be used with smoothing."},
            {"api:Thread:", XboxFinding::Note, "The original Xbox has one processor; threads share its time."},
        };
        for (const auto& rule : rules)
            if (kind.rfind(rule.prefix, 0) == 0) { out.severity = rule.severity; out.message = rule.message; return true; }
        return false;
    }

    inline std::vector<XboxFinding> xboxCheckDocument(const BlueprintDocument& document)
    {
        std::vector<XboxFinding> found;
        const auto& target = document.target();
        if (!target.xbox()) return found;
        if (target.ram != 64)
            found.push_back({XboxFinding::Warning, "Project", "Target has " + std::to_string(target.ram) + " MiB. Retail consoles have 64 MiB."});
        if (target.highResolutionWarning())
            found.push_back({XboxFinding::Warning, "Project", "1080i is very costly on the original Xbox. Try 640 x 480 first."});
        std::vector<std::pair<std::string, unsigned>> lights;
        for (size_t g = 0; g < document.graphs.size(); ++g)
        {
            const auto& graph = document.graphs[g];
            for (size_t n = 0; n < graph.nodes.size(); ++n)
            {
                const auto& node = graph.nodes[n];
                XboxFinding finding;
                const auto* spec = blueprintSpec(node.kind);
                if (xboxNodeAdvice(node.kind, finding))
                {
                    finding.where = graph.owner + " / " + graph.name + " / " + (spec ? spec->title : node.kind);
                    finding.location = {g, n};
                    found.push_back(finding);
                }
                if (node.kind.rfind("api:Entity:light:", 0) == 0 || node.kind.rfind("api:Entity:spotlight:", 0) == 0 ||
                    node.kind.rfind("api:Entity:panelLight:", 0) == 0)
                {
                    auto it = std::find_if(lights.begin(), lights.end(), [&](const auto& l) { return l.first == graph.owner; });
                    if (it == lights.end()) lights.push_back({graph.owner, 1});
                    else ++it->second;
                }
            }
        }
        for (const auto& l : lights)
            if (l.second > 4)
                found.push_back({XboxFinding::Note, l.first, std::to_string(l.second) + " light nodes. Only the four strongest lights reach each thing on the original Xbox."});
        return found;
    }

    namespace xboxAsset
    {
        inline u32 be16(const u8* p) { return (u32(p[0]) << 8) | p[1]; }
        inline u32 le16(const u8* p) { return (u32(p[1]) << 8) | p[0]; }
        inline u32 be32(const u8* p) { return (be16(p) << 16) | be16(p + 2); }
        inline u32 le32(const u8* p) { return (le16(p + 2) << 16) | le16(p); }

        // Width and height from a picture's header; false if it can't be read.
        inline bool imageSize(const std::string& ext, const u8* d, size_t n, u32& w, u32& h)
        {
            w = h = 0;
            if (ext == "png" && n >= 24 && !std::memcmp(d, "\x89PNG", 4)) { w = be32(d + 16); h = be32(d + 20); }
            else if (ext == "gif" && n >= 10 && !std::memcmp(d, "GIF8", 4)) { w = le16(d + 6); h = le16(d + 8); }
            else if (ext == "bmp" && n >= 26 && d[0] == 'B' && d[1] == 'M')
            {
                w = le32(d + 18); h = le32(d + 22);
                if (h & 0x80000000u) h = 0u - h; // stored top down
            }
            else if (ext == "tga" && n >= 18) { w = le16(d + 12); h = le16(d + 14); }
            else if (ext == "dds" && n >= 128 && !std::memcmp(d, "DDS ", 4)) { h = le32(d + 12); w = le32(d + 16); }
            else if ((ext == "jpg" || ext == "jpeg") && n >= 4 && d[0] == 0xff && d[1] == 0xd8)
            {
                size_t p = 2;
                while (p + 9 <= n && d[p] == 0xff)
                {
                    const u8 marker = d[p + 1];
                    if (marker == 0xff) { ++p; continue; }
                    if (marker >= 0xc0 && marker <= 0xcf && marker != 0xc4 && marker != 0xc8 && marker != 0xcc)
                    { h = be16(d + p + 5); w = be16(d + p + 7); break; }
                    p += 2 + be16(d + p + 2);
                }
            }
            return w && h;
        }

        // Frame size from the first MPEG-1 sequence header.
        inline bool videoSize(const u8* d, size_t n, u32& w, u32& h)
        {
            for (size_t p = 0; p + 7 <= n && p < 1024 * 1024; ++p)
                if (!d[p] && !d[p + 1] && d[p + 2] == 1 && d[p + 3] == 0xb3)
                {
                    w = (u32(d[p + 4]) << 4) | (d[p + 5] >> 4);
                    h = (u32(d[p + 5] & 15) << 8) | d[p + 6];
                    return w && h;
                }
            return false;
        }
    }

    // Checks one project file, and adds what its picture would take in memory,
    // uncooked, to textureBytes.
    inline void xboxCheckAsset(const std::string& name, const u8* data, size_t size, std::vector<XboxFinding>& found, u64& textureBytes)
    {
        const auto dot = name.rfind('.');
        std::string ext = dot == std::string::npos ? "" : name.substr(dot + 1);
        for (char& c : ext) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
        const auto add = [&](XboxFinding::Severity severity, const std::string& message) { found.push_back({severity, name, message}); };
        u32 w = 0, h = 0;
        if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "gif" || ext == "bmp" || ext == "tga" || ext == "dds")
        {
            if (!xboxAsset::imageSize(ext, data, size, w, h)) { add(XboxFinding::Warning, "Could not read the picture's size."); return; }
            const std::string dims = std::to_string(w) + " x " + std::to_string(h);
            if (w > 2048 || h > 2048) add(XboxFinding::Problem, dims + " is over the engine's 2048 pixel limit.");
            else if (w > 1024 || h > 1024) add(XboxFinding::Note, dims + " is large for a 640 x 480 screen.");
            u64 bytes = u64(w) * h * 4;
            if (ext == "dds")
            {
                if ((w & (w - 1)) || (h & (h - 1))) add(XboxFinding::Problem, dims + " DDS must have power-of-two sides on the original Xbox.");
                const bool dxt1 = !std::memcmp(data + 84, "DXT1", 4), dxt5 = !std::memcmp(data + 84, "DXT5", 4);
                if (!dxt1 && !dxt5) add(XboxFinding::Problem, "DDS must be DXT1 or DXT5.");
                else bytes = u64(w) * h / (dxt1 ? 2 : 1);
            }
            textureBytes += std::min<u64>(bytes, 1ull << 32);
        }
        else if (ext == "mpg")
        {
            if (!xboxAsset::videoSize(data, size, w, h)) { add(XboxFinding::Warning, "Could not read the video's frame size. Films must be MPEG-1."); return; }
            const std::string dims = std::to_string(w) + " x " + std::to_string(h);
            if (w > 1024 || h > 1024) add(XboxFinding::Problem, dims + " is over the engine's 1024 pixel video limit.");
            else if (u64(w) * h > 640ull * 360) add(XboxFinding::Warning, dims + " video may stutter. Use 640 x 360 or smaller.");
        }
        else if (ext == "mp4" || ext == "mov" || ext == "webm" || ext == "avi" || ext == "mkv")
            add(XboxFinding::Problem, "The engine plays only MPEG-1 (.mpg) films.");
        else if (ext == "mp3" || ext == "flac")
            add(XboxFinding::Warning, "Cook this to WAV or Ogg Vorbis before shipping.");
    }

    // Half of retail memory. A budget to notice, not a hardware limit.
    inline void xboxCheckTextureBudget(u64 textureBytes, std::vector<XboxFinding>& found)
    {
        constexpr u64 budget = 32ull * 1024 * 1024;
        if (textureBytes > budget)
            found.push_back({XboxFinding::Warning, "All pictures", "About " + std::to_string(textureBytes / (1024 * 1024)) +
                " MiB if all are loaded at once, uncooked. That is over a 32 MiB budget on a 64 MiB console."});
    }

    inline std::string xboxSummary(const std::vector<XboxFinding>& found)
    {
        size_t count[3]{};
        for (const auto& f : found) ++count[f.severity];
        const auto plural = [](size_t n, const char* word) { return std::to_string(n) + " " + word + (n == 1 ? "" : "s"); };
        return "Xbox check: " + plural(count[2], "problem") + ", " + plural(count[1], "warning") + ", " + plural(count[0], "note");
    }
}

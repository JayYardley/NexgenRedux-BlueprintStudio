#include "tools/blueprint/font_import.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <vector>

int cookFont(int argc, char** argv);

namespace nx
{
    bool blueprintConvertFont(Platform& platform, const std::string& from, const std::string& to, std::string& error)
    {
        namespace fs = std::filesystem;
        FileData source;
        if (!platform.readFile(from.c_str(), source, MemTag::General) || !source.size || source.size > 32 * 1024 * 1024)
        {
            error = "Cannot read the font (32 MiB at most).";
            return false;
        }
        static std::atomic<unsigned> next{ 0 };
        std::error_code ec;
        const fs::path folder = fs::temp_directory_path(ec) /
            ("nx-font-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string(next++));
        if (ec || !fs::create_directory(folder, ec))
        {
            error = "Cannot make a temporary folder.";
            return false;
        }
        const fs::path input = folder / "font.in", output = folder / "font.sfn";
        { std::ofstream(input, std::ios::binary).write(reinterpret_cast<const char*>(source.data), static_cast<std::streamsize>(source.size)); }
        const auto utf8 = [](const fs::path& p) { const auto text = p.u8string(); return std::string(text.begin(), text.end()); };
        // Western European letters and the usual punctuation.
        std::vector<std::string> words = { "-q", "--codes", "0x20-0x7E,0xA0-0x17F,0x2010-0x2027,0x20AC,0x2122", utf8(input), utf8(output) };
        std::vector<char*> arguments;
        for (std::string& word : words) arguments.push_back(word.data());
        const bool made = cookFont(static_cast<int>(arguments.size()), arguments.data()) == 0;
        std::vector<char> bytes;
        if (made)
        {
            std::ifstream in(output, std::ios::binary);
            bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
        fs::remove_all(folder, ec);
        if (bytes.empty())
        {
            error = "That file isn't a font that can be converted.";
            return false;
        }
        if (!platform.writeFile(to.c_str(), bytes.data(), bytes.size()))
        {
            error = "Cannot write " + to;
            return false;
        }
        return true;
    }
}

#include "app/studio_launcher.h"
#include "platform/platform.h"
#include "base/log.h"
#include <filesystem>
#include <system_error>
#if defined(_WIN32)
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#else
#include <unistd.h>
#endif

namespace nx
{
    bool launchBlueprintStudio(Platform& platform, const std::vector<std::string>& args)
    {
        namespace fs = std::filesystem;
        fs::path executable;
#if defined(_WIN32)
        wchar_t path[32768] = {};
        const DWORD length = GetModuleFileNameW(nullptr, path, static_cast<DWORD>(sizeof(path)/sizeof(path[0])));
        if (!length || length >= static_cast<DWORD>(sizeof(path)/sizeof(path[0]))) return false;
        executable = fs::path(path).parent_path() / L"nexgen-blueprint-studio.exe";
#elif defined(__APPLE__)
        char path[4096] = {};
        uint32_t length = sizeof(path);
        if (_NSGetExecutablePath(path, &length) != 0) return false;
        executable = fs::path(path).parent_path() / "nexgen-blueprint-studio";
#else
        char path[4096] = {};
        const auto length = readlink("/proc/self/exe", path, sizeof(path)-1);
        if (length <= 0 || static_cast<size_t>(length) >= sizeof(path)-1) return false;
        executable = fs::path(path).parent_path() / "nexgen-blueprint-studio";
#endif
        std::error_code error;
        if (!fs::is_regular_file(executable, error))
        {
            NX_ERROR("Blueprint Studio executable is missing from the Redux installation");
            return false;
        }
        const auto utf8 = executable.u8string();
        const std::string program(utf8.begin(), utf8.end());
        if (!platform.startBlueprintProcess(program, args, ""))
        {
            NX_ERROR("Blueprint Studio could not launch (it may already be running)");
            return false;
        }
        return true;
    }
}

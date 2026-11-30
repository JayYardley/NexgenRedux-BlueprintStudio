#pragma once
#include <string>
#include <vector>
namespace nx
{
    class Platform;
    bool launchBlueprintStudio(Platform& platform, const std::vector<std::string>& args);
}

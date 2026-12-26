#pragma once
#include "native_document.h"
#include <cctype>
#include <cstring>
#include <string>

// Finding nodes: every typed word must appear somewhere in the node's category,
// name, id or the other names people know it by.
namespace nx
{
    struct BlueprintAlias { const char* id; const char* words; };
    // Mostly the names Unreal Engine users will type.
    inline constexpr BlueprintAlias blueprintAliases[] = {
        {"debug:print", "print string debug message console"},
        {"branch", "if else condition"},
        {"sequence", "then in order"},
        {"time:delay", "wait sleep pause"},
        {"time:timer", "set timer by event repeat every"},
        {"flow:do-once", "doonce only once"},
        {"flow:flip-flop", "flipflop toggle alternate"},
        {"flow:for-int", "forloop for loop"},
        {"flow:priority", "selector behaviour behavior tree ai elseif"},
        {"flow:cooldown", "fire rate limit ai"},
        {"ai:in-view-cone", "can see sight sense perception"},
        {"actor:spawn-asset", "spawn actor from class create instance"},
        {"actor:valid", "isvalid null check"},
        {"vec3:distance", "get distance to actor range"},
        {"vec3:length", "vector magnitude size"},
        {"vec3:moveTowards", "interp to follow chase"},
        {"vec3:normalized", "unit direction"},
        {"api:Maths:lerp:float,float,float", "mix blend interpolate"},
        {"api:Maths:random:float,float", "random float in range"},
        {"api:Maths:randomInt:int,int", "random integer in range"},
        {"api:Save:Save::set:string,string", "save game store"},
    };

    inline std::string blueprintLower(std::string text)
    {
        for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return text;
    }

    // label is what the menu shows; it can differ from the catalogue name.
    inline bool blueprintNodeMatches(const std::string& id, const std::string& category, const std::string& label, const std::string& query)
    {
        std::string haystack = category + " " + label + " " + id;
        for (const auto& alias : blueprintAliases)
            if (id == alias.id) { haystack += " "; haystack += alias.words; break; }
        haystack = blueprintLower(haystack);
        const std::string wanted = blueprintLower(query);
        for (size_t at = 0; at < wanted.size();)
        {
            const size_t end = std::min(wanted.find(' ', at), wanted.size());
            if (end > at && haystack.find(wanted.substr(at, end - at)) == std::string::npos) return false;
            at = end + 1;
        }
        return true;
    }
}

#pragma once
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

// A widget's screen rules: what about it changes with the size of the screen. Written in one line:
//
//     sd: width=200 style=caption; >=720: width=360; 4:3: visible=false; fill
//
// Conditions: sd (576 lines or fewer), hd (720 or more), <=N and >=N (lines), 4:3, wide, always.
// "fill" on its own lays the page out at the screen's own shape instead of letterboxing the design.
// Where several rules match, the later one wins. Plain logic, shared by the engine and the editor.
namespace nx
{
    struct ScreenRule
    {
        std::string condition;
        std::vector<std::pair<std::string, std::string>> set;
    };
    struct ScreenRules
    {
        std::vector<ScreenRule> rules;
        bool fill = false;
    };

    inline bool screenCondition(const std::string& c, float width, float height)
    {
        if (c == "always") return true;
        if (c == "sd") return height <= 576;
        if (c == "hd") return height >= 720;
        if (c == "wide") return width >= height * 1.5f;
        if (c == "4:3") return width < height * 1.5f;
        if (c.size() > 2 && (c[0] == '<' || c[0] == '>') && c[1] == '=')
        {
            const float n = static_cast<float>(std::atof(c.c_str() + 2));
            return c[0] == '<' ? height <= n : height >= n;
        }
        return false;
    }

    inline bool parseScreenRules(const std::string& text, ScreenRules& out, std::string& error)
    {
        out = {};
        const auto words = [](const std::string& s)
        {
            std::vector<std::string> result;
            std::string word;
            for (const char c : s + " ")
            {
                if (c != ' ' && c != '\t') { word += c; continue; }
                if (!word.empty()) result.push_back(word);
                word.clear();
            }
            return result;
        };
        const auto number = [](const std::string& s)
        {
            char* end = nullptr;
            const double n = std::strtod(s.c_str(), &end);
            return !s.empty() && end == s.c_str() + s.size() && n >= -100000 && n <= 100000;
        };
        if (text.size() > 512) { error = "Screen rules are limited to 512 characters."; return false; }
        size_t start = 0;
        while (start <= text.size())
        {
            auto end = text.find(';', start);
            if (end == std::string::npos) end = text.size();
            const auto clause = text.substr(start, end - start);
            start = end + 1;
            const auto all = words(clause);
            if (all.empty()) continue;
            if (all.size() == 1 && all[0] == "fill") { out.fill = true; continue; }
            ScreenRule rule;
            rule.condition = all[0];
            if (rule.condition.back() != ':') { error = "Start each rule with a condition and a colon, such as sd: or >=720:"; return false; }
            rule.condition.pop_back();
            const bool sized = rule.condition.size() > 2 && (rule.condition.rfind("<=", 0) == 0 || rule.condition.rfind(">=", 0) == 0) && number(rule.condition.substr(2));
            if (!sized && rule.condition != "sd" && rule.condition != "hd" && rule.condition != "wide" && rule.condition != "4:3" && rule.condition != "always")
            { error = "Unknown screen condition " + rule.condition + ". Use sd, hd, wide, 4:3, <=N, >=N or always."; return false; }
            for (size_t i = 1; i < all.size(); ++i)
            {
                const auto equals = all[i].find('=');
                const auto key = all[i].substr(0, equals), value = equals == std::string::npos ? std::string() : all[i].substr(equals + 1);
                bool fine = false;
                if (key == "visible") fine = value == "true" || value == "false";
                else if (key == "style") fine = !value.empty() && value.size() < 32;
                else
                    for (const char* n : {"width", "height", "minWidth", "maxWidth", "minHeight", "maxHeight", "translateX", "translateY", "gap", "grow"})
                        if (key == n) fine = number(value);
                if (!fine) { error = "Can't set " + all[i] + " in a screen rule."; return false; }
                rule.set.emplace_back(key, value);
            }
            if (rule.set.empty()) { error = "A screen rule needs something to set, such as width=200."; return false; }
            out.rules.push_back(std::move(rule));
        }
        return true;
    }
}

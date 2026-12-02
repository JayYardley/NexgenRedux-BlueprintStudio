#include "test.h"
#include <cstring>

namespace nx::test
{
    namespace
    {
        Case* g_first = nullptr;
        int g_checks = 0;
        int g_failures = 0;
    }

    Case::Case(const char* name_, Function function_) : name(name_), function(function_), next(g_first)
    {
        g_first = this;
    }

    void expect(bool ok, const char* expression, const char* file, int line)
    {
        g_checks++;
        if (!ok)
        {
            g_failures++;
            NX_ERROR("failed: %s (%s:%d)", expression, file, line);
        }
    }

    int runAll(const char* only)
    {
        int cases = 0;
        for (Case* c = g_first; c; c = c->next)
        {
            if (only && std::strcmp(only, c->name) != 0) continue;
            const int before = g_failures;
            c->function();
            cases++;
            NX_INFO("%s %s", g_failures == before ? "pass" : "FAIL", c->name);
        }
        NX_INFO("%d tests, %d checks, %d failures", cases, g_checks, g_failures);
        if (cases == 0) { NX_ERROR("No test matched %s", only ? only : "(all)"); return 1; }
        return g_failures;
    }
}

int main(int argc, char** argv)
{
    if (argc > 2) { NX_ERROR("Expected at most one exact test name"); return 1; }
    return nx::test::runAll(argc == 2 ? argv[1] : nullptr) == 0 ? 0 : 1;
}

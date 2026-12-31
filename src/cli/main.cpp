// ColorLensCli: the command line, also used by the MCP server. Prints one line of JSON on standard output and returns
// 0 when "ok" is true.
#include <windows.h>

#include <winrt/base.h>

#include <cstdio>
#include <string>
#include <vector>

#include "cli/commands.h"

int wmain(int argc, wchar_t** argv) {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    const std::vector<std::wstring> arguments(argv + 1, argv + argc);
    const CommandResult result = RunCommand(arguments);
    std::puts(result.json.c_str());
    return result.ok ? 0 : 1;
}

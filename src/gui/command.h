#pragma once
#include <optional>
#include <string>
#include <vector>

#include "color/vision.h"
#include "core/windows_list.h"

// What a command line asks of the GUI, whether it started it or came from another process later.
struct GuiCommand {
    WindowQuery target;
    bool screen = false;
    std::optional<Vision> vision;
    std::optional<Mode> mode;
    std::optional<int> severity;
    std::optional<bool> compare;
    bool start = false;
    bool stop = false;
    bool quit = false;
    std::vector<std::wstring> images; // make a comparison sheet of each
    std::optional<std::wstring> only; // list only windows with this text in the title or the process name
    std::optional<int> request;       // number of the reply that the sender waits for
};

// The command line for a GUI that runs elsewhere: paths are made absolute, because its current directory is another one.
std::wstring PortableCommandLine(const wchar_t* commandLine);

std::optional<GuiCommand> ParseGuiCommand(const wchar_t* commandLine, std::string& error);

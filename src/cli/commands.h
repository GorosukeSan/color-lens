#pragma once
#include <span>
#include <string>

// Runs one command line, given without the program name, and returns the one-line JSON answer.
struct CommandResult {
    std::string json;
    bool ok = false;
};

CommandResult RunCommand(std::span<const std::wstring> arguments);

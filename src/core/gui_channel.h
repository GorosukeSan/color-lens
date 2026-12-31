#pragma once
#include <windows.h>

#include <optional>
#include <string>
#include <string_view>

// How the command line, and a second start of the GUI, talk to the running GUI: a command line goes over in
// WM_COPYDATA, and the GUI answers through files in the data directory.
//
// The answer cannot be the return value of the message: starting a window capture is not allowed while a message from
// another process is being handled, so the GUI queues the command and runs it afterwards.

inline constexpr std::wstring_view kWindowClassPrefix = L"ColorLensOpen.";
inline constexpr ULONG_PTR kCommandLineMessage = 0x434C4F50; // 'CLOP', tells our WM_COPYDATA from others

std::wstring GuiWindowClass(); // differs per COLOR_LENS_HOME, so that such a copy does not meet the normal one
std::wstring GuiMutexName();
HWND FindGui();

bool SendCommandLine(HWND gui, const std::wstring& commandLine);

// What the GUI is doing, as one JSON object. Removed when the GUI closes.
bool WriteState(const std::string& json);
std::string ReadState();
void RemoveState();

// The outcome of the command that carried "--request <id>": the error, or the state after success. The state is part of the
// reply because another program can keep the state file from being replaced for a while.
struct Reply {
    std::string error;
    std::string state;
};
void WriteReply(int request, const Reply& reply);
std::optional<Reply> TakeReply(int request); // empty while there is no reply yet

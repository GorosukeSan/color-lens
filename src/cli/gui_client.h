#pragma once
#include <string>

// Hands a command to the GUI and waits for its outcome. Returns the state of the GUI as JSON; on failure returns an
// empty string and fills error.
enum class WhenClosed { Launch, Fail };
std::string AskGui(const std::wstring& arguments, WhenClosed whenClosed, std::string& error);

bool QuitGui(); // false when it does not close

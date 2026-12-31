#include "core/gui_channel.h"

#include <format>

#include "core/files.h"
#include "core/text.h"

namespace {

const std::string kSuccess = "ok ";
const std::string kFailure = "error ";

std::wstring StatePath() { return DataDirectory() + L"\\state.json"; }
std::wstring ReplyPath(int request) { return DataDirectory() + std::format(L"\\reply-{}.txt", request); }

} // namespace

std::wstring GuiWindowClass() {
    std::wstring name = std::wstring(kWindowClassPrefix) + L"Main";
    const std::wstring home = Lower(HomeOverride());
    if (home.empty()) return name;
    unsigned hash = 2166136261u; // FNV-1a
    for (const wchar_t c : home) hash = (hash ^ c) * 16777619u;
    return name + std::format(L".{:08X}", hash);
}

std::wstring GuiMutexName() { return L"Local\\" + GuiWindowClass(); }

HWND FindGui() { return FindWindowW(GuiWindowClass().c_str(), nullptr); }

bool SendCommandLine(HWND gui, const std::wstring& commandLine) {
    COPYDATASTRUCT data{kCommandLineMessage, static_cast<DWORD>(commandLine.size() * sizeof(wchar_t)),
                        const_cast<wchar_t*>(commandLine.data())};
    DWORD_PTR accepted = 0;
    return SendMessageTimeoutW(gui, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&data), SMTO_ABORTIFHUNG, 5000, &accepted) &&
           accepted;
}

bool WriteState(const std::string& json) { return WriteFileAtomic(StatePath(), json); }
std::string ReadState() { return ReadTextFile(StatePath()); }
void RemoveState() { DeleteFileW(StatePath().c_str()); }

void WriteReply(int request, const Reply& reply) {
    WriteFileAtomic(ReplyPath(request), reply.error.empty() ? kSuccess + reply.state : kFailure + reply.error);
}

std::optional<Reply> TakeReply(int request) {
    const std::wstring path = ReplyPath(request);
    const std::string text = ReadTextFile(path);
    if (text.empty()) return std::nullopt;
    DeleteFileW(path.c_str());
    if (text.starts_with(kFailure)) return Reply{text.substr(kFailure.size()), {}};
    return Reply{{}, text.substr(kSuccess.size())};
}

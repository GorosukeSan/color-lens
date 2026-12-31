#include "gui/command.h"

#include <climits>

#include "core/files.h"
#include "core/options.h"
#include "core/text.h"

namespace {

using enum OptionType;

const OptionList kOptions{
    {L"hwnd", Text, "0x.."},
    {L"title", Text, "text"},
    {L"process", Text, "text"},
    {L"screen"},
    {L"filter", Text, "vision type"},
    {L"severity", Integer, "0-100", 0, 100},
    {.name = L"simulate", .excludes = L"correct"},
    {L"correct"},
    {.name = L"compare", .excludes = L"no-compare"},
    {L"no-compare"},
    {.name = L"start", .excludes = L"stop"},
    {L"stop"},
    {L"quit"},
    {L"only", Text, "text"},
    {L"request", Integer, "number", 0, INT_MAX},
};
constexpr size_t kMaximumImages = 1000;

} // namespace

std::wstring PortableCommandLine(const wchar_t* commandLine) {
    std::string error;
    const auto options = ParseOptions(SplitCommandLine(commandLine), kOptions, kMaximumImages, error);
    if (!options) return commandLine; // the receiver reports the mistake
    std::wstring result = L"ColorLens.exe" + WriteOptions(*options, kOptions);
    for (const std::wstring& image : options->Positionals()) result += L" " + QuoteArgument(FullPath(image));
    return result;
}

std::optional<GuiCommand> ParseGuiCommand(const wchar_t* commandLine, std::string& error) {
    const auto options = ParseOptions(SplitCommandLine(commandLine), kOptions, kMaximumImages, error);
    if (!options) return std::nullopt;
    GuiCommand command;
    command.target = {options->Text(L"hwnd"), options->Text(L"title"), options->Text(L"process")};
    command.screen = options->Has(L"screen");
    if (command.screen && !command.target.Empty()) {
        error = "give either --screen or a window";
        return std::nullopt;
    }
    if (command.screen && options->Has(L"compare")) {
        error = kNoScreenCompare;
        return std::nullopt;
    }
    if (options->Has(L"filter")) {
        command.vision = ParseVision(options->Text(L"filter"));
        if (!command.vision) {
            error = "unknown --filter";
            return std::nullopt;
        }
    }
    if (options->Has(L"correct") && command.vision && !CanCorrect(*command.vision)) {
        error = kNoCorrection;
        return std::nullopt;
    }
    if (options->Has(L"simulate")) command.mode = Mode::Simulate;
    if (options->Has(L"correct")) command.mode = Mode::Correct;
    if (options->Has(L"severity")) command.severity = options->Integer(L"severity", 100);
    if (options->Has(L"compare")) command.compare = true;
    if (options->Has(L"no-compare")) command.compare = false;
    command.start = options->Has(L"start");
    command.stop = options->Has(L"stop");
    command.quit = options->Has(L"quit");
    command.images = options->Positionals();
    if (options->Has(L"only")) command.only = options->Text(L"only");
    if (options->Has(L"request")) command.request = options->Integer(L"request", 0);
    return command;
}

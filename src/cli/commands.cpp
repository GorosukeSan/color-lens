#include "cli/commands.h"

#include <windows.h>

#include <algorithm>
#include <format>
#include <vector>

#include "cli/gui_client.h"
#include "color/filter.h"
#include "core/files.h"
#include "core/gui_channel.h"
#include "core/options.h"
#include "core/text.h"
#include "core/windows_list.h"
#include "image/image.h"
#include "image/sheet.h"
#include "overlay/capture.h"

namespace {

// --- answers ----------------------------------------------------------------------------------------------------

CommandResult Fail(const std::string& error) { return {"{\"ok\":false,\"error\":" + JsonString(Wide(error)) + "}", false}; }
CommandResult Succeed(const std::string& fields) { return {"{\"ok\":true" + fields + "}", true}; }

const char* JsonBool(bool value) { return value ? "true" : "false"; }

// --- options ----------------------------------------------------------------------------------------------------

using enum OptionType;

const OptionList kTargetOptions{{L"hwnd", Text, "0x.."}, {L"title", Text, "text"}, {L"process", Text, "text"}};
const Option kSeverity{L"severity", Integer, "0-100", 0, 100};
const Option kVision{L"filter", Text, "protan|deutan|tritan|achroma|none"};
const Option kOut{L"out", Text, "file.png"};
const OptionList kSheetOptions{kOut,
                               kSeverity,
                               {L"correct"},
                               {L"correct-only"},
                               {L"columns", Integer, "count", 1, 8},
                               {L"tile-width", Integer, "pixels", kMinimumTileWidth, kMaximumTileWidth},
                               {L"no-labels"}};
const OptionList kLensOptions{kVision,
                              kSeverity,
                              {.name = L"simulate", .excludes = L"correct"},
                              {L"correct"},
                              {.name = L"compare", .excludes = L"no-compare"},
                              {L"no-compare"}};

bool CheckVision(const ParsedOptions& options, std::string& error) {
    if (!options.Has(kVision.name)) return true; // what the GUI has is known to the GUI only
    const auto vision = ParseVision(options.Text(kVision.name));
    if (!vision) error = "unknown --filter (use protan, deutan, tritan, achroma or none)";
    else if (options.Has(L"correct") && !CanCorrect(*vision)) error = kNoCorrection;
    return error.empty();
}

// Pictures are always written as PNG, so another name would lie about the content.
bool CheckPngName(const std::wstring& path, std::string& error) {
    if (HasExtension(path, L".png")) return true;
    error = "the output has to end in .png: " + Utf8(path);
    return false;
}

WindowQuery QueryFrom(const ParsedOptions& options) {
    return {options.Text(L"hwnd"), options.Text(L"title"), options.Text(L"process")};
}

SheetOptions SheetOptionsFrom(const ParsedOptions& options) {
    SheetOptions sheet;
    sheet.severity = options.Integer(L"severity", sheet.severity);
    sheet.simulate = !options.Has(L"correct-only");
    sheet.correct = options.Has(L"correct") || options.Has(L"correct-only");
    sheet.columns = options.Integer(L"columns", sheet.columns);
    sheet.tileWidth = options.Integer(L"tile-width", sheet.tileWidth);
    sheet.labels = !options.Has(L"no-labels");
    return sheet;
}

// --- pictures ----------------------------------------------------------------------------------------------------

// Makes and saves the sheet, and describes it as JSON fields.
bool WriteSheet(const Image& picture, const SheetOptions& options, const std::wstring& path, std::string& fields,
                std::string& error) {
    Sheet sheet;
    if (!MakeSheet(picture, options, sheet, error) || !SavePng(path, sheet.image, error)) return false;
    fields += std::format(",\"output\":{},\"width\":{},\"height\":{},\"tiles\":{},\"columns\":{},\"tile_width\":{},"
                          "\"tile_height\":{},\"severity\":{},\"simulate\":{},\"correct\":{}",
                          JsonString(path), sheet.image.width, sheet.image.height, sheet.tiles, sheet.columns, sheet.tileWidth,
                          sheet.tileHeight, options.severity, JsonBool(options.simulate), JsonBool(options.correct));
    return true;
}

CommandResult RunSheet(const ParsedOptions& options) {
    const std::wstring input = FullPath(options.Positionals()[0]);
    Image picture;
    std::string error;
    const std::wstring output = FullPath(options.Text(L"out", SheetPath(input)));
    if (!CheckPngName(output, error) || !LoadImageFile(input, picture, error)) return Fail(error);
    std::string fields = std::format(",\"input\":{},\"input_width\":{},\"input_height\":{}", JsonString(input), picture.width,
                                     picture.height);
    if (!WriteSheet(picture, SheetOptionsFrom(options), output, fields, error)) return Fail(error);
    return Succeed(fields);
}

CommandResult RunFilter(const ParsedOptions& options) {
    std::string error;
    if (!CheckVision(options, error)) return Fail(error);
    const FilterChoice choice{ParseVision(options.Text(L"filter", L"deutan")).value(),
                              options.Has(L"correct") ? Mode::Correct : Mode::Simulate, options.Integer(L"severity", 100)};
    const std::wstring input = FullPath(options.Positionals()[0]);
    const std::wstring standard = WithoutExtension(input) + L"." + Wide(VisionCode(choice.vision)) +
                                  (choice.mode == Mode::Correct ? L".correct.png" : L".png");
    const std::wstring output = FullPath(options.Text(L"out", standard));
    Image picture;
    if (!CheckPngName(output, error) || !LoadImageFile(input, picture, error)) return Fail(error);
    ApplyFilter(picture.bgra, MakeFilter(choice));
    if (!SavePng(output, picture, error)) return Fail(error);
    return Succeed(std::format(",\"output\":{},\"filter\":\"{}\",\"severity\":{},\"mode\":\"{}\",\"width\":{},\"height\":{}",
                               JsonString(output), VisionCode(choice.vision), choice.severity, ModeCode(choice.mode),
                               picture.width, picture.height));
}

// --- windows -----------------------------------------------------------------------------------------------------

CommandResult RunWindows(const ParsedOptions& options) {
    std::string list;
    for (const WindowInfo& window : ListWindows()) {
        if (!MatchesText(window, options.Text(L"filter"))) continue;
        RECT bounds{};
        GetWindowRect(window.handle, &bounds);
        list += std::format("{}{{\"hwnd\":\"{}\",\"pid\":{},\"process\":{},\"title\":{},\"width\":{},\"height\":{},\"minimized\":{}}}",
                            list.empty() ? "" : ",", HandleText(window.handle), window.processId, JsonString(window.process),
                            JsonString(window.title), bounds.right - bounds.left, bounds.bottom - bounds.top,
                            JsonBool(IsIconic(window.handle)));
    }
    return Succeed(",\"windows\":[" + list + "]");
}

CommandResult RunSnapshot(const ParsedOptions& options) {
    const bool wantsSheet = !options.Has(L"no-sheet"), wantsOriginal = options.Has(L"save-original");
    if (!wantsSheet)
        for (const Option& option : kSheetOptions)
            if (options.Has(option.name)) return Fail("--" + Utf8(option.name) + " has no effect with --no-sheet");
    std::string error;
    std::wstring original = options.Text(L"save-original"), output = options.Text(L"out");
    if (original == L"1") original.clear();
    for (const std::wstring& name : {original, output})
        if (!name.empty() && !CheckPngName(name, error)) return Fail(error);

    const HWND window = FindWindowBy(QueryFrom(options), error);
    Image picture;
    if (!window || !CaptureWindow(window, picture, error)) return Fail(error);
    std::string fields = std::format(",\"hwnd\":\"{}\",\"title\":{},\"input_width\":{},\"input_height\":{}", HandleText(window),
                                     JsonString(WindowTitle(window)), picture.width, picture.height);
    // Only now, because asking for the standard folder creates it.
    const std::wstring stamp = TimeStamp();
    const auto place = [&](const std::wstring& name, const wchar_t* ending) {
        return name.empty() ? PicturesDirectory() + L"\\" + stamp + L"_window" + ending : FullPath(name);
    };
    if (wantsOriginal) {
        const std::wstring path = place(original, L".png");
        if (!SavePng(path, picture, error)) return Fail(error);
        fields += ",\"original\":" + JsonString(path);
    }
    if (wantsSheet && !WriteSheet(picture, SheetOptionsFrom(options), place(output, L".cvd.png"), fields, error)) return Fail(error);
    return Succeed(fields);
}

// --- the live filter ----------------------------------------------------------------------------------------------

CommandResult AnswerFromGui(const std::wstring& arguments, WhenClosed whenClosed) {
    std::string error;
    const std::string state = AskGui(arguments, whenClosed, error);
    return error.empty() ? Succeed(",\"state\":" + state) : Fail(error);
}

CommandResult RunLens(const ParsedOptions& options) {
    const WindowQuery query = QueryFrom(options);
    const bool screen = options.Has(L"screen");
    if (screen != query.Empty()) return Fail("give either --screen or one or more of --hwnd, --title and --process");
    std::string error;
    if (!CheckVision(options, error)) return Fail(error);
    if (screen && options.Has(L"compare")) return Fail(kNoScreenCompare);
    std::wstring target = L" --screen";
    if (!screen) {
        const HWND window = FindWindowBy(query, error);
        if (!window) return Fail(error);
        target = L" --hwnd " + Wide(HandleText(window));
    }
    return AnswerFromGui(target + WriteOptions(options, kLensOptions) + L" --start", WhenClosed::Launch);
}

CommandResult RunLensSet(const ParsedOptions& options) {
    std::string error;
    if (!CheckVision(options, error)) return Fail(error);
    return AnswerFromGui(WriteOptions(options, kLensOptions), WhenClosed::Fail);
}

CommandResult RunLensStop(const ParsedOptions&) { return AnswerFromGui(L" --stop", WhenClosed::Fail); }

CommandResult RunStatus(const ParsedOptions&) {
    if (!FindGui()) return Succeed(",\"gui_running\":false");
    const std::string state = ReadState();
    return Succeed(",\"gui_running\":true,\"state\":" + (state.empty() ? "null" : state));
}

CommandResult RunQuit(const ParsedOptions&) {
    if (!QuitGui()) return Fail("the GUI did not close");
    return Succeed(",\"gui_running\":false");
}

// --- the table ----------------------------------------------------------------------------------------------------

struct Command {
    std::wstring_view name;
    const char* argument; // the one positional argument, or null
    OptionList options;
    CommandResult (*run)(const ParsedOptions&);
};

const std::vector<Command>& Commands() {
    static const std::vector<Command> commands{
        {L"windows", nullptr, {{L"filter", Text, "text"}}, RunWindows},
        {L"sheet", "<image>", kSheetOptions, RunSheet},
        {L"snapshot", nullptr, Join({kTargetOptions, kSheetOptions, {{L"save-original", Text, "file.png|1"}, {L"no-sheet"}}}), RunSnapshot},
        {L"filter", "<image>", {kVision, kSeverity, {L"correct"}, kOut}, RunFilter},
        {L"lens", nullptr, Join({kTargetOptions, {{L"screen"}}, kLensOptions}), RunLens},
        {L"lens-set", nullptr, kLensOptions, RunLensSet},
        {L"lens-stop", nullptr, {}, RunLensStop},
        {L"status", nullptr, {}, RunStatus},
        {L"quit", nullptr, {}, RunQuit},
    };
    return commands;
}

std::string UsageOf(const Command& command) {
    return Utf8(command.name) + (command.argument ? std::string(" ") + command.argument : "") + Usage(command.options);
}

CommandResult RunHelp() {
    std::string list;
    for (const Command& command : Commands()) list += (list.empty() ? "" : ",") + JsonString(Wide(UsageOf(command)));
    return Succeed(",\"version\":\"" COLOR_LENS_VERSION "\",\"commands\":[" + list + "]");
}

} // namespace

CommandResult RunCommand(std::span<const std::wstring> arguments) {
    if (arguments.empty()) return Fail("no command; --help lists them");
    if (arguments[0] == L"--help" || arguments[0] == L"--version") return RunHelp();
    const auto command = std::ranges::find(Commands(), arguments[0], &Command::name);
    if (command == Commands().end()) return Fail("unknown command: " + Utf8(arguments[0]));
    std::string error;
    const auto options = ParseOptions(arguments.subspan(1), command->options, command->argument ? 1 : 0, error);
    if (!options) return Fail(error);
    if (command->argument && options->Positionals().empty()) return Fail("usage: " + UsageOf(*command));
    return command->run(*options);
}

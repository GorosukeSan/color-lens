#include "color/vision.h"

#include <algorithm>
#include <string_view>
#include <vector>

#include "core/text.h"

namespace {

struct Entry {
    Vision vision;
    const char* code;
    const wchar_t* name;
    std::vector<std::wstring_view> spellings;
};

const std::vector<Entry>& Entries() {
    static const std::vector<Entry> entries{
        {Vision::Normal, "none", L"None", {L"none", L"n", L"off", L"normal"}},
        {Vision::Protan, "protan", L"Protan", {L"protan", L"p", L"protanopia", L"protanomaly"}},
        {Vision::Deutan, "deutan", L"Deutan", {L"deutan", L"d", L"deuteranopia", L"deuteranomaly"}},
        {Vision::Tritan, "tritan", L"Tritan", {L"tritan", L"t", L"tritanopia", L"tritanomaly"}},
        {Vision::Achroma, "achroma", L"Achromatopsia", {L"achroma", L"a", L"achromatopsia", L"mono", L"gray"}},
    };
    return entries;
}

const Entry& EntryOf(Vision vision) { return Entries()[static_cast<size_t>(vision)]; }

} // namespace

const char* VisionCode(Vision vision) { return EntryOf(vision).code; }
const wchar_t* VisionName(Vision vision) { return EntryOf(vision).name; }

std::optional<Vision> ParseVision(const std::wstring& text) {
    const std::wstring wanted = Lower(text);
    for (const Entry& entry : Entries())
        if (std::ranges::find(entry.spellings, wanted) != entry.spellings.end()) return entry.vision;
    return std::nullopt;
}

const char* ModeCode(Mode mode) { return mode == Mode::Correct ? "correct" : "simulate"; }
bool HasSeverity(Vision vision) { return vision != Vision::Normal && vision != Vision::Achroma; }
bool CanCorrect(Vision vision) { return std::ranges::find(kCorrectable, vision) != kCorrectable.end(); }

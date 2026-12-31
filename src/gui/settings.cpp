#include "gui/settings.h"

#include <string>
#include <type_traits>

#include "core/files.h"

namespace {

std::wstring Path() { return DataDirectory() + L"\\settings.ini"; }

// Every setting once, for reading and writing alike: visit(section, key, value, lowest, highest), where value is an int
// that the visitor may change.
template <class Visit>
bool VisitAll(Settings& s, const Visit& visit) {
    bool ok = true;
    const auto item = [&](const wchar_t* section, const wchar_t* key, auto& field, int lowest, int highest) {
        int value = static_cast<int>(field);
        ok = visit(section, key, value, lowest, highest) && ok;
        field = static_cast<std::remove_reference_t<decltype(field)>>(value);
    };
    item(L"lens", L"vision", s.choice.vision, 0, static_cast<int>(kVisions.size()) - 1);
    item(L"lens", L"correct", s.choice.mode, 0, 1);
    item(L"lens", L"severity", s.choice.severity, 0, 100);
    item(L"lens", L"screen", s.screen, 0, 1);
    item(L"lens", L"compare", s.compare, 0, 1);
    item(L"lens", L"shortcut", s.shortcut, 0, 0xFFFF);
    item(L"pair", L"a", s.pair.a, 0, 0xFFFFFF);
    item(L"pair", L"b", s.pair.b, 0, 0xFFFFFF);
    item(L"sheet", L"corrections", s.sheetCorrections, 0, 1);
    item(L"sheet", L"open", s.openSheet, 0, 1);
    return ok;
}

} // namespace

Settings LoadSettings() {
    const std::wstring path = Path();
    Settings settings;
    VisitAll(settings, [&](const wchar_t* section, const wchar_t* key, int& value, int lowest, int highest) {
        const int stored = static_cast<int>(GetPrivateProfileIntW(section, key, value, path.c_str()));
        if (stored >= lowest && stored <= highest) value = stored;
        return true;
    });
    return settings;
}

bool SaveSettings(const Settings& settings) {
    const std::wstring path = Path();
    Settings copy = settings;
    return VisitAll(copy, [&](const wchar_t* section, const wchar_t* key, int& value, int, int) {
        return WritePrivateProfileStringW(section, key, std::to_wstring(value).c_str(), path.c_str()) != FALSE;
    });
}

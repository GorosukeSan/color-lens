#pragma once
#include <array>
#include <optional>
#include <string>

enum class Vision { Normal, Protan, Deutan, Tritan, Achroma };
enum class Mode { Simulate, Correct };

inline constexpr std::array kVisions{Vision::Normal, Vision::Protan, Vision::Deutan, Vision::Tritan, Vision::Achroma};
inline constexpr std::array kDeficiencies{Vision::Protan, Vision::Deutan, Vision::Tritan, Vision::Achroma};
inline constexpr std::array kCorrectable{Vision::Protan, Vision::Deutan, Vision::Tritan};

struct FilterChoice {
    Vision vision = Vision::Deutan;
    Mode mode = Mode::Simulate;
    int severity = 100; // percent; 100 = dichromacy, less = anomalous trichromacy

    bool operator==(const FilterChoice&) const = default;
};

const char* VisionCode(Vision vision);     // "protan", as used on the command line and in the JSON
const wchar_t* VisionName(Vision vision);  // "Protan", as shown to people
std::optional<Vision> ParseVision(const std::wstring& text); // a code, its first letter or a clinical name

inline constexpr char kNoCorrection[] = "correction works with protan, deutan and tritan only";
inline constexpr char kNoScreenCompare[] = "--compare works with a window only, not with the whole screen";

const char* ModeCode(Mode mode);
bool HasSeverity(Vision vision); // normal vision and achromatopsia have no degrees
bool CanCorrect(Vision vision);  // normal vision needs no correction, achromatopsia has no channel left for one

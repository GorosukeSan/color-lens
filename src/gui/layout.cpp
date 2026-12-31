#include "gui/layout.h"

#include <algorithm>

#include "color/vision.h"
#include "gui/ids.h"

namespace {

// Spacing from the Windows layout guidelines.
constexpr int kMargin = 7;
constexpr int kGap = 5;
constexpr int kSmallGap = 4;
constexpr int kGroupTop = 11;    // from the top of a group box to its first control
constexpr int kGroupSide = 7;
constexpr int kGroupBottom = 6;
constexpr int kButton = 14;      // height
constexpr int kChoice = 10;      // height of a radio button or a check box
constexpr int kChoicePitch = 12;
constexpr int kText = 8;
constexpr int kShortcutBox = 11;  // height; the control puts its text at the top, so no taller than the text needs

constexpr int kRightWidth = 206;
constexpr int kVisionWidth = 82;
constexpr int kFilterHeight = kGroupTop + 5 * kChoicePitch + kSmallGap;
constexpr int kUpperMinimum = kFilterHeight + kGap + kChoice + kGap + kButton + kGap + kShortcutBox;
constexpr int kLowerHeight = 102;
constexpr int kLeftMinimum = 290;
constexpr int kMinimumWidth = kMargin * 2 + kGap + kLeftMinimum + kRightWidth;
constexpr int kMinimumHeight = kMargin + kUpperMinimum + kGap + kLowerHeight + kSmallGap;
constexpr int kStandardWidth = kMinimumWidth + 10;

class Arranger {
public:
    explicit Arranger(const DialogUnits& units) : units_(units) {}

    void Place(int id, int x, int y, int width, int height) {
        placements_.push_back({id, {units_.X(x), units_.Y(y), units_.X(x + width), units_.Y(y + height)}});
    }
    std::vector<Placement> Take() { return std::move(placements_); }

private:
    const DialogUnits& units_;
    std::vector<Placement> placements_;
};

void ArrangeTarget(Arranger& a, int x, int y, int width, int height) {
    a.Place(kTargetGroup, x, y, width, height);
    const int left = x + kGroupSide, inner = width - 2 * kGroupSide;
    a.Place(kTargetWindow, left, y + kGroupTop, 45, kChoice);
    a.Place(kTargetScreen, left + 50, y + kGroupTop, 65, kChoice);
    const int listTop = y + kGroupTop + kChoice + kSmallGap;
    const int buttonTop = y + height - kGroupBottom - kButton;
    a.Place(kWindowList, left, listTop, inner, buttonTop - kSmallGap - listTop);
    a.Place(kRefresh, left, buttonTop, 50, kButton);
    a.Place(kPick, left + 54, buttonTop, 75, kButton);
}

void ArrangeFilter(Arranger& a, int x, int y) {
    a.Place(kVisionGroup, x, y, kVisionWidth, kFilterHeight);
    int row = y + kGroupTop;
    for (const Vision vision : kVisions) {
        a.Place(kVisionFirst + static_cast<int>(vision), x + kGroupSide, row, kVisionWidth - 2 * kGroupSide, kChoice);
        row += kChoicePitch;
    }

    const int modeX = x + kVisionWidth + kGap, modeWidth = kRightWidth - kVisionWidth - kGap;
    const int left = modeX + kGroupSide, inner = modeWidth - 2 * kGroupSide;
    a.Place(kModeGroup, modeX, y, modeWidth, kFilterHeight);
    a.Place(kSimulate, left, y + kGroupTop, inner, kChoice);
    a.Place(kCorrect, left, y + kGroupTop + kChoicePitch, inner, kChoice);
    const int severityTop = y + kGroupTop + 2 * kChoicePitch + kGap;
    a.Place(kSeverityLabel, left, severityTop, 32, kText);
    a.Place(kSeverityValue, left + 34, severityTop, inner - 34, kText);
    a.Place(kSeverity, left - 2, severityTop + kText + 2, inner + 4, 15);

    const int compareTop = y + kFilterHeight + kGap;
    a.Place(kCompare, x, compareTop, kRightWidth, kChoice);
    const int startTop = compareTop + kChoice + kGap;
    a.Place(kStart, x, startTop, 45, kButton);
    a.Place(kStop, x + 49, startTop, 45, kButton);
    const int shortcutTop = startTop + kButton + kGap;
    a.Place(kShortcutLabel, x, shortcutTop + (kShortcutBox - kText) / 2, 45, kText);
    a.Place(kShortcut, x + 49, shortcutTop, 80, kShortcutBox);
}

void ArrangePair(Arranger& a, int x, int y, int width) {
    a.Place(kPairGroup, x, y, width, kLowerHeight);
    const int left = x + kGroupSide;
    a.Place(kColorA, left, y + kGroupTop, 56, kButton);
    a.Place(kColorB, left + 60, y + kGroupTop, 56, kButton);
    const int listTop = y + kGroupTop + kButton + kSmallGap;
    a.Place(kPairList, left, listTop, width - 2 * kGroupSide, y + kLowerHeight - kGroupBottom - listTop);
}

void ArrangeSheet(Arranger& a, int x, int y) {
    a.Place(kSheetGroup, x, y, kRightWidth, kLowerHeight);
    const int left = x + kGroupSide, inner = kRightWidth - 2 * kGroupSide;
    a.Place(kSheetFromImage, left, y + kGroupTop, 62, kButton);
    a.Place(kSheetFromWindow, left + 66, y + kGroupTop, 100, kButton);
    const int choices = y + kGroupTop + kButton + kGap;
    a.Place(kSheetCorrections, left, choices, inner, kChoice);
    a.Place(kSheetOpen, left, choices + kChoicePitch, inner, kChoice);
    a.Place(kSheetHint, left, choices + 2 * kChoicePitch + kSmallGap, inner, 2 * kText);
}

} // namespace

DialogUnits MeasureDialogUnits(HFONT font) {
    constexpr wchar_t kLetters[] = L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    constexpr int kCount = ARRAYSIZE(kLetters) - 1;
    const HDC dc = GetDC(nullptr);
    const HGDIOBJ old = SelectObject(dc, font);
    SIZE extent{};
    GetTextExtentPoint32W(dc, kLetters, kCount, &extent);
    SelectObject(dc, old);
    ReleaseDC(nullptr, dc);
    return {(extent.cx * 2 / kCount + 1) / 2, extent.cy};
}

SIZE MinimumContentSize(const DialogUnits& units) { return {units.X(kMinimumWidth), units.Y(kMinimumHeight)}; }
SIZE StandardContentSize(const DialogUnits& units) { return {units.X(kStandardWidth), units.Y(kMinimumHeight)}; }

std::vector<Placement> ArrangeControls(const DialogUnits& units, SIZE content) {
    // Back from pixels to units; what the rounding leaves over stays empty at the right and the bottom edge.
    const int width = std::max<int>(kMinimumWidth, content.cx * 4 / units.baseX);
    const int height = std::max<int>(kMinimumHeight, content.cy * 8 / units.baseY);
    const int leftWidth = width - 2 * kMargin - kGap - kRightWidth;
    const int rightX = kMargin + leftWidth + kGap;
    const int lowerY = height - kSmallGap - kLowerHeight;

    Arranger arranger(units);
    ArrangeTarget(arranger, kMargin, kMargin, leftWidth, lowerY - kGap - kMargin);
    ArrangeFilter(arranger, rightX, kMargin);
    ArrangePair(arranger, kMargin, lowerY, leftWidth);
    ArrangeSheet(arranger, rightX, lowerY);
    return arranger.Take();
}

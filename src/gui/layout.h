#pragma once
#include <windows.h>

#include <vector>

// Where every control goes. Distances are dialog units, a quarter of the average width and an eighth of the height of a
// letter, so the layout follows the font as well as the display scale.

struct DialogUnits {
    int baseX = 7;
    int baseY = 15;
    int X(int units) const { return MulDiv(units, baseX, 4); }
    int Y(int units) const { return MulDiv(units, baseY, 8); }
};

DialogUnits MeasureDialogUnits(HFONT font);

struct Placement {
    int id;
    RECT bounds;
};

SIZE MinimumContentSize(const DialogUnits& units); // the client area without the status bar
SIZE StandardContentSize(const DialogUnits& units);

// Extra width goes to the lists, extra height to the window list; everything else keeps its size.
std::vector<Placement> ArrangeControls(const DialogUnits& units, SIZE content);

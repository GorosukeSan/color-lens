#pragma once

// Numbers of the controls. They also serve as automation IDs.
enum ControlId : int {
    kTargetGroup = 100,
    kTargetWindow,
    kTargetScreen,
    kWindowList,
    kRefresh,
    kPick,

    kVisionGroup = 200,
    kVisionFirst = 210, // + Vision

    kModeGroup = 300,
    kSimulate,
    kCorrect,
    kSeverityLabel,
    kSeverityValue,
    kSeverity,
    kCompare,

    kStart = 400,
    kStop,
    kShortcutLabel,
    kShortcut,

    kPairGroup = 500,
    kColorA,
    kColorB,
    kPairList,

    kSheetGroup = 600,
    kSheetFromImage,
    kSheetFromWindow,
    kSheetCorrections,
    kSheetOpen,
    kSheetHint,

    kStatusBar = 700,
};

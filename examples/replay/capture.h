// SPDX-License-Identifier: MIT
// openui-replay --capture: frame-exact capture from a virtual clock.
#pragma once

#include <QString>

class QQuickWindow;

struct CaptureOptions {
    QString dir;
    int fps = 60;
    /// --type: typed into the field named `typeInto`, starting at `typeAtMs` (or once the field
    /// exists), about 12 characters a second. The click that focuses it comes at `focusAtMs`.
    QString type;
    QString typeInto;
    double typeAtMs = 0;
    double focusAtMs = 0;
    /// How long to keep capturing after the stream and the typing end (rounded up to whole frames).
    double holdMs = 1500;
};

/// Plays the window's stream (Main.qml in capture mode) one frame at a time: the clock advances
/// exactly 1/fps, the stream and every QML animation move to that time, the frame renders, and is
/// saved as DIR/frame-NNNNN.png. Then writes DIR/capture.json. Returns the exit status.
int runCapture(QQuickWindow* window, const CaptureOptions& options);

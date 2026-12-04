// SPDX-License-Identifier: LGPL-2.1-or-later
// NG Launch, the effect: the pre-screen and the program's window are one thing to the eye.
// - The pre-screen comes in with a short fade and, when it goes, fades away over what is under it.
// - A window that opens while a pre-screen is up is the program it stood for: it opens with no animation (it is
//   held from the effects that animate new windows), at once and whole, under the pre-screen. What one sees is the
//   grey shapes dissolving into the real content, not one window closing and another opening.
"use strict";

const OWN = "ng-launch";
let up = 0; // the pre-screens on show
const HIDDEN = 140; // milliseconds a program's window is unseen at first, while it is put in its pre-screen's place
// A window that opens while a pre-screen is up is held from the effects that animate new windows (scale, fade, glide
// let go of a window another effect holds). This effect is loaded before them (X-KDE-Ordering), so its turn at a new
// window comes first.
// (By effect.grab: setting the window's data from a script, as the first versions did, holds nothing, and the
// program's window still grew from its centre.)
// (Not by counting as a full-screen effect while a pre-screen is up, tried on 2026-12-04: that also stops the blur
// behind every window for as long, the pre-screen's own included.)

function own(w) {
    // (the class is "name class": exactly ng-launch, not a program whose name begins with it)
    const parts = String(w.windowClass).split(" ");
    return parts.indexOf(OWN) >= 0;
}

effects.windowAdded.connect(function (w) {
    if (own(w)) {
        ++up;
        effect.grab(w, Effect.WindowAddedGrabRole, true);
        animate({window: w, duration: animationTime(120), curve: QEasingCurve.OutCubic, animations: [{type: Effect.Opacity, from: 0.0, to: 1.0}]});
        return;
    }
    if (up > 0 && w.normalWindow) {
        effect.grab(w, Effect.WindowAddedGrabRole, true);
        // Not seen for its first moment: the compositor puts a new window where it sees fit, and the script moves it
        // under its pre-screen a few milliseconds later (it has to ask ng-launch where that is). On another screen
        // than the pre-screen's the window was seen there for an instant and then jumping (2026-12-04). It shows,
        // whole and in place, while the pre-screen is still fading over it.
        animate({window: w, duration: HIDDEN, animations: [{type: Effect.Opacity, from: 0.0, to: 0.0}]});
    }
});

effects.windowClosed.connect(function (w) {
    if (!own(w)) {
        return;
    }
    up = Math.max(0, up - 1);
    effect.grab(w, Effect.WindowClosedGrabRole, true);
    // (it stays whole for as long as the program's window is unseen, then fades over it: fading at once, it was half
    // gone when the window came up under it, and that read as one window closing and another opening, 2026-12-04)
    animate({window: w, duration: HIDDEN + 20, animations: [{type: Effect.Opacity, from: 1.0, to: 1.0}]});
    animate({window: w, delay: HIDDEN + 20, duration: animationTime(240), curve: QEasingCurve.InOutCubic, animations: [{type: Effect.Opacity, from: 1.0, to: 0.0}]});
});

// SPDX-License-Identifier: LGPL-2.1-or-later
// NG Launch, the compositor's side: it tells ng-launch where each program's window is (by the program's desktop file
// name), which a client cannot know on Wayland, so that the pre-screen of its next start comes up in the same place;
// and it puts the program's window exactly where its pre-screen stands.
const OWN = "ng-launch";

function keyOf(w) {
    return String(w.desktopFileName || w.resourceClass || "");
}

// A maximized window (wholly, or along one side): its place is the compositor's, not to be set by hand. A window that
// was told a place while it was maximized stayed small with the maximized state on, and jumped to the full screen at
// the first move (Brave, 2026-12-09)
function maximized(w) {
    return Number(w.maximizeMode || 0) != 0;
}

function remember(w) {
    if (!w || !w.normalWindow || w.resourceClass == OWN || w.fullScreen || w.minimized) {
        return;
    }
    const key = keyOf(w);
    // (maximized: what is remembered is the room it fills, so that its next pre-screen fills it too)
    const g = Number(w.maximizeMode || 0) == 3 ? workspace.clientArea(KWin.MaximizeArea, w) : w.frameGeometry;
    if (!key || g.width < 200 || g.height < 150) {
        return;
    }
    callDBus("org.ng.Launch", "/Launch", "org.ng.Launch", "remember", key, Math.round(g.x), Math.round(g.y), Math.round(g.width), Math.round(g.height));
}

function watch(w) {
    w.closed.connect(function () { remember(w); });
    w.interactiveMoveResizeFinished.connect(function () { remember(w); });
    w.maximizedChanged.connect(function () { remember(w); });
}

// the pre-screen that is up (the latest, if there are more): a layer surface has no caption to tell which program it
// stands for, and there is seldom more than one
function preScreen() {
    const windows = workspace.windowList();
    for (let i = windows.length - 1; i >= 0; --i) {
        if (windows[i].resourceClass == OWN) {
            return windows[i];
        }
    }
    return null;
}

function added(w) {
    if (w.normalWindow && w.resourceClass != OWN) {
        // the program's window takes the place of its pre-screen, exactly: where the compositor would put a new
        // window is not where the last one was, and the pre-screen may have been dragged meanwhile
        // (asked of ng-launch: the pre-screen's surface is as large as the screen, only ng-launch knows where its sheet is)
        if (preScreen() && !w.fullScreen && !maximized(w)) {
            // (told whose window it is: ng-launch answers only for the pre-screen of that program)
            callDBus("org.ng.Launch", "/Launch", "org.ng.Launch", "place", keyOf(w), function (where) {
                const p = String(where).split(",");
                if (p.length != 4 || !(Number(p[2]) > 0 && Number(p[3]) > 0) || maximized(w) || w.fullScreen) {
                    return;
                }
                const want = {x: Number(p[0]), y: Number(p[1]), width: Number(p[2]), height: Number(p[3])};
                // Put there, and kept there for its first moments: some programs' windows are placed or sized once
                // more right after they show (their own saved size, the compositor's placement of a window that grew),
                // and ended somewhere else than their pre-screen (2026-12-04). The place is held, the size is tried:
                // a window that insists on another size keeps it, with its corner where the pre-screen's was.
                const since = Date.now();
                let tries = 0;
                const hold = function () {
                    if (Date.now() - since > 700 || tries >= 6 || w.fullScreen || maximized(w) || w.move || w.resize) {
                        return;
                    }
                    const g = w.frameGeometry;
                    const area = workspace.clientArea(KWin.MaximizeArea, w);
                    if (Math.abs(g.width - area.width) < 2 && Math.abs(g.height - area.height) < 2) {
                        return; // (maximized: it fills the screen, as its pre-screen will next time)
                    }
                    if (Math.abs(g.x - want.x) > 1 || Math.abs(g.y - want.y) > 1) {
                        ++tries;
                        w.frameGeometry = {x: want.x, y: want.y, width: tries <= 2 ? want.width : g.width, height: tries <= 2 ? want.height : g.height};
                    }
                };
                w.frameGeometry = want;
                w.frameGeometryChanged.connect(hold);
                // While the pre-screen stays (it is being dragged: it goes when it is let go) the window follows it
                // underneath: asked ten times a second where the sheet is, until there is none
                const follow = new QTimer();
                follow.interval = 100;
                follow.timeout.connect(function () {
                    callDBus("org.ng.Launch", "/Launch", "org.ng.Launch", "place", keyOf(w), function (now) {
                        const q = String(now).split(",");
                        if (q.length != 4 || w.fullScreen || maximized(w)) {
                            follow.stop();
                            return;
                        }
                        const g = w.frameGeometry;
                        if (Math.abs(g.x - Number(q[0])) > 1 || Math.abs(g.y - Number(q[1])) > 1) {
                            want.x = Number(q[0]);
                            want.y = Number(q[1]);
                            w.frameGeometry = {x: want.x, y: want.y, width: g.width, height: g.height};
                        }
                    });
                });
                follow.start();
                // (remembered where it was put, not where it first showed: for a start that comes before it is
                // moved or closed)
                const settled = new QTimer();
                settled.singleShot = true;
                settled.interval = 800;
                settled.timeout.connect(function () { remember(w); });
                settled.start();
                w.closed.connect(function () { settled.stop(); });
                w.closed.connect(function () { follow.stop(); });
            });
        }
        // (after the question about the place, which is answered first: the pre-screen may go now)
        callDBus("org.ng.Launch", "/Launch", "org.ng.Launch", "arrived", keyOf(w));
        watch(w);
        remember(w);
    }
}

// which screen the user is working on: a pre-screen of a program never seen before comes up there (ng-launch cannot
// know: on a computer with two screens it took the first one, which was the other, 2026-12-04)
function tellScreen() {
    const screen = workspace.activeScreen;
    if (screen) {
        callDBus("org.ng.Launch", "/Launch", "org.ng.Launch", "screen", String(screen.name));
    }
}
workspace.windowActivated.connect(tellScreen);
workspace.windowActivated.connect(function (w) {
    if (w && w.normalWindow && w.resourceClass != OWN) {
        callDBus("org.ng.Launch", "/Launch", "org.ng.Launch", "activated", keyOf(w));
    }
});
tellScreen();

workspace.windowAdded.connect(added);
workspace.windowList().forEach(function (w) {
    if (w.normalWindow && w.resourceClass != OWN) {
        watch(w);
        remember(w);
    }
});

#!/bin/sh
# qt-ng: a session that is left in the regular way did not fail, however short it was
[ -x /usr/bin/qt-ng ] && exec /usr/bin/qt-ng left

# shellcheck shell=sh
# qt-ng: Fedora's Qt with two corrections for see-through windows, only while the installed Qt is the build they were
# made for. "qt-ng off" switches it off (also from a text console, Ctrl+Alt+F3), "qt-ng status" says what is in use.
if [ -x /usr/bin/qt-ng ] && [ -n "$XDG_RUNTIME_DIR" ] && /usr/bin/qt-ng login >/dev/null 2>&1; then
    case ":$LD_LIBRARY_PATH:" in
    *":$XDG_RUNTIME_DIR/qt-ng:"*) ;;
    *) export LD_LIBRARY_PATH="$XDG_RUNTIME_DIR/qt-ng${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" ;;
    esac
fi

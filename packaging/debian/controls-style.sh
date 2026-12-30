# Chosen with a file in the session's runtime folder and not with QT_QUICK_CONTROLS_STYLE: a Flatpak application is
# handed the variable too, has no such style inside, and did not start (issue 37); the file it cannot see is passed over
if [ -z "$QT_QUICK_CONTROLS_STYLE$QT_QUICK_CONTROLS_CONF" ] && [ -n "$XDG_RUNTIME_DIR" ] && grep -qs "^Variant=Aurora" "${XDG_CONFIG_HOME:-$HOME/.config}/breezengrc" && printf '[Controls]\nStyle=org.kde.breezeng\n' > "$XDG_RUNTIME_DIR/breeze-ng-controls.conf"; then export QT_QUICK_CONTROLS_CONF="$XDG_RUNTIME_DIR/breeze-ng-controls.conf"; fi

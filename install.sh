#!/bin/sh
set -eu

REPO_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
BIN_DIR="$HOME/.local/bin"
BIN="$BIN_DIR/seecopy"
AUTOSTART_DIR="$HOME/.config/autostart"
DESKTOP="$AUTOSTART_DIR/seecopy.desktop"
SRC="$REPO_DIR/seecopy.c"
PREBUILT="$REPO_DIR/seecopy"

usage() {
    echo "Usage: $0 [--build | --uninstall]"
    echo "  (no args)    Install binary, enable login autostart, and start now"
    echo "  --build      Force rebuild from seecopy.c before installing"
    echo "  --uninstall  Stop SeeCopy and remove installed binary and autostart entry"
}

if [ "${1:-}" = "-h" ] || [ "${1:-}" = "--help" ]; then
    usage
    exit 0
fi

if [ "${1:-}" = "--uninstall" ]; then
    pkill -x seecopy 2>/dev/null || true
    rm -f "$BIN" "$DESKTOP"
    echo "SeeCopy stopped and removed."
    exit 0
fi

FORCE_BUILD=0
if [ "${1:-}" = "--build" ]; then
    FORCE_BUILD=1
elif [ -n "${1:-}" ]; then
    usage >&2
    exit 1
fi

can_use_prebuilt() {
    [ "$FORCE_BUILD" -eq 0 ] &&
    [ "$(uname -m)" = "x86_64" ] &&
    [ -f "$PREBUILT" ] &&
    [ -x "$PREBUILT" ] &&
    ! (command -v ldd >/dev/null 2>&1 && ldd "$PREBUILT" 2>/dev/null | grep -q "not found")
}

if [ "${XDG_SESSION_TYPE:-}" = "wayland" ]; then
    echo "Warning: Wayland session detected. SeeCopy only watches X11 CLIPBOARD changes." >&2
fi

if can_use_prebuilt; then
    echo "Using prebuilt x86_64 binary."
else
    if ! command -v gcc >/dev/null 2>&1; then
        echo "Error: gcc not found. Install build dependencies first:" >&2
        echo "  sudo apt install gcc libxcb1-dev libxcb-xfixes0-dev" >&2
        exit 1
    fi
    echo "Building from source..."
    if ! gcc -Os -std=c11 -Wall -Wextra -Werror \
        -ffunction-sections -fdata-sections -fno-asynchronous-unwind-tables \
        -Wl,--gc-sections -Wl,--build-id=none -Wl,-z,noseparate-code -s \
        "$SRC" -lxcb -lxcb-xfixes -o "$PREBUILT"; then
        echo "Error: build failed. On Ubuntu/Debian install:" >&2
        echo "  sudo apt install gcc libxcb1-dev libxcb-xfixes0-dev" >&2
        exit 1
    fi
fi

# Stop any running instance so the binary can be replaced cleanly.
pkill -x seecopy 2>/dev/null || true

install -Dm755 "$PREBUILT" "$BIN"

mkdir -p "$AUTOSTART_DIR"
cat > "$DESKTOP" <<EOF
[Desktop Entry]
Type=Application
Name=SeeCopy
Comment=Minimal X11 clipboard copy indicator
Exec=$BIN
Terminal=false
OnlyShowIn=GNOME;XFCE;LXDE;LXQt;MATE;Cinnamon;
X-GNOME-Autostart-enabled=true
EOF

echo "Installed: $BIN"
echo "Autostart: $DESKTOP"

if [ -n "${DISPLAY:-}" ]; then
    if command -v setsid >/dev/null 2>&1; then
        setsid "$BIN" </dev/null >/dev/null 2>&1 &
    else
        nohup "$BIN" </dev/null >/dev/null 2>&1 &
    fi
    sleep 0.2
    if pgrep -x seecopy >/dev/null 2>&1; then
        echo "SeeCopy is now running (PID $(pgrep -x seecopy | head -n 1))."
    else
        echo "Warning: SeeCopy exited immediately. Check DISPLAY=$DISPLAY and XFIXES support." >&2
        exit 1
    fi
else
    echo "DISPLAY is not set; SeeCopy will start automatically on your next X11 login."
fi

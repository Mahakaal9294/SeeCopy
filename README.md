# SeeCopy

A tiny, privacy-first copy indicator for Ubuntu (X11), written in C using only `libxcb` and `libxcb-xfixes`.

When the `CLIPBOARD` selection changes, SeeCopy briefly shows a small rounded **"Copied"** toast with a green checkmark near the mouse pointer for **700 ms**. It never steals focus, is click-through, and **never reads, stores, or logs copied content**.

## Quick Start (Ubuntu / Debian X11)

Clone and run the installer (uses the prebuilt `x86_64` binary when compatible, or builds from source; enables login autostart; and starts it immediately):

```bash
git clone https://github.com/Mahakaal9294/SeeCopy.git
cd SeeCopy
./install.sh
```

Or just run the prebuilt binary directly without installing (requires `libxcb1` and `libxcb-xfixes0`, both preinstalled on standard Ubuntu desktops):

```bash
./seecopy
```

## Build from Source

If you prefer to compile it yourself (or are on a different CPU architecture):

```bash
sudo apt install gcc libxcb1-dev libxcb-xfixes0-dev
make
```

Or with `./install.sh --build` / directly via `gcc`:

```bash
gcc -Os -std=c11 -Wall -Wextra -Werror \
    -ffunction-sections -fdata-sections -fno-asynchronous-unwind-tables \
    -Wl,--gc-sections -Wl,--build-id=none -Wl,-z,noseparate-code -s \
    seecopy.c -lxcb -lxcb-xfixes -o seecopy
```

## Usage

```bash
# Run detached in the background manually
setsid ~/.local/bin/seecopy </dev/null >/dev/null 2>&1 &

# Check if running
pgrep -a seecopy

# Stop cleanly (SIGTERM)
pkill -x seecopy

# Uninstall (stops process, removes binary and autostart entry)
./install.sh --uninstall
```

Autostart is configured via `~/.config/autostart/seecopy.desktop`, so SeeCopy starts automatically whenever you log in to an X11 desktop session.

## Specs

Measured on Ubuntu X11 (GNOME Shell / Mutter, 1920×1080, 24-bit depth):

| Metric | Value |
|---|---|
| Source | Single file (`seecopy.c`), C11, no config, no threads |
| Binary size | **14,384 bytes** stripped (`x86_64`, glibc ≥ 2.34) |
| Direct libraries | `libxcb`, `libxcb-xfixes`, `libc` (no GUI toolkit) |
| Resident (`VmRSS`) | **1,968 kB** idle |
| Private (`Clean + Dirty`) | **220 kB** idle (`192 kB` anonymous) |
| PSS | **246 kB** idle |
| Idle CPU / wakeups | **0** ticks, **0** context switches (`poll(fd, 1, -1)`) |
| Own heap allocations | **0** (`free()` only for libxcb-returned replies/events) |
| Popup | `86×30 px` rounded pill, `7x14bold` (fallback: `fixed`), 700 ms |

## Notes & Limitations

- **X11 only:** does not track native Wayland clipboard copies.
- **Clipboard managers:** if a clipboard manager takes ownership of `CLIPBOARD` when an app closes, XFixes reports a selection-owner change that cannot be distinguished from a user copy without reading the selection data.
- **Multi-monitor:** pointer clamping uses the combined X screen bounds (no RandR dependency).
- **Prebuilt binary:** compiled for `x86_64` Linux (requires glibc ≥ 2.34, e.g. Ubuntu 22.04+). Other systems will automatically build from source when using `./install.sh`.
- **Autostart scope:** `OnlyShowIn` covers GNOME, XFCE, LXDE, LXQt, MATE, and Cinnamon. Remove that line in `~/.config/autostart/seecopy.desktop` for other X11 window managers.

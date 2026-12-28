CC      ?= gcc
PREFIX  ?= $(HOME)/.local
BINDIR  ?= $(PREFIX)/bin
AUTOSTART_DIR ?= $(HOME)/.config/autostart
CFLAGS  ?= -Os -std=c11 -Wall -Wextra -Werror \
           -ffunction-sections -fdata-sections -fno-asynchronous-unwind-tables
LDFLAGS ?= -Wl,--gc-sections -Wl,--build-id=none -Wl,-z,noseparate-code -s
LDLIBS  ?= -lxcb -lxcb-xfixes

.PHONY: all install autostart uninstall clean

all: seecopy

seecopy: seecopy.c
	$(CC) $(CFLAGS) seecopy.c $(LDFLAGS) $(LDLIBS) -o $@

install: seecopy
	install -Dm755 seecopy "$(DESTDIR)$(BINDIR)/seecopy"

autostart: install
	mkdir -p "$(AUTOSTART_DIR)"
	printf '%s\n' \
		'[Desktop Entry]' \
		'Type=Application' \
		'Name=SeeCopy' \
		'Comment=Minimal X11 clipboard copy indicator' \
		'Exec=$(BINDIR)/seecopy' \
		'Terminal=false' \
		'OnlyShowIn=GNOME;XFCE;LXDE;LXQt;MATE;Cinnamon;' \
		'X-GNOME-Autostart-enabled=true' \
		> "$(AUTOSTART_DIR)/seecopy.desktop"

uninstall:
	-pkill -x seecopy 2>/dev/null
	rm -f "$(DESTDIR)$(BINDIR)/seecopy" "$(AUTOSTART_DIR)/seecopy.desktop"

clean:
	rm -f seecopy

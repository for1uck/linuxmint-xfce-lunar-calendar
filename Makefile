CC ?= cc
PKGS := libxfce4panel-2.0 libxfce4ui-2 gtk+-3.0
MULTIARCH := $(shell dpkg-architecture -qDEB_HOST_MULTIARCH 2>/dev/null || echo x86_64-linux-gnu)

CFLAGS += -O2 -Wall -fPIC $(shell pkg-config --cflags $(PKGS))
LIBS := $(shell pkg-config --libs $(PKGS))

PREFIX ?= /usr
PLUGIN_DIR := $(PREFIX)/lib/$(MULTIARCH)/xfce4/panel/plugins
DESKTOP_DIR := $(PREFIX)/share/xfce4/panel/plugins

all: liblunarcalendar.so

liblunarcalendar.so: src/xfce-lunar-calendar-plugin.c src/lunar_data.h
	$(CC) $(CFLAGS) -shared -o $@ $< $(LIBS)

install: liblunarcalendar.so
	install -d $(DESTDIR)$(PLUGIN_DIR) $(DESTDIR)$(DESKTOP_DIR)
	install -m755 liblunarcalendar.so $(DESTDIR)$(PLUGIN_DIR)/
	install -m644 data/lunarcalendar.desktop $(DESTDIR)$(DESKTOP_DIR)/

uninstall:
	rm -f $(DESTDIR)$(PLUGIN_DIR)/liblunarcalendar.so
	rm -f $(DESTDIR)$(DESKTOP_DIR)/lunarcalendar.desktop

clean:
	rm -f liblunarcalendar.so

.PHONY: all install uninstall clean

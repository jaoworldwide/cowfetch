CC ?= cc
CFLAGS ?= -O2 -static -Wall -Wextra
PREFIX ?= /usr/local

.PHONY: all install uninstall clean

all: cowfetch

cowfetch: cowfetch.c
	$(CC) -std=c99 $(CFLAGS) $(LDFLAGS) -o $@ cowfetch.c

install: cowfetch
	install -Dm755 cowfetch $(DESTDIR)$(PREFIX)/bin/cowfetch

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/cowfetch

clean:
	rm -f cowfetch

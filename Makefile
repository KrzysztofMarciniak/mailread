CC ?= cc
CFLAGS ?= -O2
CFLAGS += -std=c89 -pedantic -Wall -Wextra
PREFIX ?= /usr/local

mr: mr.c
	$(CC) $(CFLAGS) -o $@ mr.c

install: mr
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 755 mr $(DESTDIR)$(PREFIX)/bin/mr

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/mr

clean:
	rm -f mr

.PHONY: install uninstall clean

CC ?= cc
CFLAGS ?= -O2
CFLAGS += -std=c89 -pedantic -Wall -Wextra
PREFIX ?= /usr/local

OBJ = main.o mbox.o decode.o view.o

mr: $(OBJ)
	$(CC) $(LDFLAGS) -o $@ $(OBJ)

$(OBJ): mr.h

.c.o:
	$(CC) $(CFLAGS) -c $<

install: mr
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 755 mr $(DESTDIR)$(PREFIX)/bin/mr

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/mr

clean:
	rm -f mr $(OBJ)

.PHONY: install uninstall clean

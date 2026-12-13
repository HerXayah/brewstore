# Host tools. catalog_lint: brewstore's catalogue parser as a command, for
# brewstore-repo's CI.
CC ?= gcc
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -O2
CPPFLAGS += -I../source
CATALOG_SOURCES := ../source/catalog.c ../source/manifest.c ../source/json_util.c ../source/path_safe.c

.PHONY: all clean
all: catalog_lint

catalog_lint: catalog_lint.c $(CATALOG_SOURCES) ../source/catalog.h ../source/manifest.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ catalog_lint.c $(CATALOG_SOURCES)

clean:
	rm -f catalog_lint

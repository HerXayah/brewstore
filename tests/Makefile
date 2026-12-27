CC ?= gcc
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -g -O1 \
	-fsanitize=address,undefined -fno-omit-frame-pointer
CPPFLAGS += -I../source
SOURCES := ../source/manifest.c ../source/json_util.c ../source/path_safe.c ../source/catalog.c
HEADERS := ../source/manifest.h ../source/json_util.h ../source/path_safe.h ../source/catalog.h ../source/jsmn.h

.PHONY: test clean

test: test_catalog test_kaihen_libs test_extract test_version test_file_list test_install_record test_depends test_install test_app_files test_tls_errors test_catalog_messages
	./test_version
	./test_catalog
	./test_kaihen_libs
	./test_extract
	./test_file_list
	./test_install_record
	./test_depends
	./test_install
	./test_app_files
	./test_tls_errors
	./test_catalog_messages

test_catalog: test_catalog.c $(SOURCES) $(HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ test_catalog.c $(SOURCES)

test_kaihen_libs: test_kaihen_libs.c ../source/kaihen_libs.c ../source/kaihen_libs.h ../source/json_util.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ test_kaihen_libs.c ../source/kaihen_libs.c ../source/json_util.c

EXTRACT_SOURCES := ../source/archive.c ../source/zip.c ../source/path_safe.c \
	../source/kaihen_libs.c ../source/json_util.c
test_extract: test_extract.c $(EXTRACT_SOURCES) ../source/archive.h ../source/zip.h
	$(CC) $(CPPFLAGS) -D_DEFAULT_SOURCE $(CFLAGS) -o $@ test_extract.c $(EXTRACT_SOURCES) -lminizip -llzma -lz

test_version: test_version.c ../source/version.c ../source/version.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ test_version.c ../source/version.c

test_file_list: test_file_list.c ../source/file_list.c ../source/file_list.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ test_file_list.c ../source/file_list.c

test_install_record: test_install_record.c ../source/install_record.c ../source/install_record.h
	$(CC) $(CPPFLAGS) -D_DEFAULT_SOURCE $(CFLAGS) -o $@ test_install_record.c ../source/install_record.c

test_depends: test_depends.c ../source/depends.c ../source/depends.h ../source/manifest.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ test_depends.c ../source/depends.c

INSTALL_SOURCES := ../source/install.c $(EXTRACT_SOURCES) ../source/file_list.c
test_install: test_install.c $(INSTALL_SOURCES) ../source/install.h
	$(CC) $(CPPFLAGS) -D_DEFAULT_SOURCE $(CFLAGS) -o $@ test_install.c $(INSTALL_SOURCES) -lminizip -llzma -lz

APP_FILES_SOURCES := ../source/migrate.c ../source/nro.c ../source/test_repo.c \
	../source/github.c ../source/repos.c ../source/json_util.c ../source/file_list.c
test_app_files: test_app_files.c $(APP_FILES_SOURCES) ../source/migrate.h ../source/nro.h ../source/test_repo.h
	$(CC) $(CPPFLAGS) -D_DEFAULT_SOURCE $(CFLAGS) -o $@ test_app_files.c $(APP_FILES_SOURCES)

test_tls_errors: test_tls_errors.c ../source/tls_errors.c ../source/tls_errors.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ test_tls_errors.c ../source/tls_errors.c

test_catalog_messages: test_catalog_messages.c ../source/catalog_messages.c ../source/catalog_messages.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ test_catalog_messages.c ../source/catalog_messages.c

clean:
	rm -f test_catalog test_kaihen_libs test_extract test_version test_file_list test_install_record test_depends test_install test_app_files test_tls_errors test_catalog_messages

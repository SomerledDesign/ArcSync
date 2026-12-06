CC      ?= cc
CFLAGS  ?= -std=c99 -Os -Wall -Wextra -Werror -fno-exceptions -D_DARWIN_C_SOURCE
LDFLAGS ?= -lsqlite3 -lm -framework CoreFoundation -framework ImageIO -framework CoreGraphics
PREFIX  ?= /usr/local

UNAME_M := $(shell uname -m)
ifeq ($(UNAME_M),arm64)
  BANNER_S := src/banner.s
else ifeq ($(UNAME_M),x86_64)
  BANNER_S := src/banner_x86_64.s
else
  $(error unsupported arch $(UNAME_M); need arm64 or x86_64 Darwin)
endif

SRCS := src/main.c src/args.c src/util.c src/fs_dir.c src/copy.c src/thumbs.c src/html.c src/iso.c src/pipeline.c src/photos_db.c src/demo.c
OBJS := $(SRCS:.c=.o) src/banner.o

.PHONY: all clean strip install uninstall check-size test dist help

all: arcsync

arcsync: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS)

src/%.o: src/%.c src/arcsync.h
	$(CC) $(CFLAGS) -c -o $@ $<

src/banner.o: $(BANNER_S)
	$(CC) -c -o $@ $(BANNER_S)

strip: arcsync
	strip -x arcsync

check-size: strip
	@sz=$$(stat -f%z arcsync); \
	echo "arcsync stripped size: $$sz bytes (limit $$((233*1024)))"; \
	if [ "$$sz" -gt $$((233*1024)) ]; then \
	  echo "FAIL: exceeds 233 KiB"; exit 1; \
	fi

install: arcsync
	install -d $(PREFIX)/bin
	install -m 755 arcsync $(PREFIX)/bin/arcsync
	install -d $(PREFIX)/share/man/man1
	-install -m 644 man/arcsync.1 $(PREFIX)/share/man/man1/arcsync.1

uninstall:
	rm -f $(PREFIX)/bin/arcsync
	rm -f $(PREFIX)/share/man/man1/arcsync.1

test: arcsync
	./arcsync --version >/dev/null
	./arcsync --help >/dev/null
	./arcsync -n --dir testdata/vacation --media none --out /tmp/arcsync-test.iso
	./arcsync --dir testdata/vacation --media none --force --out /tmp/arcsync-test.iso
	@test -f /tmp/arcsync-test.iso
	@MNT=$$(hdiutil attach -nobrowse /tmp/arcsync-test.iso | awk '/\/Volumes\//{print $$NF; exit}'); \
	  test -n "$$MNT"; \
	  test -f "$$MNT/index.html"; \
	  test -d "$$MNT/media"; \
	  hdiutil detach "$$MNT" >/dev/null; \
	  echo "make test: ISO mount OK"
	@# v1.2: --out-dir (folder output, verify, refuses to overwrite)
	rm -rf /tmp/arcsync-test-dir
	./arcsync -q --dir testdata/vacation --out-dir /tmp/arcsync-test-dir --verify
	@test -f /tmp/arcsync-test-dir/index.html && test -f /tmp/arcsync-test-dir/manifest.tsv
	@test $$(find /tmp/arcsync-test-dir/media -type f | wc -l) -eq 8
	@if ./arcsync -q --dir testdata/vacation --out-dir /tmp/arcsync-test-dir 2>/dev/null; then \
	  echo "FAIL: --out-dir overwrote"; exit 1; else echo "make test: --out-dir no-clobber OK"; fi
	@# v1.2: --split whole-set index (tiny fake disc via ARCSYNC_MEDIA_BYTES)
	rm -rf /tmp/arcsync-test-split /tmp/arcsync-test-split-*.iso /tmp/arcsync-test-discs
	@mkdir -p /tmp/arcsync-test-split/trip; cp testdata/vacation/beach/*.jpg /tmp/arcsync-test-split/trip/; \
	  for i in 1 2 3 4 5 6; do dd if=/dev/zero of=/tmp/arcsync-test-split/trip/big$$i.jpg bs=1024 count=300 2>/dev/null; \
	    touch -t 20260$${i}011200 /tmp/arcsync-test-split/trip/big$$i.jpg; done
	ARCSYNC_MEDIA_BYTES=1300000 ./arcsync -q --dir /tmp/arcsync-test-split --media cd --split \
	  --thumb-size 96 --verify --out /tmp/arcsync-test-split.iso
	@test -f /tmp/arcsync-test-split-1.iso && test -f /tmp/arcsync-test-split-2.iso
	@MNT=$$(hdiutil attach -readonly -nobrowse /tmp/arcsync-test-split-2.iso | awk '/\/Volumes\//{print $$NF; exit}'); \
	  test -n "$$MNT"; ok=1; \
	  test -f "$$MNT/set.html" || ok=0; \
	  grep -q 'Disc 1 of' "$$MNT/set.html" || ok=0; \
	  grep -q 'this disc' "$$MNT/set.html" || ok=0; \
	  test $$(ls "$$MNT/thumbs" | wc -l) -eq 10 || ok=0; \
	  test $$(grep -c . "$$MNT/set.tsv") -eq 11 || ok=0; \
	  hdiutil detach "$$MNT" >/dev/null; \
	  test $$ok = 1 && echo "make test: split whole-set index OK"
	ARCSYNC_MEDIA_BYTES=1300000 ./arcsync -q --dir /tmp/arcsync-test-split --media cd --split \
	  --thumb-size 96 --out-dir /tmp/arcsync-test-discs
	@test -f /tmp/arcsync-test-discs/disc-1/set.html && test -f /tmp/arcsync-test-discs/disc-2/set.html
	@test $$(ls /tmp/arcsync-test-discs/disc-1/thumbs | wc -l) -eq 10
	@echo "make test: split --out-dir OK"

clean:
	rm -f arcsync $(OBJS) src/banner.o

help:
	@echo "targets: all strip check-size test install uninstall clean"

CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -std=gnu99
SRC = src/decimator.c src/nco.c src/rtlsrc.c src/spyserver.c src/main.c
LDLIBS = -lm -lpthread

build/rtl_tcp_plus: $(SRC) src/*.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ $(SRC) $(LDLIBS)

all: build/rtl_tcp_plus

build/test_dsp: tests/test_dsp.c src/decimator.c src/nco.c src/decimator.h src/nco.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tests/test_dsp.c src/decimator.c src/nco.c $(LDLIBS)

build/bench: tests/bench.c src/decimator.c src/nco.c src/decimator.h src/nco.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tests/bench.c src/decimator.c src/nco.c $(LDLIBS)

bench: build/bench
	./build/bench

test: build/test_dsp
	./build/test_dsp

PREFIX ?= /usr/local

install: build/rtl_tcp_plus
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 755 build/rtl_tcp_plus $(DESTDIR)$(PREFIX)/bin/rtl_tcp_plus

clean:
	rm -rf build

.PHONY: all test bench install clean

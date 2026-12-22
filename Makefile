CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -std=gnu99
LDLIBS = -lm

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

clean:
	rm -rf build

.PHONY: test bench clean

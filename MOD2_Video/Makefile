CC ?= cc
CFLAGS ?= -O2 -std=c99 -Wall -Wextra -Werror
ENGINE := engine/video.c engine/dsp.c engine/render.c
.PHONY: all test clean
all: build/test build/libmod2video.so
build:
	mkdir -p build
build/test: tests/test.c $(ENGINE) | build
	$(CC) $(CFLAGS) -Iengine $^ -o $@
build/libmod2video.so: engine/preview.c $(ENGINE) | build
	$(CC) $(CFLAGS) -shared -fPIC $^ -o $@
test: build/test
	./build/test
clean:
	rm -rf build

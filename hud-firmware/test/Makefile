# Host tests for components/hudcore. Plain gcc, no ESP-IDF needed:  make -C hud-firmware/test
# Once with the default options and once with German texts and camera warnings.
CC ?= cc
CFLAGS = -std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -I../components/hudcore
SRC = test_core.c $(wildcard ../components/hudcore/*.c)
DEPS = $(SRC) $(wildcard ../components/hudcore/*.h)

test: build/test_default build/test_options
	./build/test_default
	./build/test_options

build/test_default: $(DEPS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ $(SRC)

build/test_options: $(DEPS)
	@mkdir -p build
	$(CC) $(CFLAGS) -DCONFIG_HUD_GERMAN -DCONFIG_HUD_CAMERA_WARNINGS -o $@ $(SRC)

clean:
	rm -rf build

.PHONY: test clean

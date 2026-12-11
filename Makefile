# Host-side targets. The device build runs in Docker: see scripts/build.sh.

CC ?= gcc
TEST_BIN = build/test_timecontrol

.PHONY: test build clean

test:
	mkdir -p build
	$(CC) -std=gnu99 -Wall -Wextra -Isrc/common tests/test_timecontrol.c src/common/timecontrol.c -o $(TEST_BIN)
	./$(TEST_BIN)

build:
	scripts/build.sh

clean:
	rm -rf build dist

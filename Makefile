# PC test build (the Vita build is in vita/CMakeLists.txt)
#   make test    - headless test with OSMesa: checks the game and writes screenshots to shots/
SRC = src/mesh.c src/grade.c src/tex.c src/world.c src/actors.c src/audio.c src/hud.c src/env.c src/peds.c src/foot.c src/game.c
CFLAGS = -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -std=gnu99
LIBS = -lm -lpthread

lspv_test: $(SRC) tests/headless.c src/*.h
	$(CC) $(CFLAGS) -fsanitize=address,undefined -o lspv_test $(SRC) tests/headless.c -lOSMesa $(LIBS)

test: lspv_test
	ASAN_OPTIONS=detect_leaks=0 ./lspv_test shots

clean:
	rm -f lspv_test
.PHONY: test clean

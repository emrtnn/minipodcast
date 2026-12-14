CC   = gcc
PKGS = libavformat libavcodec libavutil libavfilter libswresample
SRC  = main.c

# make            debug build: no optimization, sanitizers, full debug info
# make BUILD=release
BUILD ?= debug

WARNINGS = -Wall -Wextra -Wpedantic -Wshadow -Wformat=2 -Wstrict-prototypes \
           -Wmissing-prototypes -Wnull-dereference
CFLAGS   = -std=gnu17 $(WARNINGS) -isystem $(MA_DIR) $(shell pkg-config --cflags $(PKGS))
LDLIBS   = $(shell pkg-config --libs $(PKGS)) -lpthread -lm

MA_DIR = vendor/miniaudio
MA_CFLAGS = -std=gnu17 -O2 -g
OBJ_DIR = $(dir $(TARGET))obj
MA_OBJ = $(OBJ_DIR)/miniaudio.o

ifeq ($(BUILD),release)
  TARGET  = bin/release/minipodcast
  CFLAGS += -O2 -g -DNDEBUG
else
  TARGET   = bin/minipodcast
  SANITIZE = -fsanitize=address,undefined -fno-sanitize-recover=all
  CFLAGS  += -O0 -g3 -fno-omit-frame-pointer $(SANITIZE)
  LDFLAGS += $(SANITIZE)
endif

all: $(TARGET) compile_flags.txt

# Tells clangd which flags to use, so the editor sees the same errors as gcc.
compile_flags.txt: Makefile
	printf '%s\n' -std=gnu17 -isystem $(MA_DIR) $(WARNINGS) $(shell pkg-config --cflags $(PKGS)) > $@

$(TARGET): $(SRC) $(MA_OBJ) Makefile
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(SRC) $(MA_OBJ) -o $@ $(LDFLAGS) $(LDLIBS)

$(MA_OBJ): $(MA_DIR)/miniaudio.c $(MA_DIR)/miniaudio.h
	mkdir -p $(dir $@)
	$(CC) $(MA_CFLAGS) -c $< -o $@

TONE_TARGET = $(dir $(TARGET))tone

tone: $(TONE_TARGET)

$(TONE_TARGET): tone.c $(MA_OBJ) Makefile
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $< $(MA_OBJ) -o $@ $(LDFLAGS) -lpthread -lm

run: $(TARGET)
	./$(TARGET) testfiles/test.webm

debug: $(TARGET)
	gdb --args ./$(TARGET) testfiles/test.webm

lint: compile_flags.txt
	clang-tidy $(SRC) --quiet
	cppcheck --enable=warning,style,performance,portability \
	  --suppress=missingIncludeSystem --inline-suppr --quiet --error-exitcode=1 $(SRC)

format:
	clang-format -i $(SRC)

clean:
	rm -rf bin compile_flags.txt

.PHONY: all run debug lint format clean tone

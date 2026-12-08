CC   = gcc
PKGS = libavformat libavcodec libavutil libavfilter libswresample
SRC  = main.c

# make            debug build: no optimization, sanitizers, full debug info
# make BUILD=release
BUILD ?= debug

WARNINGS = -Wall -Wextra -Wpedantic -Wshadow -Wformat=2 -Wstrict-prototypes \
           -Wmissing-prototypes -Wnull-dereference
CFLAGS   = -std=gnu17 $(WARNINGS) $(shell pkg-config --cflags $(PKGS))
LDLIBS   = $(shell pkg-config --libs $(PKGS))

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

$(TARGET): $(SRC) Makefile
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(SRC) -o $@ $(LDFLAGS) $(LDLIBS)

# Tells clangd which flags to use, so the editor sees the same errors as gcc.
compile_flags.txt: Makefile
	printf '%s\n' -std=gnu17 $(WARNINGS) $(shell pkg-config --cflags $(PKGS)) > $@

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

.PHONY: all run debug lint format clean

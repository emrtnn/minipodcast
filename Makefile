CC = gcc
CFLAGS = -O2 -g -Wall -Wextra $(shell pkg-config --cflags libavformat libavcodec libavutil libavfilter)
LDLIBS = $(shell pkg-config --libs libavformat libavcodec libavutil libavfilter)

TARGET = bin/minipodcast
SRC = main.c

all: $(TARGET)

$(TARGET): $(SRC)
	mkdir -p bin
	$(CC) $(CFLAGS) $< -o $@ $(LDLIBS)


clean:
	rm -rf bin

.PHONY: all clean

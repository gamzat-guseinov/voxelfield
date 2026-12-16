CC      ?= gcc
TARGET  = voxelfield
SRC     = main.c map.c maps_small.c maps_big.c world.c render.c audio.c post.c camfx.c glass.c
CFLAGS  = -O2 -std=gnu11 -Wall -Wextra $(shell sdl2-config --cflags)
LDFLAGS = $(shell sdl2-config --libs) -lm

ifeq ($(OS),Windows_NT)
	LDFLAGS += -lopengl32 -lws2_32
	TARGET := voxelfield.exe
else ifeq ($(shell uname),Darwin)
	LDFLAGS += -framework OpenGL
else
	LDFLAGS += -lGL
endif

.PHONY: all run clean

all: $(TARGET)

$(TARGET): $(SRC) $(wildcard *.h) $(wildcard *.inc)
	$(CC) $(CFLAGS) $(SRC) -o $@ $(LDFLAGS)

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f voxelfield voxelfield.exe

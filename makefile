CFLAGS=-std=c17 -Wall -Wextra -Werror
TARGET= chip8
all:
		gcc chip8.c -o $(TARGET) $(CFLAGS) `sdl2-config --cflags --libs`
run: all
			SDL_VIDEODRIVER=x11 ./$(TARGET)

# Galagatris Makefile  (needs raylib 5.0+ installed)
#   Linux:   sudo apt install libraylib-dev   (or build raylib from source)
#   macOS:   brew install raylib
#   Windows: use w64devkit / MinGW with raylib installed, then `make`
CXX     ?= g++
CXXFLAGS += -std=c++17 -Wall -Wextra -O2
TARGET   = galagatris
SRC      = src/main.cpp

ifeq ($(OS),Windows_NT)
    TARGET := $(TARGET).exe
    LDLIBS  = -lraylib -lopengl32 -lgdi32 -lwinmm
else
    UNAME := $(shell uname -s)
    ifeq ($(UNAME),Darwin)
        CXXFLAGS += -I/opt/homebrew/include -I/usr/local/include
        LDFLAGS += -L/opt/homebrew/lib -L/usr/local/lib
        LDLIBS  = -lraylib -framework OpenGL -framework Cocoa -framework IOKit -framework CoreVideo
    else
        CXXFLAGS += $(shell pkg-config --cflags raylib 2>/dev/null)
        LDLIBS  = $(shell pkg-config --libs raylib 2>/dev/null || echo -lraylib -lGL -lm -lpthread -ldl -lrt -lX11)
    endif
endif

all: $(TARGET)

$(TARGET): $(SRC)
	$(CXX) $(CXXFLAGS) $(SRC) -o $(TARGET) $(LDFLAGS) $(LDLIBS)

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f galagatris galagatris.exe

.PHONY: all run clean

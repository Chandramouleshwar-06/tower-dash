# Tower Dash - C++17 / SFML 3.0 build
# Use with MinGW make:   mingw32-make        (build)
#                        mingw32-make run    (build + run)
#                        mingw32-make clean
#
# The bundled toolchain in ./toolchain (WinLibs GCC 14.2.0 UCRT) matches the
# compiler SFML 3.0.0's prebuilt Windows binaries were made with.

SHELL := cmd.exe

ifneq ($(wildcard toolchain/mingw64/bin/g++.exe),)
  CXX := toolchain/mingw64/bin/g++.exe
else
  CXX := g++
endif

CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -I SFML/include -MMD -MP
LDFLAGS  := -L SFML/lib
LDLIBS   := -lsfml-graphics -lsfml-window -lsfml-audio -lsfml-system

SRC := $(wildcard src/*.cpp)
OBJ := $(patsubst src/%.cpp,build/%.o,$(SRC))
DEP := $(OBJ:.o=.d)
BIN := main.exe

all: $(BIN)

$(BIN): $(OBJ)
	$(CXX) $(OBJ) -o $@ $(LDFLAGS) $(LDLIBS)

build/%.o: src/%.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build:
	if not exist build mkdir build

run: $(BIN)
	$(BIN)

clean:
	if exist build rmdir /S /Q build
	if exist $(BIN) del /Q $(BIN)

.PHONY: all run clean

-include $(DEP)

CXX := g++
CC := gcc
WINDRES := windres
TS := third_party/tree-sitter/lib
CXXFLAGS := -std=c++20 -O3 -DNDEBUG -Wall -Wextra -Wno-missing-field-initializers -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -DNOMINMAX -Isrc -I../lattice/include -I$(TS)/include
CFLAGS := -std=gnu11 -O3 -DNDEBUG -I$(TS)/include -I$(TS)/src -Ithird_party/tree-sitter-java/src
LDFLAGS := -mwindows -static -static-libgcc -static-libstdc++ -L../lattice/build -llattice -ld3d11 -ldxgi -ld3dcompiler -ldwrite -lole32 -luuid -luser32 -lgdi32 -lcomdlg32 -lshell32

BUILD := build
TARGET := $(BUILD)/JavaDecompiler.exe
OBJS := $(addprefix $(BUILD)/,main.o ui.o selection.o search.o scroll.o highlight.o tree_sitter.o tree_sitter_java.o resources.o)
HDRS := $(wildcard src/*.h) ../lattice/include/lattice/lattice.h

all: $(TARGET)

$(TARGET): $(OBJS) ../lattice/build/liblattice.a
	$(CXX) $(OBJS) -o $@ $(LDFLAGS)

$(BUILD)/%.o: src/%.cpp $(HDRS) | $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/tree_sitter.o: $(TS)/src/lib.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/tree_sitter_java.o: third_party/tree-sitter-java/src/parser.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/resources.o: resources.rc assets/icon.ico assets/intervar.ttf assets/third_party/vineflower.jar $(wildcard assets/icons/*.svg) | $(BUILD)
	$(WINDRES) $< -O coff -o $@

$(BUILD):
	mkdir -p $(BUILD)

clean:
	rm -f $(BUILD)/*.o $(TARGET)

.PHONY: all clean

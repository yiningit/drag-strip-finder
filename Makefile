CC = gcc   # Sets the C compiler to use gcc (the GNU Compiler Collection)
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -g -fsanitize=address,undefined -Iinclude
LDFLAGS = -fsanitize=address,undefined -lm

SRC = $(wildcard src/*.c)   # Space-sep list of every .c file inside src/
OBJ = $(SRC:src/%.c=build/%.o)   # Substitution ref that maps each src/<

roadgraph: $(OBJ)   
	$(CC) $^ -o $@ $(LDFLAGS)
# Target executable: roadgraph. $^: the rule's prereqs (OBJ). $@: target name (roadgraph).

build/%.o: src/%.c | build   
	$(CC) $(CFLAGS) -c $< -o $@
# Build any .o file from a matching .c file if the .c file was last modified, ensuring build dir exists.

build:
	mkdir -p build

.PHONY: all clean

all: roadgraph

clean:
	rm -rf build roadgraph

# Compiler flags - CFLAGS
# -std=c11: use the C11 language standard
# -Wall -Wextra -Wpedantic: strict warning checks to catch bugs
# -g: embeds C variable/function names, line numbers into debug info
# -fsanitize=address,undefined: enables AddressSanitizer (memory errors) and UndefinedBehaviorSanitizer (UB)
# -Iinclude: allows us to use "" for our own project headers

# Linker flags - LDFLAGS
# -fsanitise=address: address,undefined: must match CFLAGS (link sanitizer runtimes - remove for release builds)
# -lraylib: -l flag tells the linker to search system dirs for the library file lib<name>.so (shared) or lib<name>.a (static)
# -lm: libm.so is a standard POSIX/C math library (for <math.h> and raylib)
# You could also choose NOT to manually place LDFLAGS after .o files (Line 9),
# instead relying on GNU Make which places $(LDFLAGS) before object files,
# requires you to split flags and libs (LDFLAGS, LDLIBS)
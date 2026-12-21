.PHONY: all clean build test test-e2e format run

# Default target: build using CMake
all: build

# Build using CMake. Incremental: a configure keeps the cache, and build/ is
# not wiped -- `rm -rf build` here threw away the object files (and any
# sanitizer/cross configuration) on every single build.
build:
	cmake -B build -DCMAKE_BUILD_TYPE=Release
	cmake --build build -j$$(nproc)

# Clean build artifacts
clean:
	rm -rf build

# Run the full CTest suite (gtest plus the hand-rolled test binaries).
test:
	ctest --test-dir build --output-on-failure

# Python PTY end-to-end suite (the pre-release gate; same list as CI).
test-e2e:
	./tools/run-e2e.sh

# Format code using clang-format
format:
	find src tests -name '*.cpp' -o -name '*.hpp' | xargs clang-format -i

# Run the program (for quick testing)
run:
	./build/term-ime

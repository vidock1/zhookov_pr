# Short aliases for Unix:  make | make test | make run | make clean
BUILD ?= build

.PHONY: all test run clean

all:
	cmake -S . -B $(BUILD) -DCMAKE_BUILD_TYPE=Release
	cmake --build $(BUILD)

test: all
	ctest --test-dir $(BUILD) --output-on-failure

run: all
	./$(BUILD)/tetris

clean:
	rm -rf $(BUILD)

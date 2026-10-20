CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -Werror -I include

.PHONY: test
test:
	mkdir -p build
	$(CXX) $(CXXFLAGS) test/test_logic.cpp src/settings.cpp -o build/test_logic
	./build/test_logic
	python3 tools/qlc_ws.py --self-test

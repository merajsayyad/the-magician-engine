CXX       := g++
ARCH      ?= -march=native
CXXFLAGS  := -O3 $(ARCH) -std=c++20 -Wall -Wextra -Wpedantic
TARGET    := magician
TEST_BIN  := perft_suite
SRCS      := main.cpp
HEADERS   := src/types.hpp
V11_HDRS  := src/bitboard.hpp src/position.hpp src/movegen.hpp src/perft.hpp

.PHONY: all perft test clean

all: $(TARGET)

$(TARGET): $(SRCS) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(SRCS) -o $(TARGET)

$(TEST_BIN): tests/perft_suite.cpp $(HEADERS) $(V11_HDRS)
	$(CXX) $(CXXFLAGS) tests/perft_suite.cpp -o $(TEST_BIN)

perft: $(TEST_BIN)

test: $(TEST_BIN)
	./$(TEST_BIN)

clean:
	rm -f $(TARGET) $(TEST_BIN) *.o *.d

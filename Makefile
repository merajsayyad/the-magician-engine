CXX         := g++
ARCH        ?= -march=native
CXXFLAGS    := -O3 $(ARCH) -std=c++20 -Wall -Wextra -Wpedantic -pthread
TARGET      := magician
TEST_BIN    := perft_suite
SEARCH_BIN  := search_test
EVAL_BIN    := eval_test
TT_BIN      := tt_test
SRCS        := main.cpp
HEADERS     := src/types.hpp
V11_HDRS    := src/bitboard.hpp src/position.hpp src/movegen.hpp src/perft.hpp
V12_HDRS    := src/search.hpp
V13_HDRS    := src/eval.hpp
V14_HDRS    := src/tt.hpp

.PHONY: all perft test test-search test-eval test-tt clean

all: $(TARGET)

$(TARGET): $(SRCS) $(HEADERS) $(V11_HDRS) $(V12_HDRS) $(V13_HDRS) $(V14_HDRS)
	$(CXX) $(CXXFLAGS) $(SRCS) -o $(TARGET)

$(TEST_BIN): tests/perft_suite.cpp $(HEADERS) $(V11_HDRS)
	$(CXX) $(CXXFLAGS) tests/perft_suite.cpp -o $(TEST_BIN)

perft: $(TEST_BIN)

test: $(TEST_BIN)
	./$(TEST_BIN)

$(SEARCH_BIN): tests/search_suite.cpp $(HEADERS) $(V11_HDRS) $(V12_HDRS) $(V13_HDRS) $(V14_HDRS)
	$(CXX) $(CXXFLAGS) tests/search_suite.cpp -o $(SEARCH_BIN)

test-search: $(SEARCH_BIN)
	./$(SEARCH_BIN)

$(EVAL_BIN): tests/eval_suite.cpp $(HEADERS) $(V11_HDRS) $(V12_HDRS) $(V13_HDRS) $(V14_HDRS)
	$(CXX) $(CXXFLAGS) tests/eval_suite.cpp -o $(EVAL_BIN)

test-eval: $(EVAL_BIN)
	./$(EVAL_BIN)

$(TT_BIN): tests/tt_suite.cpp $(HEADERS) $(V11_HDRS) $(V12_HDRS) $(V13_HDRS) $(V14_HDRS)
	$(CXX) $(CXXFLAGS) tests/tt_suite.cpp -o $(TT_BIN)

test-tt: $(TT_BIN)
	./$(TT_BIN)

clean:
	rm -f $(TARGET) $(TEST_BIN) $(SEARCH_BIN) $(EVAL_BIN) $(TT_BIN) *.o *.d

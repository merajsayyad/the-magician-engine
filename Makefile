CXX      := g++
ARCH     ?= -march=native
CXXFLAGS := -O3 $(ARCH) -std=c++20 -Wall -Wextra -Wpedantic
TARGET   := magician
SRCS     := main.cpp
HEADERS  := src/types.hpp

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(SRCS) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(SRCS) -o $(TARGET)

clean:
	rm -f $(TARGET) *.o *.d

# Compiler
CXX = g++
CC = gcc

# Compiler flags
CXXFLAGS = -Wall -Wextra -std=c++11
CFLAGS = -Wall -Wextra

# Source files
SRCS_CPP = server.cpp
SRCS_C = print_output.c

# Object files
OBJS_CPP = $(SRCS_CPP:.cpp=.o)
OBJS_C = print_output.o
OBJS = $(OBJS_CPP) $(OBJS_C)

# Executable name
TARGET = server

# Default target
all: $(TARGET)

# Link the object files to create the executable
$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $(TARGET) $(OBJS)

# Compile C++ source files into object files
%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Compile C source files into object files
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# Clean up build files
clean:
	rm -f $(OBJS) $(TARGET)

# Phony targets
.PHONY: all clean

CXX := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -O2 -pthread

LIBABBAURORA_DIR := ./libabbaurora
LIBABBAURORA_INC := $(LIBABBAURORA_DIR)/include
LIBABBAURORA_A := $(LIBABBAURORA_DIR)/build/libabbaurora.a

INCLUDES := -I./include -I$(LIBABBAURORA_INC)
LIBS := -pthread

SRCS := src/Config.cpp \
        src/InverterReader.cpp \
        src/FroniusApiServer.cpp \
        src/SunSpecServer.cpp \
        src/main.cpp

OBJS := $(SRCS:.cpp=.o)
TARGET := powerone_fronius

.PHONY: all clean libabbaurora

all: libabbaurora $(TARGET)

libabbaurora:
	@$(MAKE) -C $(LIBABBAURORA_DIR) static

$(TARGET): $(OBJS) $(LIBABBAURORA_A)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -o $@ $(OBJS) $(LIBABBAURORA_A) $(LIBS)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)
	@$(MAKE) -C $(LIBABBAURORA_DIR) clean

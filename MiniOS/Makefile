# MiniOS Makefile - build with `make`, run with `make run`, clean with `make clean`.
CFLAGS  = -Wall -Wextra -std=c11 -O2 -MMD -MP
SRC_DIR = src
BUILD   = build
TARGET  = $(BUILD)/minios
SRCS    = $(wildcard $(SRC_DIR)/*.c)
OBJS    = $(SRCS:$(SRC_DIR)/%.c=$(BUILD)/%.o)
DEPS    = $(OBJS:.o=.d)

.PHONY: all run clean test

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS)
	@echo "Build complete: $(TARGET)"

$(BUILD)/%.o: $(SRC_DIR)/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD):
	mkdir -p $(BUILD)

run: $(TARGET)
	./$(TARGET)

test: $(TARGET)
	sh tests/run_tests.sh

clean:
	rm -f $(BUILD)/*.o $(BUILD)/*.d $(TARGET)

-include $(DEPS)

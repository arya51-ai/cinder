# Cinder — a bytecode-compiled language. Build system.
#
#   make            Optimized release build       -> build/cinder
#   make debug      ASan + GC stress + warnings    -> build/cinder-debug
#   make test       Build and run the test suite
#   make examples   Run every program in examples/
#   make clean      Remove build artifacts

CC       := cc
SRC_DIR  := src
BUILD    := build
SOURCES  := $(wildcard $(SRC_DIR)/*.c)
OBJECTS  := $(patsubst $(SRC_DIR)/%.c,$(BUILD)/%.o,$(SOURCES))

WARNINGS := -Wall -Wextra -Wno-unused-parameter
CFLAGS   := -std=c11 $(WARNINGS) -O2
LDFLAGS  := -lm

TARGET   := $(BUILD)/cinder

.PHONY: all debug test examples clean run

all: $(TARGET)

$(TARGET): $(OBJECTS)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(OBJECTS) -o $@ $(LDFLAGS)
	@echo "Built $@"

$(BUILD)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

# Debug build: AddressSanitizer catches any memory error, and DEBUG_STRESS_GC
# forces a full collection before every allocation to flush out GC bugs.
debug: CFLAGS := -std=c11 $(WARNINGS) -O1 -g -fsanitize=address \
                 -DDEBUG_STRESS_GC
debug: clean-obj
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(SOURCES) -o $(BUILD)/cinder-debug $(LDFLAGS)
	@echo "Built $(BUILD)/cinder-debug (ASan + GC stress)"

test: $(TARGET)
	@bash tests/run_tests.sh $(TARGET)

examples: $(TARGET)
	@for f in examples/*.cin; do \
		echo "── $$f ──"; \
		$(TARGET) $$f; \
		echo ""; \
	done

clean-obj:
	@rm -f $(BUILD)/*.o

clean:
	@rm -rf $(BUILD)
	@echo "Cleaned."

include ../../sdk/p4linux.mk

TARGET := $(BUILD_DIR)/p4init
SOURCES := main.c uart_test.c
HEADERS := uart_test.h

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(SOURCES) $(HEADERS)
	mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SOURCES) $(LDFLAGS) -o $@

clean:
	rm -f $(TARGET)

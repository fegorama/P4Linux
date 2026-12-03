include ../../sdk/p4linux.mk

TARGET := $(BUILD_DIR)/p4init

.PHONY: all clean

all: $(TARGET)

$(TARGET): main.c
	mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) $< $(LDFLAGS) -o $@

clean:
	rm -f $(TARGET)

# PS5: make PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk, then send exec_mem_test.elf to an ELF loader
#      (make test PS5_HOST=<console ip>).
# Linux/FreeBSD host: make host
PS5_HOST ?= ps5
PS5_PORT ?= 9021

ifdef PS5_PAYLOAD_SDK
include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk
endif

CFLAGS := -Wall -O1

all: exec_mem_test.elf

exec_mem_test.elf: exec_mem_test.c
	$(CC) $(CFLAGS) -o $@ $^

host: exec_mem_test.c
	cc $(CFLAGS) -o exec_mem_test_host $^ -lrt

test: exec_mem_test.elf
	$(PS5_DEPLOY) -h $(PS5_HOST) -p $(PS5_PORT) $^

clean:
	rm -f exec_mem_test.elf exec_mem_test_host

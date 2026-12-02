PS5_HOST ?= ps5
PS5_PORT ?= 9021

ifdef PS5_PAYLOAD_SDK
    include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk
else
    $(error PS5_PAYLOAD_SDK is undefined)
endif

ELF := nanodns.elf
OPTIMIZER_ELF := cdnroute-dns.elf
ELF_STRIP := $(firstword $(wildcard $(PS5_PAYLOAD_SDK)/bin/prospero-llvm-strip) \
	$(wildcard $(PS5_PAYLOAD_SDK)/bin/prospero-strip))

CFLAGS := -Wall -Wextra -Werror -O2 -std=c11 -DPLATFORM_PS5=1
LDLIBS := -lSceNet

all: optimizer

.PHONY: basic
basic: $(ELF)

$(ELF): main.c
	$(CC) $(CFLAGS) -o $@ $< $(LDLIBS)
	$(ELF_STRIP) --strip-all $@

.PHONY: optimizer
optimizer:
	$(MAKE) -f optimizer.mk

clean:
	rm -f $(ELF) dist/$(OPTIMIZER_ELF)

test: optimizer
	$(PS5_DEPLOY) -h $(PS5_HOST) -p $(PS5_PORT) dist/$(OPTIMIZER_ELF)

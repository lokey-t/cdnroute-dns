.DEFAULT_GOAL := all
PYTHON ?= python3
HOST_CC ?= cc
OUT ?= dist
NETWORK_PREFIX ?= .deps/network-ps5
JSON_DIR := third_party/cjson
WEB_HEADER := build/web_assets.h
CA_HEADER := build/ca_bundle.h
SRC := $(wildcard src/*.c)
CORE := $(filter-out src/main.c src/web.c,$(SRC))
HEADERS := $(wildcard include/*.h)
HOST_CFLAGS := -Wall -Wextra -Werror -O2 -std=c11 -D_DEFAULT_SOURCE -pthread
COMMON := -Iinclude -I$(JSON_DIR) -Ibuild -DCJSON_NESTING_LIMIT=32
NETWORK_LIBS := $(addprefix $(NETWORK_PREFIX)/lib/lib,curl.a mbedtls.a mbedx509.a mbedcrypto.a everest.a p256m.a)

ifdef PS5_PAYLOAD_SDK
include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk
endif

.PHONY: all host-test clean
all: $(OUT)/cdnroute-dns.elf

$(WEB_HEADER): web/index.html web/app.css web/app.js scripts/embed_web.py
	$(PYTHON) scripts/embed_web.py $@

$(CA_HEADER): $(NETWORK_PREFIX)/cacert.pem scripts/embed_ca.py
	$(PYTHON) scripts/embed_ca.py $< $@

build/cjson-ps5.o: $(JSON_DIR)/cJSON.c $(JSON_DIR)/cJSON.h
	mkdir -p build
	$(CC) -O2 -std=c11 -Wno-unreachable-code-generic-assoc -DCJSON_NESTING_LIMIT=32 -c $< -o $@

$(OUT)/cdnroute-dns.elf: main.c $(SRC) $(HEADERS) $(WEB_HEADER) $(CA_HEADER) build/cjson-ps5.o $(NETWORK_LIBS)
	@test -n "$(PS5_PAYLOAD_SDK)" || { echo "Set PS5_PAYLOAD_SDK before building the PS5 ELF"; exit 1; }
	mkdir -p $(OUT)
	$(CC) -Wall -Wextra -Werror -O2 -std=c11 -DOPT_PS5=1 -DPLATFORM_PS5=1 -DNANODNS_OPTIMIZER=1 $(COMMON) \
	  -I$(NETWORK_PREFIX)/include main.c $(SRC) build/cjson-ps5.o $(NETWORK_LIBS) -o $@

build/host/steam-cdn-optimizer: $(SRC) $(HEADERS) $(WEB_HEADER) $(JSON_DIR)/cJSON.c
	mkdir -p build/host
	$(HOST_CC) $(HOST_CFLAGS) $(COMMON) $(shell pkg-config --cflags libcurl) \
	  $(SRC) $(JSON_DIR)/cJSON.c $(shell pkg-config --libs libcurl) -lm -o $@

build/host/unit: tests/unit.c $(CORE) $(HEADERS) $(JSON_DIR)/cJSON.c
	mkdir -p build/host
	$(HOST_CC) $(HOST_CFLAGS) $(COMMON) $(shell pkg-config --cflags libcurl) \
	  tests/unit.c $(CORE) $(JSON_DIR)/cJSON.c $(shell pkg-config --libs libcurl) -lm -o $@

host-test: build/host/unit build/host/steam-cdn-optimizer
	build/host/unit
	$(PYTHON) tests/test_service.py build/host/steam-cdn-optimizer build/host/unit

clean:
	rm -rf build/host $(WEB_HEADER) $(CA_HEADER) $(OUT)/cdnroute-dns.elf

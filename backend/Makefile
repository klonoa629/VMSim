CC = gcc
CPPFLAGS = -Iinclude
CFLAGS = -std=c17 -Wall -Wextra -Wpedantic -Wconversion

ADDRESS_SRC = src/engine/address.c
ADDRESS_HEADER = include/address.h
PAGE_TABLE_SRC = src/engine/page_table.c
PAGE_TABLE_HEADER = include/page_table.h
TLB_SRC = src/engine/tlb.c
TLB_HEADER = include/tlb.h
SIMULATOR_SRC = src/engine/simulator.c
SIMULATOR_HEADER = include/simulator.h
SIMULATOR_SOURCES = $(SIMULATOR_SRC) $(PAGE_TABLE_SRC) $(TLB_SRC) $(ADDRESS_SRC)
SIMULATOR_HEADERS = $(SIMULATOR_HEADER) $(PAGE_TABLE_HEADER) $(TLB_HEADER) $(ADDRESS_HEADER)
HTTP_SRC = src/http/http_server.c
HTTP_LDLIBS = -lcivetweb -lcjson

.PHONY: all http test

all: build/vmsim-address

http: build/vmsim-http

test: build/test_address build/test_page_table build/test_tlb build/test_simulator
	./build/test_address
	./build/test_page_table
	./build/test_tlb
	./build/test_simulator

build/vmsim-address: src/main.c $(ADDRESS_SRC) $(ADDRESS_HEADER) Makefile | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(ADDRESS_SRC) -o $@

build/test_address: tests/test_address.c $(ADDRESS_SRC) $(ADDRESS_HEADER) Makefile | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(ADDRESS_SRC) -o $@

build/test_page_table: tests/test_page_table.c $(PAGE_TABLE_SRC) $(ADDRESS_SRC) \
                       $(PAGE_TABLE_HEADER) $(ADDRESS_HEADER) Makefile | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(PAGE_TABLE_SRC) $(ADDRESS_SRC) -o $@

build/test_tlb: tests/test_tlb.c $(TLB_SRC) $(TLB_HEADER) Makefile | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(TLB_SRC) -o $@

build/test_simulator: tests/test_simulator.c $(SIMULATOR_SOURCES) $(SIMULATOR_HEADERS) Makefile | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(SIMULATOR_SOURCES) -o $@

build/vmsim-http: $(HTTP_SRC) $(SIMULATOR_SOURCES) $(SIMULATOR_HEADERS) Makefile | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(SIMULATOR_SOURCES) -o $@ $(HTTP_LDLIBS)

build:
	mkdir -p $@

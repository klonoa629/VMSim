CC = gcc
CPPFLAGS = -Iinclude
CFLAGS = -std=c17 -Wall -Wextra -Wpedantic -Wconversion

ADDRESS_SRC = src/engine/address.c
ADDRESS_HEADER = include/address.h

.PHONY: all test

all: build/vmsim-address

test: build/test_address
	./build/test_address

build/vmsim-address: src/main.c $(ADDRESS_SRC) $(ADDRESS_HEADER) Makefile | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(ADDRESS_SRC) -o $@

build/test_address: tests/test_address.c $(ADDRESS_SRC) $(ADDRESS_HEADER) Makefile | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(ADDRESS_SRC) -o $@

build:
	mkdir -p $@
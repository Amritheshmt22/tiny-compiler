CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -O2 -g

SRC = src/lexer.c src/parser.c src/codegen.c src/main.c
OBJ = $(SRC:.c=.o)

all: tinyc

tinyc: $(OBJ)
	$(CC) $(CFLAGS) -o $@ $(OBJ)

%.o: %.c src/tinyc.h
	$(CC) $(CFLAGS) -c -o $@ $<

test: tinyc
	sh tests/run_tests.sh

clean:
	rm -f $(OBJ) tinyc *.s
	rm -f tests/*.s tests/bin/*

.PHONY: all test clean

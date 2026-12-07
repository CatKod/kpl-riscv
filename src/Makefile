CFLAGS = -c -Wall
CC = gcc
PYTHON = python

OBJECTS = main.o parser.o scanner.o reader.o charcode.o token.o error.o \
          symtab.o semantics.o debug.o codegen.o riscv.o

all: kplc

kplc: $(OBJECTS)
	${CC} $(OBJECTS) -o kplc

main.o: main.c
	${CC} ${CFLAGS} main.c

parser.o: parser.c
	${CC} ${CFLAGS} parser.c

scanner.o: scanner.c
	${CC} ${CFLAGS} scanner.c

reader.o: reader.c
	${CC} ${CFLAGS} reader.c

charcode.o: charcode.c
	${CC} ${CFLAGS} charcode.c

token.o: token.c
	${CC} ${CFLAGS} token.c

error.o: error.c
	${CC} ${CFLAGS} error.c

symtab.o: symtab.c
	${CC} ${CFLAGS} symtab.c

semantics.o: semantics.c
	${CC} ${CFLAGS} semantics.c

debug.o: debug.c
	${CC} ${CFLAGS} debug.c

codegen.o: codegen.c
	${CC} ${CFLAGS} codegen.c

riscv.o: riscv.c
	${CC} ${CFLAGS} riscv.c

# Compile every KPL sample, run it, compare with tests/expected.
# Set RARS to a rars.jar path to re-check the no-input cases on real RARS.
test: kplc
	cd .. && ${PYTHON} tools/run_tests.py $(if $(RARS),--rars $(RARS),)

clean:
	rm -f $(OBJECTS) *~ kplc kplc.exe

.PHONY: all test clean

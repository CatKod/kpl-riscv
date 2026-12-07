/*
 * instructions.h -- interface of the code generator towards the parser.
 *
 * The parser never sees a stack machine opcode. It only asks for the effect
 * of an operation, and this layer decides which RISC-V instructions realise
 * it. The names are kept identical to the original stack machine backend so
 * parser.c stays byte for byte unchanged.
 *
 * Instruction* is an opaque handle for a jump whose target is not known yet.
 */

#ifndef __INSTRUCTIONS_H__
#define __INSTRUCTIONS_H__

#include <stdio.h>

#define TRUE 1
#define FALSE 0
#define DC_VALUE 0
#define INT_SIZE 1
#define CHAR_SIZE 1

typedef int WORD;

/* A logical address in the generated program. It is the index of a line in
 * the emitter, and the assembler resolves every jump through a label. */
typedef int CodeAddress;

struct Instruction_;
typedef struct Instruction_ Instruction;

void initCodeBuffer(void);
void printCodeBuffer(void);
void cleanCodeBuffer(void);

int serialize(char* fileName);

#endif

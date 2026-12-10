/*
 * riscv.h -- Direct RISC-V (RV32IM) assembly emitter for the KPL compiler.
 *
 * Uses the native RISC-V hardware stack (sp), frame pointer (s0/fp),
 * return address (ra), argument/return registers (a0-a7), and scratch
 * registers (t0-t6). No software stack machine or .data operand stack.
 */

#ifndef __RISCV_H__
#define __RISCV_H__

#include <stdio.h>
#include "instructions.h"

void rvInit(void);
void rvClean(void);

/* Append one line of assembly. */
void rvEmit(const char *fmt, ...);

/* Append a blank line for readability (collapsed if consecutive). */
void rvEmitBlank(void);

/* Allocate a fresh unique label ID (.L<id>). */
int rvNewLabel(void);

/* Place label .L<id>: at the current position. */
void rvPlaceLabel(int labelId);

/* Index of the next line to be emitted (used for backpatching frame sizes). */
int rvHere(void);

/* Overwrite a previously emitted line at `lineIndex`. Empty string omits it. */
void rvPatchLine(int lineIndex, const char *fmt, ...);

/* Write the complete RISC-V assembly program to `out`. */
void rvPrint(FILE *out);

#endif

/*
 * riscv.h -- RISC-V (RV32IM) assembly emitter for the KPL compiler.
 *
 * The stack machine of the original lab keeps three pieces of state:
 *   s[]  a word indexed stack      here: a .data region, byte addressed
 *   b    base of the current frame here: register s0, a byte address
 *   t    index of the top element  here: register s1, a byte address
 *
 * Word index w maps to byte address w*4. s0 holds b*4, s1 holds (t+1)*4.
 *
 * A logical address is the index of a line in the emitter. Every line gets
 * the label .L<index>, so a jump to logical address n is written as
 * "j .Ln" and the RARS assembler resolves it. No code address arithmetic
 * happens in the compiler.
 */

#ifndef __RISCV_H__
#define __RISCV_H__

#include <stdio.h>

#define TRUE 1
#define FALSE 0
#define DC_VALUE 0

/* Registers reserved by the generated code. See docs/design.md. */
#define RV_FRAME_BASE  "s0"   /* stack machine b, byte address            */
#define RV_STACK_TOP   "s1"   /* stack machine (t+1), byte address        */

/* Size of the KPL stack region, in words. 64K words = 256 KB, far past the
 * deepest frame the KPL test programs need. */
#define RV_STACK_WORDS 65536

typedef int CodeAddress;

/* A jump whose target is not filled in yet. */
typedef struct {
  int lineIndex;      /* line holding the jump            */
  int target;         /* logical address, -1 while unset  */
} RvJump;

void rvInit(void);
void rvClean(void);

/* Append one line of assembly. Arguments are passed to vsnprintf. */
void rvEmit(const char *fmt, ...);

/* Append a jump. The format must contain {L}, replaced by the target label
 * when the program is printed. */
RvJump *rvEmitJump(const char *fmt, ...);

/* Bind a pending jump to a logical address. */
void rvPatch(RvJump *inst, CodeAddress target);

/* Overwrite a previously emitted assembly line at `lineIndex`. */
void rvPatchLine(int lineIndex, const char *fmt, ...);

/* Record that `target` is referenced by something other than rvPatch -- a
 * call, for example -- so rvPrint knows to emit the .L<target> label. */
void rvMarkTarget(CodeAddress target);

/* Logical address of the next line to be emitted. */
CodeAddress rvHere(void);

/* Emit the label of the line that is about to be emitted, then the line. */
void rvEmitLabeled(const char *fmt, ...);

void rvPrint(FILE *out);

#endif


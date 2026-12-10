/*
 * codegen.c -- RISC-V (RV32IM) backend for the KPL compiler.
 *
 * ---------------------------------------------------------------------------
 * How the stack machine maps onto RISC-V
 * ---------------------------------------------------------------------------
 * The original backend emits instructions for a stack machine with:
 *
 *   s[]  a word indexed stack
 *   b    base of the current activation record
 *   t    index of the top of the stack
 *
 * Here the same three pieces of live state are kept in RISC-V:
 *
 *   s0   holds b, expressed as a BYTE address (b * 4)
 *   s1   holds the top of the stack, as a BYTE address of s[t]
 *   the stack itself lives in the .data region labelled kpl_stack
 *
 * So the stack machine index i is the RISC-V address kpl_stack + i*4.
 *
 * An activation record occupies four header words, exactly as in the lab
 * documentation:
 *
 *   +0  return value   (functions only)
 *   +1  dynamic link   (saved caller frame base)
 *   +2  return address
 *   +3  static link    (frame base of the scope where the callee was declared)
 *   +4  first local or parameter
 *
 * The static link is what makes base(p) work: base(0) is s0, and base(p+1) is
 * the frame base stored at offset +3 of base(p).
 *
 * ---------------------------------------------------------------------------
 * Why the stack is kept in .data and not on the hardware stack
 * ---------------------------------------------------------------------------
 * The parser is not allowed to change, and the parser drives the sequence of
 * stack operations. The stack machine has a single flat stack with a frame
 * base and a top pointer, and the operand stack of an expression lives in the
 * same memory as the frames. Reproducing that layout in .data lets every
 * stack machine operation become a direct, mechanical translation, and the
 * emitted code keeps the same shape as the original backend, which makes the
 * two backends easy to compare when a test fails.
 */

#include <stdio.h>
#include <stdlib.h>

#include "reader.h"
#include "codegen.h"
#include "riscv.h"

extern SymTab* symtab;

extern Object* readiFunction;
extern Object* readcFunction;
extern Object* writeiProcedure;
extern Object* writecProcedure;
extern Object* writelnProcedure;

/* Environment call numbers of RARS. */
#define ECALL_PRINT_INT   1
#define ECALL_PRINT_CHAR  11
#define ECALL_READ_INT    5
#define ECALL_READ_CHAR   12
#define ECALL_EXIT        10

/* ------------------------------------------------------------------------ */
/* Helpers                                                                   */
/* ------------------------------------------------------------------------ */

/* Byte address of stack word `index`. */
static int wordOffset(int index) {
  return index * WORD_SIZE;
}

/* Copy the stack top address into t0. Kept as a named helper because the
 * stack machine speaks in terms of "the top of the stack"; the generated
 * code uses s1 directly, so nothing is emitted here. */
static void loadTopAddress(void) {
}

/* rd := rs + imm, for any 32 bit imm.
 *
 * addi only takes a 12 bit signed immediate, but a frame of a large array
 * can be thousands of bytes deep, so anything outside the range is built
 * with li and added. */
static void emitAddImmediate(const char *rd, const char *rs, int imm) {
  if (imm >= -2048 && imm <= 2047) {
    rvEmit("addi %s, %s, %d", rd, rs, imm);
  } else {
    rvEmit("li t6, %d", imm);
    rvEmit("add %s, %s, t6", rd, rs);
  }
}

/* ------------------------------------------------------------------------ */
/* Nested level and frame access                                            */
/* ------------------------------------------------------------------------ */

int computeNestedLevel(Scope* scope) {
  int level = 0;
  Scope* tmp = symtab->currentScope;
  while (tmp != scope) {
    tmp = tmp->outer;
    level ++;
  }
  return level;
}

/* Load into t0 the frame base of the scope `level` levels out from the
 * current frame. base(0) is s0; base(p+1) is the static link of base(p).
 */
static void genBaseOfLevel(int level) {
  int i;

  rvEmit("addi t0, %s, 0", RV_FRAME_BASE);
  for (i = 0; i < level; i++) {
    rvEmit("lw t0, %d(t0)", wordOffset(STATIC_LINK_OFFSET));
  }
}

/* Push the address of a local at nesting level `level`, offset `offset`. */
void genLA(int level, int offset) {
  genBaseOfLevel(level);
  emitAddImmediate("t0", "t0", wordOffset(offset));
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, WORD_SIZE);
  rvEmit("sw t0, 0(%s)", RV_STACK_TOP);
}

/* Push the value of a local at nesting level `level`, offset `offset`. */
void genLV(int level, int offset) {
  genBaseOfLevel(level);
  emitAddImmediate("t0", "t0", wordOffset(offset));
  rvEmit("lw t0, 0(t0)");
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, WORD_SIZE);
  rvEmit("sw t0, 0(%s)", RV_STACK_TOP);
}

/* Push a constant. */
void genLC(WORD constant) {
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, WORD_SIZE);
  rvEmit("li t0, %d", constant);
  rvEmit("sw t0, 0(%s)", RV_STACK_TOP);
}

/* s[t] := s[s[t]] */
void genLI(void) {
  loadTopAddress();
  rvEmit("lw t0, 0(%s)", RV_STACK_TOP);
  rvEmit("lw t0, 0(t0)");
  rvEmit("sw t0, 0(%s)", RV_STACK_TOP);
}

/* t := t + q */
void genINT(int delta) {
  emitAddImmediate(RV_STACK_TOP, RV_STACK_TOP, wordOffset(delta));
}

/* Block INT: reserve a patchable li+add pair so tempMaxN can be added later. */
int genBlockINT(int locals) {
  int lineIdx = rvHere();
  rvEmit("li t6, %d", wordOffset(locals));
  rvEmit("add %s, %s, t6", RV_STACK_TOP, RV_STACK_TOP);
  return lineIdx;
}

void updateBlockINT(int inst, int locals) {
  int total = locals + symtab->currentScope->tempMaxN;
  rvPatchLine(inst, "li t6, %d", wordOffset(total));
}

/* t := t - q */
void genDCT(int delta) {
  emitAddImmediate(RV_STACK_TOP, RV_STACK_TOP, -wordOffset(delta));
}

/* ------------------------------------------------------------------------ */
/* Arithmetic                                                                */
/* ------------------------------------------------------------------------ */

/* s[t] := s[t-1] op s[t]; t := t-1 */
static void genBinary(const char *mnemonic) {
  loadTopAddress();
  rvEmit("addi t1, %s, %d", RV_STACK_TOP, -WORD_SIZE);
  rvEmit("lw t0, 0(%s)", RV_STACK_TOP);   /* right operand, s[t]   */
  rvEmit("lw t2, 0(t1)");                 /* left operand,  s[t-1] */
  rvEmit("%s t0, t2, t0", mnemonic);
  rvEmit("sw t0, 0(t1)");
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, -WORD_SIZE);
}

void genAD(void) { genBinary("add"); }
void genSB(void) { genBinary("sub"); }
void genML(void) { genBinary("mul"); }
void genDV(void) { genBinary("div"); }

/* s[t] := -s[t] */
void genNEG(void) {
  loadTopAddress();
  rvEmit("lw t0, 0(%s)", RV_STACK_TOP);
  rvEmit("sub t0, x0, t0");
  rvEmit("sw t0, 0(%s)", RV_STACK_TOP);
}

/* s[t+1] := s[t]; t := t+1 */
void genCV(void) {
  loadTopAddress();
  rvEmit("lw t0, 0(%s)", RV_STACK_TOP);
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, WORD_SIZE);
  rvEmit("sw t0, 0(%s)", RV_STACK_TOP);
}

/* ------------------------------------------------------------------------ */
/* Comparison                                                                */
/* ------------------------------------------------------------------------ */

/* s[t] := (s[t-1] op s[t]) ? 1 : 0, then t := t-1.
 *
 * s[t-1] is the left operand and s[t] is the right operand.
 * RISC-V only provides "set less than", so every ordering relation is
 * expressed through it:
 *
 *   LT   left  <  right        slt   t3, left, right
 *   GT   left  >  right    ==  right <  left        slt t3, right, left
 *   LE   left  <= right    ==  !(right < left)      slt + xori 1
 *   GE   left  >= right    ==  !(left < right)      slt + xori 1
 *
 * `swap` exchanges the operands for GT, `negate` complements the result.
 */
static void genCompare(int swap, int negate) {
  rvEmit("addi t1, %s, %d", RV_STACK_TOP, -WORD_SIZE);
  rvEmit("lw t0, 0(%s)", RV_STACK_TOP);   /* t0 = right operand, s[t]   */
  rvEmit("lw t2, 0(t1)");                 /* t2 = left operand,  s[t-1] */
  if (swap) {
    rvEmit("slt t3, t0, t2");             /* right < left               */
  } else {
    rvEmit("slt t3, t2, t0");             /* left  < right              */
  }
  if (negate) rvEmit("xori t3, t3, 1");
  rvEmit("sw t3, 0(t1)");
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, -WORD_SIZE);
}

/* EQ and NE are not an ordering relation, so they use xor plus a zero test.
 * sltiu rd, rs, 1 is "seqz"; sltu rd, x0, rs is "snez". Both are real base
 * instructions, so this stays RV32I without relying on an assembler macro.
 */
static void genEquality(int negate) {
  rvEmit("addi t1, %s, %d", RV_STACK_TOP, -WORD_SIZE);
  rvEmit("lw t0, 0(%s)", RV_STACK_TOP);
  rvEmit("lw t2, 0(t1)");
  rvEmit("xor t3, t2, t0");
  if (negate) {
    rvEmit("sltu t3, x0, t3");            /* t3 = (left != right) */
  } else {
    rvEmit("sltiu t3, t3, 1");            /* t3 = (left == right) */
  }
  rvEmit("sw t3, 0(t1)");
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, -WORD_SIZE);
}

void genEQ(void) { genEquality(0); }
void genNE(void) { genEquality(1); }
void genGT(void) { genCompare(1, 0); }   /* right < left  => left >  right */
void genGE(void) { genCompare(0, 1); }   /* !(left < right) => left >= right */
void genLT(void) { genCompare(0, 0); }   /* left < right                   */
void genLE(void) { genCompare(1, 1); }   /* !(right < left) => left <= right */

/* ------------------------------------------------------------------------ */
/* Jumps                                                                    */
/* ------------------------------------------------------------------------ */

/* Unconditional jump to a logical address.
 *
 * The parser uses two forms: genJ(DC_VALUE) and then updateJ once the target
 * is known, and genJ(label) where the label is already known (the backward
 * jump at the bottom of a loop). Both are served by the same function: the
 * jump is patched right away, and a later updateJ simply patches it again.
 */
RvJump* genJ(CodeAddress label) {
  RvJump *inst = rvEmitJump("j {L}");
  rvPatch(inst, label);
  return inst;
}

/* Jump if the value on top of the stack is false, and pop it. */
RvJump* genFJ(CodeAddress label) {
  RvJump *inst;

  loadTopAddress();
  rvEmit("lw t0, 0(%s)", RV_STACK_TOP);
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, -WORD_SIZE);
  inst = rvEmitJump("beq t0, x0, {L}");
  rvPatch(inst, label);
  return inst;
}

void updateJ(RvJump* jmp, CodeAddress label) {
  rvPatch(jmp, label);
}

void updateFJ(RvJump* jmp, CodeAddress label) {
  rvPatch(jmp, label);
}

/* ------------------------------------------------------------------------ */
/* Store                                                                    */
/* ------------------------------------------------------------------------ */

/* s[s[t-1]] := s[t]; t := t-2.
 *
 * The destination address sits one word below the value on the stack.
 */
void genST(void) {
  loadTopAddress();
  rvEmit("addi t1, %s, %d", RV_STACK_TOP, -WORD_SIZE);
  rvEmit("lw t0, 0(%s)", RV_STACK_TOP);   /* value               */
  rvEmit("lw t2, 0(t1)");                 /* destination address  */
  rvEmit("sw t0, 0(t2)");
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, -2 * WORD_SIZE);
}

/* ------------------------------------------------------------------------ */
/* Calls                                                                    */
/* ------------------------------------------------------------------------ */

/* Build the frame of a callee and jump to it.
 *
 * The caller reserved four words with INT 4, pushed the arguments above
 * them, and wound the stack back with DCT 4+k. At the moment of the call
 * the stack top t therefore points at the last reserved word and the
 * arguments sit at t+1 .. t+k in word terms. The activation record of the
 * callee starts just above t:
 *
 *   b+0   return value    (functions only)
 *   b+1   dynamic link    (the caller frame base)
 *   b+2   return address
 *   b+3   static link     (frame base of the declaring scope)
 *   b+4   first parameter, then the remaining parameters, then locals
 *
 * The callee opens its block with INT frameSize, and frameSize counts the
 * four header words plus the parameters plus the locals, so that INT lands
 * the stack top on the last word of the frame. Nothing else has to move t.
 *
 * The static link is resolved in the CALLER frame, so it is computed before
 * the frame base is switched over. The return address is a compile time
 * label of the instruction after the jump, so it is written into the frame
 * before the callee starts: storing ra after the call would be too late,
 * because the callee has already overwritten it.
 */
static int callSiteCounter = 0;

void genCALL(int level, CodeAddress label) {
  int site = callSiteCounter++;

  /* t0 = frame base of the scope where the callee was declared. */
  genBaseOfLevel(level);

  /* t1 = frame base of the callee = stack top + one word. */
  rvEmit("addi t1, %s, %d", RV_STACK_TOP, WORD_SIZE);

  rvEmit("sw x0, %d(t1)", wordOffset(RETURN_VALUE_OFFSET));
  rvEmit("sw %s, %d(t1)", RV_FRAME_BASE, wordOffset(DYNAMIC_LINK_OFFSET));
  rvEmit("la t2, .Lret%d", site);
  rvEmit("sw t2, %d(t1)", wordOffset(RETURN_ADDRESS_OFFSET));
  rvEmit("sw t0, %d(t1)", wordOffset(STATIC_LINK_OFFSET));

  /* Enter the callee. t stays where it is: the callee's own INT places it
   * on the last word of its frame. */
  rvEmit("addi %s, t1, 0", RV_FRAME_BASE);

  rvMarkTarget(label);
  rvEmit("jal x0, .L%d", label);
  rvEmit(".Lret%d:", site);
}

/* Restore the frame of the caller and jump back.
 *
 * The dynamic link of the current frame holds the caller's frame base and
 * the third word of the current frame holds the return address. Both are
 * read before the frame base moves.
 */
static void genReturn(void) {
  rvEmit("lw t0, %d(%s)", wordOffset(DYNAMIC_LINK_OFFSET), RV_FRAME_BASE);
  rvEmit("lw t1, %d(%s)", wordOffset(RETURN_ADDRESS_OFFSET), RV_FRAME_BASE);
  rvEmit("addi %s, t0, 0", RV_FRAME_BASE);
  rvEmit("jr t1");
}

/* Exit a procedure: the result is discarded and the caller's stack top is
 * restored. The caller's top is one word below the callee frame base. */
void genEP(void) {
  rvEmit("addi %s, %s, -%d", RV_STACK_TOP, RV_FRAME_BASE, WORD_SIZE);
  genReturn();
}

/* Exit a function: the return value already sits in the return value slot
 * of the frame, which is exactly the word the caller expects on top of its
 * stack, so t simply becomes the callee frame base. */
void genEF(void) {
  rvEmit("addi %s, %s, 0", RV_STACK_TOP, RV_FRAME_BASE);
  genReturn();
}

/* ------------------------------------------------------------------------ */
/* Input and output                                                         */
/* ------------------------------------------------------------------------ */

/* Read an integer and push it.
 *
 * The parser treats the read as an expression: `compileArgument` and
 * `compileExpression` expect exactly one word to appear on the stack, and
 * the store that follows (`x := READI`) pops the address it pushed earlier
 * together with this value. So the stack top moves UP by one word and the
 * value is what lands there. Reading through an address on the stack would
 * consume the caller's operand instead.
 */
void genRI(void) {
  rvEmit("li a7, %d", ECALL_READ_INT);
  rvEmit("ecall");
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, WORD_SIZE);
  rvEmit("sw a0, 0(%s)", RV_STACK_TOP);
}

/* Read a character and push it. Same shape as genRI. */
void genRC(void) {
  rvEmit("li a7, %d", ECALL_READ_CHAR);
  rvEmit("ecall");
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, WORD_SIZE);
  rvEmit("sw a0, 0(%s)", RV_STACK_TOP);
}

/* Write the integer on top of the stack. */
void genWRI(void) {
  loadTopAddress();
  rvEmit("lw a0, 0(%s)", RV_STACK_TOP);
  rvEmit("li a7, %d", ECALL_PRINT_INT);
  rvEmit("ecall");
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, -WORD_SIZE);
}

/* Write the character on top of the stack. */
void genWRC(void) {
  loadTopAddress();
  rvEmit("lw a0, 0(%s)", RV_STACK_TOP);
  rvEmit("li a7, %d", ECALL_PRINT_CHAR);
  rvEmit("ecall");
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, -WORD_SIZE);
}

/* Write a newline. */
void genWLN(void) {
  rvEmit("li a0, 10");
  rvEmit("li a7, %d", ECALL_PRINT_CHAR);
  rvEmit("ecall");
}

/* Halt the program. */
void genHL(void) {
  rvEmit("li a7, %d", ECALL_EXIT);
  rvEmit("ecall");
}

/* ------------------------------------------------------------------------ */
/* Objects                                                                   */
/* ------------------------------------------------------------------------ */

void genVariableAddress(Object* var) {
  genLA(computeNestedLevel(VARIABLE_SCOPE(var)), VARIABLE_OFFSET(var));
}

void genVariableValue(Object* var) {
  genLV(computeNestedLevel(VARIABLE_SCOPE(var)), VARIABLE_OFFSET(var));
}

void genParameterAddress(Object* param) {
  genLA(computeNestedLevel(PARAMETER_SCOPE(param)), PARAMETER_OFFSET(param));
}

void genParameterValue(Object* param) {
  genLV(computeNestedLevel(PARAMETER_SCOPE(param)), PARAMETER_OFFSET(param));
}

void genReturnValueAddress(Object* func) {
  genLA(computeNestedLevel(FUNCTION_SCOPE(func)), RETURN_VALUE_OFFSET);
}

/* index * BYTES per element, added to the element base on the stack.
 *
 * The stack machine multiplies by the size in words because its addresses
 * are word indices. The RISC-V backend addresses bytes, so the element size
 * is multiplied by WORD_SIZE here -- the single place where that conversion
 * for array indexing lives. */
void genArrayElementAddress(Type* arrayType) {
  genLC(sizeOfType(arrayType->elementType) * WORD_SIZE);
  genML();
  genAD();
}

void genArrayElementValue(Type* arrayType) {
  genArrayElementAddress(arrayType);
  genLI();
}

void genPredefinedProcedureCall(Object* proc) {
  if (proc == writeiProcedure)
    genWRI();
  else if (proc == writecProcedure)
    genWRC();
  else if (proc == writelnProcedure)
    genWLN();
}

void genProcedureCall(Object* proc) {
  int level = computeNestedLevel(proc->procAttrs->scope->outer);
  genCALL(level, proc->procAttrs->codeAddress);
}

void genPredefinedFunctionCall(Object* func) {
  if (func == readiFunction)
    genRI();
  else if (func == readcFunction)
    genRC();
}

void genFunctionCall(Object* func) {
  int level = computeNestedLevel(func->funcAttrs->scope->outer);
  genCALL(level, func->funcAttrs->codeAddress);
}

/* ------------------------------------------------------------------------ */
/* Buffer management                                                         */
/* ------------------------------------------------------------------------ */

CodeAddress getCurrentCodeAddress(void) {
  return rvHere();
}

int isPredefinedFunction(Object* func) {
  return ((func == readiFunction) || (func == readcFunction));
}

int isPredefinedProcedure(Object* proc) {
  return ((proc == writeiProcedure) || (proc == writecProcedure) || (proc == writelnProcedure));
}

void initCodeBuffer(void) {
  rvInit();
}

void printCodeBuffer(void) {
  rvPrint(stdout);
}

void cleanCodeBuffer(void) {
  rvClean();
}

int serialize(char* fileName) {
  FILE *f;

  f = fopen(fileName, "w");
  if (f == NULL) return IO_ERROR;
  rvPrint(f);
  fclose(f);
  return IO_SUCCESS;
}


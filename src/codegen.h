/*
 * codegen.h -- Direct KPL -> RISC-V (RV32IM) register-based code generator.
 *
 * Compiles KPL expressions, statements, control flow, arrays, nested scopes,
 * multi-variable assignments, and the sum operator directly to RISC-V
 * instructions using hardware sp/s0/ra/a0-a7/t0-t6 registers.
 */

#ifndef __CODEGEN_H__
#define __CODEGEN_H__

#include "symtab.h"
#include "token.h"
#include "riscv.h"

#define RESERVED_WORDS 4
#define WORD_SIZE 4

typedef enum {
  VAL_REG,      /* value in temporary register t0..t4 (reg = 0..4) */
  VAL_IMM,      /* compile-time integer/char constant (imm) */
  VAL_SPILL     /* value spilled in current frame at spillOffset(s0) */
} ValKind;

typedef struct {
  ValKind kind;
  int reg;
  int imm;
  int spillOffset;
} Val;

typedef enum {
  LVAL_LOCAL,       /* scalar local/value-param/func-RV at (level, byteOffset) */
  LVAL_REF_PARAM,   /* VAR parameter at (level, byteOffset) holding address */
  LVAL_ADDR         /* computed address in `addr` (e.g., array element) */
} LValueKind;

typedef struct {
  LValueKind kind;
  int level;
  int byteOffset;
  Val addr;
} LValue;

typedef struct {
  int lineIdx;
  int twoLines;
  int isProgram;
} FramePatch;

/* Register and value management */
void regReset(void);
int  regFreeCount(void);
Val  valImm(int imm);
Val  valEnsureReg(Val v);
Val  valSpill(Val v);
void valFree(Val v);

/* Scope and frame helpers */
int computeNestedLevel(Scope* scope);
FramePatch genBlockPrologue(Object* owner, int entryLabel);
void genBlockEpilogue(Object* owner, FramePatch patch);
void genProgramExit(FramePatch patch);

/* LValue & memory access */
LValue genLValueBase(Object* var);
Val    genLValueAddr(LValue lv);
Val    genIndexStep(Val addr, Val idx, Type* arrayType);
Val    genLoadLValue(LValue lv);
void   genStoreLValue(LValue lv, Val val);
LValue lvalueSpillAddr(LValue lv);

/* Arithmetic */
Val genAdd(Val lhs, Val rhs);
Val genSub(Val lhs, Val rhs);
Val genMul(Val lhs, Val rhs);
Val genDiv(Val lhs, Val rhs);
Val genNeg(Val v);

/* Control flow */
void genBranchIfFalse(TokenType op, Val left, Val right, int falseLabel);
void genJump(int targetLabel);

/* Calls & predefined I/O */
int  isPredefinedProcedure(Object* proc);
int  isPredefinedFunction(Object* func);
void genPredefinedProcCall(Object* proc, Val args[], int argCount);
Val  genPredefinedFuncCall(Object* func);
void genProcCall(Object* proc, Val args[], int argCount);
Val  genFuncCall(Object* func, Val args[], int argCount);

/* Code buffer lifecycle */
void initCodeBuffer(void);
void printCodeBuffer(void);
void cleanCodeBuffer(void);
int  serialize(char* fileName);

#endif

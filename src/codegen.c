/*
 * codegen.c -- Direct KPL -> RISC-V (RV32IM) register-based code generator.
 *
 * Register conventions:
 *   zero (x0)   : constant 0
 *   ra   (x1)   : return address
 *   sp   (x2)   : hardware stack pointer (grows downward)
 *   s0   (x8)   : frame pointer (fp), points to top of current frame (old sp)
 *   a0..a7      : call arguments; a0 = return value / ecall arg; a7 = ecall id
 *   t0..t4      : general expression temporary registers (pool of 5)
 *   t5          : static link passed on call; secondary scratch for large offsets
 *   t6          : internal scratch for static link walks & large immediates
 *
 * Activation record (negative byte offsets from s0):
 *   -4(s0)      : saved ra
 *   -8(s0)      : saved s0 (dynamic link)
 *   -12(s0)     : static link (enclosing lexical scope's s0)
 *   -16(s0)     : function return value (RV), initialized to 0 on entry
 *   -20(s0)..   : parameters, local variables, temporary spill slots
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "codegen.h"
#include "riscv.h"
#include "reader.h"

#define ECALL_PRINT_INT   1
#define ECALL_READ_INT    5
#define ECALL_EXIT       10
#define ECALL_PRINT_CHAR 11
#define ECALL_READ_CHAR  12

#define NUM_TEMP_REGS 5
static const char* TEMP_REG_NAMES[NUM_TEMP_REGS] = {
  "t0", "t1", "t2", "t3", "t4"
};
static int regUsed[NUM_TEMP_REGS];

extern SymTab* symtab;
extern Object* readiFunction;
extern Object* readcFunction;
extern Object* writeiProcedure;
extern Object* writecProcedure;
extern Object* writelnProcedure;

/* ------------------------------------------------------------------------ */
/* Low-level instruction emission helpers                                   */
/* ------------------------------------------------------------------------ */

static int fitsImm12(int imm) {
  return imm >= -2048 && imm <= 2047;
}

static void emitAddImm(const char* rd, const char* rs, int imm) {
  if (imm == 0) {
    if (strcmp(rd, rs) != 0)
      rvEmit("  mv %s, %s", rd, rs);
  } else if (fitsImm12(imm)) {
    rvEmit("  addi %s, %s, %d", rd, rs, imm);
  } else {
    const char* scratch = (strcmp(rs, "t6") == 0) ? "t5" : "t6";
    rvEmit("  li %s, %d", scratch, imm);
    rvEmit("  add %s, %s, %s", rd, rs, scratch);
  }
}

static void emitLoadOffset(const char* rd, const char* base, int byteOffset) {
  if (fitsImm12(byteOffset)) {
    rvEmit("  lw %s, %d(%s)", rd, byteOffset, base);
  } else {
    const char* scratch = (strcmp(base, "t6") == 0) ? "t5" : "t6";
    rvEmit("  li %s, %d", scratch, byteOffset);
    rvEmit("  add %s, %s, %s", scratch, base, scratch);
    rvEmit("  lw %s, 0(%s)", rd, scratch);
  }
}

static void emitStoreOffset(const char* rs, const char* base, int byteOffset) {
  if (fitsImm12(byteOffset)) {
    rvEmit("  sw %s, %d(%s)", rs, byteOffset, base);
  } else {
    const char* scratch = (strcmp(base, "t6") == 0) ? "t5" : "t6";
    rvEmit("  li %s, %d", scratch, byteOffset);
    rvEmit("  add %s, %s, %s", scratch, base, scratch);
    rvEmit("  sw %s, 0(%s)", rs, scratch);
  }
}

/* Return the register holding the frame pointer `level` scopes out.
 * Level 0 returns "s0" directly with zero instructions.
 * Level > 0 walks static links into "t6". */
static const char* emitStaticBase(int level) {
  int i;
  if (level == 0) return "s0";
  rvEmit("  lw t6, -12(s0)");
  for (i = 1; i < level; i++) {
    rvEmit("  lw t6, -12(t6)");
  }
  return "t6";
}

/* ------------------------------------------------------------------------ */
/* Register and Val management                                              */
/* ------------------------------------------------------------------------ */

void regReset(void) {
  int i;
  for (i = 0; i < NUM_TEMP_REGS; i++)
    regUsed[i] = 0;
}

int regFreeCount(void) {
  int i, count = 0;
  for (i = 0; i < NUM_TEMP_REGS; i++)
    if (!regUsed[i]) count++;
  return count;
}

static int regAlloc(void) {
  int i;
  for (i = 0; i < NUM_TEMP_REGS; i++) {
    if (!regUsed[i]) {
      regUsed[i] = 1;
      return i;
    }
  }
  fprintf(stderr, "codegen: internal error -- out of temp registers\n");
  exit(1);
}

static void regFree(int r) {
  if (r >= 0 && r < NUM_TEMP_REGS)
    regUsed[r] = 0;
}

static const char* regName(int r) {
  return TEMP_REG_NAMES[r];
}

Val valImm(int imm) {
  Val v;
  v.kind = VAL_IMM;
  v.reg = -1;
  v.imm = imm;
  v.spillOffset = 0;
  return v;
}

static Val valReg(int r) {
  Val v;
  v.kind = VAL_REG;
  v.reg = r;
  v.imm = 0;
  v.spillOffset = 0;
  return v;
}

Val valEnsureReg(Val v) {
  int r;
  if (v.kind == VAL_REG) return v;
  r = regAlloc();
  if (v.kind == VAL_IMM) {
    rvEmit("  li %s, %d", regName(r), v.imm);
  } else { /* VAL_SPILL */
    emitLoadOffset(regName(r), "s0", v.spillOffset);
  }
  return valReg(r);
}

Val valSpill(Val v) {
  Val s;
  if (v.kind != VAL_REG) return v;
  s.kind = VAL_SPILL;
  s.reg = -1;
  s.imm = 0;
  s.spillOffset = allocFrameTemp();
  emitStoreOffset(regName(v.reg), "s0", s.spillOffset);
  regFree(v.reg);
  return s;
}

void valFree(Val v) {
  if (v.kind == VAL_REG)
    regFree(v.reg);
}

/* Materialize `v` into a named target register (e.g. "a0") and free `v`. */
static void emitMoveValTo(const char* dstReg, Val v) {
  if (v.kind == VAL_IMM) {
    rvEmit("  li %s, %d", dstReg, v.imm);
  } else if (v.kind == VAL_REG) {
    if (strcmp(dstReg, regName(v.reg)) != 0)
      rvEmit("  mv %s, %s", dstReg, regName(v.reg));
    regFree(v.reg);
  } else { /* VAL_SPILL */
    emitLoadOffset(dstReg, "s0", v.spillOffset);
  }
}

/* ------------------------------------------------------------------------ */
/* Scope and block prologue / epilogue                                      */
/* ------------------------------------------------------------------------ */

int computeNestedLevel(Scope* scope) {
  int level = 0;
  Scope* tmp = symtab->currentScope;
  while (tmp != scope) {
    tmp = tmp->outer;
    level++;
  }
  return level;
}

FramePatch genBlockPrologue(Object* owner, int entryLabel) {
  FramePatch patch;
  Scope* scope = symtab->currentScope;
  int localsBytes;
  ObjectNode* paramNode = NULL;

  regReset();

  if (owner->kind == OBJ_PROGRAM) {
    patch.isProgram = 1;
    localsBytes = scope->frameSize * WORD_SIZE;

    rvEmit("  mv s0, sp");
    patch.lineIdx = rvHere();
    if (localsBytes <= 1536) {
      patch.twoLines = 0;
      rvEmit("");
    } else {
      patch.twoLines = 1;
      rvEmit("");
      rvEmit("");
    }
    rvEmitBlank();
    return patch;
  }

  /* Function or Procedure */
  patch.isProgram = 0;
  localsBytes = (scope->frameSize - RESERVED_WORDS) * WORD_SIZE;

  rvPlaceLabel(entryLabel);
  rvEmit("  addi sp, sp, -16");
  rvEmit("  sw ra, 12(sp)");
  rvEmit("  sw s0, 8(sp)");
  rvEmit("  addi s0, sp, 16");
  rvEmit("  sw t5, -12(s0)");
  if (owner->kind == OBJ_FUNCTION) {
    rvEmit("  sw zero, -16(s0)");
    paramNode = owner->funcAttrs->paramList;
  } else {
    paramNode = owner->procAttrs->paramList;
  }

  patch.lineIdx = rvHere();
  if (localsBytes <= 1536) {
    patch.twoLines = 0;
    rvEmit("");
  } else {
    patch.twoLines = 1;
    rvEmit("");
    rvEmit("");
  }

  /* Store incoming arguments from a0..a7 (or caller stack for arg >= 8)
   * into their parameter slots in the frame. */
  while (paramNode != NULL) {
    Object* param = paramNode->object;
    int idx = param->paramAttrs->localOffset - RESERVED_WORDS;
    int byteOff = -(param->paramAttrs->localOffset + 1) * WORD_SIZE;
    if (idx >= 0 && idx < 8) {
      char aReg[16];
      snprintf(aReg, sizeof(aReg), "a%d", idx);
      emitStoreOffset(aReg, "s0", byteOff);
    } else {
      int callerOff = (idx - 8) * WORD_SIZE;
      emitLoadOffset("t6", "s0", callerOff);
      emitStoreOffset("t6", "s0", byteOff);
    }
    paramNode = paramNode->next;
  }

  return patch;
}

static void patchFrameAlloc(FramePatch patch, int bytes) {
  if (bytes <= 0) {
    rvPatchLine(patch.lineIdx, "");
    if (patch.twoLines)
      rvPatchLine(patch.lineIdx + 1, "");
    return;
  }
  if (!patch.twoLines && fitsImm12(-bytes)) {
    rvPatchLine(patch.lineIdx, "  addi sp, sp, %d", -bytes);
  } else if (patch.twoLines) {
    rvPatchLine(patch.lineIdx, "  li t6, %d", -bytes);
    rvPatchLine(patch.lineIdx + 1, "  add sp, sp, t6");
  } else {
    /* Fallback: should not happen with 512B headroom, but guard safely */
    fprintf(stderr, "codegen: frame temp overflow (%d bytes)\n", bytes);
    exit(1);
  }
}

void genBlockEpilogue(Object* owner, FramePatch patch) {
  Scope* scope = symtab->currentScope;
  int extraBytes = (scope->frameSize + scope->tempMax - RESERVED_WORDS) * WORD_SIZE;
  patchFrameAlloc(patch, extraBytes);

  if (owner->kind == OBJ_FUNCTION) {
    rvEmit("  lw a0, -16(s0)");
  }
  rvEmit("  lw ra, -4(s0)");
  rvEmit("  mv t6, s0");
  rvEmit("  lw s0, -8(s0)");
  rvEmit("  mv sp, t6");
  rvEmit("  ret");
  rvEmitBlank();
}

void genProgramExit(FramePatch patch) {
  Scope* scope = symtab->currentScope;
  int totalBytes = 0;
  if (scope->frameSize > RESERVED_WORDS || scope->tempMax > 0) {
    totalBytes = (scope->frameSize + scope->tempMax) * WORD_SIZE;
  }
  patchFrameAlloc(patch, totalBytes);
  rvEmit("  li a7, %d", ECALL_EXIT);
  rvEmit("  ecall");
}

/* ------------------------------------------------------------------------ */
/* LValues & memory access                                                  */
/* ------------------------------------------------------------------------ */

LValue genLValueBase(Object* var) {
  LValue lv;
  memset(&lv, 0, sizeof(lv));

  switch (var->kind) {
  case OBJ_VARIABLE:
    lv.kind = LVAL_LOCAL;
    lv.level = computeNestedLevel(var->varAttrs->scope);
    lv.byteOffset = -(var->varAttrs->localOffset + sizeOfType(var->varAttrs->type)) * WORD_SIZE;
    break;
  case OBJ_PARAMETER:
    lv.kind = (var->paramAttrs->kind == PARAM_REFERENCE) ? LVAL_REF_PARAM : LVAL_LOCAL;
    lv.level = computeNestedLevel(var->paramAttrs->scope);
    lv.byteOffset = -(var->paramAttrs->localOffset + 1) * WORD_SIZE;
    break;
  case OBJ_FUNCTION:
    lv.kind = LVAL_LOCAL;
    lv.level = computeNestedLevel(var->funcAttrs->scope);
    lv.byteOffset = -16; /* RV slot */
    break;
  default:
    lv.kind = LVAL_LOCAL;
    lv.level = 0;
    lv.byteOffset = 0;
    break;
  }
  return lv;
}

Val genLValueAddr(LValue lv) {
  const char* base;
  int r;

  if (lv.kind == LVAL_ADDR)
    return lv.addr;

  base = emitStaticBase(lv.level);
  r = regAlloc();
  if (lv.kind == LVAL_REF_PARAM) {
    emitLoadOffset(regName(r), base, lv.byteOffset);
  } else {
    emitAddImm(regName(r), base, lv.byteOffset);
  }
  return valReg(r);
}

Val genIndexStep(Val addr, Val idx, Type* arrayType) {
  int elemBytes = sizeOfType(arrayType->elementType) * WORD_SIZE;
  addr = valEnsureReg(addr);

  if (idx.kind == VAL_IMM) {
    emitAddImm(regName(addr.reg), regName(addr.reg), idx.imm * elemBytes);
    return addr;
  }

  idx = valEnsureReg(idx);
  if (elemBytes == 4) {
    rvEmit("  slli %s, %s, 2", regName(idx.reg), regName(idx.reg));
  } else if (elemBytes == 8) {
    rvEmit("  slli %s, %s, 3", regName(idx.reg), regName(idx.reg));
  } else if (elemBytes == 16) {
    rvEmit("  slli %s, %s, 4", regName(idx.reg), regName(idx.reg));
  } else if (elemBytes != 1) {
    rvEmit("  li t6, %d", elemBytes);
    rvEmit("  mul %s, %s, t6", regName(idx.reg), regName(idx.reg));
  }
  rvEmit("  add %s, %s, %s", regName(addr.reg), regName(addr.reg), regName(idx.reg));
  valFree(idx);
  return addr;
}

Val genLoadLValue(LValue lv) {
  const char* base;
  int r;

  if (lv.kind == LVAL_ADDR) {
    Val a = valEnsureReg(lv.addr);
    rvEmit("  lw %s, 0(%s)", regName(a.reg), regName(a.reg));
    return a;
  }

  base = emitStaticBase(lv.level);
  r = regAlloc();
  emitLoadOffset(regName(r), base, lv.byteOffset);
  if (lv.kind == LVAL_REF_PARAM) {
    rvEmit("  lw %s, 0(%s)", regName(r), regName(r));
  }
  return valReg(r);
}

void genStoreLValue(LValue lv, Val val) {
  const char* valRegName;
  int valIsZero = (val.kind == VAL_IMM && val.imm == 0);

  if (valIsZero) {
    valRegName = "zero";
  } else {
    val = valEnsureReg(val);
    valRegName = regName(val.reg);
  }

  if (lv.kind == LVAL_LOCAL) {
    const char* base = emitStaticBase(lv.level);
    emitStoreOffset(valRegName, base, lv.byteOffset);
  } else if (lv.kind == LVAL_REF_PARAM) {
    const char* base = emitStaticBase(lv.level);
    emitLoadOffset("t6", base, lv.byteOffset);
    rvEmit("  sw %s, 0(t6)", valRegName);
  } else { /* LVAL_ADDR */
    Val a = valEnsureReg(lv.addr);
    rvEmit("  sw %s, 0(%s)", valRegName, regName(a.reg));
    valFree(a);
  }

  if (!valIsZero)
    valFree(val);
}

LValue lvalueSpillAddr(LValue lv) {
  if (lv.kind == LVAL_ADDR) {
    lv.addr = valSpill(lv.addr);
  }
  return lv;
}

/* ------------------------------------------------------------------------ */
/* Arithmetic with constant folding and immediate forms                     */
/* ------------------------------------------------------------------------ */

Val genAdd(Val lhs, Val rhs) {
  if (lhs.kind == VAL_IMM && rhs.kind == VAL_IMM)
    return valImm(lhs.imm + rhs.imm);

  if (rhs.kind == VAL_IMM) {
    lhs = valEnsureReg(lhs);
    emitAddImm(regName(lhs.reg), regName(lhs.reg), rhs.imm);
    return lhs;
  }
  if (lhs.kind == VAL_IMM) {
    rhs = valEnsureReg(rhs);
    emitAddImm(regName(rhs.reg), regName(rhs.reg), lhs.imm);
    return rhs;
  }

  lhs = valEnsureReg(lhs);
  rhs = valEnsureReg(rhs);
  rvEmit("  add %s, %s, %s", regName(lhs.reg), regName(lhs.reg), regName(rhs.reg));
  valFree(rhs);
  return lhs;
}

Val genSub(Val lhs, Val rhs) {
  if (lhs.kind == VAL_IMM && rhs.kind == VAL_IMM)
    return valImm(lhs.imm - rhs.imm);

  if (rhs.kind == VAL_IMM) {
    lhs = valEnsureReg(lhs);
    emitAddImm(regName(lhs.reg), regName(lhs.reg), -rhs.imm);
    return lhs;
  }

  lhs = valEnsureReg(lhs);
  rhs = valEnsureReg(rhs);
  rvEmit("  sub %s, %s, %s", regName(lhs.reg), regName(lhs.reg), regName(rhs.reg));
  valFree(rhs);
  return lhs;
}

Val genMul(Val lhs, Val rhs) {
  if (lhs.kind == VAL_IMM && rhs.kind == VAL_IMM)
    return valImm(lhs.imm * rhs.imm);

  if (rhs.kind == VAL_IMM) {
    lhs = valEnsureReg(lhs);
    if (rhs.imm == 0) {
      rvEmit("  li %s, 0", regName(lhs.reg));
    } else if (rhs.imm == 1) {
      /* no-op */
    } else if (rhs.imm == 2) {
      rvEmit("  slli %s, %s, 1", regName(lhs.reg), regName(lhs.reg));
    } else if (rhs.imm == 4) {
      rvEmit("  slli %s, %s, 2", regName(lhs.reg), regName(lhs.reg));
    } else if (rhs.imm == 8) {
      rvEmit("  slli %s, %s, 3", regName(lhs.reg), regName(lhs.reg));
    } else {
      rvEmit("  li t6, %d", rhs.imm);
      rvEmit("  mul %s, %s, t6", regName(lhs.reg), regName(lhs.reg));
    }
    return lhs;
  }
  if (lhs.kind == VAL_IMM) {
    return genMul(rhs, lhs);
  }

  lhs = valEnsureReg(lhs);
  rhs = valEnsureReg(rhs);
  rvEmit("  mul %s, %s, %s", regName(lhs.reg), regName(lhs.reg), regName(rhs.reg));
  valFree(rhs);
  return lhs;
}

Val genDiv(Val lhs, Val rhs) {
  if (lhs.kind == VAL_IMM && rhs.kind == VAL_IMM && rhs.imm != 0)
    return valImm(lhs.imm / rhs.imm);

  if (rhs.kind == VAL_IMM) {
    lhs = valEnsureReg(lhs);
    if (rhs.imm != 1) {
      rvEmit("  li t6, %d", rhs.imm);
      rvEmit("  div %s, %s, t6", regName(lhs.reg), regName(lhs.reg));
    }
    return lhs;
  }

  lhs = valEnsureReg(lhs);
  rhs = valEnsureReg(rhs);
  rvEmit("  div %s, %s, %s", regName(lhs.reg), regName(lhs.reg), regName(rhs.reg));
  valFree(rhs);
  return lhs;
}

Val genNeg(Val v) {
  if (v.kind == VAL_IMM)
    return valImm(-v.imm);
  v = valEnsureReg(v);
  rvEmit("  neg %s, %s", regName(v.reg), regName(v.reg));
  return v;
}

/* ------------------------------------------------------------------------ */
/* Control flow                                                             */
/* ------------------------------------------------------------------------ */

void genJump(int targetLabel) {
  rvEmit("  j .L%d", targetLabel);
}

void genBranchIfFalse(TokenType op, Val left, Val right, int falseLabel) {
  const char* rL;
  const char* rR;
  const char* br = "bne";

  if (left.kind == VAL_IMM && right.kind == VAL_IMM) {
    int cond = 0;
    switch (op) {
    case SB_EQ:  cond = (left.imm == right.imm); break;
    case SB_NEQ: cond = (left.imm != right.imm); break;
    case SB_LT:  cond = (left.imm <  right.imm); break;
    case SB_LE:  cond = (left.imm <= right.imm); break;
    case SB_GT:  cond = (left.imm >  right.imm); break;
    case SB_GE:  cond = (left.imm >= right.imm); break;
    default: break;
    }
    if (!cond) genJump(falseLabel);
    return;
  }

  if (left.kind == VAL_IMM) {
    if (left.imm == 0) {
      rL = "zero";
    } else {
      rvEmit("  li t6, %d", left.imm);
      rL = "t6";
    }
  } else {
    left = valEnsureReg(left);
    rL = regName(left.reg);
  }

  if (right.kind == VAL_IMM) {
    if (right.imm == 0) {
      rR = "zero";
    } else {
      rvEmit("  li t5, %d", right.imm);
      rR = "t5";
    }
  } else {
    right = valEnsureReg(right);
    rR = regName(right.reg);
  }

  switch (op) {
  case SB_EQ:  br = "bne"; break;
  case SB_NEQ: br = "beq"; break;
  case SB_LT:  br = "bge"; break;
  case SB_LE:  br = "bgt"; break;
  case SB_GT:  br = "ble"; break;
  case SB_GE:  br = "blt"; break;
  default: break;
  }

  rvEmit("  %s %s, %s, .L%d", br, rL, rR, falseLabel);
  valFree(left);
  valFree(right);
}

/* ------------------------------------------------------------------------ */
/* Calls and predefined I/O                                                 */
/* ------------------------------------------------------------------------ */

int isPredefinedProcedure(Object* proc) {
  return ((proc == writeiProcedure) ||
          (proc == writecProcedure) ||
          (proc == writelnProcedure));
}

int isPredefinedFunction(Object* func) {
  return ((func == readiFunction) ||
          (func == readcFunction));
}

void genPredefinedProcCall(Object* proc, Val args[], int argCount) {
  if (proc == writeiProcedure) {
    if (argCount > 0) emitMoveValTo("a0", args[0]);
    rvEmit("  li a7, %d", ECALL_PRINT_INT);
    rvEmit("  ecall");
  } else if (proc == writecProcedure) {
    if (argCount > 0) emitMoveValTo("a0", args[0]);
    rvEmit("  li a7, %d", ECALL_PRINT_CHAR);
    rvEmit("  ecall");
  } else if (proc == writelnProcedure) {
    rvEmit("  li a0, 10");
    rvEmit("  li a7, %d", ECALL_PRINT_CHAR);
    rvEmit("  ecall");
  }
}

Val genPredefinedFuncCall(Object* func) {
  int r;
  if (func == readiFunction) {
    rvEmit("  li a7, %d", ECALL_READ_INT);
    rvEmit("  ecall");
  } else if (func == readcFunction) {
    rvEmit("  li a7, %d", ECALL_READ_CHAR);
    rvEmit("  ecall");
  }
  if (regFreeCount() > 0) {
    r = regAlloc();
    rvEmit("  mv %s, a0", regName(r));
    return valReg(r);
  } else {
    Val s;
    s.kind = VAL_SPILL;
    s.reg = -1;
    s.imm = 0;
    s.spillOffset = allocFrameTemp();
    emitStoreOffset("a0", "s0", s.spillOffset);
    return s;
  }
}

static Val genCallCommon(Object* obj, int isFunc, Val args[], int argCount) {
  int inArgs[NUM_TEMP_REGS];
  int savedRegs[NUM_TEMP_REGS];
  int savedCount = 0;
  int extraStackArgs = (argCount > 8) ? (argCount - 8) : 0;
  int i, regArgs, level, targetLabel;
  Scope* parentScope;

  for (i = 0; i < NUM_TEMP_REGS; i++) inArgs[i] = 0;
  for (i = 0; i < argCount; i++) {
    if (args[i].kind == VAL_REG && args[i].reg >= 0 && args[i].reg < NUM_TEMP_REGS)
      inArgs[args[i].reg] = 1;
  }
  for (i = 0; i < NUM_TEMP_REGS; i++) {
    if (regUsed[i] && !inArgs[i])
      savedRegs[savedCount++] = i;
  }

  /* Save live caller-saved temp registers across the call */
  if (savedCount > 0) {
    rvEmit("  addi sp, sp, %d", -(savedCount * WORD_SIZE));
    for (i = 0; i < savedCount; i++) {
      rvEmit("  sw %s, %d(sp)", regName(savedRegs[i]), i * WORD_SIZE);
    }
  }

  /* Push extra arguments (> 8) onto hardware stack */
  if (extraStackArgs > 0) {
    rvEmit("  addi sp, sp, %d", -(extraStackArgs * WORD_SIZE));
    for (i = 8; i < argCount; i++) {
      emitMoveValTo("t6", args[i]);
      rvEmit("  sw t6, %d(sp)", (i - 8) * WORD_SIZE);
    }
  }

  /* Place first <= 8 arguments into a0..a7 */
  regArgs = (argCount < 8) ? argCount : 8;
  for (i = 0; i < regArgs; i++) {
    char aReg[8];
    snprintf(aReg, sizeof(aReg), "a%d", i);
    emitMoveValTo(aReg, args[i]);
  }

  /* Compute static link into t5 */
  parentScope = isFunc ? obj->funcAttrs->scope->outer : obj->procAttrs->scope->outer;
  level = computeNestedLevel(parentScope);
  if (level == 0) {
    rvEmit("  mv t5, s0");
  } else {
    rvEmit("  lw t5, -12(s0)");
    for (i = 1; i < level; i++) {
      rvEmit("  lw t5, -12(t5)");
    }
  }

  targetLabel = isFunc ? obj->funcAttrs->codeAddress : obj->procAttrs->codeAddress;
  rvEmit("  call .L%d", targetLabel);

  if (extraStackArgs > 0) {
    rvEmit("  addi sp, sp, %d", extraStackArgs * WORD_SIZE);
  }

  if (savedCount > 0) {
    for (i = 0; i < savedCount; i++) {
      rvEmit("  lw %s, %d(sp)", regName(savedRegs[i]), i * WORD_SIZE);
    }
    rvEmit("  addi sp, sp, %d", savedCount * WORD_SIZE);
  }

  if (isFunc) {
    if (regFreeCount() > 0) {
      int r = regAlloc();
      rvEmit("  mv %s, a0", regName(r));
      return valReg(r);
    } else {
      Val s;
      s.kind = VAL_SPILL;
      s.reg = -1;
      s.imm = 0;
      s.spillOffset = allocFrameTemp();
      emitStoreOffset("a0", "s0", s.spillOffset);
      return s;
    }
  }

  return valImm(0);
}

void genProcCall(Object* proc, Val args[], int argCount) {
  genCallCommon(proc, 0, args, argCount);
}

Val genFuncCall(Object* func, Val args[], int argCount) {
  return genCallCommon(func, 1, args, argCount);
}

/* ------------------------------------------------------------------------ */
/* Code buffer lifecycle                                                    */
/* ------------------------------------------------------------------------ */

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
  FILE* f = fopen(fileName, "w");
  if (f == NULL) return IO_ERROR;
  rvPrint(f);
  fclose(f);
  return IO_SUCCESS;
}

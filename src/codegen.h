/*
 * codegen.h -- code generation for the KPL compiler, RISC-V (RV32IM) backend.
 *
 * The parser calls exactly the same set of functions as the original stack
 * machine backend, so parser.c, scanner.c, symtab.c and semantics.c are
 * reused unchanged. Only the bodies of these functions differ: instead of
 * appending a stack machine instruction, they append RISC-V instructions.
 *
 * Word based offsets of the stack machine (local offsets, frame sizes, return
 * value offset) are multiplied by 4 here, because RISC-V addresses bytes.
 */

#ifndef __CODEGEN_H__
#define __CODEGEN_H__

#include "symtab.h"
#include "instructions.h"
#include "riscv.h"

#define RESERVED_WORDS 4

/* Byte size of one stack machine word. */
#define WORD_SIZE 4

#define PROCEDURE_PARAM_COUNT(proc) (proc->procAttrs->paramCount)
#define PROCEDURE_SCOPE(proc) (proc->procAttrs->scope)
#define PROCEDURE_FRAME_SIZE(proc) (proc->procAttrs->scope->frameSize)

#define FUNCTION_PARAM_COUNT(func) (func->funcAttrs->paramCount)
#define FUNCTION_SCOPE(func) (func->funcAttrs->scope)
#define FUNCTION_FRAME_SIZE(func) (func->funcAttrs->scope->frameSize)

#define PROGRAM_SCOPE(prog) (prog->progAttrs->scope)
#define PROGRAM_FRAME_SIZE(prog) (prog->progAttrs->scope->frameSize)

#define VARIABLE_OFFSET(var) (var->varAttrs->localOffset)
#define VARIABLE_SCOPE(var) (var->varAttrs->scope)

#define PARAMETER_OFFSET(param) (param->paramAttrs->localOffset)
#define PARAMETER_SCOPE(param) (param->paramAttrs->scope)

#define RETURN_VALUE_OFFSET 0
#define DYNAMIC_LINK_OFFSET 1
#define RETURN_ADDRESS_OFFSET 2
#define STATIC_LINK_OFFSET 3

int computeNestedLevel(Scope* scope);

void genVariableAddress(Object* var);
void genVariableValue(Object* var);

void genParameterAddress(Object* param);
void genParameterValue(Object* param);

void genReturnValueAddress(Object* func);

void genArrayElementAddress(Type* arrayType);
void genArrayElementValue(Type* arrayType);

void genPredefinedProcedureCall(Object* proc);
void genProcedureCall(Object* proc);

void genPredefinedFunctionCall(Object* func);
void genFunctionCall(Object* func);

void genLA(int level, int offset);
void genLV(int level, int offset);
void genLC(WORD constant);
void genLI(void);
void genINT(int delta);
int genBlockINT(int locals);
void updateBlockINT(int inst, int locals);
void genDCT(int delta);
RvJump* genJ(CodeAddress label);
RvJump* genFJ(CodeAddress label);
void genHL(void);
void genST(void);
void genCALL(int level, CodeAddress label);
void genEP(void);
void genEF(void);
void genRC(void);
void genRI(void);
void genWRC(void);
void genWRI(void);
void genWLN(void);
void genAD(void);
void genSB(void);
void genML(void);
void genDV(void);
void genNEG(void);
void genCV(void);
void genEQ(void);
void genNE(void);
void genGT(void);
void genGE(void);
void genLT(void);
void genLE(void);

void updateJ(RvJump* jmp, CodeAddress label);
void updateFJ(RvJump* jmp, CodeAddress label);

CodeAddress getCurrentCodeAddress(void);
int isPredefinedProcedure(Object* proc);
int isPredefinedFunction(Object* func);

void initCodeBuffer(void);
void printCodeBuffer(void);
void cleanCodeBuffer(void);

int serialize(char* fileName);

#endif


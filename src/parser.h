/* 
 * @copyright (c) 2008, Hedspi, Hanoi University of Technology
 * @author Huu-Duc Nguyen
 * @version 1.0
 */
#ifndef __PARSER_H__
#define __PARSER_H__
#include "token.h"
#include "symtab.h"
#include "codegen.h"

void scan(void);
void eat(TokenType tokenType);

void compileProgram(void);
void compileBlock(Object* owner, int entryLabel);
void compileConstDecls(void);
void compileTypeDecls(void);
void compileVarDecls(void);
void compileSubDecls(void);
void compileFuncDecl(void);
void compileProcDecl(void);
ConstantValue* compileUnsignedConstant(void);
ConstantValue* compileConstant(void);
ConstantValue* compileConstant2(void);
Type* compileType(void);
Type* compileBasicType(void);
void compileParams(void);
void compileParam(void);
void compileStatements(void);
void compileStatement(void);
LValue compileLValue(Type** outType);
LValue compileLValueAfterIdent(Type** outType);
void compileAssignSt(void);
int  isMultiAssignAhead(void);
void compileMultiAssignSt(void);
void compileCallSt(void);
void compileGroupSt(void);
void compileIfSt(void);
void compileWhileSt(void);
void compileForSt(void);
Val  compileArgument(Object* param);
int  compileArguments(ObjectNode* paramList, Val args[], int maxArgs);
void compileCondition(int falseLabel);
Val  compileExpression(Type** outType);
Val  compileExpression2(Type** outType);
Val  compileExpression3(Type* argType1, Val lhs, Type** outType);
Val  compileTerm(Type** outType);
Val  compileTerm2(Type* argType1, Val lhs, Type** outType);
Val  compileSumFactor(Type** outType);
Val  compileFactor(Type** outType);
Val  compileIndexes(Type* arrayType, Val baseAddr, Type** outType);

int compile(char *fileName);

#endif

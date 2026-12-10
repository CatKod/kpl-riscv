/* 
 * @copyright (c) 2008, Hedspi, Hanoi University of Technology
 * @author Huu-Duc Nguyen
 * @version 1.0
 *
 * Modified to emit native RISC-V (RV32IM) directly via codegen.h without
 * passing through a stack-machine intermediate representation.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "reader.h"
#include "scanner.h"
#include "parser.h"
#include "semantics.h"
#include "error.h"
#include "debug.h"
#include "codegen.h"

#define MAX_MULTI_VARS 32
#define MAX_CALL_ARGS  32

Token *currentToken;
Token *lookAhead;

extern Type* intType;
extern Type* charType;
extern SymTab* symtab;

int isMultiAssignAhead(void) {
  Token* next = peekTokenAfterIndexes();
  return (next != NULL) && (next->tokenType == SB_COMMA);
}

void scan(void) {
  Token* tmp = currentToken;
  currentToken = lookAhead;
  lookAhead = getBufferedToken();
  free(tmp);
}

void eat(TokenType tokenType) {
  if (lookAhead->tokenType == tokenType) {
    scan();
  } else missingToken(tokenType, lookAhead->lineNo, lookAhead->colNo);
}

void compileProgram(void) {
  Object* program;

  eat(KW_PROGRAM);
  eat(TK_IDENT);

  program = createProgramObject(currentToken->string);
  program->progAttrs->codeAddress = 0;
  enterBlock(program->progAttrs->scope);

  eat(SB_SEMICOLON);

  compileBlock(program, -1);
  eat(SB_PERIOD);

  exitBlock();
}

void compileConstDecls(void) {
  Object* constObj;
  ConstantValue* constValue;

  if (lookAhead->tokenType == KW_CONST) {
    eat(KW_CONST);
    do {
      eat(TK_IDENT);
      checkFreshIdent(currentToken->string);
      constObj = createConstantObject(currentToken->string);
      declareObject(constObj);

      eat(SB_EQ);
      constValue = compileConstant();
      constObj->constAttrs->value = constValue;

      eat(SB_SEMICOLON);
    } while (lookAhead->tokenType == TK_IDENT);
  }
}

void compileTypeDecls(void) {
  Object* typeObj;
  Type* actualType;

  if (lookAhead->tokenType == KW_TYPE) {
    eat(KW_TYPE);
    do {
      eat(TK_IDENT);

      checkFreshIdent(currentToken->string);
      typeObj = createTypeObject(currentToken->string);
      declareObject(typeObj);

      eat(SB_EQ);
      actualType = compileType();
      typeObj->typeAttrs->actualType = actualType;

      eat(SB_SEMICOLON);
    } while (lookAhead->tokenType == TK_IDENT);
  }
}

void compileVarDecls(void) {
  Object* varObj;
  Type* varType;

  if (lookAhead->tokenType == KW_VAR) {
    eat(KW_VAR);
    do {
      eat(TK_IDENT);
      checkFreshIdent(currentToken->string);
      varObj = createVariableObject(currentToken->string);
      eat(SB_COLON);
      varType = compileType();
      varObj->varAttrs->type = varType;
      declareObject(varObj);
      eat(SB_SEMICOLON);
    } while (lookAhead->tokenType == TK_IDENT);
  }
}

void compileBlock(Object* owner, int entryLabel) {
  FramePatch patch;

  compileConstDecls();
  compileTypeDecls();
  compileVarDecls();

  if (owner->kind == OBJ_PROGRAM) {
    if ((lookAhead->tokenType == KW_FUNCTION) || (lookAhead->tokenType == KW_PROCEDURE)) {
      int mainBody = rvNewLabel();
      genJump(mainBody);
      compileSubDecls();
      rvPlaceLabel(mainBody);
    }
  } else {
    compileSubDecls();
  }

  patch = genBlockPrologue(owner, entryLabel);

  eat(KW_BEGIN);
  compileStatements();
  eat(KW_END);

  if (owner->kind == OBJ_PROGRAM)
    genProgramExit(patch);
  else
    genBlockEpilogue(owner, patch);
}

void compileSubDecls(void) {
  while ((lookAhead->tokenType == KW_FUNCTION) || (lookAhead->tokenType == KW_PROCEDURE)) {
    if (lookAhead->tokenType == KW_FUNCTION)
      compileFuncDecl();
    else
      compileProcDecl();
  }
}

void compileFuncDecl(void) {
  Object* funcObj;
  Type* returnType;
  int entryLabel;

  eat(KW_FUNCTION);
  eat(TK_IDENT);

  checkFreshIdent(currentToken->string);
  funcObj = createFunctionObject(currentToken->string);
  entryLabel = rvNewLabel();
  funcObj->funcAttrs->codeAddress = entryLabel;
  declareObject(funcObj);

  enterBlock(funcObj->funcAttrs->scope);

  compileParams();

  eat(SB_COLON);
  returnType = compileBasicType();
  funcObj->funcAttrs->returnType = returnType;

  eat(SB_SEMICOLON);

  compileBlock(funcObj, entryLabel);

  eat(SB_SEMICOLON);

  exitBlock();
}

void compileProcDecl(void) {
  Object* procObj;
  int entryLabel;

  eat(KW_PROCEDURE);
  eat(TK_IDENT);

  checkFreshIdent(currentToken->string);
  procObj = createProcedureObject(currentToken->string);
  entryLabel = rvNewLabel();
  procObj->procAttrs->codeAddress = entryLabel;
  declareObject(procObj);

  enterBlock(procObj->procAttrs->scope);

  compileParams();

  eat(SB_SEMICOLON);

  compileBlock(procObj, entryLabel);

  eat(SB_SEMICOLON);

  exitBlock();
}

ConstantValue* compileUnsignedConstant(void) {
  ConstantValue* constValue = NULL;
  Object* obj;

  switch (lookAhead->tokenType) {
  case TK_NUMBER:
    eat(TK_NUMBER);
    constValue = makeIntConstant(currentToken->value);
    break;
  case TK_IDENT:
    eat(TK_IDENT);
    obj = checkDeclaredConstant(currentToken->string);
    constValue = duplicateConstantValue(obj->constAttrs->value);
    break;
  case TK_CHAR:
    eat(TK_CHAR);
    constValue = makeCharConstant(currentToken->string[0]);
    break;
  default:
    error(ERR_INVALID_CONSTANT, lookAhead->lineNo, lookAhead->colNo);
    break;
  }
  return constValue;
}

ConstantValue* compileConstant(void) {
  ConstantValue* constValue;

  switch (lookAhead->tokenType) {
  case SB_PLUS:
    eat(SB_PLUS);
    constValue = compileConstant2();
    break;
  case SB_MINUS:
    eat(SB_MINUS);
    constValue = compileConstant2();
    constValue->intValue = - constValue->intValue;
    break;
  case TK_CHAR:
    eat(TK_CHAR);
    constValue = makeCharConstant(currentToken->string[0]);
    break;
  default:
    constValue = compileConstant2();
    break;
  }
  return constValue;
}

ConstantValue* compileConstant2(void) {
  ConstantValue* constValue = NULL;
  Object* obj;

  switch (lookAhead->tokenType) {
  case TK_NUMBER:
    eat(TK_NUMBER);
    constValue = makeIntConstant(currentToken->value);
    break;
  case TK_IDENT:
    eat(TK_IDENT);
    obj = checkDeclaredConstant(currentToken->string);
    if (obj->constAttrs->value->type == TP_INT)
      constValue = duplicateConstantValue(obj->constAttrs->value);
    else
      error(ERR_UNDECLARED_INT_CONSTANT, currentToken->lineNo, currentToken->colNo);
    break;
  default:
    error(ERR_INVALID_CONSTANT, lookAhead->lineNo, lookAhead->colNo);
    break;
  }
  return constValue;
}

Type* compileType(void) {
  Type* type = NULL;
  Type* elementType;
  int arraySize;
  Object* obj;

  switch (lookAhead->tokenType) {
  case KW_INTEGER:
    eat(KW_INTEGER);
    type = makeIntType();
    break;
  case KW_CHAR:
    eat(KW_CHAR);
    type = makeCharType();
    break;
  case KW_ARRAY:
    eat(KW_ARRAY);
    eat(SB_LSEL);
    eat(TK_NUMBER);

    arraySize = currentToken->value;

    eat(SB_RSEL);
    eat(KW_OF);
    elementType = compileType();
    type = makeArrayType(arraySize, elementType);
    break;
  case TK_IDENT:
    eat(TK_IDENT);
    obj = checkDeclaredType(currentToken->string);
    type = duplicateType(obj->typeAttrs->actualType);
    break;
  default:
    error(ERR_INVALID_TYPE, lookAhead->lineNo, lookAhead->colNo);
    break;
  }
  return type;
}

Type* compileBasicType(void) {
  Type* type = NULL;

  switch (lookAhead->tokenType) {
  case KW_INTEGER:
    eat(KW_INTEGER);
    type = makeIntType();
    break;
  case KW_CHAR:
    eat(KW_CHAR);
    type = makeCharType();
    break;
  default:
    error(ERR_INVALID_BASICTYPE, lookAhead->lineNo, lookAhead->colNo);
    break;
  }
  return type;
}

void compileParams(void) {
  if (lookAhead->tokenType == SB_LPAR) {
    eat(SB_LPAR);
    compileParam();
    while (lookAhead->tokenType == SB_SEMICOLON) {
      eat(SB_SEMICOLON);
      compileParam();
    }
    eat(SB_RPAR);
  }
}

void compileParam(void) {
  Object* param;
  Type* type;
  enum ParamKind paramKind = PARAM_VALUE;

  if (lookAhead->tokenType == KW_VAR) {
    paramKind = PARAM_REFERENCE;
    eat(KW_VAR);
  }

  eat(TK_IDENT);
  checkFreshIdent(currentToken->string);
  param = createParameterObject(currentToken->string, paramKind);
  eat(SB_COLON);
  type = compileBasicType();
  param->paramAttrs->type = type;
  declareObject(param);
}

void compileStatements(void) {
  compileStatement();
  while (lookAhead->tokenType == SB_SEMICOLON) {
    eat(SB_SEMICOLON);
    compileStatement();
  }
}

void compileStatement(void) {
  int savedTemp = saveTempTop();

  switch (lookAhead->tokenType) {
  case TK_IDENT:
    if (isMultiAssignAhead())
      compileMultiAssignSt();
    else
      compileAssignSt();
    regReset();
    rvEmitBlank();
    break;
  case KW_CALL:
    compileCallSt();
    regReset();
    rvEmitBlank();
    break;
  case KW_BEGIN:
    compileGroupSt();
    break;
  case KW_IF:
    compileIfSt();
    rvEmitBlank();
    break;
  case KW_WHILE:
    compileWhileSt();
    rvEmitBlank();
    break;
  case KW_FOR:
    compileForSt();
    rvEmitBlank();
    break;
    // EmptySt needs to check FOLLOW tokens
  case SB_SEMICOLON:
  case KW_END:
  case KW_ELSE:
    break;
  default:
    error(ERR_INVALID_STATEMENT, lookAhead->lineNo, lookAhead->colNo);
    break;
  }

  restoreTempTop(savedTemp);
}

LValue compileLValue(Type** outType) {
  eat(TK_IDENT);
  return compileLValueAfterIdent(outType);
}

LValue compileLValueAfterIdent(Type** outType) {
  Object* var;
  Type* varType = NULL;
  LValue lv;

  var = checkDeclaredLValueIdent(currentToken->string);
  lv = genLValueBase(var);

  switch (var->kind) {
  case OBJ_VARIABLE:
    if (var->varAttrs->type->typeClass == TP_ARRAY) {
      Val baseAddr = genLValueAddr(lv);
      lv.kind = LVAL_ADDR;
      lv.addr = compileIndexes(var->varAttrs->type, baseAddr, &varType);
    } else {
      varType = var->varAttrs->type;
    }
    break;
  case OBJ_PARAMETER:
    varType = var->paramAttrs->type;
    break;
  case OBJ_FUNCTION:
    varType = var->funcAttrs->returnType;
    break;
  default:
    error(ERR_INVALID_LVALUE, currentToken->lineNo, currentToken->colNo);
  }

  *outType = varType;
  return lv;
}

void compileAssignSt(void) {
  Type* varType = NULL;
  Type* expType = NULL;
  LValue lv;
  Val expVal;

  lv = compileLValue(&varType);
  if (lv.kind == LVAL_ADDR && regFreeCount() <= 2) {
    lv = lvalueSpillAddr(lv);
  }

  eat(SB_ASSIGN);
  expVal = compileExpression(&expType);
  checkTypeEquality(varType, expType);

  genStoreLValue(lv, expVal);
}

void compileMultiAssignSt(void) {
  LValue lhs[MAX_MULTI_VARS];
  Type*  varTypes[MAX_MULTI_VARS];
  Val    rhs[MAX_MULTI_VARS];
  Type*  expTypes[MAX_MULTI_VARS];
  int nVars = 0, nExps = 0;
  int i;

  /* 1. Parse LHS variables; keep scalar lvalues zero-cost, spill array addrs if tight */
  do {
    eat(TK_IDENT);
    lhs[nVars] = compileLValueAfterIdent(&varTypes[nVars]);
    if (lhs[nVars].kind == LVAL_ADDR && regFreeCount() <= 2) {
      lhs[nVars] = lvalueSpillAddr(lhs[nVars]);
    }
    nVars++;
    if (lookAhead->tokenType == SB_COMMA) {
      eat(SB_COMMA);
    } else break;
  } while (nVars < MAX_MULTI_VARS);

  eat(SB_ASSIGN);

  /* 2. Evaluate all RHS expressions into registers (spilling only if regs get tight) */
  do {
    rhs[nExps] = compileExpression(&expTypes[nExps]);
    if (regFreeCount() <= 2) {
      rhs[nExps] = valSpill(rhs[nExps]);
    }
    nExps++;
    if (lookAhead->tokenType == SB_COMMA) {
      eat(SB_COMMA);
    } else break;
  } while (nExps < MAX_MULTI_VARS);

  /* 3. Semantic checks */
  if (nVars != nExps)
    error(ERR_ASSIGN_COUNT_INCONSISTENCY, currentToken->lineNo, currentToken->colNo);

  for (i = 0; i < nVars; i++)
    checkTypeEquality(varTypes[i], expTypes[i]);

  /* 4. Store all RHS values into their corresponding LHS targets */
  for (i = 0; i < nVars; i++) {
    genStoreLValue(lhs[i], rhs[i]);
  }
}

void compileCallSt(void) {
  Object* proc;
  Val args[MAX_CALL_ARGS];
  int argCount;

  eat(KW_CALL);
  eat(TK_IDENT);

  proc = checkDeclaredProcedure(currentToken->string);
  argCount = compileArguments(proc->procAttrs->paramList, args, MAX_CALL_ARGS);

  if (isPredefinedProcedure(proc)) {
    genPredefinedProcCall(proc, args, argCount);
  } else {
    genProcCall(proc, args, argCount);
  }
}

void compileGroupSt(void) {
  eat(KW_BEGIN);
  compileStatements();
  eat(KW_END);
}

void compileIfSt(void) {
  int falseLabel = rvNewLabel();

  eat(KW_IF);
  compileCondition(falseLabel);
  eat(KW_THEN);

  compileStatement();
  if (lookAhead->tokenType == KW_ELSE) {
    int endLabel = rvNewLabel();
    genJump(endLabel);
    rvPlaceLabel(falseLabel);
    eat(KW_ELSE);
    compileStatement();
    rvPlaceLabel(endLabel);
  } else {
    rvPlaceLabel(falseLabel);
  }
}

void compileWhileSt(void) {
  int beginWhile = rvNewLabel();
  int endWhile = rvNewLabel();

  rvPlaceLabel(beginWhile);
  eat(KW_WHILE);
  compileCondition(endWhile);
  eat(KW_DO);
  compileStatement();
  genJump(beginWhile);
  rvPlaceLabel(endWhile);
}

void compileForSt(void) {
  int beginLoop = rvNewLabel();
  int endLoop = rvNewLabel();
  Type* varType = NULL;
  Type* type = NULL;
  LValue lv;
  Val initVal, curVal, limitVal, nextVal;

  eat(KW_FOR);

  lv = compileLValue(&varType);
  /* If loop var is an array element, spill its address so it persists across the body */
  if (lv.kind == LVAL_ADDR) {
    lv = lvalueSpillAddr(lv);
  }

  eat(SB_ASSIGN);
  initVal = compileExpression(&type);
  checkTypeEquality(varType, type);
  genStoreLValue(lv, initVal);

  rvPlaceLabel(beginLoop);
  eat(KW_TO);

  curVal = genLoadLValue(lv);
  if (regFreeCount() <= 1) curVal = valSpill(curVal);
  limitVal = compileExpression(&type);
  checkTypeEquality(varType, type);
  genBranchIfFalse(SB_LE, curVal, limitVal, endLoop);

  eat(KW_DO);
  compileStatement();

  nextVal = genLoadLValue(lv);
  nextVal = genAdd(nextVal, valImm(1));
  genStoreLValue(lv, nextVal);

  genJump(beginLoop);
  rvPlaceLabel(endLoop);
}

Val compileArgument(Object* param) {
  Type* type = NULL;
  Val v;

  if (param->paramAttrs->kind == PARAM_VALUE) {
    v = compileExpression(&type);
    checkTypeEquality(type, param->paramAttrs->type);
  } else {
    LValue lv = compileLValue(&type);
    checkTypeEquality(type, param->paramAttrs->type);
    v = genLValueAddr(lv);
  }
  return v;
}

int compileArguments(ObjectNode* paramList, Val args[], int maxArgs) {
  ObjectNode* node = paramList;
  int count = 0;

  switch (lookAhead->tokenType) {
  case SB_LPAR:
    eat(SB_LPAR);
    if (node == NULL)
      error(ERR_PARAMETERS_ARGUMENTS_INCONSISTENCY, currentToken->lineNo, currentToken->colNo);
    args[count] = compileArgument(node->object);
    if (regFreeCount() <= 1) args[count] = valSpill(args[count]);
    count++;
    node = node->next;

    while (lookAhead->tokenType == SB_COMMA) {
      eat(SB_COMMA);
      if (node == NULL)
        error(ERR_PARAMETERS_ARGUMENTS_INCONSISTENCY, currentToken->lineNo, currentToken->colNo);
      if (count < maxArgs) {
        args[count] = compileArgument(node->object);
        if (regFreeCount() <= 1) args[count] = valSpill(args[count]);
        count++;
      }
      node = node->next;
    }

    if (node != NULL)
      error(ERR_PARAMETERS_ARGUMENTS_INCONSISTENCY, currentToken->lineNo, currentToken->colNo);

    eat(SB_RPAR);
    break;
    // Check FOLLOW set
  case SB_TIMES:
  case SB_SLASH:
  case SB_PLUS:
  case SB_MINUS:
  case KW_TO:
  case KW_DO:
  case SB_RPAR:
  case SB_COMMA:
  case SB_EQ:
  case SB_NEQ:
  case SB_LE:
  case SB_LT:
  case SB_GE:
  case SB_GT:
  case SB_RSEL:
  case SB_SEMICOLON:
  case KW_END:
  case KW_ELSE:
  case KW_THEN:
    break;
  default:
    error(ERR_INVALID_ARGUMENTS, lookAhead->lineNo, lookAhead->colNo);
  }
  return count;
}

void compileCondition(int falseLabel) {
  Type* type1 = NULL;
  Type* type2 = NULL;
  TokenType op;
  Val left, right;

  left = compileExpression(&type1);
  checkBasicType(type1);
  if (regFreeCount() <= 1) left = valSpill(left);

  op = lookAhead->tokenType;
  switch (op) {
  case SB_EQ:  eat(SB_EQ);  break;
  case SB_NEQ: eat(SB_NEQ); break;
  case SB_LE:  eat(SB_LE);  break;
  case SB_LT:  eat(SB_LT);  break;
  case SB_GE:  eat(SB_GE);  break;
  case SB_GT:  eat(SB_GT);  break;
  default:
    error(ERR_INVALID_COMPARATOR, lookAhead->lineNo, lookAhead->colNo);
  }

  right = compileExpression(&type2);
  checkTypeEquality(type1, type2);

  genBranchIfFalse(op, left, right, falseLabel);
}

Val compileExpression(Type** outType) {
  Type* type = NULL;
  Val v;

  switch (lookAhead->tokenType) {
  case SB_PLUS:
    eat(SB_PLUS);
    v = compileExpression2(&type);
    checkIntType(type);
    break;
  case SB_MINUS:
    eat(SB_MINUS);
    v = compileExpression2(&type);
    checkIntType(type);
    v = genNeg(v);
    break;
  default:
    v = compileExpression2(&type);
    break;
  }
  *outType = type;
  return v;
}

Val compileExpression2(Type** outType) {
  Type* type = NULL;
  Val v;

  v = compileTerm(&type);
  v = compileExpression3(type, v, outType);
  return v;
}

Val compileExpression3(Type* argType1, Val lhs, Type** outType) {
  Type* argType2 = NULL;
  Val rhs;

  switch (lookAhead->tokenType) {
  case SB_PLUS:
    eat(SB_PLUS);
    checkIntType(argType1);
    if (regFreeCount() <= 1) lhs = valSpill(lhs);
    rhs = compileTerm(&argType2);
    checkIntType(argType2);
    lhs = genAdd(lhs, rhs);
    return compileExpression3(argType1, lhs, outType);
  case SB_MINUS:
    eat(SB_MINUS);
    checkIntType(argType1);
    if (regFreeCount() <= 1) lhs = valSpill(lhs);
    rhs = compileTerm(&argType2);
    checkIntType(argType2);
    lhs = genSub(lhs, rhs);
    return compileExpression3(argType1, lhs, outType);
    // check the FOLLOW set
  case KW_TO:
  case KW_DO:
  case SB_RPAR:
  case SB_COMMA:
  case SB_EQ:
  case SB_NEQ:
  case SB_LE:
  case SB_LT:
  case SB_GE:
  case SB_GT:
  case SB_RSEL:
  case SB_SEMICOLON:
  case KW_END:
  case KW_ELSE:
  case KW_THEN:
    *outType = argType1;
    return lhs;
  default:
    error(ERR_INVALID_EXPRESSION, lookAhead->lineNo, lookAhead->colNo);
  }
  *outType = argType1;
  return lhs;
}

Val compileTerm(Type** outType) {
  Type* type = NULL;
  Val v;

  v = compileFactor(&type);
  v = compileTerm2(type, v, outType);
  return v;
}

Val compileTerm2(Type* argType1, Val lhs, Type** outType) {
  Type* argType2 = NULL;
  Val rhs;

  switch (lookAhead->tokenType) {
  case SB_TIMES:
    eat(SB_TIMES);
    checkIntType(argType1);
    if (regFreeCount() <= 1) lhs = valSpill(lhs);
    rhs = compileFactor(&argType2);
    checkIntType(argType2);
    lhs = genMul(lhs, rhs);
    return compileTerm2(argType1, lhs, outType);
  case SB_SLASH:
    eat(SB_SLASH);
    checkIntType(argType1);
    if (regFreeCount() <= 1) lhs = valSpill(lhs);
    rhs = compileFactor(&argType2);
    checkIntType(argType2);
    lhs = genDiv(lhs, rhs);
    return compileTerm2(argType1, lhs, outType);
    // check the FOLLOW set
  case SB_PLUS:
  case SB_MINUS:
  case KW_TO:
  case KW_DO:
  case SB_RPAR:
  case SB_COMMA:
  case SB_EQ:
  case SB_NEQ:
  case SB_LE:
  case SB_LT:
  case SB_GE:
  case SB_GT:
  case SB_RSEL:
  case SB_SEMICOLON:
  case KW_END:
  case KW_ELSE:
  case KW_THEN:
    *outType = argType1;
    return lhs;
  default:
    error(ERR_INVALID_TERM, lookAhead->lineNo, lookAhead->colNo);
  }
  *outType = argType1;
  return lhs;
}

Val compileSumFactor(Type** outType) {
  Type* type = NULL;
  Type* expType = NULL;
  Val acc, rhs;

  acc = compileExpression(&type);
  checkIntType(type);

  while (lookAhead->tokenType == SB_COMMA) {
    eat(SB_COMMA);
    if (regFreeCount() <= 1) acc = valSpill(acc);
    rhs = compileExpression(&expType);
    checkIntType(expType);
    acc = genAdd(acc, rhs);
  }

  *outType = intType;
  return acc;
}

Val compileFactor(Type** outType) {
  Type* type = NULL;
  Object* obj;
  Val v = valImm(0);

  switch (lookAhead->tokenType) {
  case TK_NUMBER:
    eat(TK_NUMBER);
    type = intType;
    v = valImm(currentToken->value);
    break;
  case TK_CHAR:
    eat(TK_CHAR);
    type = charType;
    v = valImm(currentToken->value);
    break;
  case TK_IDENT:
    if (strcmp(lookAhead->string, "SUM") == 0 && isSumOperator(lookAhead->string)) {
      eat(TK_IDENT);
      v = compileSumFactor(&type);
      break;
    }
    eat(TK_IDENT);
    obj = checkDeclaredIdent(currentToken->string);

    switch (obj->kind) {
    case OBJ_CONSTANT:
      switch (obj->constAttrs->value->type) {
      case TP_INT:
        type = intType;
        v = valImm(obj->constAttrs->value->intValue);
        break;
      case TP_CHAR:
        type = charType;
        v = valImm(obj->constAttrs->value->charValue);
        break;
      default:
        break;
      }
      break;
    case OBJ_VARIABLE:
      if (obj->varAttrs->type->typeClass == TP_ARRAY) {
        LValue lv = genLValueBase(obj);
        Val baseAddr = genLValueAddr(lv);
        LValue elemLv;
        elemLv.kind = LVAL_ADDR;
        elemLv.level = 0;
        elemLv.byteOffset = 0;
        elemLv.addr = compileIndexes(obj->varAttrs->type, baseAddr, &type);
        v = genLoadLValue(elemLv);
      } else {
        LValue lv = genLValueBase(obj);
        type = obj->varAttrs->type;
        v = genLoadLValue(lv);
      }
      break;
    case OBJ_PARAMETER: {
      LValue lv = genLValueBase(obj);
      type = obj->paramAttrs->type;
      v = genLoadLValue(lv);
      break;
    }
    case OBJ_FUNCTION: {
      Val args[MAX_CALL_ARGS];
      int argCount = compileArguments(obj->funcAttrs->paramList, args, MAX_CALL_ARGS);
      if (isPredefinedFunction(obj)) {
        v = genPredefinedFuncCall(obj);
      } else {
        v = genFuncCall(obj, args, argCount);
      }
      type = obj->funcAttrs->returnType;
      break;
    }
    default:
      error(ERR_INVALID_FACTOR, currentToken->lineNo, currentToken->colNo);
      break;
    }
    break;
  case SB_LPAR:
    eat(SB_LPAR);
    v = compileExpression(&type);
    eat(SB_RPAR);
    break;
  default:
    error(ERR_INVALID_FACTOR, lookAhead->lineNo, lookAhead->colNo);
  }

  *outType = type;
  return v;
}

Val compileIndexes(Type* arrayType, Val baseAddr, Type** outType) {
  Type* type = NULL;
  Val idx;

  while (lookAhead->tokenType == SB_LSEL) {
    eat(SB_LSEL);
    if (regFreeCount() <= 1) baseAddr = valSpill(baseAddr);
    idx = compileExpression(&type);
    checkIntType(type);
    checkArrayType(arrayType);

    baseAddr = genIndexStep(baseAddr, idx, arrayType);
    arrayType = arrayType->elementType;
    eat(SB_RSEL);
  }
  checkBasicType(arrayType);
  *outType = arrayType;
  return baseAddr;
}

int compile(char *fileName) {
  if (openInputStream(fileName) == IO_ERROR)
    return IO_ERROR;

  currentToken = NULL;
  lookAhead = getBufferedToken();

  initSymTab();

  compileProgram();

  cleanSymTab();
  free(currentToken);
  free(lookAhead);
  resetTokenBuffer();
  closeInputStream();
  return IO_SUCCESS;
}

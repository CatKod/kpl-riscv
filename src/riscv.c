/*
 * riscv.c -- RISC-V (RV32IM) assembly emitter for the KPL compiler.
 *
 * The whole program is kept in memory as a list of text lines. Every line
 * owns the label .L<index>, so a jump to logical address n becomes "j .Ln"
 * and the RARS assembler resolves all branches itself.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "riscv.h"

#define MAX_LINES 200000
#define LINE_LEN  256

struct Line_ {
  char text[LINE_LEN];
  int  jumpLine;   /* index of the line to jump to, -1 if none */
};

static struct Line_ *lines;
static int lineCount;
static int lineCapacity;

/* marks[i] is 1 when line i must carry a .L<i> label: some jump or call
 * refers to it. It is kept independently of lineCount because a call can
 * refer to a line that has not been emitted yet. */
static unsigned char *marks;
static int markCapacity;

static void growMarks(int needed) {
  int newCapacity = markCapacity == 0 ? 1024 : markCapacity;
  while (newCapacity <= needed) newCapacity *= 2;
  marks = (unsigned char *) realloc(marks, newCapacity);
  memset(marks + markCapacity, 0, newCapacity - markCapacity);
  markCapacity = newCapacity;
}

static void setMark(int index) {
  if (index < 0) return;
  if (index >= markCapacity) growMarks(index);
  marks[index] = 1;
}

static void growLines(void) {
  int newCapacity = lineCapacity == 0 ? 1024 : lineCapacity * 2;
  lines = (struct Line_ *) realloc(lines, newCapacity * sizeof(struct Line_));
  lineCapacity = newCapacity;
}

void rvInit(void) {
  lineCount = 0;
  if (lines == NULL) growLines();
}

void rvClean(void) {
  free(lines); lines = NULL; lineCapacity = 0; lineCount = 0;
  free(marks); marks = NULL; markCapacity = 0;
}

void rvEmit(const char *fmt, ...) {
  va_list args;

  if (lineCount >= MAX_LINES) {
    fprintf(stderr, "riscv: program too large (%d lines)\n", lineCount);
    exit(1);
  }
  if (lineCount >= lineCapacity) growLines();

  va_start(args, fmt);
  vsnprintf(lines[lineCount].text, LINE_LEN, fmt, args);
  va_end(args);

  lines[lineCount].jumpLine = -1;
  lineCount++;
}

RvJump *rvEmitJump(const char *fmt, ...) {
  va_list args;
  RvJump *inst;
  char body[LINE_LEN];
  char buffer[LINE_LEN];
  const char *placeholder;
  int headLen;

  if (lineCount >= lineCapacity) growLines();

  va_start(args, fmt);
  vsnprintf(body, LINE_LEN, fmt, args);
  va_end(args);

  placeholder = strstr(body, "{L}");
  if (placeholder != NULL) {
    headLen = (int)(placeholder - body);
    snprintf(buffer, LINE_LEN, "%.*s{L}%s", headLen, body, placeholder + 3);
  } else {
    snprintf(buffer, LINE_LEN, "%s {L}", body);
  }

  inst = (RvJump *) malloc(sizeof(RvJump));
  inst->lineIndex = lineCount;
  inst->target = -1;

  snprintf(lines[lineCount].text, LINE_LEN, "%s", buffer);
  lines[lineCount].jumpLine = -1;
  lineCount++;

  return inst;
}

void rvPatch(RvJump *inst, CodeAddress target) {
  if (inst == NULL) return;
  inst->target = target;
  if (inst->lineIndex >= 0 && inst->lineIndex < lineCount) {
    lines[inst->lineIndex].jumpLine = target;
    setMark(target);
  }
}

void rvPatchLine(int lineIndex, const char *fmt, ...) {
  va_list args;
  if (lineIndex < 0 || lineIndex >= lineCount) return;
  va_start(args, fmt);
  vsnprintf(lines[lineIndex].text, LINE_LEN, fmt, args);
  va_end(args);
}

void rvMarkTarget(CodeAddress target) {
  setMark(target);
}

CodeAddress rvHere(void) {
  return lineCount;
}

void rvEmitLabeled(const char *fmt, ...) {
  va_list args;
  char body[LINE_LEN];

  va_start(args, fmt);
  vsnprintf(body, LINE_LEN, fmt, args);
  va_end(args);

  /* The label of this line is .L<lineCount>; rvPrint writes it before the
   * line because every emitted line is a possible jump target. */
  rvEmit("%s", body);
}

void rvPrint(FILE *out) {
  int i;

  fprintf(out, ".data\n");
  fprintf(out, ".align 2\n");
  fprintf(out, "kpl_stack:\n");
  fprintf(out, ".space %d\n", RV_STACK_WORDS * 4);
  fprintf(out, ".text\n");
  fprintf(out, ".globl main\n");
  fprintf(out, "main:\n");
  /* The stack machine numbers words from 0; the region in .data is the
   * memory behind word 0, so the frame base starts at kpl_stack and the
   * stack top starts one word below it, so that the first push lands on
   * kpl_stack[0]. */
  fprintf(out, "  la %s, kpl_stack\n", RV_FRAME_BASE);
  fprintf(out, "  la %s, kpl_stack\n", RV_STACK_TOP);
  fprintf(out, "  addi %s, %s, -4\n", RV_STACK_TOP, RV_STACK_TOP);

  for (i = 0; i < lineCount; i++) {
    char buffer[LINE_LEN];
    char *placeholder;

    /* Every line that some jump or call targets carries its own label. */
    if (i < markCapacity && marks[i]) fprintf(out, ".L%d:\n", i);

    strcpy(buffer, lines[i].text);

    /* Substitute the jump placeholder with the target label. */
    while ((placeholder = strstr(buffer, "{L}")) != NULL) {
      int target = lines[i].jumpLine;
      char label[32];
      char rebuilt[LINE_LEN];
      int headLen = (int)(placeholder - buffer);

      if (target < 0) {
        snprintf(label, sizeof(label), ".Lunknown");
      } else {
        snprintf(label, sizeof(label), ".L%d", target);
      }
      snprintf(rebuilt, LINE_LEN, "%.*s%s%s", headLen, buffer, label, placeholder + 3);
      strcpy(buffer, rebuilt);
    }

    fprintf(out, "%s\n", buffer);
  }
}


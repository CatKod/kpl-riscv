/*
 * riscv.c -- Direct RISC-V (RV32IM) assembly emitter for the KPL compiler.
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
};

static struct Line_ *lines = NULL;
static int lineCount = 0;
static int lineCapacity = 0;
static int nextLabelId = 0;

static void growLines(void) {
  int newCapacity = lineCapacity == 0 ? 1024 : lineCapacity * 2;
  lines = (struct Line_ *) realloc(lines, newCapacity * sizeof(struct Line_));
  lineCapacity = newCapacity;
}

void rvInit(void) {
  lineCount = 0;
  nextLabelId = 0;
  if (lines == NULL) growLines();
}

void rvClean(void) {
  free(lines);
  lines = NULL;
  lineCapacity = 0;
  lineCount = 0;
  nextLabelId = 0;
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

  lineCount++;
}

void rvEmitBlank(void) {
  if (lineCount == 0) return;
  if (lines[lineCount - 1].text[0] == '\n') return;
  rvEmit("\n");
}

int rvNewLabel(void) {
  return nextLabelId++;
}

void rvPlaceLabel(int labelId) {
  rvEmit(".L%d:", labelId);
}

int rvHere(void) {
  return lineCount;
}

void rvPatchLine(int lineIndex, const char *fmt, ...) {
  va_list args;
  if (lineIndex < 0 || lineIndex >= lineCount) return;
  va_start(args, fmt);
  vsnprintf(lines[lineIndex].text, LINE_LEN, fmt, args);
  va_end(args);
}

void rvPrint(FILE *out) {
  int i;

  fprintf(out, ".text\n");
  fprintf(out, ".globl main\n");
  fprintf(out, "main:\n");

  for (i = 0; i < lineCount; i++) {
    if (lines[i].text[0] == '\0') continue;
    if (lines[i].text[0] == '\n') {
      fprintf(out, "\n");
      continue;
    }
    fprintf(out, "%s\n", lines[i].text);
  }
}

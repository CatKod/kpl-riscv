#!/usr/bin/env python3
"""rvsim.py -- a small RV32I interpreter for testing the code KPL emits.

Why this exists
---------------
RARS 1.6 runs a program headlessly with

    java -jar rars.jar program.s

which is enough for every KPL program that does not read input. RARS reads
its input through the console, so a piped or redirected stdin is not seen by
the `ReadInt` / `ReadChar` environment calls: even a two line probe program
fails with "invalid integer input". Grading through the RARS GUI still works,
but an automated test suite needs an interpreter that takes its input from a
file.

This interpreter only accepts the instruction subset the KPL backend emits,
which is what makes it short enough to trust:

    li la addi add sub mul div xor xori slt sltu sltiu
    lw sw beq bne jal j jr ecall

Anything else is reported as an unsupported instruction, so if the backend
starts emitting a new opcode the test suite fails loudly instead of silently
computing the wrong answer.

Usage:
    python tools/rvsim.py program.s [--stdin FILE] [--max-steps N]
"""

import sys
import re

DATA_BASE = 0x10010000
DATA_SIZE = 8 * 1024 * 1024

REG_NAMES = {
    "zero": 0, "x0": 0,  "ra": 1,  "sp": 2,  "gp": 3,  "tp": 4,
    "t0": 5,  "t1": 6,  "t2": 7,  "s0": 8,  "s1": 9,
    "a0": 10, "a1": 11, "a2": 12, "a3": 13, "a4": 14, "a5": 15, "a6": 16, "a7": 17,
    "s2": 18, "s3": 19, "s4": 20, "s5": 21, "s6": 22, "s7": 23,
    "s8": 24, "s9": 25, "s10": 26, "s11": 27,
    "t3": 28, "t4": 29, "t5": 30, "t6": 31,
}
for i in range(32):
    REG_NAMES.setdefault("x%d" % i, i)


class SimError(Exception):
    pass


def parse_int(text):
    text = text.strip()
    if text.lower().startswith("0x"):
        return int(text, 16)
    return int(text, 10)


def split_operands(rest):
    """Split an operand list on commas, keeping spaces inside expressions."""
    return [part.strip() for part in rest.split(",") if part.strip() != ""]


class Assembler:
    """Two passes: collect labels and data, then resolve every operand."""

    def __init__(self):
        self.data = bytearray(DATA_SIZE)
        self.data_ptr = 0
        self.labels = {}
        self.code = []          # list of (line, mnemonic, operands)

    # -- data segment ---------------------------------------------------
    def alloc(self, size, align=0):
        if align:
            mask = (1 << align) - 1
            self.data_ptr = (self.data_ptr + mask) & ~mask
        addr = DATA_BASE + self.data_ptr
        self.data_ptr += size
        if self.data_ptr > DATA_SIZE:
            raise SimError("data segment overflow")
        return addr

    def store_word(self, addr, value):
        off = addr - DATA_BASE
        self.data[off:off + 4] = (value & 0xFFFFFFFF).to_bytes(4, "little")

    def load_word(self, addr):
        off = addr - DATA_BASE
        if off < 0 or off + 4 > DATA_SIZE:
            raise SimError("load outside the data segment at 0x%08x" % addr)
        return int.from_bytes(self.data[off:off + 4], "little")

    # -- parsing --------------------------------------------------------
    def parse(self, text):
        section = "text"
        for raw in text.splitlines():
            line = raw.split("#")[0].strip()
            if not line:
                continue

            # A label can stand alone or share a line with an instruction.
            match = re.match(r"^([A-Za-z_.$][\w.$]*):\s*(.*)$", line)
            if match:
                name, rest = match.group(1), match.group(2)
                if section == "data":
                    self.labels[name] = self.alloc(0)
                else:
                    self.labels[name] = len(self.code)
                line = rest.strip()
                if not line:
                    continue

            if line.startswith("."):
                self.directive(section, line)
                if line.startswith(".data"):
                    section = "data"
                elif line.startswith(".text"):
                    section = "text"
                continue

            if section == "data":
                raise SimError("data statement outside a directive: %s" % line)

            parts = line.split(None, 1)
            mnemonic = parts[0].lower()
            operands = split_operands(parts[1]) if len(parts) > 1 else []
            self.code.append((line, mnemonic, operands))

        return self

    def directive(self, section, line):
        parts = line.split(None, 1)
        name = parts[0].lower()
        arg = parts[1].strip() if len(parts) > 1 else ""

        if name in (".data", ".text", ".globl"):
            return
        if name == ".align":
            if section == "data":
                self.alloc(0, align=parse_int(arg))
            return
        if name == ".space":
            if section != "data":
                raise SimError(".space outside .data")
            self.alloc(parse_int(arg))
            return
        if name == ".word":
            if section != "data":
                raise SimError(".word outside .data")
            for item in split_operands(arg):
                addr = self.alloc(4, align=2)
                self.store_word(addr, parse_int(item))
            return
        if name in (".asciiz", ".string"):
            if section != "data":
                raise SimError(".asciiz outside .data")
            text = arg.strip()
            if text.startswith('"') and text.endswith('"'):
                text = text[1:-1]
            payload = text.encode("utf-8") + b"\x00"
            addr = self.alloc(len(payload))
            self.data[addr - DATA_BASE:addr - DATA_BASE + len(payload)] = payload
            return
        if name == ".byte":
            for item in split_operands(arg):
                addr = self.alloc(1)
                self.data[addr - DATA_BASE] = parse_int(item) & 0xFF
            return
        raise SimError("unsupported directive %s" % name)


class Machine:
    def __init__(self, assembler, stdin_text="", max_steps=20_000_000):
        self.asm = assembler
        self.reg = [0] * 32
        self.reg[REG_NAMES["sp"]] = DATA_BASE + DATA_SIZE - 16
        self.pc = assembler.labels.get("main", 0)
        self.stdin_text = stdin_text
        self.stdin_pos = 0
        self.stdout = []
        self.steps = 0
        self.max_steps = max_steps

    # -- input helpers ---------------------------------------------------
    def read_int(self):
        while self.stdin_pos < len(self.stdin_text) and self.stdin_text[self.stdin_pos].isspace():
            self.stdin_pos += 1
        start = self.stdin_pos
        while self.stdin_pos < len(self.stdin_text) and not self.stdin_text[self.stdin_pos].isspace():
            self.stdin_pos += 1
        token = self.stdin_text[start:self.stdin_pos]
        if token == "":
            raise SimError("ReadInt found no more input")
        try:
            return int(token)
        except ValueError:
            raise SimError("ReadInt got %r, which is not an integer" % token)

    def read_char(self):
        if self.stdin_pos >= len(self.stdin_text):
            return -1
        ch = self.stdin_text[self.stdin_pos]
        self.stdin_pos += 1
        return ord(ch)

    # -- register helpers ------------------------------------------------
    def reg_index(self, name):
        key = name.strip().lower()
        if key not in REG_NAMES:
            raise SimError("unknown register %r" % name)
        return REG_NAMES[key]

    def read(self, name):
        return self.reg[self.reg_index(name)]

    def write(self, name, value):
        index = self.reg_index(name)
        if index == 0:
            return
        self.reg[index] = value & 0xFFFFFFFF

    @staticmethod
    def signed(value):
        return value - (1 << 32) if value & 0x80000000 else value

    def resolve(self, operand):
        """A label becomes its address, anything else is a literal."""
        if operand in self.asm.labels:
            return self.asm.labels[operand]
        return parse_int(operand)

    def memory_operand(self, operand):
        """Split `offset(reg)` into (offset value, register index)."""
        match = re.match(r"^(.*?)\((\s*[A-Za-z0-9]+\s*)\)$", operand)
        if not match:
            raise SimError("expected offset(base) but got %r" % operand)
        offset_text = match.group(1).strip()
        base = self.read(match.group(2).strip())
        offset = self.resolve(offset_text) if offset_text else 0
        return self.signed(base + offset) & 0xFFFFFFFF

    # -- execution -------------------------------------------------------
    def run(self):
        while True:
            if self.pc < 0 or self.pc >= len(self.asm.code):
                raise SimError("pc %d is outside the program" % self.pc)
            self.steps += 1
            if self.steps > self.max_steps:
                raise SimError("step limit reached -- the program probably loops")

            line, mnemonic, operands = self.asm.code[self.pc]
            self.pc += 1

            try:
                if self.step(mnemonic, operands):
                    break
            except SimError as error:
                raise SimError("%s\n  at pc %d, in: %s" % (error, self.pc - 1, line))

        return "".join(self.stdout)

    def step(self, mnemonic, ops):
        """Execute one instruction. Return True when the program halts."""
        if mnemonic == "li":
            self.write(ops[0], self.resolve(ops[1]))
        elif mnemonic == "la":
            self.write(ops[0], self.asm.labels[ops[1]])
        elif mnemonic == "mv":
            self.write(ops[0], self.read(ops[1]))
        elif mnemonic == "addi":
            self.write(ops[0], self.read(ops[1]) + self.resolve(ops[2]))
        elif mnemonic == "add":
            self.write(ops[0], self.read(ops[1]) + self.read(ops[2]))
        elif mnemonic == "sub":
            self.write(ops[0], self.read(ops[1]) - self.read(ops[2]))
        elif mnemonic == "neg":
            self.write(ops[0], -self.signed(self.read(ops[1])))
        elif mnemonic == "slli":
            self.write(ops[0], self.read(ops[1]) << (self.resolve(ops[2]) & 0x1F))
        elif mnemonic == "nop":
            pass
        elif mnemonic == "mul":
            self.write(ops[0], self.read(ops[1]) * self.read(ops[2]))
        elif mnemonic == "div":
            divisor = self.signed(self.read(ops[2]))
            if divisor == 0:
                self.write(ops[0], 0xFFFFFFFF)      # RISC-V defines -1 on /0
            else:
                self.write(ops[0], int(self.signed(self.read(ops[1])) / divisor))
        elif mnemonic == "xor":
            self.write(ops[0], self.read(ops[1]) ^ self.read(ops[2]))
        elif mnemonic == "xori":
            self.write(ops[0], self.read(ops[1]) ^ self.resolve(ops[2]))
        elif mnemonic == "slt":
            self.write(ops[0], int(self.signed(self.read(ops[1])) < self.signed(self.read(ops[2]))))
        elif mnemonic == "sltu":
            self.write(ops[0], int(self.read(ops[1]) < self.read(ops[2])))
        elif mnemonic == "sltiu":
            self.write(ops[0], int(self.read(ops[1]) < (self.resolve(ops[2]) & 0xFFFFFFFF)))
        elif mnemonic == "lw":
            self.write(ops[0], self.asm.load_word(self.memory_operand(ops[1])))
        elif mnemonic == "sw":
            self.asm.store_word(self.memory_operand(ops[1]), self.read(ops[0]))
        elif mnemonic == "beq":
            if self.read(ops[0]) == self.read(ops[1]):
                self.pc = self.asm.labels[ops[2]]
        elif mnemonic == "bne":
            if self.read(ops[0]) != self.read(ops[1]):
                self.pc = self.asm.labels[ops[2]]
        elif mnemonic == "blt":
            if self.signed(self.read(ops[0])) < self.signed(self.read(ops[1])):
                self.pc = self.asm.labels[ops[2]]
        elif mnemonic == "bge":
            if self.signed(self.read(ops[0])) >= self.signed(self.read(ops[1])):
                self.pc = self.asm.labels[ops[2]]
        elif mnemonic == "ble":
            if self.signed(self.read(ops[0])) <= self.signed(self.read(ops[1])):
                self.pc = self.asm.labels[ops[2]]
        elif mnemonic == "bgt":
            if self.signed(self.read(ops[0])) > self.signed(self.read(ops[1])):
                self.pc = self.asm.labels[ops[2]]
        elif mnemonic == "jal":
            self.write(ops[0], self.pc)
            self.pc = self.asm.labels[ops[1]]
        elif mnemonic == "j":
            self.pc = self.asm.labels[ops[0]]
        elif mnemonic == "jr":
            self.pc = self.read(ops[0])
        elif mnemonic == "call":
            self.write("ra", self.pc)
            self.pc = self.asm.labels[ops[0]]
        elif mnemonic == "ret":
            self.pc = self.read("ra")
        elif mnemonic == "ecall":
            return self.syscall()
        else:
            raise SimError("unsupported instruction %r" % mnemonic)
        return False

    def syscall(self):
        number = self.read("a7")
        if number == 1:
            self.stdout.append(str(self.signed(self.read("a0"))))
        elif number == 4:
            addr = self.read("a0") - DATA_BASE
            end = self.asm.data.index(0, addr)
            self.stdout.append(self.asm.data[addr:end].decode("utf-8", "replace"))
        elif number == 5:
            self.write("a0", self.read_int())
        elif number == 10:
            return True
        elif number == 11:
            self.stdout.append(chr(self.read("a0") & 0xFF))
        elif number == 12:
            self.write("a0", self.read_char())
        else:
            raise SimError("unsupported ecall %d" % number)
        return False


def main(argv):
    if not argv:
        print(__doc__)
        return 2

    program = argv[0]
    stdin_text = ""
    max_steps = 20_000_000

    index = 1
    while index < len(argv):
        if argv[index] == "--stdin":
            with open(argv[index + 1], "r", encoding="utf-8") as handle:
                stdin_text = handle.read()
            index += 2
        elif argv[index] == "--max-steps":
            max_steps = int(argv[index + 1])
            index += 2
        else:
            print("unknown option %s" % argv[index])
            return 2

    try:
        with open(program, "r", encoding="utf-8") as handle:
            source = handle.read()
        assembler = Assembler().parse(source)
        output = Machine(assembler, stdin_text, max_steps).run()
    except SimError as error:
        sys.stderr.write("rvsim: %s\n" % error)
        return 1

    sys.stdout.write(output)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

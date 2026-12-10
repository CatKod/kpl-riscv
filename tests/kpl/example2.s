.data
.align 2
kpl_stack:
.space 262144
.text
.globl main
main:
  la s0, kpl_stack
  la s1, kpl_stack
  addi s1, s1, -4
.L0:
j .L86
.L1:
j .L2
.L2:
addi s1, s1, 20
addi t0, s0, 0
addi t0, t0, 16
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
addi s1, s1, 4
li t0, 0
sw t0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
xor t3, t2, t0
sltiu t3, t3, 1
sw t3, 0(t1)
addi s1, s1, -4
lw t0, 0(s1)
addi s1, s1, -4
beq t0, x0, .L34
addi t0, s0, 0
addi t0, t0, 0
addi s1, s1, 4
sw t0, 0(s1)
addi s1, s1, 4
li t0, 1
sw t0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
sw t0, 0(t2)
addi s1, s1, -8
j .L81
.L34:
addi t0, s0, 0
addi t0, t0, 0
addi s1, s1, 4
sw t0, 0(s1)
addi t0, s0, 0
addi t0, t0, 16
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
addi s1, s1, 16
addi t0, s0, 0
addi t0, t0, 16
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
addi s1, s1, 4
li t0, 1
sw t0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
sub t0, t2, t0
sw t0, 0(t1)
addi s1, s1, -4
addi s1, s1, -20
addi t0, s0, 0
lw t0, 12(t0)
addi t1, s1, 4
sw x0, 0(t1)
sw s0, 4(t1)
la t2, .Lret0
sw t2, 8(t1)
sw t0, 12(t1)
addi s0, t1, 0
jal x0, .L1
.Lret0:
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
mul t0, t2, t0
sw t0, 0(t1)
addi s1, s1, -4
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
sw t0, 0(t2)
addi s1, s1, -8
.L81:
addi s1, s0, 0
lw t0, 4(s0)
lw t1, 8(s0)
addi s0, t0, 0
jr t1
.L86:
addi s1, s1, 20
addi t0, s0, 0
addi t0, t0, 16
addi s1, s1, 4
sw t0, 0(s1)
lw t0, 0(s1)
addi s1, s1, 4
sw t0, 0(s1)
addi s1, s1, 4
li t0, 1
sw t0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
sw t0, 0(t2)
addi s1, s1, -8
lw t0, 0(s1)
addi s1, s1, 4
sw t0, 0(s1)
lw t0, 0(s1)
lw t0, 0(t0)
sw t0, 0(s1)
.L108:
addi s1, s1, 4
li t0, 7
sw t0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
slt t3, t0, t2
xori t3, t3, 1
sw t3, 0(t1)
addi s1, s1, -4
lw t0, 0(s1)
addi s1, s1, -4
beq t0, x0, .L175
li a0, 10
li a7, 11
ecall
addi s1, s1, 16
addi t0, s0, 0
addi t0, t0, 16
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
addi s1, s1, -20
addi t0, s0, 0
addi t1, s1, 4
sw x0, 0(t1)
sw s0, 4(t1)
la t2, .Lret1
sw t2, 8(t1)
sw t0, 12(t1)
addi s0, t1, 0
jal x0, .L1
.Lret1:
lw a0, 0(s1)
li a7, 1
ecall
addi s1, s1, -4
lw t0, 0(s1)
addi s1, s1, 4
sw t0, 0(s1)
lw t0, 0(s1)
addi s1, s1, 4
sw t0, 0(s1)
lw t0, 0(s1)
lw t0, 0(t0)
sw t0, 0(s1)
addi s1, s1, 4
li t0, 1
sw t0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
add t0, t2, t0
sw t0, 0(t1)
addi s1, s1, -4
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
sw t0, 0(t2)
addi s1, s1, -8
lw t0, 0(s1)
addi s1, s1, 4
sw t0, 0(s1)
lw t0, 0(s1)
lw t0, 0(t0)
sw t0, 0(s1)
j .L108
.L175:
addi s1, s1, -4
li a7, 10
ecall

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
j .L1
.L1:
li t6, 280
add s1, s1, t6
addi t0, s0, 0
addi t0, t0, 16
addi s1, s1, 4
sw t0, 0(s1)
li a7, 5
ecall
addi s1, s1, 4
sw a0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
sw t0, 0(t2)
addi s1, s1, -8
addi t0, s0, 0
addi t0, t0, 20
addi s1, s1, 4
sw t0, 0(s1)
li a7, 5
ecall
addi s1, s1, 4
sw a0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
sw t0, 0(t2)
addi s1, s1, -8
addi t0, s0, 0
addi t0, t0, 24
addi s1, s1, 4
sw t0, 0(s1)
addi t0, s0, 0
addi t0, t0, 16
addi s1, s1, 4
sw t0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
sw t0, 0(t2)
addi s1, s1, -8
addi t0, s0, 0
addi t0, t0, 28
addi s1, s1, 4
sw t0, 0(s1)
addi t0, s0, 0
addi t0, t0, 20
addi s1, s1, 4
sw t0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
sw t0, 0(t2)
addi s1, s1, -8
addi t0, s0, 0
addi t0, t0, 152
addi s1, s1, 4
sw t0, 0(s1)
addi t0, s0, 0
addi t0, t0, 20
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
sw t0, 0(t2)
addi s1, s1, -8
addi t0, s0, 0
addi t0, t0, 156
addi s1, s1, 4
sw t0, 0(s1)
addi t0, s0, 0
addi t0, t0, 16
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
sw t0, 0(t2)
addi s1, s1, -8
addi t0, s0, 0
addi t0, t0, 24
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
addi t0, s0, 0
addi t0, t0, 152
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
sw t0, 0(t2)
addi s1, s1, -8
addi t0, s0, 0
addi t0, t0, 28
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
addi t0, s0, 0
addi t0, t0, 156
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
sw t0, 0(t2)
addi s1, s1, -8
addi t0, s0, 0
addi t0, t0, 16
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
lw a0, 0(s1)
li a7, 1
ecall
addi s1, s1, -4
addi s1, s1, 4
li t0, 32
sw t0, 0(s1)
lw a0, 0(s1)
li a7, 11
ecall
addi s1, s1, -4
addi t0, s0, 0
addi t0, t0, 20
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
lw a0, 0(s1)
li a7, 1
ecall
addi s1, s1, -4
li a0, 10
li a7, 11
ecall
li a7, 10
ecall

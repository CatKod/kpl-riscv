.text
.globl main
main:
  j .L0
.L1:
  addi sp, sp, -16
  sw ra, 12(sp)
  sw s0, 8(sp)
  addi s0, sp, 16
  sw t5, -12(s0)
  sw zero, -16(s0)
  addi sp, sp, -4
  sw a0, -20(s0)
  lw t0, -20(s0)
  bne t0, zero, .L2
  li t0, 1
  sw t0, -16(s0)

  j .L3
.L2:
  lw t0, -20(s0)
  lw t1, -20(s0)
  addi t1, t1, -1
  addi sp, sp, -4
  sw t0, 0(sp)
  mv a0, t1
  lw t5, -12(s0)
  call .L1
  lw t0, 0(sp)
  addi sp, sp, 4
  mv t1, a0
  mul t0, t0, t1
  sw t0, -16(s0)

.L3:

  lw a0, -16(s0)
  lw ra, -4(s0)
  mv t6, s0
  lw s0, -8(s0)
  mv sp, t6
  ret

.L0:
  mv s0, sp
  addi sp, sp, -20

  li t0, 1
  sw t0, -20(s0)
.L4:
  lw t0, -20(s0)
  li t5, 7
  bgt t0, t5, .L5
  li a0, 10
  li a7, 11
  ecall

  lw t0, -20(s0)
  mv a0, t0
  mv t5, s0
  call .L1
  mv t0, a0
  mv a0, t0
  li a7, 1
  ecall

  lw t0, -20(s0)
  addi t0, t0, 1
  sw t0, -20(s0)
  j .L4
.L5:

  li a7, 10
  ecall

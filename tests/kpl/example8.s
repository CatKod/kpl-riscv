.text
.globl main
main:
  mv s0, sp
  li t6, -4044
  add sp, sp, t6

  li a7, 5
  ecall
  mv t0, a0
  sw t0, -24(s0)

  li a7, 5
  ecall
  mv t0, a0
  sw t0, -20(s0)

  li a7, 5
  ecall
  mv t0, a0
  sw t0, -28(s0)

  li t6, -4032
  add t6, s0, t6
  sw zero, 0(t6)
.L0:
  li t6, -4032
  add t6, s0, t6
  lw t0, 0(t6)
  lw t1, -24(s0)
  addi t1, t1, -1
  bgt t0, t1, .L1
  li t6, -4036
  add t6, s0, t6
  sw zero, 0(t6)
.L2:
  li t6, -4036
  add t6, s0, t6
  lw t0, 0(t6)
  lw t1, -20(s0)
  addi t1, t1, -1
  bgt t0, t1, .L3
  li t6, -4040
  add t6, s0, t6
  sw zero, 0(t6)
.L4:
  li t6, -4040
  add t6, s0, t6
  lw t0, 0(t6)
  lw t1, -28(s0)
  addi t1, t1, -1
  bgt t0, t1, .L5
  li t6, -4028
  add t0, s0, t6
  li t6, -4032
  add t6, s0, t6
  lw t1, 0(t6)
  li t6, 400
  mul t1, t1, t6
  add t0, t0, t1
  li t6, -4036
  add t6, s0, t6
  lw t1, 0(t6)
  li t6, 40
  mul t1, t1, t6
  add t0, t0, t1
  li t6, -4040
  add t6, s0, t6
  lw t1, 0(t6)
  slli t1, t1, 2
  add t0, t0, t1
  li a7, 5
  ecall
  mv t1, a0
  sw t1, 0(t0)

  li t6, -4040
  add t6, s0, t6
  lw t0, 0(t6)
  addi t0, t0, 1
  li t6, -4040
  add t6, s0, t6
  sw t0, 0(t6)
  j .L4
.L5:

  li t6, -4036
  add t6, s0, t6
  lw t0, 0(t6)
  addi t0, t0, 1
  li t6, -4036
  add t6, s0, t6
  sw t0, 0(t6)
  j .L2
.L3:

  li t6, -4032
  add t6, s0, t6
  lw t0, 0(t6)
  addi t0, t0, 1
  li t6, -4032
  add t6, s0, t6
  sw t0, 0(t6)
  j .L0
.L1:

  li t6, -4044
  add t6, s0, t6
  sw zero, 0(t6)

  li t6, -4032
  add t6, s0, t6
  sw zero, 0(t6)
.L6:
  li t6, -4032
  add t6, s0, t6
  lw t0, 0(t6)
  lw t1, -24(s0)
  addi t1, t1, -1
  bgt t0, t1, .L7
  li t6, -4036
  add t6, s0, t6
  sw zero, 0(t6)
.L8:
  li t6, -4036
  add t6, s0, t6
  lw t0, 0(t6)
  lw t1, -20(s0)
  addi t1, t1, -1
  bgt t0, t1, .L9
  li t6, -4040
  add t6, s0, t6
  sw zero, 0(t6)
.L10:
  li t6, -4040
  add t6, s0, t6
  lw t0, 0(t6)
  lw t1, -28(s0)
  addi t1, t1, -1
  bgt t0, t1, .L11
  li t6, -4044
  add t6, s0, t6
  lw t0, 0(t6)
  li t6, -4028
  add t1, s0, t6
  li t6, -4032
  add t6, s0, t6
  lw t2, 0(t6)
  li t6, 400
  mul t2, t2, t6
  add t1, t1, t2
  li t6, -4036
  add t6, s0, t6
  lw t2, 0(t6)
  li t6, 40
  mul t2, t2, t6
  add t1, t1, t2
  li t6, -4040
  add t6, s0, t6
  lw t2, 0(t6)
  slli t2, t2, 2
  add t1, t1, t2
  lw t1, 0(t1)
  add t0, t0, t1
  li t6, -4044
  add t6, s0, t6
  sw t0, 0(t6)

  li t6, -4040
  add t6, s0, t6
  lw t0, 0(t6)
  addi t0, t0, 1
  li t6, -4040
  add t6, s0, t6
  sw t0, 0(t6)
  j .L10
.L11:

  li t6, -4036
  add t6, s0, t6
  lw t0, 0(t6)
  addi t0, t0, 1
  li t6, -4036
  add t6, s0, t6
  sw t0, 0(t6)
  j .L8
.L9:

  li t6, -4032
  add t6, s0, t6
  lw t0, 0(t6)
  addi t0, t0, 1
  li t6, -4032
  add t6, s0, t6
  sw t0, 0(t6)
  j .L6
.L7:

  li t6, -4044
  add t6, s0, t6
  lw t0, 0(t6)
  mv a0, t0
  li a7, 1
  ecall

  li a7, 10
  ecall

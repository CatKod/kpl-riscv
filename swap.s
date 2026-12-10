.text
.globl main
main:
  mv s0, sp
  addi sp, sp, -24

  li a7, 5
  ecall
  mv t0, a0
  sw t0, -20(s0)

  li a7, 5
  ecall
  mv t0, a0
  sw t0, -24(s0)

  lw t0, -24(s0)
  lw t1, -20(s0)
  sw t0, -20(s0)
  sw t1, -24(s0)

  lw t0, -20(s0)
  mv a0, t0
  li a7, 1
  ecall

  li a0, 32
  li a7, 11
  ecall

  lw t0, -24(s0)
  mv a0, t0
  li a7, 1
  ecall

  li a0, 10
  li a7, 11
  ecall

  li a7, 10
  ecall

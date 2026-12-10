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
li t6, 4044
add s1, s1, t6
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
addi t0, t0, 24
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
li t6, 4028
add t0, t0, t6
addi s1, s1, 4
sw t0, 0(s1)
lw t0, 0(s1)
addi s1, s1, 4
sw t0, 0(s1)
addi s1, s1, 4
li t0, 0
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
.L64:
addi t0, s0, 0
addi t0, t0, 20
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
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
slt t3, t0, t2
xori t3, t3, 1
sw t3, 0(t1)
addi s1, s1, -4
lw t0, 0(s1)
addi s1, s1, -4
beq t0, x0, .L348
addi t0, s0, 0
li t6, 4032
add t0, t0, t6
addi s1, s1, 4
sw t0, 0(s1)
lw t0, 0(s1)
addi s1, s1, 4
sw t0, 0(s1)
addi s1, s1, 4
li t0, 0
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
.L110:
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
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
slt t3, t0, t2
xori t3, t3, 1
sw t3, 0(t1)
addi s1, s1, -4
lw t0, 0(s1)
addi s1, s1, -4
beq t0, x0, .L317
addi t0, s0, 0
li t6, 4036
add t0, t0, t6
addi s1, s1, 4
sw t0, 0(s1)
lw t0, 0(s1)
addi s1, s1, 4
sw t0, 0(s1)
addi s1, s1, 4
li t0, 0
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
.L156:
addi t0, s0, 0
addi t0, t0, 24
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
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
slt t3, t0, t2
xori t3, t3, 1
sw t3, 0(t1)
addi s1, s1, -4
lw t0, 0(s1)
addi s1, s1, -4
beq t0, x0, .L286
addi t0, s0, 0
addi t0, t0, 28
addi s1, s1, 4
sw t0, 0(s1)
addi t0, s0, 0
li t6, 4028
add t0, t0, t6
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
addi s1, s1, 4
li t0, 400
sw t0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
mul t0, t2, t0
sw t0, 0(t1)
addi s1, s1, -4
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
add t0, t2, t0
sw t0, 0(t1)
addi s1, s1, -4
addi t0, s0, 0
li t6, 4032
add t0, t0, t6
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
addi s1, s1, 4
li t0, 40
sw t0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
mul t0, t2, t0
sw t0, 0(t1)
addi s1, s1, -4
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
add t0, t2, t0
sw t0, 0(t1)
addi s1, s1, -4
addi t0, s0, 0
li t6, 4036
add t0, t0, t6
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
addi s1, s1, 4
li t0, 4
sw t0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
mul t0, t2, t0
sw t0, 0(t1)
addi s1, s1, -4
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
add t0, t2, t0
sw t0, 0(t1)
addi s1, s1, -4
li a7, 5
ecall
addi s1, s1, 4
sw a0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
sw t0, 0(t2)
addi s1, s1, -8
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
j .L156
.L286:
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
j .L110
.L317:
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
j .L64
.L348:
addi s1, s1, -4
addi t0, s0, 0
li t6, 4040
add t0, t0, t6
addi s1, s1, 4
sw t0, 0(s1)
addi s1, s1, 4
li t0, 0
sw t0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
sw t0, 0(t2)
addi s1, s1, -8
addi t0, s0, 0
li t6, 4028
add t0, t0, t6
addi s1, s1, 4
sw t0, 0(s1)
lw t0, 0(s1)
addi s1, s1, 4
sw t0, 0(s1)
addi s1, s1, 4
li t0, 0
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
.L384:
addi t0, s0, 0
addi t0, t0, 20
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
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
slt t3, t0, t2
xori t3, t3, 1
sw t3, 0(t1)
addi s1, s1, -4
lw t0, 0(s1)
addi s1, s1, -4
beq t0, x0, .L684
addi t0, s0, 0
li t6, 4032
add t0, t0, t6
addi s1, s1, 4
sw t0, 0(s1)
lw t0, 0(s1)
addi s1, s1, 4
sw t0, 0(s1)
addi s1, s1, 4
li t0, 0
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
.L430:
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
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
slt t3, t0, t2
xori t3, t3, 1
sw t3, 0(t1)
addi s1, s1, -4
lw t0, 0(s1)
addi s1, s1, -4
beq t0, x0, .L653
addi t0, s0, 0
li t6, 4036
add t0, t0, t6
addi s1, s1, 4
sw t0, 0(s1)
lw t0, 0(s1)
addi s1, s1, 4
sw t0, 0(s1)
addi s1, s1, 4
li t0, 0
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
.L476:
addi t0, s0, 0
addi t0, t0, 24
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
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
slt t3, t0, t2
xori t3, t3, 1
sw t3, 0(t1)
addi s1, s1, -4
lw t0, 0(s1)
addi s1, s1, -4
beq t0, x0, .L622
addi t0, s0, 0
li t6, 4040
add t0, t0, t6
addi s1, s1, 4
sw t0, 0(s1)
addi t0, s0, 0
li t6, 4040
add t0, t0, t6
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
addi t0, s0, 0
addi t0, t0, 28
addi s1, s1, 4
sw t0, 0(s1)
addi t0, s0, 0
li t6, 4028
add t0, t0, t6
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
addi s1, s1, 4
li t0, 400
sw t0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
mul t0, t2, t0
sw t0, 0(t1)
addi s1, s1, -4
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
add t0, t2, t0
sw t0, 0(t1)
addi s1, s1, -4
addi t0, s0, 0
li t6, 4032
add t0, t0, t6
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
addi s1, s1, 4
li t0, 40
sw t0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
mul t0, t2, t0
sw t0, 0(t1)
addi s1, s1, -4
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
add t0, t2, t0
sw t0, 0(t1)
addi s1, s1, -4
addi t0, s0, 0
li t6, 4036
add t0, t0, t6
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
addi s1, s1, 4
li t0, 4
sw t0, 0(s1)
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
mul t0, t2, t0
sw t0, 0(t1)
addi s1, s1, -4
addi t1, s1, -4
lw t0, 0(s1)
lw t2, 0(t1)
add t0, t2, t0
sw t0, 0(t1)
addi s1, s1, -4
lw t0, 0(s1)
lw t0, 0(t0)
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
j .L476
.L622:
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
j .L430
.L653:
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
j .L384
.L684:
addi s1, s1, -4
addi t0, s0, 0
li t6, 4040
add t0, t0, t6
lw t0, 0(t0)
addi s1, s1, 4
sw t0, 0(s1)
lw a0, 0(s1)
li a7, 1
ecall
addi s1, s1, -4
li a7, 10
ecall

# STATE - kpl-riscv (BTL Thuc hanh Chuong trinh Dich, IT3322E)

## Da xong
- [x] Backend RISC-V viet lai: codegen.c, riscv.c/.h, instructions.h
- [x] symtab.c: sizeOfType(), declareObject()
- [x] parser.c: 2 sua toi thieu (RvJump*, genArrayElementAddress)
- [x] 9/9 test pass byte-for-byte (tools/run_tests.py)
- [x] 5 bai khong stdin doi chieu RARS 1.6 that: khop
- [x] tools/rvsim.py (RV32I interpreter) + tools/run_tests.py
- [x] README.md (174 dong), docs/DESIGN.md (211 dong)
- [x] Makefile co target `make test`, .gitignore

## Loi da sua (de nho)
1. s0/s1 = 0 -> la kpl_stack, s1 -= 4
2. s0 = s1 -> s0 = s1 + 4 (khung callee nam TREN dinh)
3. RA ghi sau call -> ghi truoc, dung nhan .LretN
4. RI/RC pop -> push a0
5. Chi so mang nhan theo tu -> nhan 4 (byte)
6. addi tran 12 bit -> emitAddImmediate (li t6 + add)
7. Nhan dich cua call khong duoc in -> rvMarkTarget
8. So sanh dung beq -> xor+sltiu/sltu, slt (+xori 1)

## Con lai / tuy chon
- Chua git init / commit (repo hien khong phai git)
- Quota Gemini sau batch: xem gemini_quota

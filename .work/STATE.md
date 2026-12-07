# STATE — kpl-riscv (BTL Thực hành Chương trình Dịch, IT3322E)

## Đã xong

- [x] Backend RISC-V viết lại: `src/codegen.c`, `src/riscv.c/.h`, `src/instructions.h`
- [x] `src/symtab.c`: điền `sizeOfType()`, `declareObject()`
- [x] `src/parser.c`: 2 sửa tối thiểu (kiểu `RvJump*`, gọi `genArrayElementAddress`)
- [x] 9/9 test pass byte-for-byte qua `tools/run_tests.py`
- [x] 5 bài không cần stdin đối chiếu RARS 1.6 thật: khớp
- [x] `tools/rvsim.py` (thông dịch RV32I) + `tools/run_tests.py` + `tests/in`, `tests/expected`
- [x] `README.md` (174 dòng), `docs/DESIGN.md` (211 dòng)
- [x] `src/Makefile` có target `make test`; `.gitignore`, `.gitattributes` (EOL=LF)
- [x] `git init` + commit; clone sạch build lại và test 9/9 pass

## Lỗi đã sửa (ghi để nhớ khi vấn đáp)

1. `s0`/`s1` khởi tạo 0 → phải `la` từ `kpl_stack`, `s1 -= 4`
2. Đáy khung callee đặt bằng `s1` → phải `s1 + 4` (khung nằm TRÊN đỉnh)
3. RA ghi sau khi gọi → phải ghi trước, bằng nhãn `.LretN`
4. `RI`/`RC` pop → phải `push a0`
5. Chỉ số mảng nhân theo từ → nhân 4 (byte)
6. `addi` tràn immediate 12 bit → `emitAddImmediate` (`li t6` + `add`)
7. Nhãn đích của `call` không được in → `rvMarkTarget`
8. So sánh dùng `beq` → `xor`+`sltiu`/`sltu`, `slt` (+`xori 1`)

## Việc còn có thể làm

- Chạy thử các bài có stdin trên RARS GUI (thủ công) để đối chiếu thêm
- Nếu giáo viên yêu cầu: thêm báo cáo PDF từ README + DESIGN

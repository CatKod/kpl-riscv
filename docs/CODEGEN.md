# `src/codegen.c` — Giải thích từng hàm

> Tài liệu này giải thích chi tiết cấu trúc dữ liệu và từng hàm trong
> `src/codegen.c` và `src/codegen.h` — bộ sinh mã **trực tiếp KPL → RISC-V
> (`RV32IM`) dùng thanh ghi**, không đi qua mã máy ngăn xếp trung gian.
>
> Tài liệu đi kèm: [`DESIGN.md`](./DESIGN.md) (kiến trúc tổng thể) và
> [`RISCV.md`](./RISCV.md) (tầng phát hợp ngữ `src/riscv.c`).

---

## 1. Kiểu dữ liệu trung tâm (`codegen.h`)

Thay vì đẩy mọi thứ lên một ngăn xếp phần mềm, `parser.c` và `codegen.c` trao đổi nhau qua 3 kiểu giá trị nhỏ gọn:

### 1.1. `Val` — Kết quả của một biểu thức

```c
typedef enum {
  VAL_REG,      /* giá trị đang nằm trong thanh ghi t0..t4 (reg = 0..4) */
  VAL_IMM,      /* hằng số biên dịch (imm), chưa cần nạp vào thanh ghi */
  VAL_SPILL     /* giá trị đã được spill xuống frame tại spillOffset(s0) */
} ValKind;
```

- `VAL_IMM` cho phép **gộp hằng** (`10 + 20` → `30`), phát lệnh immediate (`addi`, `slli`), và dùng thẳng `zero` khi hằng là `0`.
- `VAL_REG` giữ kết quả trung gian trên 5 thanh ghi tạm `t0`–`t4`.
- `VAL_SPILL` là cơ chế dự phòng khi biểu thức lồng sâu hoặc có nhiều đối số/biến gán song song làm cạn thanh ghi tạm.

### 1.2. `LValue` — Mô tả đích gán hoặc nguồn đọc

```c
typedef enum {
  LVAL_LOCAL,       /* biến cục bộ / tham trị / RV của hàm tại (level, byteOffset) */
  LVAL_REF_PARAM,   /* tham biến VAR tại (level, byteOffset) chứa con trỏ tới biến gốc */
  LVAL_ADDR         /* địa chỉ byte đã tính sẵn trong `addr` (ví dụ phần tử mảng) */
} LValueKind;
```

Nhờ tách `LVAL_LOCAL` khỏi `LVAL_ADDR`, một phép gán `X := 5` hoặc gán song song `X, Y := Y, X` **không cần tính địa chỉ của `X`, `Y` vào thanh ghi** — `genStoreLValue()` phát thẳng `sw t0, -20(s0)`.

### 1.3. `FramePatch` — Handle vá kích thước frame

```c
typedef struct {
  int lineIdx;     /* chỉ số dòng đã chừa trong riscv.c */
  int twoLines;    /* 0: chừa 1 dòng addi; 1: chừa 2 dòng li+add */
  int isProgram;   /* 1 nếu là khối chương trình chính main */
} FramePatch;
```

---

## 2. Bản đồ các nhóm hàm trong `codegen.c`

```mermaid
flowchart TD
  P["parser.c"] --> REG["Quản lý thanh ghi & Val<br/>regReset, regFreeCount, valImm,<br/>valEnsureReg, valSpill, valFree"]
  P --> BLK["Khung & Block<br/>genBlockPrologue, genBlockEpilogue,<br/>genProgramExit, computeNestedLevel"]
  P --> MEM["LValue & Mảng<br/>genLValueBase, genLValueAddr,<br/>genIndexStep, genLoadLValue, genStoreLValue"]
  P --> ALU["Số học & Tối ưu hằng<br/>genAdd, genSub, genMul, genDiv, genNeg"]
  P --> CTL["Điều khiển luồng<br/>genBranchIfFalse, genJump"]
  P --> CALL["Gọi hàm & I/O<br/>genProcCall, genFuncCall,<br/>genPredefinedProcCall, genPredefinedFuncCall"]

  REG & BLK & MEM & ALU & CTL & CALL --> HLP["Helper nội bộ<br/>emitAddImm, emitLoadOffset,<br/>emitStoreOffset, emitStaticBase"]
  HLP --> RV["riscv.c (rvEmit / rvPatchLine / rvPlaceLabel)"]
```

---

## 3. Nhóm helper nội bộ (`static`)

### 3.1. `fitsImm12(int imm)` và `emitAddImm(rd, rs, imm)`

Kiểm tra immediate có nằm trong miền 12-bit có dấu `[-2048, 2047]` hay không:
- Nếu `imm == 0`: chỉ phát `mv rd, rs` khi `rd != rs`.
- Nếu vừa 12-bit: phát `addi rd, rs, imm` (1 lệnh).
- Nếu vượt 12-bit: chọn thanh ghi nháp `scratch = (rs == "t6") ? "t5" : "t6"`, phát `li scratch, imm` rồi `add rd, rs, scratch` (2 lệnh).

### 3.2. `emitLoadOffset(rd, base, byteOffset)` và `emitStoreOffset(rs, base, byteOffset)`

Đọc/ghi một từ 32-bit tại `base + byteOffset`:
- Nếu `byteOffset` vừa 12-bit: phát thẳng `lw rd, byteOffset(base)` hoặc `sw rs, byteOffset(base)`.
- Nếu vượt 12-bit (ví dụ biến nằm sau mảng 3 chiều 4000 byte trong `example8.kpl`): tính địa chỉ bằng `li scratch, byteOffset; add scratch, base, scratch` rồi `lw`/`sw` qua `0(scratch)`. Việc tự chọn `t5` khi `base == "t6"` tránh xung đột với `emitStaticBase()`.

### 3.3. `emitStaticBase(int level)`

Trả về tên thanh ghi đang giữ frame pointer ở mức lồng `level`:
- `level == 0`: trả về `"s0"` ngay lập tức (**0 lệnh**).
- `level > 0`: phát `lw t6, -12(s0)` rồi lặp `level - 1` lần `lw t6, -12(t6)`, trả về `"t6"`.

---

## 4. Nhóm quản lý thanh ghi và `Val`

Bể thanh ghi tạm gồm 5 phần tử: `t0, t1, t2, t3, t4`, theo dõi bằng mảng `regUsed[5]`.

| Hàm | Hành vi |
| :--- | :--- |
| `regReset()` | Giải phóng toàn bộ `t0`–`t4` (gọi đầu block và cuối câu lệnh lá) |
| `regFreeCount()` | Trả về số thanh ghi tạm còn trống; `parser.c` kiểm tra trước khi đệ quy để chủ động spill |
| `valImm(imm)` | Tạo `Val` dạng hằng `VAL_IMM` (không tốn thanh ghi, không phát lệnh) |
| `valEnsureReg(v)` | Nếu `v` đã là `VAL_REG` thì giữ nguyên; nếu là `VAL_IMM` thì phát `li`; nếu là `VAL_SPILL` thì `lw` từ `s0 + spillOffset` |
| `valSpill(v)` | Nếu `v` là `VAL_REG`, xin 1 ô tạm bằng `allocFrameTemp()`, phát `sw` xuống `s0 + offset`, giải phóng thanh ghi và trả về `VAL_SPILL` |
| `valFree(v)` | Giải phóng thanh ghi nếu `v.kind == VAL_REG` |
| `emitMoveValTo(dstReg, v)` | Đưa `v` (hằng, thanh ghi hoặc spill) trực tiếp vào thanh ghi đích (như `a0`..`a7`) và giải phóng `v` |

---

## 5. Nhóm Block Prologue / Epilogue

### 5.1. `computeNestedLevel(Scope* scope)`

Đếm số bước `outer` từ `symtab->currentScope` lên `scope`.

### 5.2. `genBlockPrologue(Object* owner, int entryLabel)`

- **Nếu là `OBJ_PROGRAM` (`main`)**:
  - Phát `mv s0, sp`.
  - Chừa 1 dòng (nếu `frameSize * 4 <= 1536`) hoặc 2 dòng để vá `sp -= totalBytes` ở cuối chương trình.
- **Nếu là `OBJ_FUNCTION` hoặc `OBJ_PROCEDURE`**:
  - Đặt nhãn `.L<entryLabel>:`.
  - Cấp phát header 16 byte, lưu `ra` (`-4(s0)`), lưu `s0` (`-8(s0)`), đặt `s0 = sp + 16`, lưu static link `t5` (`-12(s0)`).
  - Nếu là hàm: phát `sw zero, -16(s0)` để khởi tạo giá trị trả về bằng `0`.
  - Chừa 1 hoặc 2 dòng vá cho phần biến cục bộ + ô tạm.
  - Lưu các tham số hình thức từ `a0`..`a7` (hoặc từ `0(s0)`, `4(s0)`, ... nếu có hơn 8 tham số) vào slot tương ứng `-(localOffset + 1) * 4(s0)`.

### 5.3. `genBlockEpilogue(Object* owner, FramePatch patch)` và `genProgramExit(FramePatch patch)`

- Vá lại dòng cấp phát `sp` dựa trên `frameSize + tempMax` (nếu không cần cấp phát thêm thì vá thành `""`).
- `genBlockEpilogue`: nếu là hàm thì `lw a0, -16(s0)`; sau đó khôi phục `ra`, `s0`, `sp` và phát `ret`.
- `genProgramExit`: phát `li a7, 10; ecall` để kết thúc chương trình.

---

## 6. Nhóm LValue, Bộ nhớ và Mảng

| Hàm | Hành vi |
| :--- | :--- |
| `genLValueBase(var)` | Trả về `LValue` mô tả biến (`-(localOffset + size)*4`), tham số (`LVAL_LOCAL` hoặc `LVAL_REF_PARAM`), hoặc ô trả về của hàm (`-16`) — **0 lệnh** |
| `genLValueAddr(lv)` | Tính địa chỉ byte của `lv` vào một thanh ghi (dùng cho địa chỉ cơ sở mảng và truyền đối số `VAR`) |
| `genIndexStep(addr, idx, arrayType)` | Cộng `idx * (sizeOfType(elementType) * 4)` vào `addr`: gộp trực tiếp nếu `idx` là hằng; dùng `slli` nếu kích thước phần tử là `4`/`8`/`16` byte; ngược lại dùng `li t6, elemBytes; mul` |
| `genLoadLValue(lv)` | Nạp giá trị của `lv` vào thanh ghi (1 lệnh `lw` cho biến cục bộ; 2 lệnh `lw` cho tham biến `VAR`) |
| `genStoreLValue(lv, val)` | Ghi `val` vào `lv` (dùng thẳng `zero` nếu `val` là hằng `0`) rồi giải phóng `val` |
| `lvalueSpillAddr(lv)` | Spill địa chỉ của phần tử mảng xuống frame (dùng trong `FOR` hoặc gán song song nhiều phần tử mảng) |

---

## 7. Nhóm Số học (`genAdd`, `genSub`, `genMul`, `genDiv`, `genNeg`)

Tất cả đều áp dụng **constant folding** trước, sau đó tận dụng dạng immediate:
- `genAdd` / `genSub`: nếu một vế là `VAL_IMM` → gọi `emitAddImm` (`addi rd, rs, ±imm`).
- `genMul`: nếu một vế là `VAL_IMM` → tối ưu các trường hợp đặc biệt `0` (`li 0`), `1` (không phát lệnh), `2`/`4`/`8` (`slli 1/2/3`), các hằng khác nạp vào `t6` rồi `mul`.
- `genDiv`: nếu số chia là hằng `1` thì bỏ qua; hằng khác nạp `t6` rồi `div`.
- `genNeg`: nếu là `VAL_IMM` thì đổi dấu ngay lúc biên dịch; ngược lại phát `neg r, r`.

---

## 8. Nhóm Điều khiển luồng (`genJump`, `genBranchIfFalse`)

`genBranchIfFalse(op, left, right, falseLabel)` phát thẳng lệnh rẽ nhánh khi điều kiện **sai**:

| Toán tử KPL | Lệnh nhánh khi sai |
| :---: | :---: |
| `=` (`SB_EQ`) | `bne rL, rR, .L<false>` |
| `!=` (`SB_NEQ`) | `beq rL, rR, .L<false>` |
| `<` (`SB_LT`) | `bge rL, rR, .L<false>` |
| `<=` (`SB_LE`) | `bgt rL, rR, .L<false>` |
| `>` (`SB_GT`) | `ble rL, rR, .L<false>` |
| `>=` (`SB_GE`) | `blt rL, rR, .L<false>` |

- Nếu cả hai vế là hằng: tính ngay lúc biên dịch (nếu sai thì `j .L<false>`, nếu đúng thì không phát lệnh).
- Nếu một vế là hằng `0`: dùng thẳng thanh ghi `zero` (ví dụ `IF N = 0 THEN` → `lw t0, -20(s0); bne t0, zero, .L2`).

---

## 9. Nhóm Gọi hàm và I/O (`genCallCommon`, `genPredefined*`)

- **I/O định sẵn**:
  - `WRITEI(v)`: `emitMoveValTo("a0", v); li a7, 1; ecall`.
  - `WRITEC(v)`: `emitMoveValTo("a0", v); li a7, 11; ecall`.
  - `WRITELN`: `li a0, 10; li a7, 11; ecall`.
  - `READI` / `READC`: `li a7, 5` (hoặc `12`); `ecall`; chuyển `a0` vào thanh ghi tạm.
- **Gọi hàm/thủ tục người dùng (`genCallCommon`)**:
  1. Lưu các thanh ghi `t0`–`t4` đang sống (trừ các thanh ghi đang chứa đối số của chính lời gọi này) lên `sp`.
  2. Đẩy đối số thứ 9 trở đi lên `sp` (nếu `argCount > 8`).
  3. Nạp tối đa 8 đối số đầu vào `a0`..`a7`.
  4. Tính static link của scope cha nơi khai báo hàm vào `t5`.
  5. Phát `call .L<target>`.
  6. Thu hồi đối số tràn và khôi phục các thanh ghi `t0`–`t4` đã lưu.
  7. Nếu là hàm: chuyển `a0` sang một thanh ghi tạm mới (hoặc spill nếu hết thanh ghi).

---

## 10. Ví dụ mã hợp ngữ thực tế sinh ra

### 10.1. `swap.kpl` (33 dòng)

```asm
.text
.globl main
main:
  mv s0, sp
  addi sp, sp, -24
  li a7, 5
  ecall
  mv t0, a0
  sw t0, -20(s0)          # X := READI
  li a7, 5
  ecall
  mv t0, a0
  sw t0, -24(s0)          # Y := READI
  lw t0, -24(s0)          # đọc Y
  lw t1, -20(s0)          # đọc X
  sw t0, -20(s0)          # X := Y (cũ)
  sw t1, -24(s0)          # Y := X (cũ)
  lw t0, -20(s0)
  mv a0, t0
  li a7, 1
  ecall                   # CALL WRITEI(X)
  li a0, 32
  li a7, 11
  ecall                   # CALL WRITEC(' ')
  lw t0, -24(s0)
  mv a0, t0
  li a7, 1
  ecall                   # CALL WRITEI(Y)
  li a0, 10
  li a7, 11
  ecall                   # CALL WRITELN
  li a7, 10
  ecall
```

### 10.2. Hàm đệ quy `F(n)` trong `example2.kpl`

```asm
.L1:
  addi sp, sp, -16
  sw ra, 12(sp)
  sw s0, 8(sp)
  addi s0, sp, 16
  sw t5, -12(s0)
  sw zero, -16(s0)
  addi sp, sp, -4
  sw a0, -20(s0)          # lưu tham số n
  lw t0, -20(s0)
  bne t0, zero, .L2       # if n = 0
  li t0, 1
  sw t0, -16(s0)          # F := 1
  j .L3
.L2:
  lw t0, -20(s0)          # t0 = n (được lưu qua lời gọi đệ quy)
  lw t1, -20(s0)
  addi t1, t1, -1         # t1 = n - 1
  addi sp, sp, -4
  sw t0, 0(sp)            # bảo toàn t0 trước call
  mv a0, t1
  lw t5, -12(s0)          # truyền static link
  call .L1                # F(n - 1)
  lw t0, 0(sp)            # khôi phục t0 = n
  addi sp, sp, 4
  mv t1, a0
  mul t0, t0, t1          # n * F(n - 1)
  sw t0, -16(s0)          # F := kết quả
.L3:
  lw a0, -16(s0)          # trả về F
  lw ra, -4(s0)
  mv t6, s0
  lw s0, -8(s0)
  mv sp, t6
  ret
```

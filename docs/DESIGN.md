# Thiết kế kỹ thuật Trình biên dịch trực tiếp KPL → RISC-V (RV32IM)

## 1. Mục đích tài liệu

Tài liệu này mô tả thiết kế kỹ thuật của trình biên dịch **KPL → RISC-V (`RV32IM`) trực tiếp** (`kpl-riscv`). Khác với cách tiếp cận mô phỏng máy ngăn xếp trung gian (dùng mảng `.data` `kpl_stack` và con trỏ đỉnh `s1` để `push`/`pop` từng toán hạng), phiên bản hiện tại biên dịch **trực tiếp** từ cú pháp KPL sang hợp ngữ RISC-V chuẩn:

- Sử dụng **ngăn xếp phần cứng (`sp`)**, **con trỏ khung (`s0`/`fp`)**, **địa chỉ trở về (`ra`)**, **thanh ghi tham số/kết quả (`a0`–`a7`)** và **bể thanh ghi tạm (`t0`–`t4`)**.
- Thực hiện tối ưu cục bộ ngay khi sinh mã: gộp hằng (constant folding), dùng dạng immediate (`addi`, `slli`, `zero`), rẽ nhánh trực tiếp (`beq`/`bne`/`blt`/`bge`/`ble`/`bgt`), và tự động spill vào frame khi biểu thức sâu.
- Hỗ trợ đầy đủ đặc tả KPL (hàm/thủ tục lồng nhau, đệ quy, tham biến `VAR`, mảng nhiều chiều) cùng 2 mở rộng: **gán song song nhiều biến** (`x, y := e1, e2`) và **toán tử `sum`** (`sum e1, e2, ...`).
- Kết quả thực thi khớp từng byte với toàn bộ 9/9 bài test chuẩn trên `tools/rvsim.py` và tương thích RARS 1.6.

---

## 2. Kiến trúc tổng thể

```mermaid
flowchart LR
  SRC[".kpl source"] --> LEX["scanner.c / reader.c<br/>(từ vựng + bộ đệm lookahead)"]
  LEX --> PAR["parser.c<br/>(cú pháp + ngữ nghĩa + điều phối)"]
  PAR <--> SYM["symtab.c / semantics.c<br/>(bảng ký hiệu, frame, temp slots)"]
  PAR --> CG["codegen.c<br/>(cấp phát thanh ghi, Val/LValue,<br/>tối ưu hằng, gọi hàm, rẽ nhánh)"]
  CG --> RV["riscv.c<br/>(buffer dòng, nhãn .Ln, vá dòng)"]
  RV --> OUT[".s (RV32IM assembly)"]
```

| Thành phần | Tệp nguồn | Vai trò |
| :--- | :--- | :--- |
| Từ vựng | `reader.c`, `charcode.c`, `token.c`, `scanner.c` | Đọc nguồn, tách token; `scanner.c` bổ sung bộ đệm stack lookahead (`peekTokenAfterIndexes`) để nhận diện gán nhiều biến |
| Phân tích cú pháp | `parser.c`, `parser.h` | Phân tích cú pháp đệ quy xuống, trả về `Val` / `LValue` và gọi trực tiếp API sinh mã RISC-V |
| Bảng ký hiệu & Ngữ nghĩa | `symtab.c`, `symtab.h`, `semantics.c`, `semantics.h` | Quản lý scope, tính `localOffset`/`frameSize`, cấp phát ô tạm trong frame (`allocFrameTemp`/`saveTempTop`/`restoreTempTop`), nhận diện `sum` theo ngữ cảnh (`isSumOperator`) |
| Báo lỗi | `error.c`, `error.h` | Báo lỗi từ vựng, cú pháp, ngữ nghĩa (gồm `ERR_ASSIGN_COUNT_INCONSISTENCY`) |
| Bộ sinh mã RISC-V | `codegen.c`, `codegen.h` | Quản lý bể thanh ghi `t0`–`t4`, spill tự động, tính địa chỉ/mảng, số học + constant folding, rẽ nhánh trực tiếp, prologue/epilogue và quy ước gọi hàm chuẩn |
| Bộ phát hợp ngữ | `riscv.c`, `riscv.h` | Giữ danh sách dòng hợp ngữ, cấp phát nhãn `.L<id>`, vá dòng kích thước frame và xuất `.s` |
| Trình điều khiển | `main.c` | Xử lý tham số dòng lệnh `kplc <input.kpl> <output.s> [-dump]` |

---

## 3. Quy ước thanh ghi và mô hình ngăn xếp

Trình biên dịch dùng trực tiếp ngăn xếp phần cứng `sp` (tăng trưởng **đi xuống** về phía địa chỉ thấp), không cần vùng `.data` `kpl_stack` hay con trỏ ngăn xếp phần mềm `s1`.

| Thanh ghi | Vai trò trong `kpl-riscv` |
| :--- | :--- |
| `zero` (`x0`) | Hằng `0` (dùng trực tiếp khi gán `0` hoặc so sánh với `0`) |
| `ra` (`x1`) | Địa chỉ trở về của lệnh `call` / `ret` |
| `sp` (`x2`) | Con trỏ đỉnh ngăn xếp phần cứng (hardware stack pointer) |
| `s0` (`x8`) | Con trỏ khung hiện tại (`fp`), luôn trỏ tới **đỉnh trên** của frame (`old sp`) |
| `a0`–`a7` | Truyền 8 đối số đầu tiên khi gọi hàm/thủ tục; `a0` giữ giá trị trả về và đối số `ecall`; `a7` giữ mã dịch vụ `ecall` |
| `t0`–`t4` | Bể 5 thanh ghi tạm cho đánh giá biểu thức (caller-saved) |
| `t5` | Truyền **static link** khi gọi hàm/thủ tục; đồng thời là thanh ghi phụ khi cộng offset > 12 bit trên nền `t6` |
| `t6` | Thanh ghi nội bộ cho duyệt chuỗi static link, nạp hằng/offset > 12 bit và khôi phục `sp` lúc thoát hàm |

---

## 4. Bố cục bản ghi kích hoạt (Activation Record) và Liên kết tĩnh

Mỗi khung kích hoạt tăng trưởng xuống dưới từ `s0` (`fp`), với phần header cố định `RESERVED_WORDS = 4` từ (16 byte):

| Độ lệch từ `s0` | Trường | Ý nghĩa |
| :--- | :--- | :--- |
| `-4(s0)` | Saved `ra` | Địa chỉ trở về của nơi gọi |
| `-8(s0)` | Saved `s0` (DL) | Liên kết động — con trỏ khung của nơi gọi |
| `-12(s0)` | Static Link (SL) | Con trỏ khung của phạm vi từ vựng chứa khai báo hàm/thủ tục |
| `-16(s0)` | Return Value (RV) | Ô lưu giá trị trả về của hàm (khởi tạo bằng `0` khi vào hàm) |
| `-20(s0)` trở xuống | Tham số, biến cục bộ, ô tạm | Tham số hình thức, biến cục bộ (scalar/mảng) và ô spill tạm |

```mermaid
flowchart TB
  subgraph Frame["Activation Record (địa chỉ giảm dần từ s0 xuống sp)"]
    direction TB
    h0["-4(s0)  · saved ra"]
    h1["-8(s0)  · saved s0 (dynamic link)"]
    h2["-12(s0) · static link (SL)"]
    h3["-16(s0) · return value (RV, khởi tạo 0)"]
    p0["-20(s0) · param 0 / biến cục bộ đầu tiên"]
    v1["...     · biến cục bộ / mảng"]
    tmp["...     · ô tạm (spill / địa chỉ mảng trong vòng lặp)"]
  end
  h0 --- h1 --- h2 --- h3 --- p0 --- v1 --- tmp
```

### Quy tắc tính địa chỉ biến và mảng

Trong `symtab.c`, mỗi biến/tham số có `localOffset` tính bằng từ (bắt đầu từ `4`), kích thước `S = sizeOfType(type)` từ:
- Độ lệch byte cơ sở tính từ `s0`:
  $$\text{byteOffset} = -(\text{localOffset} + S) \times 4$$
- Với biến vô hướng ($S = 1$): nằm tại `-((localOffset + 1) * 4)(s0)`.
- Với mảng ($S > 1$): chiếm vùng `[-(localOffset + S) * 4, -localOffset * 4)` tương đối theo `s0`; phần tử thứ `i` có địa chỉ `base + i * elemBytes`, nên chỉ số tăng lên vẫn nằm trọn trong vùng đã cấp phát của mảng.

### Truy cập biến ở phạm vi ngoài (Static Link)

- Nếu biến nằm ngay phạm vi hiện tại (`level = 0`): truy cập trực tiếp bằng `s0` — **không phát thêm lệnh nào**.
- Nếu `level > 0`: duyệt `level` bước qua `-12(...)` vào `t6`:
  ```asm
  lw t6, -12(s0)      # bước 1
  lw t6, -12(t6)      # lặp (level - 1) lần
  ```
- Nhờ lưu `RV` tại `-16(s0)` thay vì chỉ giữ trong `a0`, một thủ tục lồng bên trong (như `psum1` trong `example9.kpl`) vẫn có thể gán giá trị trả về cho hàm bao ngoài (`fsum := s + t`) thông qua static link, và hàm không gán giá trị trả về (như `SUM` trong `example4.kpl`) luôn trả về `0`.

---

## 5. Quy ước gọi hàm và trở về

### Phía nơi gọi (`genCallCommon`)

1. Xác định các thanh ghi `t0`–`t4` đang chứa giá trị sống của biểu thức bên ngoài (không thuộc danh sách đối số của lời gọi này) và lưu chúng lên `sp`.
2. Nếu có hơn 8 đối số: đẩy các đối số từ thứ 8 trở đi lên `sp` (nằm tại `0(s0)`, `4(s0)`, ... nhìn từ phía hàm được gọi).
3. Chuyển 8 đối số đầu tiên vào `a0`–`a7`.
4. Tính static link (`base(level)`) vào `t5`.
5. Phát lệnh `call .L<target>`.
6. Thu hồi đối số tràn trên `sp` (nếu có) và khôi phục các thanh ghi `t0`–`t4` đã lưu.
7. Nếu là hàm: chuyển kết quả từ `a0` vào một thanh ghi tạm mới (hoặc spill nếu hết thanh ghi).

### Phía hàm/thủ tục được gọi (`genBlockPrologue` / `genBlockEpilogue`)

```asm
.L1:
  addi sp, sp, -16          # cấp phát header 16 byte
  sw ra, 12(sp)             # lưu ra tại -4(s0)
  sw s0, 8(sp)              # lưu fp cũ tại -8(s0)
  addi s0, sp, 16           # s0 = old sp
  sw t5, -12(s0)            # lưu static link
  sw zero, -16(s0)          # khởi tạo RV = 0 (chỉ cho hàm)
  addi sp, sp, -<extra>     # vá ở cuối block sau khi biết tempMax
  sw a0, -20(s0)            # lưu các tham số vào slot trong frame
  ...
  lw a0, -16(s0)            # nạp kết quả vào a0 (chỉ cho hàm)
  lw ra, -4(s0)
  mv t6, s0
  lw s0, -8(s0)
  mv sp, t6
  ret
```

Điểm đáng chú ý:
- Với `main`, nếu chương trình không có khai báo hàm/thủ tục con (như `swap.kpl`), trình biên dịch **không** phát lệnh nhảy `j` thừa ở đầu `main`.
- Nếu `extra == 0` (block không có biến cục bộ hay ô tạm), lệnh cấp phát phần mở rộng frame được vá thành chuỗi rỗng và bỏ qua khi xuất `.s`.

---

## 6. Tối ưu sinh mã trực tiếp

1. **Biểu diễn đa trạng thái `Val` (`VAL_IMM`, `VAL_REG`, `VAL_SPILL`)**:
   - **Constant folding**: biểu thức gồm các hằng (ví dụ `sum 10, 20`, `2 + 3 * 4`) được tính ngay lúc biên dịch thành một hằng `VAL_IMM` duy nhất.
   - **Toán hạng tức thì**: `x + 1` → `addi t0, t0, 1`; `x - 1` → `addi t0, t0, -1`; nhân với `2`/`4`/`8` hoặc nhân chỉ số mảng 4/8/16 byte → `slli`.
   - **Gán và so sánh với `0`**: dùng thẳng thanh ghi `zero` (`sw zero, ...`, `bne t0, zero, .L2`), không cần nạp `li ..., 0`.
2. **Rẽ nhánh trực tiếp (`genBranchIfFalse`)**:
   - `IF`, `WHILE`, `FOR` không tạo giá trị boolean `0`/`1` trung gian mà phát thẳng lệnh nhánh đảo điều kiện (`beq`, `bne`, `blt`, `bge`, `ble`, `bgt`).
3. **Cấp phát ô tạm theo khối và tái sử dụng (`saveTempTop` / `restoreTempTop`)**:
   - Mỗi câu lệnh lưu lại `tempTop` trước khi biên dịch và khôi phục lại sau khi kết thúc, giúp các ô tạm (spill biểu thức, địa chỉ mảng trong `FOR`/gán nhiều biến) được tái sử dụng tối đa giữa các câu lệnh nối tiếp.
4. **Xử lý offset vượt 12 bit (`[-2048, 2047]`)**:
   - Các hàm `emitAddImm`, `emitLoadOffset`, `emitStoreOffset` tự động chuyển sang `li t6, offset; add ...` (hoặc dùng `t5` làm thanh ghi phụ nếu thanh ghi nền đang là `t6`) khi frame chứa mảng lớn như `example8.kpl` (> 4000 byte).

---

## 7. Hai tính năng mở rộng

### 7.1. Gán đồng thời nhiều biến (`x, y, ... := e1, e2, ...`)

- **Nhận diện cú pháp**: `scanner.c` cung cấp bộ đệm stack token và hàm `peekTokenAfterIndexes()` bỏ qua toàn bộ cặp ngoặc chỉ số mảng `(. ... .)` rồi kiểm tra token tiếp theo có phải dấu phẩy `,` hay không. Nhờ đó `A(.I.) := 5` không bị nhầm với gán nhiều biến.
- **Sinh mã tối ưu**:
  - Biến vô hướng bên trái (`LVAL_LOCAL`, `LVAL_REF_PARAM`) không phát bất kỳ lệnh nào khi đọc vế trái.
  - Phần tử mảng bên trái (`LVAL_ADDR`) được tính địa chỉ trước để bảo toàn chỉ số cũ nếu chính biến chỉ số bị thay đổi.
  - Toàn bộ vế phải được đánh giá vào thanh ghi `t0`–`t4` (chỉ spill vào frame khi số lượng biến lớn), kiểm tra khớp số lượng (`ERR_ASSIGN_COUNT_INCONSISTENCY`) và khớp kiểu từng cặp, rồi mới lưu đồng loạt vào vế trái.
  - Ví dụ `X, Y := Y, X;` chỉ sinh đúng **4 lệnh**:
    ```asm
    lw t0, -24(s0)
    lw t1, -20(s0)
    sw t0, -20(s0)
    sw t1, -24(s0)
    ```

### 7.2. Toán tử `sum <E>, <E>, ...`

- `sum` được xử lý như **từ khóa theo ngữ cảnh** qua `isSumOperator()` trong `semantics.c`: chỉ hiểu là toán tử khi `lookupObject("SUM") == NULL` (không có biến/hàm nào tên `SUM` ở phạm vi hiện tại hoặc bao ngoài). Nhờ vậy `example4.kpl` (khai báo `FUNCTION SUM : INTEGER`) vẫn hoạt động bình thường.
- Trong `compileSumFactor()`, từng biểu thức được kiểm tra kiểu nguyên (`checkIntType`) và cộng dồn trực tiếp bằng `genAdd()` (tự động gộp hằng và cộng trực tiếp trên thanh ghi).

---

## 8. Kiểm thử và so sánh hiệu quả

- **Bộ test tự động**: `python tools/run_tests.py` biên dịch và chạy toàn bộ `example1`..`example9` trên `tools/rvsim.py`, so khớp từng byte với `tests/expected/*.txt` → **9/9 passed**.
- **Trình mô phỏng `tools/rvsim.py`**: khởi tạo `sp` ở đỉnh vùng nhớ `DATA_BASE + DATA_SIZE - 16` (tương đương hành vi khởi tạo `sp` của RARS 1.6) và hỗ trợ đầy đủ tập lệnh RV32IM mà backend phát ra (`li`, `la`, `mv`, `addi`, `add`, `sub`, `neg`, `slli`, `mul`, `div`, `xor`, `xori`, `slt`, `sltu`, `sltiu`, `lw`, `sw`, `beq`, `bne`, `blt`, `bge`, `ble`, `bgt`, `jal`, `j`, `jr`, `call`, `ret`, `nop`, `ecall`).

### So sánh kích thước mã sinh ra (Trước vs Sau)

| Chương trình | Backend mô phỏng stack cũ | Backend RISC-V trực tiếp mới | Mức giảm |
| :--- | :---: | :---: | :---: |
| `swap.kpl` | 155 dòng | **33 dòng** | **−78.7%** |
| `example2.kpl` (Giai thừa đệ quy) | ~170 dòng | **66 dòng** | **−61.2%** |

# Thiết kế kỹ thuật Backend RISC-V cho Trình biên dịch KPL

## 1. Mục đích tài liệu

Tài liệu này mô tả thiết kế kỹ thuật của backend sinh mã hợp ngữ RISC-V (RV32IM) cho trình biên dịch KPL (bài tập lớn môn học HUST IT3322E). Mục tiêu của backend là biên dịch chương trình KPL sang hợp ngữ RV32IM chạy được trên trình giả lập RARS 1.6, với kết quả thực thi trùng khớp hoàn toàn so với máy ngăn xếp tham chiếu. Tài liệu tập trung vào mô hình thực thi, ánh xạ lệnh, cơ chế phát nhãn và các quyết định thiết kế phục vụ kiểm tra, bảo trì và vấn đáp.

## 2. Kiến trúc tổng thể và ranh giới frontend/backend

Trình biên dịch giữ nguyên toàn bộ phần frontend và bổ sung các mô-đun backend mới:

| Thành phần | Tệp nguồn | Vai trò |
| :--- | :--- | :--- |
| Frontend (giữ nguyên) | `reader.c`, `charcode.c`, `token.c`, `scanner.c` | Đọc nguồn và phân tích từ vựng |
| Frontend (giữ nguyên) | `parser.c` | Phân tích cú pháp và điều phối sinh mã |
| Frontend (giữ nguyên) | `symtab.c`, `semantics.c` | Quản lý bảng ký hiệu và kiểm tra ngữ nghĩa |
| Frontend (giữ nguyên) | `error.c`, `debug.c` | Báo lỗi và hỗ trợ gỡ lỗi |
| Backend (viết mới) | `codegen.c`, `codegen.h` | Cài đặt đúng bộ hàm `gen*` mà `parser.c` gọi |
| Backend (viết mới) | `riscv.c`, `riscv.h` | Bộ phát hợp ngữ: buffer dòng, nhãn, vá nhãn |
| Backend (viết mới) | `instructions.h` | Định nghĩa cấu trúc/hằng số liên quan đến lệnh |

Điểm thay đổi ở frontend được giới hạn tối thiểu:
- `parser.c` chỉ sửa 2 chỗ:
  1. Đổi kiểu handle lệnh nhảy từ `Instruction*` sang `RvJump*`.
  2. Trong `compileIndexes`, gọi `genArrayElementAddress(arrayType)` thay cho chuỗi `genLC(sizeOfType)`, `genML()`, `genAD()`, vì phép nhân chỉ số mảng phải tính theo đơn vị byte.
- `symtab.c` hoàn thiện hai hàm:
  - `sizeOfType()`: tính kích thước kiểu theo đơn vị TỪ (word), xử lý đệ quy đối với kiểu mảng.
  - `declareObject()`: gán `localOffset = frameSize` hiện tại rồi tăng `frameSize` (biến tăng theo `sizeOfType`, tham số luôn tăng 1); với hàm và thủ tục, ghi `scope->outer` bằng phạm vi hiện tại để thiết lập liên kết tĩnh.

## 3. Mô hình bộ nhớ và thanh ghi

Máy ngăn xếp tham chiếu sử dụng mảng `s[]`, con trỏ đáy khung hiện tại `b` (đơn vị TỪ) và chỉ số đỉnh ngăn xếp `t` (đơn vị TỪ). Backend ánh xạ trạng thái này sang bộ nhớ và thanh ghi RISC-V như sau:

- Ngăn xếp thực thi được cấp phát tĩnh trong phân đoạn `.data` tại nhãn `kpl_stack` với kích thước `.space 262144` (262144 byte, tương ứng 65536 từ 32-bit).
- `s0`: lưu `b * 4`, tức địa chỉ BYTE của đáy khung hiện tại.
- `s1`: lưu địa chỉ BYTE của phần tử đỉnh ngăn xếp `s[t]`.
- Các thanh ghi tạm: `t0`, `t1`, `t2`, `t3`, và `t6` (chỉ dùng nội bộ trong `emitAddImmediate`).
- Các thanh ghi hệ thống: `a0` và `a7` dùng cho lời gọi `ecall`.

Quy ước thao tác ngăn xếp trên `s1`:
- Đẩy giá trị `x` (`push x`):
  ```asm
  addi s1, s1, 4
  sw x, 0(s1)
  ```
- Lấy/bỏ một từ trên đỉnh (`pop`):
  ```asm
  addi s1, s1, -4
  ```

Khởi tạo ở đầu hàm `main`:
```asm
la s0, kpl_stack
la s1, kpl_stack
addi s1, s1, -4
```
Với giá trị khởi tạo `s1 = kpl_stack - 4`, thao tác `push` đầu tiên sẽ tăng `s1` lên 4 byte và ghi đúng vào phần tử đầu tiên `kpl_stack[0]`.

## 4. Bố cục bản ghi kích hoạt và liên kết tĩnh

Mỗi bản ghi kích hoạt (activation record) có phần đầu cố định gồm `RESERVED_WORDS = 4` từ, tính từ đáy khung `b`:

| Vị trí (TỪ) | Độ lệch (BYTE) | Trường | Ý nghĩa |
| :--- | :--- | :--- | :--- |
| `b + 0` | `0(s0)` | RV | Giá trị trả về (chỉ dùng cho hàm) |
| `b + 1` | `4(s0)` | DL | Liên kết động (đáy khung nơi gọi) |
| `b + 2` | `8(s0)` | RA | Địa chỉ quay về sau lời gọi |
| `b + 3` | `12(s0)` | SL | Liên kết tĩnh (đáy khung phạm vi khai báo) |
| `b + 4..` | `16(s0)..` | Tham số, biến cục bộ | Các tham số hình thức rồi đến biến cục bộ |

Để truy cập biến hoặc tham số ở mức lồng `level` (tính tương đối từ khung hiện tại), hàm `base(level)` được tính theo chuỗi liên kết tĩnh:
- `base(0) = s0`
- `base(k + 1) = mem[base(k) + 12]`

## 5. Sinh mã lời gọi và trở về

### 5.1. Sinh mã lời gọi (`genCALL`)

Trước khi gọi `genCALL(level, label)`, `parser.c` đã sinh mã thực hiện lần lượt: `genINT(4)` (`s1 += 16`), đẩy `k` tham số lên ngăn xếp, và `genDCT(4 + k)` (`s1 -= (4 + k) * 4`). Tại thời điểm vào `genCALL`, đỉnh ngăn xếp là `T`, còn `k` tham số đã nằm sẵn tại `s[T + 5]..s[T + 4 + k]`.

`genCALL(level, label)` phát ra chuỗi lệnh theo đúng thứ tự sau:
1. `genBaseOfLevel(level)`: nạp `t0 = s0` rồi lặp `level` lần `lw t0, 12(t0)` để lấy `t0 = base(level)` trong khung của nơi gọi.
2. `addi t1, s1, 4`: tính `t1 = T + 1`, chính là đáy khung mới của callee.
3. `sw x0, 0(t1)`: khởi tạo RV = 0.
4. `sw s0, 4(t1)`: lưu DL = đáy khung hiện tại của nơi gọi.
5. `la t2, .LretN` và `sw t2, 8(t1)`: lưu RA = địa chỉ nhãn lệnh ngay sau lời gọi.
6. `sw t0, 12(t1)`: lưu SL = `base(level)`.
7. `addi s0, t1, 0`: chuyển `s0` sang khung mới.
8. `jal x0, .L<đích>`: nhảy không điều kiện tới thân hàm/thủ tục.
9. `.LretN:`: nhãn đích để callee quay về.

Điểm mấu chốt: địa chỉ quay về RA được ghi trực tiếp từ hằng nhãn `.LretN` TRƯỚC khi nhảy. Nếu dùng thanh ghi `ra` của RISC-V và ghi ở phía callee, các lời gọi lồng nhau sẽ ghi đè `ra`. Sau khi callee mở khối, chính callee tự gọi `genINT(frameSize)` để đặt `s1` lên từ cuối của khung mình; nơi gọi không cần chỉnh lại `s1`.

Ví dụ minh hoạ đoạn hợp ngữ do `genCALL(1, .L5)` phát ra:
```asm
  addi t0, s0, 0
  lw t0, 12(t0)
  addi t1, s1, 4
  sw x0, 0(t1)
  sw s0, 4(t1)
  la t2, .Lret0
  sw t2, 8(t1)
  sw t0, 12(t1)
  addi s0, t1, 0
  jal x0, .L5
.Lret0:
```

### 5.2. Sinh mã trở về (`genEP` và `genEF`)

- Thoát thủ tục (`genEP`): đặt đỉnh ngăn xếp về ngay dưới đáy khung cũ (`s1 = s0 - 4`), khôi phục `s0` từ DL (`4(s0)`), nạp RA từ `8(s0)` và nhảy về bằng `jr`:
  ```asm
  addi s1, s0, -4
  lw t0, 4(s0)
  lw t1, 8(s0)
  addi s0, t0, 0
  jr t1
  ```
- Thoát hàm (`genEF`): giữ lại từ đầu tiên của khung (`b + 0`, nơi chứa RV) làm đỉnh ngăn xếp mới (`s1 = s0`), sau đó thực hiện cùng ba lệnh khôi phục và `jr`:
  ```asm
  addi s1, s0, 0
  lw t0, 4(s0)
  lw t1, 8(s0)
  addi s0, t0, 0
  jr t1
  ```
Sự khác biệt giữa `-4` và `0` xuất phát từ quy ước máy ngăn xếp: nơi gọi mong đợi giá trị trả về của hàm nằm trên đỉnh ngăn xếp sau khi lời gọi kết thúc, trong khi thủ tục không để lại giá trị nào.

## 6. Bảng ánh xạ đầy đủ các lệnh máy ngăn xếp

| Lệnh máy ngăn xếp | Hành vi và chuỗi lệnh RISC-V phát ra |
| :--- | :--- |
| `LA(level, off)` | `t0 = base(level) + off * 4` (qua `emitAddImmediate`); `push t0` |
| `LV(level, off)` | `t0 = base(level) + off * 4` (qua `emitAddImmediate`); `lw t0, 0(t0)`; `push t0` |
| `LC(c)` | Nạp hằng `c` (`li t0, c`); `push t0` |
| `LI` | `lw t0, 0(s1)`; `lw t0, 0(t0)`; `sw t0, 0(s1)` |
| `INT(q)` | Tăng `s1` thêm `q * 4` byte (qua `emitAddImmediate`) |
| `DCT(q)` | Giảm `s1` đi `q * 4` byte (qua `emitAddImmediate`) |
| `AD`, `SB`, `ML`, `DV` | `t1 = s1 - 4`; `t0 = mem[s1]` (phải); `t2 = mem[t1]` (trái); `op t0, t2, t0` (`add`/`sub`/`mul`/`div`); `sw t0, 0(t1)`; `s1 -= 4` |
| `NEG` | `lw t0, 0(s1)`; `sub t0, x0, t0`; `sw t0, 0(s1)` |
| `CV` | `lw t0, 0(s1)`; `addi s1, s1, 4`; `sw t0, 0(s1)` |
| `EQ` | `t1 = s1 - 4`; `t0 = mem[s1]`; `t2 = mem[t1]`; `xor t3, t2, t0`; `sltiu t3, t3, 1`; `sw t3, 0(t1)`; `s1 -= 4` |
| `NE` | `t1 = s1 - 4`; `t0 = mem[s1]`; `t2 = mem[t1]`; `xor t3, t2, t0`; `sltu t3, x0, t3`; `sw t3, 0(t1)`; `s1 -= 4` |
| `LT` | `t1 = s1 - 4`; `t0 = mem[s1]`; `t2 = mem[t1]`; `slt t3, t2, t0`; `sw t3, 0(t1)`; `s1 -= 4` |
| `GT` | `t1 = s1 - 4`; `t0 = mem[s1]`; `t2 = mem[t1]`; `slt t3, t0, t2`; `sw t3, 0(t1)`; `s1 -= 4` |
| `LE` | `t1 = s1 - 4`; `t0 = mem[s1]`; `t2 = mem[t1]`; `slt t3, t0, t2`; `xori t3, t3, 1`; `sw t3, 0(t1)`; `s1 -= 4` |
| `GE` | `t1 = s1 - 4`; `t0 = mem[s1]`; `t2 = mem[t1]`; `slt t3, t2, t0`; `xori t3, t3, 1`; `sw t3, 0(t1)`; `s1 -= 4` |
| `ST` | `t1 = s1 - 4`; `t0 = mem[s1]` (giá trị); `t2 = mem[t1]` (địa chỉ đích); `sw t0, 0(t2)`; `s1 -= 8` |
| `J` | `j .L<đích>` |
| `FJ` | `lw t0, 0(s1)`; `addi s1, s1, -4`; `beq t0, x0, .L<đích>` |
| `WRI` | `lw a0, 0(s1)`; `li a7, 1`; `ecall`; `addi s1, s1, -4` |
| `WRC` | `lw a0, 0(s1)`; `li a7, 11`; `ecall`; `addi s1, s1, -4` |
| `WLN` | `li a0, 10`; `li a7, 11`; `ecall` |
| `RI` | `li a7, 5`; `ecall`; `push a0` |
| `RC` | `li a7, 12`; `ecall`; `push a0` |
| `HL` | `li a7, 10`; `ecall` |

Lưu ý về `RI` và `RC`: hai lệnh này đẩy kết quả đọc được lên đỉnh ngăn xếp (`push a0`), không đọc qua con trỏ trên đỉnh ngăn xếp. `parser.c` xử lý `READI`/`READC` như một biểu thức: đẩy địa chỉ biến đích trước, gọi `RI`/`RC`, rồi phát `ST` để gán giá trị trên đỉnh ngăn xếp vào địa chỉ đó.

## 7. Bộ phát hợp ngữ và cơ chế nhãn

Mô-đun `riscv.c` lưu toàn bộ chương trình hợp ngữ trong một mảng động các dòng lệnh. Mỗi phần tử gồm:
- `text`: bộ đệm 256 byte chứa nội dung dòng hợp ngữ.
- `jumpLine`: chỉ số dòng đích nếu là lệnh nhảy, hoặc `-1` nếu không phải.

Cơ chế phát và vá nhãn hoạt động theo hai lượt:
- `rvEmitJump(fmt)` phát một dòng có chứa chuỗi giữ chỗ `{L}` và trả về con trỏ `RvJump {lineIndex, target}`.
- `rvPatch(jmp, target)` ghi chỉ số `target` vào `jumpLine` của dòng tương ứng và đánh dấu dòng `target` trong mảng `marks`.
- `rvMarkTarget(target)` đánh dấu một dòng đích độc lập với `rvPatch`, dùng cho đích nhảy của lệnh gọi hàm/thủ tục.
- `rvPrint()` duyệt toàn bộ mảng dòng: trước mỗi dòng `i`, nếu `marks[i]` được bật thì in nhãn `.L<i>:`; nếu dòng có `{L}` thì thay bằng `.L<target>`.

Nhờ mảng `marks`, nhãn chỉ được in ra tại những dòng thực sự có lệnh nhảy hoặc lời gọi trỏ tới, giúp mã hợp ngữ sạch và không sinh nhãn thừa. Đồng thời, mọi lời gọi đều phát `jal x0, .L<đích>` thay vì lệnh `call` phụ thuộc thanh ghi `ra`.

## 8. Immediate 12 bit và `emitAddImmediate`

Lệnh `addi` trong RV32I chỉ mã hoá được hằng số có dấu 12 bit trong khoảng `[-2048, 2047]`. Khi độ lệch biến cục bộ trong khung hoặc kích thước khung vượt quá giới hạn này (ví dụ mảng ba chiều trong `example8` cần hơn 4000 byte), trình hợp dịch sẽ báo lỗi nếu dùng trực tiếp `addi`.

Hàm `emitAddImmediate(rd, rs, imm)` giải quyết bằng cách kiểm tra miền giá trị:
- Nếu `-2048 <= imm <= 2047`: phát `addi rd, rs, imm`.
- Ngược lại: phát `li t6, <imm>` rồi `add rd, rs, t6`.

Hàm này được sử dụng tại `LA`, `LV` (tính địa chỉ dịch chuyển trong khung) và `INT`, `DCT` (cấp phát hoặc giải phóng khung lớn).

## 9. Đánh địa chỉ mảng

`sizeOfType()` trong `symtab.c` trả về kích thước theo đơn vị TỪ, trong khi bộ nhớ RISC-V đánh địa chỉ theo BYTE. Nếu giữ cách làm cũ trong `parser.c` (`compileIndexes` tự nhân chỉ số với `sizeOfType(elementType)`), độ lệch tính ra sẽ sai 4 lần.

Do đó, `parser.c` gọi `genArrayElementAddress(arrayType)` từ `codegen.c`. Hàm này thực hiện:
1. `genLC(sizeOfType(elementType) * 4)`
2. `genML()`
3. `genAD()`

## 10. Những lỗi đã gặp và cách sửa

1. **Nhãn đích của lời gọi hàm/thủ tục không được in**: `rvPrint()` chỉ in nhãn cho các dòng được đánh dấu trong `marks`. Ban đầu đích của `genCALL` không đi qua `rvPatch` nên bị bỏ sót nhãn. Khắc phục bằng cách thêm `rvMarkTarget(target)` để đánh dấu đích của lời gọi.
2. **Khung rỗng bị ghi đè**: ban đầu đặt `s0 = s1` khi tạo khung mới, làm phần tử trên đỉnh khung trước bị trùng với `RV` của khung mới. Sửa thành `addi t1, s1, 4` rồi `addi s0, t1, 0`.
3. **`RI`/`RC` làm sai đỉnh ngăn xếp (pop nhầm)**: nhầm lẫn rằng `RI`/`RC` tự lấy địa chỉ đích trên ngăn xếp rồi ghi vào đó. Thực tế `parser.c` đã đẩy địa chỉ đích trước rồi dùng `ST` sau, nên sửa `RI`/`RC` thành `push a0`.
4. **Chỉ số mảng nhân theo đơn vị từ**: tính độ lệch mảng theo `sizeOfType(elementType)` khiến trỏ sai địa chỉ byte. Sửa `parser.c` sang gọi `genArrayElementAddress(arrayType)` để nhân thêm 4.
5. **Tràn immediate 12 bit của `addi`**: các khung kích thước lớn (như `example8`) vượt quá 2047 byte làm `addi` không hợp lệ. Khắc phục bằng `emitAddImmediate` dùng `li t6, <imm>` kết hợp `add`.
6. **`s0`/`s1` khởi tạo bằng 0**: khi chưa nạp địa chỉ `kpl_stack`, mọi thao tác ngăn xếp ghi vào vùng địa chỉ 0 không hợp lệ. Sửa phần khởi động `main` thành `la s0, kpl_stack`, `la s1, kpl_stack`, `addi s1, s1, -4`.

## 11. Kiểm thử

- Toàn bộ 9/9 chương trình mẫu đều biên dịch thành công sang hợp ngữ RV32IM và chạy ra kết quả khớp từng byte với các tệp chuẩn trong `tests/expected/`.
- Cả 9 tệp `.s` đều được assembler của RARS 1.6 chấp nhận ở chế độ `a` (assemble only), kể cả bốn bài cần dữ liệu nhập mà RARS CLI không chạy được.
- 5 chương trình không yêu cầu dữ liệu nhập từ bàn phím (`example1`, `example2`, `example5`, `example6`, `example7`) đã được chạy kiểm chứng trực tiếp trên RARS 1.6 thật và cho kết quả giống hệt trình mô phỏng `tools/rvsim.py`.
- Lý do tồn tại `tools/rvsim.py`: khi chạy RARS 1.6 ở chế độ dòng lệnh (`java -jar rars.jar file.s`), lệnh hệ thống `ecall` 5 đọc `stdin` qua console riêng của RARS nên dữ liệu pipe hoặc redirect từ shell không được nhận (ngay cả chương trình thử 2 dòng cũng báo `"invalid integer input"`). Vì vậy, `tools/rvsim.py` được viết bằng Python để thông dịch đúng tập lệnh mà backend phát ra (`li`, `la`, `mv`, `addi`, `add`, `sub`, `mul`, `div`, `xor`, `xori`, `slt`, `sltu`, `sltiu`, `lw`, `sw`, `beq`, `bne`, `jal`, `j`, `jr`, `call`, `ret`, `ecall`) và báo lỗi ngay nếu gặp lệnh ngoài danh sách này để tránh tính sai âm thầm.

## 12. Hạn chế

- Backend không sử dụng thanh ghi `sp` của RISC-V; toàn bộ ngăn xếp đặt tại vùng `.data` tĩnh kích thước 256 KB (65536 từ). Chương trình có độ sâu đệ quy hoặc tổng kích thước khung vượt quá 65536 từ sẽ bị tràn mà không có kiểm tra tràn ngăn xếp lúc chạy.
- Không có kiểm tra tràn số nguyên và không có bước tối ưu thanh ghi; mã được sinh theo hướng dịch thẳng (straightforward translation) từ lệnh máy ngăn xếp để ưu tiên tính đúng đắn và khả năng đối chiếu với máy ngăn xếp tham chiếu.
- Không hỗ trợ các tính năng ngoài đặc tả KPL như con trỏ, kiểu số thực, hay nhập/xuất chuỗi ký tự.

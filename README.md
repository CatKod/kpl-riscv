# KPL-RISC-V (IT3322E - Thực hành Chương trình Dịch)

Bài tập lớn môn Thực hành Chương trình Dịch (HUST, mã học phần `IT3322E`): viết lại bộ sinh mã (backend) của trình biên dịch ngôn ngữ KPL để phát ra hợp ngữ RISC-V (`RV32IM`) chạy trên trình giả lập RARS 1.6, đảm bảo kết quả thực thi khớp hoàn toàn với máy ngăn xếp tham chiếu của bài lab.

## Mục tiêu bài tập

- Thay thế bộ sinh mã máy ngăn xếp mặc định bằng backend sinh hợp ngữ RISC-V (`RV32IM`) chạy được trên RARS 1.6.
- Giữ nguyên toàn bộ frontend (từ vựng, cú pháp, ngữ nghĩa, bảng ký hiệu) và hạn chế tối đa sửa đổi ở `parser.c`.
- Đảm bảo mọi chương trình mẫu KPL biên dịch ra hợp ngữ RISC-V cho kết quả đầu ra giống hệt byte-for-byte so với máy ngăn xếp tham chiếu.

## Cấu trúc thư mục

| Đường dẫn | Vai trò |
| --- | --- |
| `src/main.c` | Điểm vào của trình biên dịch `kplc` |
| `src/scanner.c/.h`, `src/reader.c/.h`, `src/charcode.c/.h`, `src/token.c/.h` | Phân tích từ vựng |
| `src/parser.c/.h` | Phân tích cú pháp và điều phối sinh mã |
| `src/symtab.c/.h`, `src/semantics.c/.h` | Bảng ký hiệu và phân tích ngữ nghĩa |
| `src/error.c/.h`, `src/debug.c/.h` | Báo lỗi và hỗ trợ gỡ lỗi |
| `src/codegen.c/.h` | Bộ sinh mã backend RISC-V mới |
| `src/riscv.c/.h`, `src/instructions.h` | Bộ phát hợp ngữ RISC-V và định nghĩa lệnh |
| `src/Makefile` | Cấu hình biên dịch trình biên dịch `kplc.exe` |
| `tests/kpl/example1.kpl` .. `example9.kpl` | 9 chương trình KPL mẫu để kiểm thử |
| `tests/in/example3.txt`, `example4.txt`, `example8.txt`, `example9.txt` | Dữ liệu đầu vào `stdin` cho các bài cần nhập |
| `tests/expected/example1.txt` .. `example9.txt` | Kết quả đầu ra chuẩn để đối chiếu |
| `tools/rvsim.py` | Trình thông dịch RV32I viết bằng Python phục vụ test tự động |
| `tools/run_tests.py` | Script chạy toàn bộ test và so khớp byte-for-byte |

## Phần nào giữ nguyên, phần nào viết lại

| Thành phần | Trạng thái | Ghi chú |
| --- | --- | --- |
| `scanner.c`, `reader.c`, `charcode.c`, `token.c` | Giữ nguyên | Không thay đổi phân tích từ vựng |
| `semantics.c`, `error.c`, `debug.c` | Giữ nguyên | Không thay đổi ngữ nghĩa, xử lý lỗi, debug |
| `symtab.c` | Điền bổ sung | Hoàn thiện `sizeOfType()` và `declareObject()` (tính `frameSize` và `localOffset`) |
| `parser.c` | Sửa tối thiểu (2 chỗ) | Đổi kiểu handle lệnh nhảy từ `Instruction*` sang `RvJump*`; trong `compileIndexes` gọi `genArrayElementAddress()` để nhân chỉ số theo byte thay vì theo word |
| `codegen.c/.h`, `riscv.c/.h`, `instructions.h` | Viết lại hoàn toàn | Backend sinh mã và bộ phát hợp ngữ RISC-V |

## Mô hình máy

Máy ngăn xếp gốc sử dụng mảng `s[]`, thanh ghi đáy khung hiện tại `b` và chỉ số đỉnh `t`. Trên backend RISC-V:

- Thanh ghi `s0` giữ đáy khung `b` dưới dạng **địa chỉ byte**.
- Thanh ghi `s1` giữ đỉnh ngăn xếp dưới dạng **địa chỉ byte** của `s[t]`.
- Ngăn xếp nằm trong vùng `.data` có nhãn `kpl_stack`, kích thước `65536` từ (`262144` byte), khai báo bằng `.space`.
- Chỉ số từ `i` tương ứng với địa chỉ `kpl_stack + i * 4`.
- Lúc khởi động: `la s0, kpl_stack`, `la s1, kpl_stack`, `addi s1, s1, -4` để lần push đầu tiên rơi đúng vào từ `0`.

### Bố cục bản ghi kích hoạt (activation record)

Tính theo đơn vị từ (4 byte/từ), với đáy khung là `b` và hằng số `RESERVED_WORDS = 4`:

| Độ lệch | Ý nghĩa |
| --- | --- |
| `b + 0` | Giá trị trả về (`RV`), chỉ dùng cho hàm |
| `b + 1` | Liên kết động (`DL`), lưu đáy khung của nơi gọi |
| `b + 2` | Địa chỉ trở về (`RA`) |
| `b + 3` | Liên kết tĩnh (`SL`), lưu đáy khung của phạm vi nơi hàm/thủ tục được khai báo |
| `b + 4` trở đi | Tham số, tiếp theo là biến cục bộ |

Truy cập biến ở mức lồng `p`: `base(0) = s0`; `base(p + 1) = mem[base(p) + 12]` (do `SL` ở từ thứ 3, `3 * 4 = 12` byte). Địa chỉ byte của biến là `base(p) + localOffset * 4`.

### Trình tự lời gọi và trở về

1. Phía nơi gọi (do `parser.c` điều khiển): gọi `genINT(4)` nâng đỉnh ngăn xếp 4 từ để chừa header, đẩy `k` tham số lên ngăn xếp, gọi `genDCT(4 + k)` hạ đỉnh ngăn xếp về vị trí cũ `T`, rồi gọi `genCALL`.
2. Tại thời điểm `genCALL`: đỉnh ngăn xếp là `T`, tham số nằm ở `s[T + 5] .. s[T + 4 + k]`. `genCALL` đặt `base = T + 1`; ghi `RV = 0`, `DL = s0`, `RA = .LretN` (nhãn lệnh ngay sau lời gọi), `SL = base(level)` tính trong khung của nơi gọi; cập nhật `s0 = base`; nhảy `jal x0, .L<đích>` và đặt nhãn `.LretN` ngay sau đó. `RA` phải ghi trước khi nhảy để tránh lời gọi lồng nhau ghi đè thanh ghi `ra`.
3. Khi trở về: `genEP` (thoát thủ tục) đặt `s1 = s0 - 4`; `genEF` (thoát hàm) đặt `s1 = s0` (giữ `RV` ở `b + 0` làm đỉnh ngăn xếp mới); sau đó cả hai đọc `DL`, `RA` từ khung, khôi phục `s0 = DL` và nhảy `jr RA`.

### Ánh xạ lệnh máy ngăn xếp sang RISC-V

| Lệnh máy ngăn xếp | Hành vi trên backend RISC-V |
| --- | --- |
| `LA(level, offset)` | `t0 = base(level) + offset * 4`; push `t0` |
| `LV(level, offset)` | `t0 = base(level) + offset * 4`; `t0 = mem[t0]`; push `t0` |
| `LC(hằng)` | Push hằng số lên ngăn xếp |
| `LI` | `s[t] = mem[s[t]]` (nạp gián tiếp qua con trỏ) |
| `INT(q)` / `DCT(q)` | `s1 += q * 4` / `s1 -= q * 4` |
| `AD` / `SB` / `ML` / `DV` | Lấy `t0 = s[t]` (phải), `t2 = s[t-1]` (trái), tính toán, ghi vào `s[t-1]`, `s1 -= 4` |
| `NEG` | `t0 = -s[t]` (đảo dấu phần tử đỉnh) |
| `CV` | Push bản sao của `s[t]` |
| `EQ` / `NE` | `xor t3, trái, phải`; sau đó `sltiu t3, t3, 1` (`EQ`) hoặc `sltu t3, x0, t3` (`NE`) |
| `LT` / `GT` | `slt t3, trái, phải` (`LT`) hoặc `slt t3, phải, trái` (`GT`) |
| `LE` / `GE` | `slt t3, phải, trái` rồi `xori t3, t3, 1` (`LE` = phủ định của `phải < trái`); `slt t3, trái, phải` rồi `xori t3, t3, 1` (`GE` = phủ định của `trái < phải`) |
| `ST` | `mem[s[t-1]] = s[t]`; `s1 -= 8` |
| `J` / `FJ` | Nhảy không điều kiện / nhảy nếu đỉnh ngăn xếp bằng `0` (và pop) |
| `WRI` / `WRC` | `ecall` `a7 = 1` (in số nguyên) / `a7 = 11` (in ký tự), rồi pop |
| `WLN` | In ký tự `10` (xuống dòng) |
| `RI` / `RC` | `ecall` `a7 = 5` (đọc số nguyên) / `a7 = 12` (đọc ký tự) và push giá trị vừa đọc |
| `HL` | `ecall` `a7 = 10` (kết thúc chương trình) |

## Cách dựng và chạy

Môi trường: Windows với MSYS2/MinGW64 `gcc`.

```bash
cd src && make
./src/kplc.exe tests/kpl/example2.kpl out.s
java -jar rars.jar out.s
```

Cú pháp dòng lệnh của trình biên dịch:

```bash
kplc.exe <input.kpl> <output.s> [-dump]
```

Tùy chọn `-dump` in mã hợp ngữ đã sinh ra màn hình. Để dọn file `.o` và tệp thực thi, chạy `make clean` trong thư mục `src/`.

## Kiểm thử

Kết quả hiện tại: `9/9` chương trình mẫu biên dịch và chạy đúng, khớp byte-for-byte với `tests/expected/`. Cả 9 file `.s` đều được **assembler thật của RARS** chấp nhận (chế độ `a`, assemble only). Ngoài ra, 5 bài không cần dữ liệu nhập (`example1`, `2`, `5`, `6`, `7`) đã được chạy lại trên RARS 1.6 thật và cho kết quả giống hệt `tools/rvsim.py`.

| Bài test | Đặc tả ngắn | Đầu vào (`tests/in/`) | Kết quả mong đợi (`tests/expected/`) |
| --- | --- | --- | --- |
| `example1` | Chương trình rỗng | Không | Không in gì |
| `example2` | Đệ quy tính giai thừa `1..7` | Không | Dòng trống đầu tiên, sau đó `1`, `2`, `6`, `24`, `120`, `720`, `5040` (mỗi số một dòng) |
| `example3` | Tháp Hà Nội, đọc 4 ký tự bằng `READC` | `example3.txt` | In bảng chuyển động cho `N = 2, 3, 4` |
| `example4` | Mảng một chiều + thủ tục + hàm | `example4.txt` | Đọc `N` và `N` số, in lại từng số rồi in tổng |
| `example5` | Chỉ có khai báo (hằng, kiểu, hàm lồng) | Không | Không in gì |
| `example6` | Phạm vi lồng nhau, hàm lồng trong thủ tục, tham số trị và biến | Không | Không in gì |
| `example7` | Vòng lặp `For` | Không | In `1..7`, mỗi số một dòng |
| `example8` | Mảng ba chiều, đọc 3 kích thước và dữ liệu | `example8.txt` | In tổng (với dữ liệu mẫu cho ra `36`) |
| `example9` | Hàm lồng nhau, tham số biến, truy cập biến toàn cục qua `SL` | `example9.txt` | Với dữ liệu mẫu `5 4` cho ra `15` rồi `15` |

Lệnh chạy kiểm thử:

```bash
python tools/run_tests.py
python tools/run_tests.py --rars <đường-dẫn-rars.jar>
python tools/run_tests.py --regenerate
```

Với `--rars`, mọi file `.s` đều được assembler của RARS kiểm tra ở chế độ assemble only, và 5 bài không cần dữ liệu nhập còn được chạy thật để đối chiếu kết quả với `tools/rvsim.py`.

## Ghi chú thiết kế

- **Quản lý nhãn nhảy (`riscv.c`)**: Chương trình được lưu dưới dạng danh sách dòng đánh chỉ số; mảng `marks` đánh dấu các dòng thực sự là đích của lệnh nhảy hoặc lời gọi, chỉ những dòng đó mới in nhãn `.L<chỉ số>`. Trình biên dịch không cần tự tính địa chỉ mã mà để assembler của RARS tự giải quyết.
- **Immediate vượt quá 12 bit (`emitAddImmediate()`)**: Lệnh `addi` chỉ nhận immediate 12 bit có dấu (`-2048..2047`). Với các độ lệch lớn (như khung của mảng 1000 phần tử), hàm `emitAddImmediate()` tự động phát `li t6, <hằng>` rồi `add`.
- **Tính địa chỉ phần tử mảng**: Chỉ số mảng được nhân với `sizeOfType(phần tử) * 4` (tính theo byte), không phải `sizeOfType` (tính theo từ).

## Hạn chế đã biết

- RARS 1.6 ở chế độ dòng lệnh (`java -jar rars.jar file.s`) đọc `stdin` qua console nội bộ nên `stdin` được pipe hoặc redirect không được `ecall 5` nhìn thấy (báo `"invalid integer input"`). Do đó, các bài cần `stdin` được kiểm thử tự động qua `tools/rvsim.py`.
- `tools/rvsim.py` chỉ chấp nhận đúng tập lệnh con RV32I/M mà backend phát ra (`li`, `la`, `mv`, `addi`, `add`, `sub`, `mul`, `div`, `xor`, `xori`, `slt`, `sltu`, `sltiu`, `lw`, `sw`, `beq`, `bne`, `jal`, `j`, `jr`, `call`, `ret`, `ecall`) và sẽ báo lỗi ngay nếu gặp lệnh lạ.

## Câu hỏi vấn đáp thường gặp

**1. Vì sao ngăn xếp KPL đặt trong vùng `.data` (`kpl_stack`) thay vì dùng thanh ghi `sp` của RISC-V?**
Ngăn xếp của KPL vừa là nơi chứa dữ liệu tính toán, vừa chứa các bản ghi kích hoạt có địa chỉ tăng dần và truy cập theo chỉ số từ (`kpl_stack + i * 4`) bằng `s0` và `s1`. Đặt `kpl_stack` trong `.data` với kích thước cố định `65536` từ giữ nguyên hoàn toàn mô hình đánh địa chỉ của máy ngăn xếp tham chiếu.

**2. Liên kết tĩnh (`SL`) dùng để làm gì và vì sao `base(p + 1) = mem[base(p) + 12]`?**
`SL` trỏ tới đáy khung của phạm vi nơi hàm hoặc thủ tục được khai báo, giúp truy cập biến ở các mức lồng bao ngoài. Trong bản ghi kích hoạt, `SL` nằm ở `b + 3`; mỗi từ dài 4 byte nên độ lệch byte là `3 * 4 = 12`.

**3. Vì sao địa chỉ trở về `RA` phải ghi vào khung trước khi nhảy?**
Khi có lời gọi hàm/thủ tục lồng nhau bên trong, thanh ghi `ra` sẽ bị ghi đè. Ghi nhãn `.LretN` vào `b + 2` trước khi thực hiện `jal x0, .L<đích>` đảm bảo mọi khung đều giữ được đúng điểm quay về của riêng mình.

**4. Vì sao `genEF` đặt `s1 = s0` còn `genEP` đặt `s1 = s0 - 4`?**
Hàm trả về giá trị tại `b + 0` (địa chỉ `s0`), nên `genEF` đặt `s1 = s0` để giá trị trả về trở thành đỉnh ngăn xếp mới cho nơi gọi sử dụng. Thủ tục không có giá trị trả về nên `genEP` đặt `s1 = s0 - 4` để giải phóng toàn bộ khung của thủ tục.

**5. Vì sao các phép so sánh dùng `slt` mà không dùng `beq`?**
Trong máy ngăn xếp KPL, các lệnh `EQ`, `NE`, `LT`, `GT`, `LE`, `GE` phải đẩy giá trị logic `0` hoặc `1` lên đỉnh ngăn xếp chứ không rẽ nhánh trực tiếp. Tổ hợp `xor` + `sltiu`/`sltu` và `slt` (+ `xori 1`) tạo ra đúng kết quả `0`/`1` trên thanh ghi.

**6. Vì sao chỉ số mảng phải nhân thêm `4`?**
`sizeOfType()` trả về kích thước tính theo đơn vị từ, trong khi bộ nhớ RISC-V đánh địa chỉ theo byte (1 từ = 4 byte). Do đó `genArrayElementAddress()` phải nhân chỉ số với `sizeOfType(phần tử) * 4`.

**7. Vì sao cần hàm `emitAddImmediate()`?**
Lệnh `addi` của RISC-V chỉ mã hóa được hằng số 12 bit có dấu (`-2048..2047`). Khi cấp phát khung hoặc tính địa chỉ có độ lệch vượt ngưỡng này, `emitAddImmediate()` chuyển sang nạp hằng vào `t6` bằng `li` rồi cộng bằng `add`.

**8. Vì sao phải viết thêm `tools/rvsim.py` thay vì chạy toàn bộ bằng RARS?**
RARS 1.6 ở chế độ CLI không nhận `stdin` được pipe/redirect cho `ecall 5`, khiến các bài có dữ liệu nhập thất bại khi tự động hóa. `tools/rvsim.py` giải quyết việc chạy tự động các bài có `stdin` và chỉ chấp nhận đúng tập lệnh con mà backend phát ra để tránh che giấu lỗi.

**9. Cơ chế nhãn `.L<chỉ số>` trong `riscv.c` hoạt động như thế nào?**
`riscv.c` lưu từng dòng lệnh theo chỉ số và đánh dấu vào mảng `marks` các dòng có lệnh nhảy hoặc lời gọi trỏ tới. Khi xuất file `.s`, chỉ những dòng được đánh dấu mới in ra nhãn `.L<chỉ số>`, giúp RARS tự tính khoảng cách nhảy mà trình biên dịch không cần tính địa chỉ máy.

**10. Vì sao `parser.c` gần như không phải sửa?**
Toàn bộ ngữ pháp và trình tự sinh mã trừu tượng của KPL được giữ nguyên, backend mới vẫn cài đặt đúng giao diện các hàm `gen*` mà `parser.c` gọi. Chỉ cần đổi kiểu con trỏ lệnh nhảy từ `Instruction*` sang `RvJump*` và sửa `compileIndexes` để nhân chỉ số mảng theo byte.

# `src/riscv.c` — Giải thích từng hàm

> Tài liệu này giải thích tầng phát mã hợp ngữ (**assembly emitter**) trong
> `src/riscv.c` và `src/riscv.h`.
>
> Tài liệu đi kèm: [`CODEGEN.md`](./CODEGEN.md) (tầng dịch ngữ nghĩa KPL sang
> thanh ghi và lệnh RISC-V) và [`DESIGN.md`](./DESIGN.md) (kiến trúc tổng thể).

---

## 1. Ý tưởng cốt lõi

`src/riscv.c` là một bộ đệm dòng hợp ngữ tối giản nằm trong bộ nhớ:

- Mỗi lời gọi `rvEmit()` nối một dòng văn bản vào mảng động `lines[]`.
- Nhãn nhảy và nhãn hàm được cấp phát qua bộ đếm số nguyên tăng dần `nextLabelId` (`rvNewLabel()` → `0, 1, 2, ...`) và đặt tại vị trí bất kỳ bằng `rvPlaceLabel(id)` (sinh dòng `.L<id>:`).
- Khi cần **vá ngược** (backpatch) một dòng đã phát — cụ thể là lệnh cấp phát kích thước frame `addi sp, sp, -F` ở đầu block sau khi biết tổng `tempMax` — `codegen.c` lưu chỉ số dòng qua `rvHere()` và ghi đè lại nội dung dòng đó qua `rvPatchLine(lineIndex, ...)`.
- Nếu một dòng bị vá thành chuỗi rỗng `""` (ví dụ block không có biến cục bộ và không dùng ô tạm), `rvPrint()` tự động bỏ qua dòng đó để không sinh lệnh thừa.

```mermaid
flowchart TD
  A["codegen.c / parser.c"] -->|"rvNewLabel() / rvPlaceLabel()"| L["nhãn .L0, .L1, ..."]
  A -->|"rvEmit() / rvHere()"| B["mảng động lines[]"]
  A -->|"rvPatchLine(idx, ...)"| B
  B -->|"rvPrint(out)"| C[".text / .globl main / main:<br/>(bỏ qua dòng rỗng)"]
  C --> D["file .s (RV32IM)"]
```

So với phiên bản cũ (dùng `marks[]`, `jumpLine`, struct `RvJump` và thay chuỗi giữ chỗ `{L}`), thiết kế mới gọn nhẹ hơn hẳn:
- Không còn mảng `marks[]` và không cần `malloc` từng `RvJump`.
- Có thể cấp phát nhãn entry cho hàm/thủ tục **trước** khi biên dịch các hàm con lồng bên trong, nên lời gọi đệ quy hay gọi lẫn nhau dùng thẳng `.L<id>`.
- Không sinh phân đoạn `.data` / `kpl_stack` giả lập; chỉ xuất phần `.text` thuần cho RISC-V.

---

## 2. Hằng số và cấu trúc dữ liệu

| Thành phần | Định nghĩa | Vai trò |
| :--- | :--- | :--- |
| `MAX_LINES` | `200000` | Giới hạn an toàn tổng số dòng hợp ngữ |
| `LINE_LEN` | `256` | Độ dài tối đa (byte) của một dòng lệnh |
| `struct Line_` | `{ char text[LINE_LEN]; }` | Một dòng hợp ngữ trong buffer |
| `lines` | `static struct Line_ *` | Mảng động chứa toàn bộ chương trình |
| `lineCount` | `static int` | Số dòng đã phát |
| `lineCapacity` | `static int` | Sức chứa hiện tại của mảng `lines` |
| `nextLabelId` | `static int` | Bộ đếm cấp phát nhãn `.L<id>` duy nhất |

---

## 3. Chi tiết từng hàm

### 3.1. `growLines(void)` (`static`)

Nhân đôi sức chứa của mảng `lines` (khởi đầu `1024` dòng) bằng `realloc` mỗi khi `lineCount >= lineCapacity`.

### 3.2. `rvInit(void)` và `rvClean(void)`

- `rvInit()`: đặt `lineCount = 0`, `nextLabelId = 0`, cấp phát mảng `lines` ban đầu nếu chưa có. Được gọi từ `initCodeBuffer()` trước khi biên dịch.
- `rvClean()`: giải phóng `lines` và đặt lại toàn bộ biến trạng thái về `0` / `NULL`. Được gọi từ `cleanCodeBuffer()` sau khi ghi file `.s`.

### 3.3. `rvEmit(const char *fmt, ...)`

Phát một dòng hợp ngữ mới theo định dạng `printf` (`vsnprintf`) vào `lines[lineCount].text` rồi tăng `lineCount`.
- Các lệnh thông thường được `codegen.c` truyền kèm 2 dấu cách thụt lề (`"  addi sp, sp, -16"`).
- Nếu vượt `MAX_LINES`, in thông báo lỗi ra `stderr` và thoát với mã `1`.

### 3.4. `rvNewLabel(void)` và `rvPlaceLabel(int labelId)`

- `rvNewLabel()`: trả về `nextLabelId++`, bảo đảm mọi nhãn trong chương trình là duy nhất.
- `rvPlaceLabel(labelId)`: gọi `rvEmit(".L%d:", labelId)` để đặt nhãn ở cột 0.

Ví dụ dùng trong `IF ... THEN ... ELSE`:
```c
int falseLabel = rvNewLabel();
compileCondition(falseLabel);   // phát: bne t0, zero, .L2
compileStatement();
rvPlaceLabel(falseLabel);       // phát: .L2:
```

### 3.5. `rvHere(void)` và `rvPatchLine(int lineIndex, const char *fmt, ...)`

- `rvHere()`: trả về `lineCount` — chỉ số của dòng sắp được phát tiếp theo.
- `rvPatchLine(lineIndex, fmt, ...)`: ghi đè nội dung của `lines[lineIndex].text` (nếu `0 <= lineIndex < lineCount`).

Ứng dụng chính: trong `genBlockPrologue()`, trình biên dịch chừa sẵn 1 dòng rỗng (hoặc 2 dòng nếu frame lớn > 1536 byte) bằng `rvEmit("")` và ghi nhớ `rvHere()`. Khi kết thúc block và đã biết chính xác số ô tạm `tempMax`, `patchFrameAlloc()` gọi `rvPatchLine()` để điền `  addi sp, sp, -<bytes>` (hoặc `li t6, -<bytes>` + `add sp, sp, t6`), hoặc để nguyên `""` nếu không cần cấp phát thêm.

### 3.6. `rvPrint(FILE *out)`

Xuất toàn bộ chương trình hợp ngữ ra luồng `out` (`stdout` khi dùng cờ `-dump`, hoặc file đích khi gọi `serialize()`):

```asm
.text
.globl main
main:
  <các dòng khác rỗng trong lines[0 .. lineCount-1]>
```

Mọi dòng có `lines[i].text[0] == '\0'` đều bị bỏ qua, giúp file `.s` sạch sẽ, không có dòng trống hay `nop` thừa.

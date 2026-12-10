# `src/codegen.c` — Giải thích từng hàm

> Tài liệu này giải thích **từng hàm** trong `src/codegen.c`: hàm nhận gì, phát
> ra những lệnh RISC-V nào, và nó thay đổi trạng thái "máy ngăn xếp" (stack
> machine) ra sao.
>
> Đây là tài liệu song sinh với [`RISCV.md`](./RISCV.md) — file kia giải thích
> tầng phát mã (`src/riscv.c`), file này giải thích tầng *dịch ngữ nghĩa*
> ngăn xếp sang RISC-V.

---

## 1. Ý tưởng cốt lõi

Backend gốc của bài lab phát lệnh cho một **máy ngăn xếp** với 3 thành phần
trạng thái sống:

| Ký hiệu | Ý nghĩa |
|---|---|
| `s[]` | mảng word, ngăn xếp |
| `b` | chỉ số word của base frame hiện tại (base của activation record) |
| `t` | chỉ số word của phần tử đỉnh ngăn xếp |

Backend này **không** phát minh lại kiến trúc. Nó giữ nguyên 3 thành phần đó,
chỉ đổi cách biểu diễn:

```mermaid
flowchart LR
  subgraph SM["Máy ngăn xếp (mô hình lab)"]
    s["s[] — mảng word"]
    b["b — base frame (chỉ số word)"]
    t["t — đỉnh ngăn xếp (chỉ số word)"]
  end

  subgraph RV["RISC-V thực tế"]
    mem[("vùng .data<br/>nhãn kpl_stack")]
    s0["s0 = b * 4<br/>(địa chỉ BYTE frame base)"]
    s1["s1 = địa chỉ BYTE<br/>của s[t]"]
  end

  s --> mem
  b --> s0
  t --> s1
```

Công thức quy đổi duy nhất:

```
địa chỉ byte của word thứ i  =  kpl_stack + i * 4
```

Mọi phép đổi trong file này đều đi qua `WORD_SIZE` (= 4), chủ yếu qua
`wordOffset()`.

> **Lưu ý về một comment lệch trong `riscv.h`.** Phần đầu `riscv.h` ghi
> *"`s1` holds `(t+1)*4`"*, nhưng code thực tế thì `s1` là **địa chỉ byte của
> `s[t]`**: prologue đặt `s1 = kpl_stack - 4` (tức `t = -1`), và mỗi lần push
> là `s1 += 4` rồi `sw ..., 0(s1)`. Cộng dồn lại, `s1 = kpl_stack + t*4`. Tài
> liệu này theo **code**, không theo comment đó.

### 1.1. Vì sao ngăn xếp nằm trong `.data` chứ không dùng stack phần cứng?

- `parser.c` **không được phép sửa** và chính nó điều khiển thứ tự các thao tác
  ngăn xếp.
- Máy ngăn xếp có **một** ngăn xếp phẳng: frame của hàm và toán hạng của biểu
  thức dùng chung một vùng nhớ.
- Dựng lại đúng layout đó trong `.data` khiến mỗi thao tác của máy ngăn xếp
  thành một phép dịch cơ học, và code sinh ra giữ nguyên hình dạng so với
  backend gốc — rất tiện khi so sánh hai backend lúc test fail.

### 1.2. Layout của một activation record

Bốn word header cố định (macro trong `codegen.h`):

| Offset (word) | Macro | Nội dung |
|---|---|---|
| `+0` | `RETURN_VALUE_OFFSET` | giá trị trả về (chỉ hàm) |
| `+1` | `DYNAMIC_LINK_OFFSET` | frame base của hàm gọi |
| `+2` | `RETURN_ADDRESS_OFFSET` | địa chỉ quay về (label `.LretN`) |
| `+3` | `STATIC_LINK_OFFSET` | frame base của scope khai báo hàm |
| `+4` | — | tham số đầu tiên, rồi tham số khác, rồi biến cục bộ |

```mermaid
flowchart TB
  subgraph Frame["Activation record (đơn vị: word)"]
    w0["b+0 · return value"]
    w1["b+1 · dynamic link"]
    w2["b+2 · return address"]
    w3["b+3 · static link"]
    w4["b+4 · param 0"]
    w5["b+5 · param 1 …"]
    w6["… · local, array …"]
  end
  w0 --- w1 --- w2 --- w3 --- w4 --- w5 --- w6
```

`static link` là thứ làm cho `base(p)` hoạt động: `base(0) = s0`, còn
`base(p+1)` là frame base nằm ở offset `+3` của `base(p)`.

---

## 2. Bản đồ các hàm

```mermaid
flowchart TD
  P["parser.c"] -->|"gọi đúng bộ API như backend cũ"| API

  subgraph API["codegen.c — API cho parser"]
    A1["Truy cập biến / tham số / giá trị trả về"]
    A2["Gọi hàm / thủ tục (kể cả predefined)"]
    A3["Thao tác ngăn xếp: LA, LV, LC, LI, INT, DCT, CV, ST"]
    A4["Số học và so sánh: AD, SB, ML, DV, NEG, EQ, NE, GT, GE, LT, LE"]
    A5["Điều khiển: J, FJ, updateJ, updateFJ, HL"]
    A6["I/O: RI, RC, WRI, WRC, WLN"]
    A7["Quản lý buffer: init, getCurrent, print, clean, serialize"]
  end

  API -->|"rvEmit / rvEmitJump / rvPatch / rvHere"| R["riscv.c (tầng phát mã)"]
  API --> HLP["Helper static: wordOffset, loadTopAddress,<br/>emitAddImmediate, genBaseOfLevel, genBinary,<br/>genCompare, genEquality, genReturn"]
  HLP --> R
```

Nhóm helper `static` chỉ dùng nội bộ file; nhóm API là thứ `parser.c` gọi.

---

## 3. Nhóm helper (`static`)

### 3.1. `wordOffset(int index)`

```c
static int wordOffset(int index) {
  return index * WORD_SIZE;
}
```

Đổi **chỉ số word** → **offset byte**. Đây là điểm nghẽn duy nhất của phép quy
đổi đơn vị: mọi `localOffset`, `frameSize`, offset header đều tính bằng word
theo mô hình lab, nên trước khi dùng làm offset load/store RISC-V phải nhân 4.

```mermaid
flowchart LR
  i["index (word)"] --> M["× WORD_SIZE"] --> o["offset (byte)"]
```

### 3.2. `loadTopAddress(void)`

```c
static void loadTopAddress(void) { /* rỗng */ }
```

Hàm **rỗng có chủ đích**. Ở backend máy ngăn xếp, trước thao tác với đỉnh ngăn
xếp phải "nạp địa chỉ đỉnh" vào một thanh ghi; ở đây địa chỉ đó đã nằm sẵn
trong `s1` (`RV_STACK_TOP`) nên không cần phát lệnh nào.

Giữ lời gọi hàm này trong các hàm khác để **cấu trúc code song song với backend
gốc** — khi so sánh hai backend, ranh giới từng bước vẫn trùng nhau.

### 3.3. `emitAddImmediate(rd, rs, imm)` — cộng immediate 32-bit

```c
static void emitAddImmediate(const char *rd, const char *rs, int imm) {
  if (imm >= -2048 && imm <= 2047) {
    rvEmit("addi %s, %s, %d", rd, rs, imm);
  } else {
    rvEmit("li t6, %d", imm);
    rvEmit("add %s, %s, t6", rd, rs);
  }
}
```

**Vấn đề:** `addi` chỉ nhận immediate có dấu 12-bit (`[-2048, 2047]`). Một frame
chứa mảng lớn có thể sâu hàng nghìn byte, vượt xa giới hạn đó.

```mermaid
flowchart TD
  I["imm"] --> C{"−2048 ≤ imm ≤ 2047 ?"}
  C -->|có| A["addi rd, rs, imm<br/>(1 lệnh)"]
  C -->|không| B["li t6, imm<br/>add rd, rs, t6<br/>(2 lệnh, phá t6)"]
```

**Lưu ý:** nhánh 2 **phá `t6`**. Mọi nơi gọi hàm này trong file đều truyền
`rs` = `t0` hoặc `s1`, không ai giữ giá trị sống trong `t6`, nên an toàn.

---

## 4. Nhóm nesting và truy cập frame

### 4.1. `computeNestedLevel(Scope* scope)`

```c
int computeNestedLevel(Scope* scope) {
  int level = 0;
  Scope* tmp = symtab->currentScope;
  while (tmp != scope) {
    tmp = tmp->outer;
    level ++;
  }
  return level;
}
```

Đếm **số bước nhảy `outer`** từ scope đang biên dịch (`symtab->currentScope`)
ngược lên `scope`. Kết quả chính là chỉ số `p` trong biểu thức `base(p)`.

```mermaid
flowchart RL
  cur["currentScope<br/>(level 0)"] -->|outer| l1["scope cha<br/>(level 1)"] -->|outer| l2["scope ông<br/>(level 2)"] -->|outer| g["program scope<br/>(level 3)"]
```

Ví dụ: đang trong thân `proc` lồng trong `outer` lồng trong chương trình chính,
`computeNestedLevel(scope của chương trình)` → `2`.

> **Không có kiểm tra biên.** Nếu `scope` không nằm trên chuỗi `outer` của
> `currentScope` thì `tmp` thành `NULL` và vòng `while` dereference `NULL`.
> Code hiện tại chỉ gọi với scope lấy từ chính object đang biên dịch, nên
> invariant đó do người gọi giữ.

### 4.2. `genBaseOfLevel(int level)` — nạp `base(level)` vào `t0`

```c
static void genBaseOfLevel(int level) {
  int i;
  rvEmit("addi t0, %s, 0", RV_FRAME_BASE);
  for (i = 0; i < level; i++) {
    rvEmit("lw t0, %d(t0)", wordOffset(STATIC_LINK_OFFSET));
  }
}
```

Đi theo chuỗi static link `level` lần, kết quả để trong `t0`.

```mermaid
flowchart LR
  s0["s0 = base(0)"] -->|"level ≥ 1:<br/>lw t0, 12(t0)"| b1["base(1)"]
  b1 -->|"lw t0, 12(t0)"| b2["base(2)"]
  b2 -->|"…"| bn["base(level)"]
```

Offset dùng là `wordOffset(3)` = **12**. Ví dụ `level = 1` (trích `out.s`):

```asm
addi t0, s0, 0
lw   t0, 12(t0)      # t0 = static link của frame hiện tại
```


---

## 5. Nhóm thao tác ngăn xếp

> Quy ước chung: **push** = `addi s1, s1, 4` rồi `sw <giá trị>, 0(s1)` (ở đây
> `<giá trị>` nghĩa là nội dung cần đẩy).
> **pop** = `addi s1, s1, -4`.
>
> `s1` luôn trỏ tới **địa chỉ byte của `s[t]`**. Trong prologue của `rvPrint`,
> `s1 = kpl_stack - 4`, tương đương `t = -1`, để lần push đầu tiên rơi đúng
> vào `kpl_stack[0]`.

### 5.1. `genLA(level, offset)` — push **địa chỉ** biến cục bộ

```c
void genLA(int level, int offset) {
  genBaseOfLevel(level);
  emitAddImmediate("t0", "t0", wordOffset(offset));
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, WORD_SIZE);
  rvEmit("sw t0, 0(%s)", RV_STACK_TOP);
}
```

```asm
addi t0, s0, 0              # t0 = base(level)
lw   t0, 12(t0)             # ... lặp level lần
addi t0, t0, offset*4       # hoặc li t6 / add nếu offset lớn
addi s1, s1, 4              # t := t + 1
sw   t0, 0(s1)              # s[t] := địa chỉ
```

**Hiệu ứng:** `t := t + 1`, `s[t] := base(level) + offset*4`.

```mermaid
flowchart LR
  before["s1 → s[t]"] -->|"+4 rồi sw"| after["s1 → s[t+1] = địa chỉ"]
```

### 5.2. `genLV(level, offset)` — push **giá trị** biến cục bộ

Giống `genLA` nhưng có thêm **một** lệnh `lw t0, 0(t0)` để lấy nội dung ô nhớ:

```asm
addi t0, s0, 0
...
addi t0, t0, offset*4
lw   t0, 0(t0)              # ← khác genLA: đọc giá trị
addi s1, s1, 4
sw   t0, 0(s1)
```

### 5.3. `genLC(WORD constant)` — push hằng số

```c
void genLC(WORD constant) {
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, WORD_SIZE);
  rvEmit("li t0, %d", constant);
  rvEmit("sw t0, 0(%s)", RV_STACK_TOP);
}
```

```asm
addi s1, s1, 4
li   t0, <constant>
sw   t0, 0(s1)
```

Dùng `li` (pseudo-instruction của RARS) nên nhận được hằng 32-bit bất kỳ.

### 5.4. `genLI(void)` — load indirect: `s[t] := s[s[t]]`

```c
void genLI(void) {
  loadTopAddress();
  rvEmit("lw t0, 0(%s)", RV_STACK_TOP);
  rvEmit("lw t0, 0(t0)");
  rvEmit("sw t0, 0(%s)", RV_STACK_TOP);
}
```

```mermaid
flowchart LR
  a["s[t] = addr"] -->|"lw t0, 0(s1)"| r1["t0 = addr"]
  r1 -->|"lw t0, 0(t0)"| r2["t0 = mem[addr]"]
  r2 -->|"sw t0, 0(s1)"| out["s[t] = mem[addr]"]
```

Dùng ở: đọc phần tử mảng (sau khi đã tính địa chỉ), tham số reference
(`PARAM_REFERENCE`), và nhịp `genCV; genLI` của vòng `for` trong `parser.c`.

### 5.5. `genINT(int delta)` — `t := t + delta`

```c
void genINT(int delta) {
  emitAddImmediate(RV_STACK_TOP, RV_STACK_TOP, wordOffset(delta));
}
```

Chỉ cộng con trỏ, **không** ghi gì. `genINT(RESERVED_WORDS)` (parser gọi trước
khi đẩy tham số) đẩy `s1` lên 16 byte để "để dành" 4 word header.

### 5.6. `genDCT(int delta)` — `t := t - delta`

```c
void genDCT(int delta) {
  emitAddImmediate(RV_STACK_TOP, RV_STACK_TOP, -wordOffset(delta));
}
```

Đối xứng với `genINT`. `parser.c` dùng để cuộn ngăn xếp về sau khi đẩy tham số:
`genDCT(RESERVED_WORDS + paramCount)`.

### 5.7. `genCV(void)` — copy đỉnh ngăn xếp: `s[t+1] := s[t]`

```c
void genCV(void) {
  loadTopAddress();
  rvEmit("lw t0, 0(%s)", RV_STACK_TOP);
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, WORD_SIZE);
  rvEmit("sw t0, 0(%s)", RV_STACK_TOP);
}
```

```asm
lw   t0, 0(s1)
addi s1, s1, 4
sw   t0, 0(s1)
```

Dùng để nhân bản một địa chỉ trước khi gán (`x := x + 1` cần cả địa chỉ để lưu
lẫn giá trị để tính).

### 5.8. `genST(void)` — store: `s[s[t-1]] := s[t]`, `t := t-2`

```c
void genST(void) {
  loadTopAddress();
  rvEmit("addi t1, %s, %d", RV_STACK_TOP, -WORD_SIZE);
  rvEmit("lw t0, 0(%s)", RV_STACK_TOP);   /* value              */
  rvEmit("lw t2, 0(t1)");                 /* destination addr   */
  rvEmit("sw t0, 0(t2)");
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, -2 * WORD_SIZE);
}
```

```mermaid
flowchart TD
  st["s[t] = value<br/>s[t-1] = địa chỉ đích"] --> l1["t1 = s1 - 4"]
  l1 --> l2["t0 = *s1  (value)"]
  l2 --> l3["t2 = *t1  (địa chỉ)"]
  l3 --> l4["*t2 = t0"]
  l4 --> l5["s1 -= 8  (pop cả hai)"]
```

Đây là bước cuối của **mọi** câu lệnh gán: `parser.c` đẩy địa chỉ đích, đẩy
giá trị, rồi gọi `genST`.

---

## 6. Số học

### 6.1. `genBinary(const char *mnemonic)` — khuôn chung

```c
static void genBinary(const char *mnemonic) {
  loadTopAddress();
  rvEmit("addi t1, %s, %d", RV_STACK_TOP, -WORD_SIZE);
  rvEmit("lw t0, 0(%s)", RV_STACK_TOP);   /* right operand s[t]   */
  rvEmit("lw t2, 0(t1)");                 /* left operand  s[t-1] */
  rvEmit("%s t0, t2, t0", mnemonic);
  rvEmit("sw t0, 0(t1)");
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, -WORD_SIZE);
}
```

```mermaid
flowchart LR
  in["s[t-1] = left<br/>s[t] = right"] --> a["t0 = right"]
  a --> b["t2 = left"]
  b --> c["t0 = left &lt;op&gt; right"]
  c --> d["s[t-1] = t0"]
  d --> e["s1 -= 4"]
```

### 6.2. `genAD / genSB / genML / genDV`

```c
void genAD(void) { genBinary("add"); }
void genSB(void) { genBinary("sub"); }
void genML(void) { genBinary("mul"); }
void genDV(void) { genBinary("div"); }
```

`mul` và `div` nằm trong **tập M** của `RV32IM`, khớp việc toolchain đích là
RARS hỗ trợ M extension.

### 6.3. `genNEG(void)` — `s[t] := -s[t]`

```c
void genNEG(void) {
  loadTopAddress();
  rvEmit("lw t0, 0(%s)", RV_STACK_TOP);
  rvEmit("sub t0, x0, t0");          /* 0 - value */
  rvEmit("sw t0, 0(%s)", RV_STACK_TOP);
}
```

Không pop: số hạng đổi dấu tại chỗ, nên `s1` giữ nguyên.

---

## 7. So sánh

### 7.1. `genCompare(int swap, int negate)` — các quan hệ thứ tự

RISC-V chỉ có **set less than**. Mọi quan hệ thứ tự được biểu diễn qua nó:

| Quan hệ | Định nghĩa | `swap` | `negate` |
|---|---|---|---|
| `LT` left < right | `slt(left, right)` | 0 | 0 |
| `GT` left > right | `slt(right, left)` | 1 | 0 |
| `LE` left ≤ right | `!(right < left)` | 1 | 1 |
| `GE` left ≥ right | `!(left < right)` | 0 | 1 |

```c
static void genCompare(int swap, int negate) {
  rvEmit("addi t1, %s, %d", RV_STACK_TOP, -WORD_SIZE);
  rvEmit("lw t0, 0(%s)", RV_STACK_TOP);   /* t0 = right, s[t]   */
  rvEmit("lw t2, 0(t1)");                 /* t2 = left,  s[t-1] */
  if (swap) {
    rvEmit("slt t3, t0, t2");             /* right < left */
  } else {
    rvEmit("slt t3, t2, t0");             /* left  < right */
  }
  if (negate) rvEmit("xori t3, t3, 1");
  rvEmit("sw t3, 0(t1)");
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, -WORD_SIZE);
}
```

```mermaid
flowchart TD
  s["left = s[t-1], right = s[t]"] --> sw{"swap?"}
  sw -->|0| sl["slt t3, left, right"]
  sw -->|1| sr["slt t3, right, left"]
  sl --> n{"negate?"}
  sr --> n
  n -->|1| x["xori t3, t3, 1"]
  n -->|0| k["giữ t3"]
  x --> w["s[t-1] = t3, s1 -= 4"]
  k --> w
```

Kết quả luôn là **0 hoặc 1** trong một word.

### 7.2. `genEquality(int negate)` — `EQ` / `NE` qua `xor`

```c
static void genEquality(int negate) {
  rvEmit("addi t1, %s, %d", RV_STACK_TOP, -WORD_SIZE);
  rvEmit("lw t0, 0(%s)", RV_STACK_TOP);
  rvEmit("lw t2, 0(t1)");
  rvEmit("xor t3, t2, t0");
  if (negate) {
    rvEmit("sltu t3, x0, t3");            /* t3 = (left != right) */
  } else {
    rvEmit("sltiu t3, t3, 1");            /* t3 = (left == right) */
  }
  rvEmit("sw t3, 0(t1)");
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, -WORD_SIZE);
}
```

`left ^ right == 0` ⟺ hai bên bằng nhau. Comment trong code ghi rõ:
`sltiu rd, rs, 1` chính là `seqz`, và `sltu rd, x0, rs` chính là `snez` — cả
hai đều là **lệnh base RV32I thật**, không dựa vào macro của assembler.

### 7.3. Các wrapper

```c
void genEQ(void) { genEquality(0); }
void genNE(void) { genEquality(1); }
void genGT(void) { genCompare(1, 0); }   /* right < left  => left >  right */
void genGE(void) { genCompare(0, 1); }   /* !(left < right) => left >= right */
void genLT(void) { genCompare(0, 0); }   /* left < right                   */
void genLE(void) { genCompare(1, 1); }   /* !(right < left) => left <= right */
```

---

## 8. Nhảy

### 8.1. `genJ(CodeAddress label)` — nhảy không điều kiện

```c
RvJump* genJ(CodeAddress label) {
  RvJump *inst = rvEmitJump("j {L}");
  rvPatch(inst, label);
  return inst;
}
```

`parser.c` dùng hai dạng:

| Dạng | Cách dùng |
|---|---|
| `genJ(DC_VALUE)` + `updateJ` sau | nhảy **tiến**, đích chưa biết (vd. nhảy qua khai báo con) |
| `genJ(beginLoop)` | nhảy **lùi** ở cuối vòng lặp, đích đã biết |

Cả hai phục vụ cùng một hàm: lần `rvPatch` đầu tiên đã vá ngay, `updateJ` sau
đó chỉ vá lại.

### 8.2. `genFJ(CodeAddress label)` — nhảy nếu đỉnh ngăn xếp là false, rồi pop

```c
RvJump* genFJ(CodeAddress label) {
  RvJump *inst;
  loadTopAddress();
  rvEmit("lw t0, 0(%s)", RV_STACK_TOP);
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, -WORD_SIZE);
  inst = rvEmitJump("beq t0, x0, {L}");
  rvPatch(inst, label);
  return inst;
}
```

```mermaid
flowchart TD
  c["điều kiện = s[t]"] --> pop["pop: s1 -= 4"]
  pop --> t{"t0 == 0 ?"}
  t -->|đúng| j["beq t0, x0, .Ltarget<br/>→ nhảy"]
  t -->|sai| n["rơi xuống dòng kế"]
```

Dùng cho `if`, `while`, và vòng `for` — mọi nơi cần "nếu sai thì thoát khối".

### 8.3. `updateJ` và `updateFJ`

```c
void updateJ(RvJump* jmp, CodeAddress label)  { rvPatch(jmp, label); }
void updateFJ(RvJump* jmp, CodeAddress label) { rvPatch(jmp, label); }
```

Hai hàm **giống hệt nhau** về mặt thực thi. Chúng tồn tại chỉ vì API backend
gốc phân biệt "vá nhảy thường" với "vá nhảy điều kiện"; giữ nguyên tên gọi để
`parser.c` không phải sửa. `rvPatch` tự xử lý con trỏ `NULL` nên gọi lại nhiều
lần cũng an toàn.


---

## 9. Gọi hàm và thủ tục

### 9.1. Bối cảnh: ngăn xếp tại thời điểm `genCALL`

`parser.c` gọi theo trình tự cố định:

```mermaid
sequenceDiagram
  participant P as parser.c
  participant CG as codegen.c
  P->>CG: genINT(RESERVED_WORDS)
  Note over CG: s1 += 16 (4 word header)
  P->>CG: compileArguments(...)
  Note over CG: đẩy k tham số, s1 += 4k
  P->>CG: genDCT(RESERVED_WORDS + paramCount)
  Note over CG: s1 -= 4*(4+k)
  P->>CG: genProcedureCall(proc) / genFunctionCall(func)
```

Sau `genDCT`, `s1` trỏ lại đúng **word cuối cùng đã để dành**, và các tham số
nằm ở `t+1 .. t+k`. Frame của callee bắt đầu ngay trên `t`.

### 9.2. `genCALL(int level, CodeAddress label)`

```c
static int callSiteCounter = 0;

void genCALL(int level, CodeAddress label) {
  int site = callSiteCounter++;

  genBaseOfLevel(level);                                  /* t0 = static link */

  rvEmit("addi t1, %s, %d", RV_STACK_TOP, WORD_SIZE);      /* t1 = base callee */

  rvEmit("sw x0, %d(t1)", wordOffset(RETURN_VALUE_OFFSET));
  rvEmit("sw %s, %d(t1)", RV_FRAME_BASE, wordOffset(DYNAMIC_LINK_OFFSET));
  rvEmit("la t2, .Lret%d", site);
  rvEmit("sw t2, %d(t1)", wordOffset(RETURN_ADDRESS_OFFSET));
  rvEmit("sw t0, %d(t1)", wordOffset(STATIC_LINK_OFFSET));

  rvEmit("addi %s, t1, 0", RV_FRAME_BASE);

  rvMarkTarget(label);
  rvEmit("jal x0, .L%d", label);
  rvEmit(".Lret%d:", site);
}
```

```mermaid
flowchart TD
  a["genBaseOfLevel(level)<br/>t0 = base(level)"] --> b["t1 = s1 + 4<br/>= base của callee"]
  b --> c["sw x0, 0(t1)   ← return value"]
  c --> d["sw s0, 4(t1)   ← dynamic link"]
  d --> e["la t2, .LretN ; sw t2, 8(t1)<br/>← return address"]
  e --> f["sw t0, 12(t1)  ← static link"]
  f --> g["s0 = t1<br/>(chuyển frame base)"]
  g --> h["jal x0, .Llabel"]
  h --> i[".LretN: <br/>điểm quay về"]
```

Ba điểm then chốt, đúng như comment dài trong code:

1. **Static link được tính trong frame của CALLER**, trước khi `s0` bị thay đổi.
   Nếu đổi `s0` trước rồi mới đi theo chuỗi link thì đã đi sai chuỗi.
2. **Return address là label biên dịch được** (`.LretN`), nên ghi vào frame
   **trước** khi nhảy. Nếu dùng `ra` và store sau khi gọi thì quá muộn — callee
   đã ghi đè `ra`.
3. **`s1` không đổi.** Callee tự mở block bằng `genINT(frameSize)`, và
   `frameSize` đã tính cả 4 word header + tham số + cục bộ, nên `INT` đặt `s1`
   đúng vào word cuối của frame. Không ai khác phải sửa `t`.

`callSiteCounter` là biến static toàn cục trong file, đảm bảo mỗi site có label
`.LretN` riêng. Đánh số tăng dần nên hai lời gọi ở hai chỗ khác nhau không bao
giờ trùng nhãn.

### 9.3. `genReturn(void)` — khôi phục frame caller và nhảy về

```c
static void genReturn(void) {
  rvEmit("lw t0, %d(%s)", wordOffset(DYNAMIC_LINK_OFFSET), RV_FRAME_BASE);
  rvEmit("lw t1, %d(%s)", wordOffset(RETURN_ADDRESS_OFFSET), RV_FRAME_BASE);
  rvEmit("addi %s, t0, 0", RV_FRAME_BASE);
  rvEmit("jr t1");
}
```

```mermaid
flowchart LR
  a["lw t0, 4(s0)<br/>caller frame base"] --> b["lw t1, 8(s0)<br/>return address"]
  b --> c["s0 = t0"]
  c --> d["jr t1"]
```

Cả hai giá trị đều được đọc **trước** khi `s0` đổi, vì sau khi đổi thì offset
`4(s0)` đã trỏ sang frame khác.

### 9.4. `genEP(void)` — thoát thủ tục

```c
void genEP(void) {
  rvEmit("addi %s, %s, -%d", RV_STACK_TOP, RV_FRAME_BASE, WORD_SIZE);
  genReturn();
}
```

Đỉnh ngăn xếp của caller nằm ngay **dưới** frame base của callee một word, nên
`t_caller = b_callee - 1`. Kết quả của thủ tục bị bỏ.

### 9.5. `genEF(void)` — thoát hàm

```c
void genEF(void) {
  rvEmit("addi %s, %s, 0", RV_STACK_TOP, RV_FRAME_BASE);
  genReturn();
}
```

Giá trị trả về đã nằm sẵn ở offset `+0` của frame callee — đúng word mà caller
chờ đợi ở đỉnh ngăn xếp của nó. Vì thế chỉ cần `s1 = s0`, không cần copy gì.

```mermaid
flowchart TD
  subgraph EP["genEP (thủ tục)"]
    e1["s1 = s0 - 4<br/>(bỏ giá trị trả về)"]
  end
  subgraph EF["genEF (hàm)"]
    e2["s1 = s0<br/>(giữ lại word return value)"]
  end
  e1 --> r["genReturn: s0 = caller base; jr ra"]
  e2 --> r
```

### 9.6. `genProcedureCall(Object* proc)`

```c
void genProcedureCall(Object* proc) {
  int level = computeNestedLevel(proc->procAttrs->scope->outer);
  genCALL(level, proc->procAttrs->codeAddress);
}
```

Level dùng `scope->outer` — tức **scope nơi thủ tục được khai báo**, không phải
scope thân của nó. Đó chính là định nghĩa của static link.

### 9.7. `genFunctionCall(Object* func)`

```c
void genFunctionCall(Object* func) {
  int level = computeNestedLevel(func->funcAttrs->scope->outer);
  genCALL(level, func->funcAttrs->codeAddress);
}
```

Giống `genProcedureCall` nhưng lấy `codeAddress` từ `funcAttrs`.

### 9.8. `genPredefinedProcedureCall` / `genPredefinedFunctionCall`

```c
void genPredefinedProcedureCall(Object* proc) {
  if (proc == writeiProcedure)      genWRI();
  else if (proc == writecProcedure) genWRC();
  else if (proc == writelnProcedure) genWLN();
}

void genPredefinedFunctionCall(Object* func) {
  if (func == readiFunction) genRI();
  else if (func == readcFunction) genRC();
}
```

So sánh **con trỏ object** với các singleton mà `symtab` đã tạo cho thủ tục/hàm
dựng sẵn. Không có `else` cuối: nếu object lạ rơi vào đây thì im lặng không
phát gì — nhưng `parser.c` đã lọc qua `isPredefinedProcedure` /
`isPredefinedFunction` trước đó nên nhánh này không xảy ra.

---

## 10. Vào/ra (syscall RARS)

Bảng mã ecall định nghĩa ở đầu file:

| Macro | Số hiệu | Ý nghĩa |
|---|---|---|
| `ECALL_PRINT_INT` | 1 | in số nguyên (`a0`) |
| `ECALL_PRINT_CHAR` | 11 | in ký tự (`a0`) |
| `ECALL_READ_INT` | 5 | đọc số nguyên → `a0` |
| `ECALL_READ_CHAR` | 12 | đọc ký tự → `a0` |
| `ECALL_EXIT` | 10 | kết thúc chương trình |

### 10.1. `genRI(void)` — đọc số nguyên và push

```c
void genRI(void) {
  rvEmit("li a7, %d", ECALL_READ_INT);
  rvEmit("ecall");
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, WORD_SIZE);
  rvEmit("sw a0, 0(%s)", RV_STACK_TOP);
}
```

Comment trong code nhấn mạnh: parser coi `READI` là một **biểu thức** cần đúng
**một** word trên ngăn xếp. Vì vậy `t` phải **tăng** một word và giá trị đọc
được đặt vào đó. Nếu đọc "qua địa chỉ trên ngăn xếp" thì sẽ ăn mất toán hạng
của caller.

### 10.2. `genRC(void)` — đọc ký tự và push

```c
void genRC(void) {
  rvEmit("li a7, %d", ECALL_READ_CHAR);
  rvEmit("ecall");
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, WORD_SIZE);
  rvEmit("sw a0, 0(%s)", RV_STACK_TOP);
}
```

Cùng hình dạng với `genRI`, chỉ khác số hiệu ecall.

### 10.3. `genWRI(void)` — in số nguyên ở đỉnh ngăn xếp

```c
void genWRI(void) {
  loadTopAddress();
  rvEmit("lw a0, 0(%s)", RV_STACK_TOP);
  rvEmit("li a7, %d", ECALL_PRINT_INT);
  rvEmit("ecall");
  rvEmit("addi %s, %s, %d", RV_STACK_TOP, RV_STACK_TOP, -WORD_SIZE);
}
```

Đọc giá trị vào `a0`, ecall, rồi pop.

### 10.4. `genWRC(void)` — in ký tự ở đỉnh ngăn xếp

Giống `genWRI` với `ECALL_PRINT_CHAR`.

### 10.5. `genWLN(void)` — in ký tự xuống dòng

```c
void genWLN(void) {
  rvEmit("li a0, 10");
  rvEmit("li a7, %d", ECALL_PRINT_CHAR);
  rvEmit("ecall");
}
```

`10` = `'\n'`. **Không** đụng tới ngăn xếp, không pop.

### 10.6. `genHL(void)` — dừng chương trình

```c
void genHL(void) {
  rvEmit("li a7, %d", ECALL_EXIT);
  rvEmit("ecall");
}
```

`parser.c` gọi ở cuối chương trình chính.

---

## 11. Truy cập object (lớp tiện ích quanh `genLA` / `genLV`)

Các hàm này chỉ là lớp mỏng dịch thuộc tính của `Object` thành cặp
`(level, offset)` rồi gọi `genLA`/`genLV`:

| Hàm | Gọi tới | Lấy từ |
|---|---|---|
| `genVariableAddress(var)` | `genLA` | `VARIABLE_SCOPE`, `VARIABLE_OFFSET` |
| `genVariableValue(var)` | `genLV` | `VARIABLE_SCOPE`, `VARIABLE_OFFSET` |
| `genParameterAddress(param)` | `genLA` | `PARAMETER_SCOPE`, `PARAMETER_OFFSET` |
| `genParameterValue(param)` | `genLV` | `PARAMETER_SCOPE`, `PARAMETER_OFFSET` |
| `genReturnValueAddress(func)` | `genLA` | `FUNCTION_SCOPE`, offset `0` |

```mermaid
flowchart LR
  o["Object* (var / param / func)"] --> n["computeNestedLevel(scope)"]
  o --> f["offset (word)"]
  n --> g["genLA / genLV"]
  f --> g
  g --> rv["lệnh RISC-V"]
```

### 11.1. `genArrayElementAddress(Type* arrayType)`

```c
void genArrayElementAddress(Type* arrayType) {
  genLC(sizeOfType(arrayType->elementType) * WORD_SIZE);
  genML();
  genAD();
}
```

Đẩy kích thước phần tử tính bằng **byte**, nhân với index, cộng vào base.
Comment trong code nói rõ: máy ngăn xếp nhân với kích thước tính bằng **word**
vì địa chỉ của nó là chỉ số word; backend RISC-V địa chỉ theo **byte**, nên phải
nhân thêm `WORD_SIZE`. Đây là **nơi duy nhất** chứa phép quy đổi đó cho việc
truy cập mảng.

```mermaid
flowchart LR
  i["index trên ngăn xếp"] --> m["× (sizeOfType(elem) × 4)"]
  b["base địa chỉ mảng"] --> a["+"]
  m --> a
  a --> out["địa chỉ byte của phần tử"]
```

Với `int`/`char`, `sizeOfType` trả `1`, nên hệ số là `4` — đúng một word.

### 11.2. `genArrayElementValue(Type* arrayType)`

```c
void genArrayElementValue(Type* arrayType) {
  genArrayElementAddress(arrayType);
  genLI();
}
```

Tính địa chỉ rồi deref ngay bằng `genLI` — chuỗi "địa chỉ → giá trị" quen thuộc.


---

## 12. Quản lý buffer và xuất file

Nhóm này là cầu nối giữa `codegen.c` và `riscv.c`. Toàn bộ chúng chỉ gọi sang
tầng phát mã, không phát lệnh nào:

### 12.1. `getCurrentCodeAddress(void)`

```c
CodeAddress getCurrentCodeAddress(void) {
  return rvHere();
}
```

Trả về địa chỉ logic của **dòng kế tiếp sẽ được phát**. `parser.c` dùng làm
đích cho `updateJ` / `updateFJ`. Chính vì thế backend không cần địa chỉ byte
thật: nhảy tới `.Ln` là đủ, assembler của RARS tự tính.

### 12.2. `initCodeBuffer(void)`

```c
void initCodeBuffer(void) { rvInit(); }
```

Reset bộ đếm dòng về 0.

### 12.3. `printCodeBuffer(void)`

```c
void printCodeBuffer(void) { rvPrint(stdout); }
```

In toàn bộ chương trình ra stdout — dùng khi chạy `kplc` không có tham số file
đích.

### 12.4. `cleanCodeBuffer(void)`

```c
void cleanCodeBuffer(void) { rvClean(); }
```

Giải phóng hai mảng động bên `riscv.c`. Gọi khi kết thúc main.

### 12.5. `serialize(char* fileName)`

```c
int serialize(char* fileName) {
  FILE *f;
  f = fopen(fileName, "w");
  if (f == NULL) return IO_ERROR;
  rvPrint(f);
  fclose(f);
  return IO_SUCCESS;
}
```

Mở file, ghi, đóng. Chỉ kiểm tra được lỗi **mở file**; lỗi ghi giữa chừng
(đầy đĩa, …) không được bắt vì `rvPrint` không trả về trạng thái.

### 12.6. `isPredefinedFunction` / `isPredefinedProcedure`

```c
int isPredefinedFunction(Object* func) {
  return ((func == readiFunction) || (func == readcFunction));
}

int isPredefinedProcedure(Object* proc) {
  return ((proc == writeiProcedure) || (proc == writecProcedure) || (proc == writelnProcedure));
}
```

Hai hàm so sánh **con trỏ** với các singleton trong `symtab` (extern khai báo ở
đầu file). `parser.c` dùng chúng để chọn giữa "gọi bằng syscall inline" và "gọi
bằng `genCALL` dựng frame đầy đủ".

---

## 13. Luồng tổng thể của một lời gọi hàm

Ghép tất cả mảnh ở trên thành một hình duy nhất:

```mermaid
sequenceDiagram
  autonumber
  participant P as parser.c
  participant CG as codegen.c
  participant RV as riscv.c
  participant RARS as RARS

  P->>CG: genINT(4) — chừa 4 word header
  CG->>RV: addi s1, s1, 16
  P->>CG: compileArguments(...) — đẩy k tham số
  CG->>RV: push từng tham số
  P->>CG: genDCT(4+k)
  CG->>RV: s1 -= 4*(4+k)
  P->>CG: genFunctionCall(f)
  CG->>CG: computeNestedLevel(f->scope->outer)
  CG->>RV: genBaseOfLevel → t0 = static link
  CG->>RV: t1 = s1 + 4
  CG->>RV: ghi return value / dyn link / ret addr / static link
  CG->>RV: s0 = t1
  CG->>RV: jal x0, .L<code>
  Note over RV: rvPrint về sau đổi {L} thành .Ln
  RV-->>RARS: file .s hoàn chỉnh
```

---

## 14. Bảng tra nhanh: hàm → lệnh RISC-V

| Hàm | Lệnh chính | Ảnh hưởng `s1` |
|---|---|---|
| `genLA` | `addi t0,s0,0 … sw t0,0(s1)` | `+4` |
| `genLV` | như trên `+ lw t0,0(t0)` | `+4` |
| `genLC` | `li t0,k ; sw` | `+4` |
| `genLI` | `lw t0,0(s1); lw t0,0(t0); sw` | `0` |
| `genINT` | `addi s1,s1,4*delta` | `+4*delta` |
| `genDCT` | `addi s1,s1,-4*delta` | `-4*delta` |
| `genCV` | `lw; addi s1,4; sw` | `+4` |
| `genST` | `sw t0,0(t2)` | `-8` |
| `genAD/SB/ML/DV` | `add/sub/mul/div` | `-4` |
| `genNEG` | `sub t0,x0,t0` | `0` |
| `genCompare` | `slt` `[+ xori]` | `-4` |
| `genEquality` | `xor` `+ slt`/`sltiu` | `-4` |
| `genJ` | `j .Ln` | `0` |
| `genFJ` | `beq t0,x0,.Ln` | `-4` |
| `genCALL` | ghi 4 word header, `jal` | `0` (callee tự `INT`) |
| `genEP` | `s1 = s0 - 4`, `jr` | trả về mức caller |
| `genEF` | `s1 = s0`, `jr` | trả về mức caller |
| `genRI/RC` | `ecall` (5 / 12) | `+4` |
| `genWRI/WRC` | `ecall` (1 / 11) | `-4` |
| `genWLN` | `ecall` (11, `a0=10`) | `0` |
| `genHL` | `ecall` (10) | `0` |

---

## 15. Ghi chú thiết kế & cạm bẫy

1. **`loadTopAddress()` rỗng** — đừng "tối ưu" bằng cách xoá các lời gọi tới
   nó, vì chúng đánh dấu ranh giới bước song song với backend gốc.
2. **`emitAddImmediate` phá `t6`** — không được dựa vào `t6` sống qua lời gọi.
3. **`updateJ` và `updateFJ` trùng nhau** — cố ý, để giữ API cũ.
4. **`computeNestedLevel` không kiểm tra biên** — phụ thuộc invariant của
   `parser.c`.
5. **`callSiteCounter` là biến static toàn cục** — không reset giữa các lần
   compile trong cùng process, nhưng mỗi chương trình chỉ compile một lần nên
   không có va chạm nhãn.
6. **Không có register allocator** — mọi giá trị sống trên ngăn xếp; `t0..t3`,
   `t6`, `a0`, `a7` chỉ là thanh ghi nháp và không bao giờ sống qua một dòng
   `ecall` hay một lời gọi hàm. Đây là đánh đổi có chủ đích để backend khớp
   từng bước với mô hình ngăn xếp.

---

## Xem thêm

- [`RISCV.md`](./RISCV.md) — tầng phát mã (`src/riscv.c`): quản lý dòng, nhãn,
  vá nhảy, in ra file `.s`.
- [`DESIGN.md`](./DESIGN.md) — tài liệu thiết kế tổng thể của compiler.


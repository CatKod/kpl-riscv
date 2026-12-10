# `src/riscv.c` — Giải thích từng hàm

> Tài liệu này giải thích **từng hàm** trong `src/riscv.c`: bộ phát mã (assembly
> emitter) của backend RISC-V cho compiler KPL.
>
> Đây là tài liệu song sinh với [`CODEGEN.md`](./CODEGEN.md) — file kia giải
> thích *ngữ nghĩa* của từng thao tác ngăn xếp, file này giải thích *cơ chế hạ
> tầng*: giữ chương trình trong bộ nhớ, đánh nhãn, vá nhảy, in ra `.s`.

---

## 1. Ý tưởng cốt lõi

Toàn bộ chương trình được giữ **trong bộ nhớ** dưới dạng một **mảng các dòng
text**. Mỗi dòng có một **địa chỉ logic** = chỉ số của nó trong mảng. Không có
số học địa chỉ máy nào xảy ra trong compiler.

```mermaid
flowchart LR
  subgraph MEM["Bộ nhớ trong riscv.c"]
    d0["lines[0]<br/>addi ...<br/>jumpLine = −1"]
    d1["lines[1]<br/>beq t0, x0, {L}<br/>jumpLine = 5"]
    d3["lines[5] …"]
  end
  d1 -.->|"target 5"| d3
```

Khi in ra, mỗi dòng `i` **có thể** mang nhãn `` `.L` + i ``. Một nhảy tới địa chỉ logic
`n` được viết là `` `j .Ln` ``, và assembler (RARS) tự phân giải. Nhờ vậy compiler
**không cần** biết địa chỉ byte thật, không cần biết một lệnh dài bao nhiêu
byte, không cần relocation.

```mermaid
flowchart TD
  A["codegen.c phát lệnh<br/>rvEmit / rvEmitJump"] --> B["mảng lines[]<br/>(trong bộ nhớ)"]
  B --> C["rvPatch / rvMarkTarget<br/>ghi jumpLine + marks"]
  C --> D["rvPrint<br/>thay {L} → .Ln, chèn nhãn"]
  D --> E["file .s<br/>(stdout hoặc file)"]
  E --> F["RARS assembler<br/>phân giải nhãn"]
  F --> G["mã máy RV32IM"]
```

### 1.1. Hai mảng song song, và vì sao chúng tách rời

| Mảng | Nội dung | Cấp phát |
|---|---|---|
| `lines[]` | `text` của từng dòng + `jumpLine` (đích nhảy, hoặc `-1`) | theo số dòng đã phát |
| `marks[]` | `1` nếu dòng `i` phải mang nhãn `.L` + i | theo **chỉ số lớn nhất được tham chiếu** |

Comment trong code nói rõ lý do tách: một lời gọi có thể trỏ tới một dòng **chưa
được phát**. Nếu gộp `marks` vào struct `Line_` thì phải `realloc` mảng theo cả
hai hướng. Tách ra thì `marks` chỉ co giãn theo chỉ số đích.

```mermaid
flowchart LR
  subgraph L["lines[] — theo lineCount"]
    l0["0"] --- l1["1"] --- l2["2"]
  end
  subgraph M["marks[] — theo index được trỏ tới"]
    m5["… 5"]
  end
  l1 -->|"jumpLine = 5"| m5
```

---

## 2. Hằng số và kiểu dữ liệu

| Tên | Giá trị | Vai trò |
|---|---|---|
| `MAX_LINES` | `200000` | chặn trên; phát quá thì `exit(1)` |
| `LINE_LEN` | `256` | độ dài tối đa một dòng assembly |

```c
struct Line_ {
  char text[LINE_LEN];
  int  jumpLine;   /* index của dòng cần nhảy tới, -1 nếu không phải lệnh nhảy */
};
```

`RvJump` khai báo trong `riscv.h`:

```c
typedef struct {
  int lineIndex;   /* dòng chứa lệnh nhảy            */
  int target;      /* địa chỉ logic, -1 khi chưa biết */
} RvJump;
```

```mermaid
classDiagram
  class Line_ {
    char text[256]
    int jumpLine
  }
  class RvJump {
    int lineIndex
    int target
  }
  RvJump ..> Line_ : "trỏ vào lines[lineIndex]"
```

### 2.1. Biến trạng thái `static` toàn file

```c
static struct Line_ *lines;
static int lineCount;
static int lineCapacity;

static unsigned char *marks;
static int markCapacity;
```

Đây là **singleton toàn cục**: một process compile đúng một chương trình, nên
không cần truyền context xuyên qua `codegen.c`.

---

## 3. Nhóm quản lý cấp phát

### 3.1. `growMarks(int needed)` — mở rộng mảng `marks`

```c
static void growMarks(int needed) {
  int newCapacity = markCapacity == 0 ? 1024 : markCapacity;
  while (newCapacity <= needed) newCapacity *= 2;
  marks = (unsigned char *) realloc(marks, newCapacity);
  memset(marks + markCapacity, 0, newCapacity - markCapacity);
  markCapacity = newCapacity;
}
```

Chiến lược: **nhân đôi** cho tới khi `newCapacity > needed`, rồi `memset` phần
mới về 0. Nhờ vậy mọi index từ `0` tới `newCapacity-1` đều có giá trị xác định.

```mermaid
flowchart TD
  n["needed"] --> s{"markCapacity == 0 ?"}
  s -->|có| c1["newCapacity = 1024"]
  s -->|không| c2["newCapacity = markCapacity"]
  c1 --> w{"newCapacity ≤ needed ?"}
  c2 --> w
  w -->|có| d["newCapacity ×= 2"]
  d --> w
  w -->|không| r["realloc + memset phần mới"]
```

**Chi tiết tinh tế:** điều kiện là `newCapacity <= needed`, không phải `<`. Vì
`marks[i]` phải truy cập được với `i == needed`, capacity phải **lớn hơn**
`needed` ít nhất 1. Dùng `<=` là đúng.

`memset(marks + markCapacity, 0, newCapacity - markCapacity)` chỉ zero **phần
mới**, giữ nguyên các mark cũ — đúng ý đồ.

### 3.2. `setMark(int index)` — đánh dấu "dòng này cần nhãn"

```c
static void setMark(int index) {
  if (index < 0) return;
  if (index >= markCapacity) growMarks(index);
  marks[index] = 1;
}
```

Ba bước: bỏ qua index âm (đích chưa biết), mở rộng nếu cần, rồi bật bit. Hàm
**idempotent** — gọi nhiều lần cho cùng một index vẫn chỉ ra `1`.

### 3.3. `growLines(void)` — mở rộng mảng `lines`

```c
static void growLines(void) {
  int newCapacity = lineCapacity == 0 ? 1024 : lineCapacity * 2;
  lines = (struct Line_ *) realloc(lines, newCapacity * sizeof(struct Line_));
  lineCapacity = newCapacity;
}
```

Khác `growMarks`: **không** nhận `needed` và **không** `memset`. Chỉ cần "thêm
chỗ cho ít nhất một dòng nữa", vì nơi gọi luôn kiểm tra `lineCount >=
lineCapacity` **trước** khi phát thêm một dòng duy nhất.

> Phần mới của `lines` không được zero, nhưng an toàn: mỗi lần phát dòng, nơi
> phát luôn ghi đầy đủ `text` và `jumpLine` trước khi tăng `lineCount`. Không có
> dòng nào bị đọc khi chưa khởi tạo.

```mermaid
flowchart LR
  a["lineCount ≥ lineCapacity"] --> b["growLines()"]
  b --> c["capacity × 2<br/>(hoặc 1024 lần đầu)"]
  c --> d["ghi text + jumpLine"]
  d --> e["lineCount++"]
```

---

## 4. Nhóm vòng đời buffer

### 4.1. `rvInit(void)`

```c
void rvInit(void) {
  lineCount = 0;
  if (lines == NULL) growLines();
}
```

Reset bộ đếm dòng và cấp phát lần đầu nếu cần. **Không** giải phóng bộ nhớ cũ —
nhờ vậy gọi `rvInit` lần thứ hai sẽ tái sử dụng mảng đã có thay vì `free` rồi
`malloc` lại.

### 4.2. `rvClean(void)`

```c
void rvClean(void) {
  free(lines); lines = NULL; lineCapacity = 0; lineCount = 0;
  free(marks); marks = NULL; markCapacity = 0;
}
```

Giải phóng cả hai mảng và đặt lại **mọi** biến trạng thái — "tắt máy hoàn toàn".
Sau đó `rvInit` sẽ cấp phát lại từ đầu.

```mermaid
stateDiagram-v2
  [*] --> ChuaCapPhat
  ChuaCapPhat --> SanSang: rvInit()
  SanSang --> DangPhat: rvEmit / rvEmitJump
  DangPhat --> DangPhat: rvEmit / rvEmitJump
  DangPhat --> DaIn: rvPrint()
  DaIn --> SanSang: rvInit() (chỉ reset lineCount)
  DangPhat --> ChuaCapPhat: rvClean()
  DaIn --> ChuaCapPhat: rvClean()
```


---

## 5. Phát một dòng thường

### 5.1. `rvEmit(const char *fmt, ...)`

```c
void rvEmit(const char *fmt, ...) {
  va_list args;

  if (lineCount >= MAX_LINES) {
    fprintf(stderr, "riscv: program too large (%d lines)\n", lineCount);
    exit(1);
  }
  if (lineCount >= lineCapacity) growLines();

  va_start(args, fmt);
  vsnprintf(lines[lineCount].text, LINE_LEN, fmt, args);
  va_end(args);

  lines[lineCount].jumpLine = -1;
  lineCount++;
}
```

Đây là **hàm nóng nhất** của cả backend — mọi lệnh RISC-V đều đi qua đây.

```mermaid
flowchart TD
  a["rvEmit(fmt, ...)"] --> b{"lineCount ≥ MAX_LINES ?"}
  b -->|đúng| x["fprintf stderr + exit(1)"]
  b -->|sai| c{"lineCount ≥ lineCapacity ?"}
  c -->|đúng| g["growLines()"]
  c -->|sai| f
  g --> f["vsnprintf → lines[lineCount].text"]
  f --> h["jumpLine = −1"]
  h --> i["lineCount++"]
```

**Ba điểm cần nhớ:**

1. `vsnprintf` có giới hạn `LINE_LEN` — **cắt cụt an toàn** thay vì tràn buffer,
   kể cả khi format dài quá 255 ký tự.
2. `jumpLine = -1` mặc định: dòng không phải lệnh nhảy.
3. Vượt `MAX_LINES` thì `exit(1)` — hàng rào an toàn, không phải xử lý lỗi thân
   thiện.

---

## 6. Phát lệnh nhảy — cơ chế hai pha

Đây là phần **thú vị nhất** của file. Vấn đề: lệnh nhảy cần một đích, nhưng đích
thường **chưa được phát** tại thời điểm phát lệnh nhảy (nhảy tiến qua một khối
lệnh chưa biên dịch).

Giải pháp: **placeholder `{L}` + vá sau**.

```mermaid
sequenceDiagram
  participant CG as codegen.c
  participant RV as riscv.c
  participant OUT as rvPrint

  CG->>RV: rvEmitJump("beq t0, x0, {L}")
  Note over RV: ghi text "beq t0, x0, {L}"<br/>jumpLine = −1<br/>trả RvJump* (lineIndex = 7)
  CG->>CG: … biên dịch khối thân …
  CG->>RV: rvPatch(j, 42)
  Note over RV: lines[7].jumpLine = 42<br/>marks[42] = 1
  CG->>OUT: rvPrint(f)
  Note over OUT: dòng 7 → "beq t0, x0, .L42"<br/>trước dòng 42 in ".L42:"
```

### 6.1. `rvEmitJump(const char *fmt, ...)`

```c
RvJump *rvEmitJump(const char *fmt, ...) {
  va_list args;
  RvJump *inst;
  char body[LINE_LEN];
  char buffer[LINE_LEN];
  const char *placeholder;
  int headLen;

  if (lineCount >= lineCapacity) growLines();

  va_start(args, fmt);
  vsnprintf(body, LINE_LEN, fmt, args);
  va_end(args);

  placeholder = strstr(body, "{L}");
  if (placeholder != NULL) {
    headLen = (int)(placeholder - body);
    snprintf(buffer, LINE_LEN, "%.*s{L}%s", headLen, body, placeholder + 3);
  } else {
    snprintf(buffer, LINE_LEN, "%s {L}", body);
  }

  inst = (RvJump *) malloc(sizeof(RvJump));
  inst->lineIndex = lineCount;
  inst->target = -1;

  snprintf(lines[lineCount].text, LINE_LEN, "%s", buffer);
  lines[lineCount].jumpLine = -1;
  lineCount++;

  return inst;
}
```

**Điều đáng chú ý:** khối `if (placeholder != NULL)` **không thay đổi gì** về
mặt nội dung. Nó dựng lại đúng chuỗi ban đầu (`"%.*s{L}%s"` với `headLen` = vị
trí `{L}`, rồi nối `placeholder + 3` = phần sau `{L}`). Kết quả giống hệt
`body` — chỉ là bước chuẩn hoá phòng thủ, không có tác dụng thực chất.

Nhánh `else` mới có việc: nếu format **không** chứa `{L}`, tự nối thêm `" {L}"`
vào cuối. Nhờ vậy `rvEmitJump("j")` vẫn hợp lệ.

```mermaid
flowchart TD
  a["fmt, ..."] --> b["vsnprintf → body"]
  b --> c{"body chứa '{L}' ?"}
  c -->|có| d["dựng lại buffer y hệt body"]
  c -->|không| e["buffer = body + ' {L}'"]
  d --> f["malloc RvJump<br/>lineIndex = lineCount, target = −1"]
  e --> f
  f --> g["ghi lines[lineCount].text = buffer<br/>jumpLine = −1"]
  g --> h["lineCount++"]
  h --> i["return inst"]
```

**Rò rỉ bộ nhớ có chủ đích:** mỗi `RvJump*` được `malloc` và **không bao giờ
`free`**. Với chương trình compile một lần rồi thoát, đây là đánh đổi hợp lý
(API đơn giản: không cần danh sách jump để dọn).

### 6.2. `rvPatch(RvJump *inst, CodeAddress target)`

```c
void rvPatch(RvJump *inst, CodeAddress target) {
  if (inst == NULL) return;
  inst->target = target;
  if (inst->lineIndex >= 0 && inst->lineIndex < lineCount) {
    lines[inst->lineIndex].jumpLine = target;
    setMark(target);
  }
}
```

Vá đích cho một lệnh nhảy đã phát. Hai việc:

1. Ghi `target` vào **cả** `inst` (bản ghi phía caller) **và**
   `lines[lineIndex].jumpLine` (bản ghi phía emitter). `rvPrint` đọc bản thứ hai.
2. `setMark(target)` để dòng đích sẽ được in nhãn `.L` + `target`.

```mermaid
flowchart TD
  a["rvPatch(inst, target)"] --> b{"inst == NULL ?"}
  b -->|đúng| z["return (an toàn)"]
  b -->|sai| c["inst->target = target"]
  c --> d{"0 ≤ lineIndex < lineCount ?"}
  d -->|đúng| e["lines[i].jumpLine = target<br/>setMark(target)"]
  d -->|sai| f["chỉ cập nhật inst"]
```

**Vì sao kiểm tra `lineIndex < lineCount`?** Tại thời điểm vá, dòng chứa lệnh
nhảy chắc chắn đã được phát (nó phát trước khi vá), nên điều kiện này luôn đúng
— kiểm tra phòng thủ.

**Vì sao `rvPatch` có thể gọi nhiều lần?** Vì `parser.c` gọi `genJ(DC_VALUE)` rồi
sau đó `updateJ(...)`, tức là vá hai lần cho cùng một lệnh. Lần thứ hai ghi đè
`jumpLine` và đánh mark đích mới. Đích cũ vẫn giữ mark — vô hại, chỉ thừa một
nhãn không ai nhảy tới.

### 6.3. `rvMarkTarget(CodeAddress target)`

```c
void rvMarkTarget(CodeAddress target) {
  setMark(target);
}
```

Đánh dấu một địa chỉ là đích đến **mà không có `RvJump` nào**. Dùng cho **lời gọi
hàm**: `genCALL` phát `jal x0, .L` + `label` trực tiếp bằng `rvEmit`, không qua
`rvEmitJump`, nên không có `RvJump*` để `rvPatch`. Vẫn cần nhãn ở dòng đích, và
đây là cách báo cho `rvPrint`.

```mermaid
flowchart LR
  subgraph J1["Đường 1: nhảy nội bộ"]
    j["rvEmitJump('j {L}')"] --> p["rvPatch(j, n)<br/>→ setMark(n)"]
  end
  subgraph J2["Đường 2: gọi hàm"]
    c["rvMarkTarget(n)"] --> m["setMark(n)"]
    c2["rvEmit('jal x0, .Ln')"] --> txt["đích là text cứng"]
  end
  p --> out["rvPrint in '.Ln:' trước dòng n"]
  m --> out
```

### 6.4. `rvHere(void)`

```c
CodeAddress rvHere(void) {
  return lineCount;
}
```

Trả về địa chỉ logic của **dòng kế tiếp**, tức "con trỏ lệnh hiện tại". Đây là
nguồn của mọi `getCurrentCodeAddress()` bên `codegen.c`.

> `rvHere()` trả `lineCount`, không phải `lineCount - 1`: nghĩa là "vị trí mà
> lệnh tiếp theo sẽ được ghi vào". Đó chính là ngữ nghĩa đúng cho
> `updateJ(j, getCurrentCodeAddress())` — nhảy tới **ngay sau** khối vừa biên
> dịch.

### 6.5. `rvEmitLabeled(const char *fmt, ...)`

```c
void rvEmitLabeled(const char *fmt, ...) {
  va_list args;
  char body[LINE_LEN];

  va_start(args, fmt);
  vsnprintf(body, LINE_LEN, fmt, args);
  va_end(args);

  rvEmit("%s", body);
}
```

Comment trong code nói hàm này "phát nhãn của dòng sắp phát, rồi phát dòng".
Nhưng **phần thân chỉ gọi `rvEmit`** — nó **không** in nhãn. Việc in nhãn đã do
`rvPrint` lo, dựa trên mảng `marks`:

```c
if (i < markCapacity && marks[i]) fprintf(out, ".L%d:\n", i);
```

Vì vậy hiện tại `rvEmitLabeled` **tương đương `rvEmit`** (chậm hơn một lần
`vsnprintf` phụ). Nó có mặt trong `riscv.h` như API dự phòng, nhưng `codegen.c`
**không dùng**.


---

## 7. In ra file — `rvPrint(FILE *out)`

```c
void rvPrint(FILE *out) {
  int i;

  fprintf(out, ".data\n");
  fprintf(out, ".align 2\n");
  fprintf(out, "kpl_stack:\n");
  fprintf(out, ".space %d\n", RV_STACK_WORDS * 4);
  fprintf(out, ".text\n");
  fprintf(out, ".globl main\n");
  fprintf(out, "main:\n");
  fprintf(out, "  la %s, kpl_stack\n", RV_FRAME_BASE);
  fprintf(out, "  la %s, kpl_stack\n", RV_STACK_TOP);
  fprintf(out, "  addi %s, %s, -4\n", RV_STACK_TOP, RV_STACK_TOP);

  for (i = 0; i < lineCount; i++) {
    char buffer[LINE_LEN];
    char *placeholder;

    if (i < markCapacity && marks[i]) fprintf(out, ".L%d:\n", i);

    strcpy(buffer, lines[i].text);

    while ((placeholder = strstr(buffer, "{L}")) != NULL) {
      int target = lines[i].jumpLine;
      char label[32];
      char rebuilt[LINE_LEN];
      int headLen = (int)(placeholder - buffer);

      if (target < 0) {
        snprintf(label, sizeof(label), ".Lunknown");
      } else {
        snprintf(label, sizeof(label), ".L%d", target);
      }
      snprintf(rebuilt, LINE_LEN, "%.*s%s%s", headLen, buffer, label, placeholder + 3);
      strcpy(buffer, rebuilt);
    }

    fprintf(out, "%s\n", buffer);
  }
}
```

Đây là hàm duy nhất thực sự **sinh ra văn bản assembly**. Ba giai đoạn:

```mermaid
flowchart TD
  s["rvPrint(out)"] --> p1

  subgraph P1["1 · Prologue cố định"]
    p1[".data / .align 2 / kpl_stack / .space 262144"]
    p1 --> p2[".text / .globl main / main:"]
    p2 --> p3["la s0, kpl_stack<br/>la s1, kpl_stack<br/>addi s1, s1, −4"]
  end

  p3 --> p4

  subgraph P2["2 · Vòng lặp từng dòng"]
    p4{"marks[i] ?"} -->|đúng| p5["in '.Li:'"]
    p4 -->|sai| p6
    p5 --> p6["copy text → buffer"]
    p6 --> p7{"buffer còn '{L}' ?"}
    p7 -->|có| p8["thay bằng '.L&lt;jumpLine&gt;'<br/>hoặc '.Lunknown'"]
    p8 --> p7
    p7 -->|hết| p9["in buffer"]
  end

  p9 --> e["hết dòng → xong"]
```

### 7.1. Prologue: vì sao `s1` bắt đầu ở `kpl_stack - 4`

```asm
.data
.align 2
kpl_stack:
.space 262144        # RV_STACK_WORDS * 4 = 65536 word
.text
.globl main
main:
  la   s0, kpl_stack
  la   s1, kpl_stack
  addi s1, s1, -4
```

- `s0 = kpl_stack` → frame base ở word 0.
- `s1 = kpl_stack - 4` → **một word dưới** vùng nhớ, tương đương `t = -1`.

Nhờ đó lần **push đầu tiên** (`addi s1, s1, 4; sw ...`) rơi đúng vào
`kpl_stack[0]`. Nếu `s1` bắt đầu ở `kpl_stack` thì push đầu tiên ghi vào
`kpl_stack[1]` và bỏ phí word 0.

```mermaid
flowchart LR
  subgraph Mem["kpl_stack (byte offset)"]
    m0["+0 · word 0"]
    m4["+4 · word 1"]
    m8["+8 · word 2"]
  end
  s0["s0 = kpl_stack"] --> m0
  s1["s1 = kpl_stack − 4<br/>(t = −1)"] -.->|"push: +4"| m0
```

`RV_STACK_WORDS = 65536` → `.space 262144` (256 KB), dư sức cho mọi frame sâu
nhất của chương trình test KPL (ghi chú trong `riscv.h`).

### 7.2. Nhãn: chỉ in khi thực sự có người nhảy tới

```c
if (i < markCapacity && marks[i]) fprintf(out, ".L%d:\n", i);
```

Chỉ dòng **có trong `marks`** mới mang nhãn. Lợi ích: file `.s` sạch hơn nhiều,
không có hàng nghìn nhãn thừa.

### 7.3. Thay `{L}`: vòng `while` và `strcpy`

```c
while ((placeholder = strstr(buffer, "{L}")) != NULL) { … }
```

Vòng `while` (không phải `if`) cho phép một dòng chứa **nhiều** `{L}`. Thực tế
mỗi dòng có tối đa một `{L}`, nhưng vòng lặp an toàn hơn.

```mermaid
flowchart LR
  b["buffer"] --> h["%.*s<br/>phần trước {L}"]
  b --> t["placeholder + 3<br/>phần sau {L}"]
  h --> r["rebuilt"]
  t --> r
  l["label = '.L&lt;n&gt;'"] --> r
  r -->|"strcpy"| b2["buffer (lần lặp kế)"]
```

`strcpy(buffer, rebuilt)` **tự copy chồng lên chính nó**, an toàn vì:

- `buffer` và `rebuilt` là **hai mảng khác nhau**.
- `headLen ≤ strlen(buffer) < LINE_LEN`, nên `snprintf` ghi vào `rebuilt` không
  quá `LINE_LEN`.

> **Cạm bẫy tiềm ẩn:** `strcpy` không kiểm tra độ dài. Nếu nhãn `.L` + số dài
> hơn `{L}`, `buffer` có thể **tràn**. Thực tế label chỉ gồm `.L` + vài chữ số,
> nên chênh tối đa 6 ký tự — luôn nằm trong khoảng trống 255 ký tự. Nhưng biên
> đó **không** được code kiểm tra.

### 7.4. `.Lunknown` — "quên vá"

```c
if (target < 0) snprintf(label, sizeof(label), ".Lunknown");
```

Nếu một `RvJump` **chưa được vá** khi in, nó thành `j .Lunknown`. Nhãn này
**không tồn tại** trong file, nên RARS báo lỗi assemble — chính xác là hành vi
mong muốn: lỗi biên dịch rõ ràng thay vì một nhảy tới địa chỉ rác.

```mermaid
flowchart TD
  j["RvJump chưa vá (target = −1)"] --> p["rvPrint"]
  p --> u["'j .Lunknown'"]
  u --> a["RARS: label không tồn tại"]
  a --> e["LỖI BUILD — đúng như mong đợi"]
```

### 7.5. Ví dụ output thực tế (trích `out.s`)

Prologue:

```asm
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
j .L86
```

`.L0` xuất hiện vì dòng 0 là đích của một lời gọi (`rvMarkTarget`) — nhảy tới
thân chương trình chính.

Một site gọi hàm:

```asm
addi t0, s0, 0
lw   t0, 12(t0)
addi t1, s1, 4
sw x0, 0(t1)
sw s0, 4(t1)
la t2, .Lret0
sw t2, 8(t1)
sw t0, 12(t1)
addi s0, t1, 0
jal x0, .L1
.Lret0:
```

`jal x0, .L1` là chỗ `rvMarkTarget(1)` đảm bảo dòng 1 được in nhãn `.L1:`.
`.Lret0` là nhãn do `rvEmit(".Lret%d", site)` phát — nó **không** đi qua `marks`
mà là text cứng, nên luôn được in.

---

## 8. Bảng tra nhanh

| Hàm | Visibility | Vai trò | Phát lệnh? |
|---|---|---|---|
| `growMarks` | static | nhân đôi `marks[]` + zero phần mới | không |
| `setMark` | static | bật `marks[i] = 1` | không |
| `growLines` | static | nhân đôi `lines[]` (không zero) | không |
| `rvInit` | public | reset `lineCount`, cấp phát lần đầu | không |
| `rvClean` | public | `free` cả hai mảng, reset tất cả | không |
| `rvEmit` | public | thêm 1 dòng thường | có (1 dòng) |
| `rvEmitJump` | public | thêm 1 dòng nhảy có placeholder `{L}` | có (1 dòng) |
| `rvPatch` | public | ghi đích + đánh nhãn cho dòng đích | không |
| `rvMarkTarget` | public | đánh nhãn cho đích không qua `RvJump` | không |
| `rvHere` | public | địa chỉ logic của dòng kế tiếp | không |
| `rvEmitLabeled` | public | hiện tương đương `rvEmit` | có (1 dòng) |
| `rvPrint` | public | sinh văn bản `.s` hoàn chỉnh | in ra `FILE*` |

---

## 9. Quan hệ với `codegen.c`

```mermaid
flowchart TD
  subgraph CG["codegen.c"]
    c1["initCodeBuffer()"]
    c2["rvEmit(...)"]
    c3["genJ / genFJ → rvEmitJump"]
    c4["updateJ / updateFJ → rvPatch"]
    c5["genCALL → rvMarkTarget + rvEmit('jal')"]
    c6["getCurrentCodeAddress()"]
    c7["printCodeBuffer() / serialize()"]
    c8["cleanCodeBuffer()"]
  end

  subgraph RV["riscv.c"]
    r1["rvInit"]
    r2["rvEmit"]
    r3["rvEmitJump"]
    r4["rvPatch"]
    r5["rvMarkTarget"]
    r6["rvHere"]
    r7["rvPrint"]
    r8["rvClean"]
  end

  c1 --> r1
  c2 --> r2
  c3 --> r3
  c4 --> r4
  c5 --> r5
  c6 --> r6
  c7 --> r7
  c8 --> r8
```

`codegen.c` **không** biết gì về `Line_`, `marks`, hay `{L}` — nó chỉ nói "phát
lệnh này", "vá đích kia", "hiện tôi ở đâu". Toàn bộ cơ chế nhãn là chi tiết nội
bộ của `riscv.c`.

---

## 10. Cạm bẫy & ghi chú thiết kế

1. **Rò rỉ `RvJump*`** — mỗi lệnh nhảy `malloc` một struct và không bao giờ
   `free`. Chấp nhận được với compile một lần, nhưng là điểm cần sửa nếu
   `riscv.c` được dùng lại trong long-running process (vd. language server).
2. **`strcpy` trong `rvPrint`** — không kiểm tra biên (xem §7.3).
3. **`rvEmitLabeled` là dead API** — thân hàm không khớp comment; comment mô tả
   hành vi đã chuyển sang `rvPrint`.
4. **Nhánh `if (placeholder != NULL)` trong `rvEmitJump` dư thừa** — dựng lại
   đúng chuỗi ban đầu. Giữ nguyên không hại, nhưng người đọc dễ tưởng nó làm gì
   đó.
5. **`MAX_LINES` = 200000 với `LINE_LEN` = 256** — trần lý thuyết ~50 MB text.
   Quá đủ cho chương trình KPL, nhưng là giới hạn cứng, không cấu hình được.
6. **Không có kiểm tra cú pháp assembly** — `riscv.c` chỉ là bộ nối chuỗi. Mọi
   lệnh sai chính tả do `codegen.c` phát ra sẽ chỉ lộ khi chạy RARS.
7. **`marks` không bao giờ được thu nhỏ** — mảng chỉ tăng. Với một lần compile
   thì vô hại; `rvClean` giải phóng toàn bộ nếu cần dùng lại.

---

## Xem thêm

- [`CODEGEN.md`](./CODEGEN.md) — tầng dịch ngữ nghĩa (`src/codegen.c`): từng
  thao tác ngăn xếp ánh xạ thành lệnh RISC-V nào.
- [`DESIGN.md`](./DESIGN.md) — tài liệu thiết kế tổng thể của compiler.


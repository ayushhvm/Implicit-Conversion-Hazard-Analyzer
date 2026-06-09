# 🚀 Implicit Conversion Hazard Analyzer v2.0

A **Clang LibTooling-based** static analysis tool that detects risky implicit type conversions in C/C++ — with context-aware risk scoring, literal value-loss computation, compiler-style source snippets, and JSON output for CI integration.

[![CI](https://github.com/Brahati/Implicit-Conversion-Analyzer/actions/workflows/ci.yml/badge.svg)](https://github.com/Brahati/Implicit-Conversion-Analyzer/actions/workflows/ci.yml)
[![Language](https://img.shields.io/badge/Language-C%2B%2B17-blue)]()
[![Built with](https://img.shields.io/badge/Built%20with-Clang%20LibTooling%2022-orange)]()
[![Platform](https://img.shields.io/badge/Platform-macOS%20%7C%20Linux-green)]()

---

## ✨ What This Tool Does (That the Compiler Doesn't)

```
$ ./build/analyzer bad_code.cpp -- -std=c++17

╔══════════════════════════════════════════════╗
  [HIGH RISK]  double → _Bool  │  loop_condition  │  score 9
  ─────────────────────────────────────────────
  File      : bad_code.cpp:12:14
  12 │    for (; remaining;) {
     │               ^~~~
  Category  : Float → Bool
  Fix       : Explicit comparison: (value != 0.0)
╚══════════════════════════════════════════════╝

╔══════════════════════════════════════════════╗
  [MEDIUM RISK]  int → short  │  variable_initialization  │  score 4
  ─────────────────────────────────────────────
  File      : bad_code.cpp:5:15
  5 │    short b = 40000;
    │              ^~~~
  Category  : Signed → Signed (narrow)
  Value Loss: 40000 → -25536 (overflow/wrap!)
  Fix       : static_cast<short>(value)  — validate range first
╚══════════════════════════════════════════════╝
```

---

## 📊 This Tool vs `-Wconversion` (head-to-head)

| Capability | `clang -Wconversion` | This Analyzer |
|---|:---:|:---:|
| Detects float→int narrowing | ✅ | ✅ |
| Detects signed→unsigned confusion | ✅ `-Wsign-conversion` | ✅ |
| **Risk level (HIGH / MEDIUM)** | ❌ | ✅ |
| **Context-aware severity** (loop is riskier) | ❌ | ✅ |
| **Source snippet with `^` caret** | ✅ (compiler only) | ✅ |
| **Literal value-loss** (`3.7→3, loss 0.7`) | ❌ | ✅ |
| **Fix suggestions per type pair** | ❌ | ✅ |
| **JSON output** for CI / IDE integration | ❌ | ✅ |
| **Per-category summary** (Float→Int: 22) | ❌ | ✅ |
| `size_t` / `ptrdiff_t` / `int8_t`–`int64_t` | Partial | ✅ |
| **Findings count (same test file)** | **77** | **99** (+28%) |

> **On `test_all_types.cpp`:** This tool reports **99 findings** vs `clang -Wconversion -Wsign-conversion`'s 77.  
> The extra 22 come from context-sensitive scoring and additional type combinations.

---

## 🔍 Detection Coverage

### All C/C++ Scalar Types

| Category | Types Detected |
|---|---|
| **Floating-point** | `float`, `double`, `long double` |
| **Signed integers** | `signed char`, `char`, `short`, `int`, `long`, `long long` |
| **Unsigned integers** | `unsigned char`, `unsigned short`, `unsigned int`, `unsigned long`, `unsigned long long` |
| **Fixed-width** | `int8_t`–`int64_t`, `uint8_t`–`uint64_t` |
| **Platform types** | `size_t`, `ptrdiff_t`, `intptr_t`, `uintptr_t`, `ssize_t`, `wchar_t` |
| **Boolean** | `_Bool` |

### All Conversion Categories

| Category | Risk | Example |
|---|---|---|
| Float → Float (narrowing) | MEDIUM | `double d; float f = d;` |
| Float → Signed Int | MEDIUM–HIGH | `double d; int i = d;` |
| Float → Unsigned Int | MEDIUM–HIGH | `float f; unsigned int u = f;` |
| Float → Bool | MEDIUM–HIGH | `if (d) { ... }` |
| Signed → Signed (narrow) | MEDIUM | `long l; int i = l;` |
| Unsigned → Unsigned (narrow) | MEDIUM | `unsigned long ul; unsigned short us = ul;` |
| Signed → Unsigned | MEDIUM | `int n = -5; unsigned u = n;` — wraps! |
| Unsigned → Signed | MEDIUM | `unsigned u = 3000000000; int i = u;` |
| Int/Uint → Bool | MEDIUM–HIGH | `long long n; while (n) { ... }` |

### All Detection Contexts

| Context | Bonus | Why |
|---|:---:|---|
| `loop_condition` | +6 | Bug runs repeatedly every iteration |
| `ternary_condition` | +4 | Silent bool conversion hides bugs |
| `array_subscript` | +3 | Index overflow → buffer overread |
| `if_condition` | +3 | Wrong branch taken silently |
| `switch_condition` | +3 | Wrong case matched |
| `return_value` | +3 | Caller receives corrupt data |
| `function_argument` | +2 | Callee gets wrong value |
| `binary_expression` | +2 | Arithmetic result silently wrong |
| `compound_assignment` | +2 | `+=`, `-=` silently truncates |
| `variable_initialization` | +2 | Wrong initial state |

---

## ⚙️ Setup

### macOS

```bash
# 1. Install LLVM (required — Xcode's clang lacks LibTooling headers)
brew install llvm cmake

# 2. Clone
git clone https://github.com/Brahati/Implicit-Conversion-Analyzer.git
cd Implicit-Conversion-Analyzer

# 3. Build (one command)
chmod +x build.sh && ./build.sh
```

### Linux (Ubuntu/Debian)

```bash
sudo apt install -y clang llvm libclang-dev cmake build-essential
git clone https://github.com/Brahati/Implicit-Conversion-Analyzer.git
cd Implicit-Conversion-Analyzer
chmod +x build.sh && ./build.sh
```

---

## ▶️ Usage

### Basic analysis

```bash
# macOS
./build/analyzer myfile.cpp -- -std=c++17 -isysroot $(xcrun --show-sdk-path)

# Linux
./build/analyzer myfile.cpp -- -std=c++17
```

### Show only HIGH risk findings

```bash
./build/analyzer myfile.cpp --min-risk=HIGH -- -std=c++17
```

### JSON output (for CI / tool integration)

```bash
./build/analyzer myfile.cpp --output-format=json -- -std=c++17
# Pipe to Python for pretty-printing:
./build/analyzer myfile.cpp --output-format=json -- -std=c++17 | python3 -m json.tool
```

> **Note:** We provide full outputs for all test cases as JSON files in the `json_outputs/` directory. You can view these files to see real examples of the analyzer's output in JSON format, or use them to capture screenshots with proper syntax highlighting.

### Run on the included test suites

```bash
# Focused test (original)
./build/analyzer test.cpp -- -std=c++17 -isysroot $(xcrun --show-sdk-path)

# All-types comprehensive test
./build/analyzer test_all_types.cpp -- -std=c++17 -isysroot $(xcrun --show-sdk-path)
```

---

## 📄 Output Format

### Text (default)

```
╔══════════════════════════════════════════════╗
  [HIGH RISK]  double → int  │  loop_condition  │  score 10
  ─────────────────────────────────────────────
  File      : example.cpp:23:17
  23 │    for (int i = 0; i < limit; i++) {
     │                    ^~~~
  Category  : Float → Signed Int
  Value Loss: 4.8 → 4 (fractional loss: +0.8)
  Fix       : static_cast<int>(value) — validate !isnan/!isinf ...
╚══════════════════════════════════════════════╝
```

### JSON (`--output-format=json`)

```json
{
  "tool": "Implicit Conversion Analyzer",
  "version": "2.0",
  "findings": [
    {
      "risk": "HIGH",
      "score": 10,
      "file": "example.cpp",
      "line": 23,
      "col": 17,
      "from": "double",
      "to": "int",
      "category": "Float → Signed Int",
      "context": "loop_condition",
      "snippet": "    for (int i = 0; i < limit; i++) {",
      "value_loss": "4.8 → 4 (fractional loss: +0.8)",
      "fix": "static_cast<int>(value) — validate !isnan/!isinf ..."
    }
  ],
  "summary": {
    "high": 1,
    "medium": 11,
    "total": 12,
    "by_category": {
      "Float to Signed Int": 4,
      "Signed to Signed (narrow)": 3,
      "..."
    }
  }
}
```

### Summary (text mode)

```
══════════════════════════════════════════════════
  ANALYSIS SUMMARY
══════════════════════════════════════════════════
  HIGH risk findings   : 2
  MEDIUM risk findings : 97
  Total reported       : 99
  (LOW findings suppressed; safe widenings ignored)

  CONVERSION CATEGORY BREAKDOWN
  ─────────────────────────────────────────────────
  Float → Float (precision)   : 4
  Float → Signed Int          : 15
  Float → Unsigned Int        : 8
  Float → Bool                : 5
  Signed → Signed (narrow)    : 22
  Unsigned → Unsigned (narrow): 10
  Signed → Unsigned           : 16
  Unsigned → Signed           : 11
  Int/Uint → Bool             : 8
══════════════════════════════════════════════════
```

---

## 🏗️ Architecture

```
main.cpp
├── CLI (llvm::cl) — --output-format, --min-risk
├── Type Classification Engine
│   ├── normalise()       — canonical spelling (e.g. "signed short int" → "short")
│   ├── classify()        — TypeDesc{category, rank}  for ALL C scalar types
│   ├── baseRiskScore()   — systematic risk from (from_cat, from_rank, to_cat, to_rank)
│   └── fixSuggestion()   — specific, actionable fix per category pair
├── getSourceSnippet()    — compiler-style source line + ^ caret from SourceManager
├── analyseLiteralLoss()  — APFloat/APSInt evaluation of compile-time constants
│   ├── Float → Int:      EvaluateAsFloat → show truncated value + fractional loss
│   ├── Float → Float:    APFloat::convert → detect precision loss
│   └── Int → Int:        EvaluateAsInt → compute wrap/overflow target value
├── CastHandler (MatchFinder callback)
│   ├── Type filters       — skip array decay, function ptrs, pointers, enums
│   ├── Context detection  — walk parent chain (25 levels), detect 10 contexts
│   ├── Scoring            — base score + context bonus
│   └── Per-category counters (9 categories)
└── Output
    ├── printText()        — boxed format with snippet, value loss, fix
    ├── printJson()        — machine-readable with full summary block
    └── printSummaryText() — totals + category breakdown table
```

**Key Clang APIs:**
- `ImplicitCastExpr`, `ASTContext::getParents()` — AST traversal
- `QualType::getAsString(PrintingPolicy)` — typedef-preserving type names
- `Expr::EvaluateAsFloat()`, `Expr::EvaluateAsInt()` — constant folding
- `SourceManager::getBufferData()`, `translateLineCol()` — source extraction

---

## ⚠️ Known Limitations

- **Templates**: Each instantiation creates separate AST nodes; may produce duplicate findings for heavily templated code
- **Macros**: Source location points to macro expansion site, not definition
- **`auto` deduction**: Complex auto types may not classify correctly
- **Multi-file projects**: Use a `compile_commands.json` for accurate project-wide analysis
- **`wchar_t` platform variance**: Classified as rank-2 signed int (32-bit most platforms)

---

## 🤝 Contributing

```bash
git checkout -b feature/detect-pointer-narrowing
# Add detection logic following baseRiskScore() / fixSuggestion() pattern
# Add test cases in test_all_types.cpp with expected-risk comments
cmake --build build --parallel
./build/analyzer test_all_types.cpp -- -std=c++17
```

**Ideas for contributions:**
- JSON output → HTML report generator
- `clang-tidy` check wrapper
- VS Code extension for inline highlighting
- `// NOLINT(implicit-conversion)` suppress comment support
- Pointer arithmetic narrowing detection

---

## 📄 License

MIT License – see [LICENSE](LICENSE) for details.

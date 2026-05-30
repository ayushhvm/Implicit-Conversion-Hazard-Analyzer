# 🚀 Implicit Conversion Hazard Analyzer (C/C++)

A **Clang LibTooling-based** static analysis tool that traverses the AST of C/C++ source files and detects risky implicit type conversions — with context-aware risk scoring and actionable fix suggestions.

[![Language](https://img.shields.io/badge/Language-C%2B%2B17-blue)]()
[![Built with](https://img.shields.io/badge/Built%20with-Clang%20LibTooling-orange)]()
[![Platform](https://img.shields.io/badge/Platform-macOS%20%7C%20Linux-green)]()

---

## 📌 What This Project Does

C/C++ silently allows implicit conversions like:

```cpp
double limit = 4.8;
for (int i = 0; i < limit; i++) { ... }  // double→int every iteration!

int x = 3.7;   // Silently loses 0.7
```

These compile with no errors or warnings by default, but they:
- **Lose precision** (e.g. 3.7 becomes 3)
- **Cause logical bugs** (e.g. loop runs wrong number of times)
- **Produce undefined behavior** for out-of-range conversions

This tool:
- 🔍 **Detects** implicit conversions using Clang's AST
- 📍 **Locates** each finding with file, line, and column
- 🧠 **Understands context** — a conversion in a loop is riskier than in a simple assignment
- ⚖️ **Assigns risk levels** — HIGH / MEDIUM / LOW
- 💡 **Suggests fixes** — specific, actionable remediation
- 📊 **Reports a summary** — total HIGH/MEDIUM counts at end of run

---

## ✨ Features

| Feature | Details |
|---|---|
| AST-level analysis | Uses Clang's `MatchFinder` + `ImplicitCastExpr` nodes |
| Context detection | Loop conditions, if-conditions, return statements, function arguments, ternary operators, assignments |
| Conversion types | `double→int`, `float→int`, `double→float`, `double→_Bool`, `long→int`, `int→char`, `signed↔unsigned` |
| Risk scoring | Composite score from type pair + context |
| Fix suggestions | Specific cast or comparison suggestions per conversion |
| Noise filtering | Skips system headers, pure widening conversions, array decay |
| Summary report | Prints HIGH/MEDIUM totals after analysis |

---

## ⚙️ Setup Instructions

### macOS (recommended)

**Step 1: Install Xcode Command Line Tools** (if not already installed)
```bash
xcode-select --install
```

**Step 2: Install Homebrew LLVM**

> **Why?** macOS ships with Apple Clang, but it doesn't include the C++ LibTooling development headers needed to build Clang tools. You must install the full LLVM stack via Homebrew.

```bash
brew install llvm cmake
```

This installs LLVM 22+ to `/opt/homebrew/opt/llvm` (~1.9 GB).

**Step 3: Verify**
```bash
/opt/homebrew/opt/llvm/bin/clang++ --version
# Expected: clang version 22.x.x
```

---

### Linux (Ubuntu / Debian)

**Step 1: Update and install dependencies**
```bash
sudo apt update
sudo apt install -y clang llvm libclang-dev cmake build-essential git
```

**Step 2: Verify**
```bash
clang++ --version
llvm-config --version
```

---

## 📦 Clone the Project

```bash
git clone https://github.com/Brahati/Implicit-Conversion-Analyzer.git
cd Implicit-Conversion-Analyzer
```

---

## 🏗️ Build the Project

### Quick build (recommended)
```bash
chmod +x build.sh
./build.sh
```

The script auto-detects your OS and LLVM installation.

### Manual build

**macOS:**
```bash
mkdir build && cd build
cmake -DCMAKE_PREFIX_PATH="$(brew --prefix llvm)" ..
cmake --build . --parallel
```

**Linux:**
```bash
mkdir build && cd build
cmake ..
cmake --build . --parallel
```

**Expected output:**
```
[100%] Built target analyzer
✅ Build complete!
```

---

## ▶️ Run the Analyzer

> **Important:** Run from the project root directory (not inside `build/`)

**macOS:**
```bash
./build/analyzer test.cpp -- -std=c++17 -isysroot $(xcrun --show-sdk-path)
```

**Linux:**
```bash
./build/analyzer test.cpp -- -std=c++17
```

You can also analyze any other C/C++ file:
```bash
# macOS
./build/analyzer path/to/your/code.cpp -- -std=c++17 -isysroot $(xcrun --show-sdk-path)

# Linux
./build/analyzer path/to/your/code.cpp -- -std=c++17
```

---

## 🧪 Example Input & Output

**Input (`test.cpp`):**
```cpp
double limit = 4.8;
for (; limit;) {                // HIGH RISK: double→_Bool in loop
    limit -= 0.5;
}

double val = 3.2;
if (val) {                      // MEDIUM RISK: double→_Bool in if-condition
    printf("Hello\n");
}

int x = 3.7;                   // MEDIUM RISK: double→int initialization
```

**Output:**
```
╔══════════════════════════════════════════════╗
  [HIGH RISK]
  Location : test.cpp:51:12
  Conversion: double → _Bool
  Context  : loop_condition
  Score    : 9
  Fix      : Use explicit comparison: (double_var != 0.0)
╚══════════════════════════════════════════════╝

╔══════════════════════════════════════════════╗
  [MEDIUM RISK]
  Location : test.cpp:62:9
  Conversion: double → _Bool
  Context  : if_condition
  Score    : 6
  Fix      : Use explicit comparison: (double_var != 0.0)
╚══════════════════════════════════════════════╝

╔══════════════════════════════════════════════╗
  [MEDIUM RISK]
  Location : test.cpp:72:13
  Conversion: double → int
  Context  : variable_initialization
  Score    : 6
  Fix      : Use explicit cast: static_cast<int>(value), or change loop bound to integer type
╚══════════════════════════════════════════════╝

══════════════════════════════════════════════════
  ANALYSIS SUMMARY
══════════════════════════════════════════════════
  HIGH risk findings   : 3
  MEDIUM risk findings : 9
  Total reported       : 12
  (LOW risk findings are suppressed)
══════════════════════════════════════════════════
```

---

## 📐 Architecture

```
main.cpp
├── CLI setup (llvm::cl)
├── CastHandler : MatchFinder::MatchCallback
│   ├── run()
│   │   ├── Filter: skip system headers, widening, array decay
│   │   ├── baseRiskScore() — score from type pair
│   │   ├── Context detection — walk parent chain up to 25 levels
│   │   │   ├── ForStmt / WhileStmt / DoStmt → "loop_condition"  (+6)
│   │   │   ├── IfStmt                       → "if_condition"    (+3)
│   │   │   ├── ReturnStmt                   → "return_value"    (+3)
│   │   │   ├── ConditionalOperator          → "ternary_*"       (+4)
│   │   │   ├── CallExpr                     → "function_argument" (+2)
│   │   │   └── BinaryOperator / DeclStmt    → "assignment_*"    (+2)
│   │   ├── Risk classification: HIGH(≥8) / MEDIUM(≥4) / LOW(<4)
│   │   ├── fixSuggestion() — specific fix per type pair
│   │   └── Output: file:line:col + risk + conversion + fix
│   └── Global counters: gHighCount, gMediumCount
└── main() — ClangTool + MatchFinder setup + summary report
```

**Key Clang APIs used:**
- `clang::tooling::ClangTool` — runs the tool over source files
- `clang::ast_matchers::MatchFinder` — pattern matching on the AST
- `clang::ImplicitCastExpr` — node for any implicit type cast
- `clang::ASTContext::getParents()` — walks up the AST parent chain

---

## ⚠️ Known Limitations

- **Template code**: Instantiation-specific implicit casts may not be fully detected
- **Macros**: Source location may point to macro expansion site
- **`auto` deductions**: Some complex `auto` type deductions may not be attributed correctly
- **Enum conversions**: Filtered out to reduce noise; can be enabled
- **Multi-file projects**: Use a `compile_commands.json` for accurate analysis

---

## 🤝 Contributing

1. Fork the repository
2. Create a feature branch: `git checkout -b feature/detect-pointer-casts`
3. Add your detection logic to `main.cpp` (follow the existing `baseRiskScore()` / `fixSuggestion()` pattern)
4. Add corresponding test cases to `test.cpp` with expected-risk comments
5. Rebuild and verify output
6. Submit a pull request

### Ideas for Contributions
- Detect `void*` casts
- JSON output mode (`--output-format=json`)
- Integration with `clang-tidy` as a custom check
- CI workflow (GitHub Actions)
- VS Code extension for inline highlighting

---

## 📄 License

MIT License – see [LICENSE](LICENSE) for details.

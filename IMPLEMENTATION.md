# IMPLEMENTATION — LLVM/Clang API Details

## 1. Project Structure

```
CDel/
├── main.cpp                    ← All analysis logic (~600 lines)
├── CMakeLists.txt              ← Build system
├── build.sh                   ← One-command build script
├── run.sh                     ← One-command run script
├── testcases/                  ← 7 focused test cases (tc1–tc7)
├── test_all_types.cpp          ← Comprehensive 870-line test (all type combos)
├── DESIGN.md                  ← Approach + alternatives
├── IMPLEMENTATION.md           ← This file
├── EVALUATION.md               ← Metrics + comparison
└── README.md                   ← Usage guide
```

---

## 2. Core Clang APIs

### 2.1 `ImplicitCastExpr` — The Target Node

Every implicit type conversion in Clang's AST is represented as an
`ImplicitCastExpr` node wrapping the original expression. For example:

```cpp
double d = 3.7;
int    i = d;    // AST: ImplicitCastExpr (CastKind=FloatingToIntegral)
                 //        └─ DeclRefExpr 'd' (type: double)
```

We register a `MatchFinder` matcher to catch every such node:

```cpp
// In main():
MatchFinder finder;
CastHandler handler;
finder.addMatcher(implicitCastExpr().bind("cast"), &handler);
tool.run(newFrontendActionFactory(&finder).get());

// In CastHandler::run():
const auto *cast = Result.Nodes.getNodeAs<ImplicitCastExpr>("cast");
```

### 2.2 `QualType::getAsString(PrintingPolicy)` — Type Name Extraction

```cpp
// Get the ASTContext's PrintingPolicy to preserve typedef names
const PrintingPolicy &PP = Result.Context->getPrintingPolicy();

// From-type: the expression being converted
std::string from = cast->getSubExpr()->getType().getAsString(PP);

// To-type: the destination type
std::string to = cast->getType().getAsString(PP);
```

The `PrintingPolicy` is critical. Without it, `size_t` becomes `unsigned long`,
`int32_t` becomes `int`, etc. — losing user-meaningful type names.

### 2.3 `SourceManager::isWrittenInMainFile()` — Header Filtering

```cpp
SourceLocation loc = cast->getExprLoc();

// Skip implicit casts in system headers (stdio.h, stdint.h, etc.)
if (!Result.SourceManager->isWrittenInMainFile(loc)) return;
```

This is essential — without this filter, the tool would report hundreds of
spurious findings from system header conversions.

### 2.4 `ASTContext::getParents()` — Context Detection

The context of a conversion (loop, if, return, etc.) is determined by walking
up the parent chain of the AST node:

```cpp
const Stmt *current = cast;

for (int i = 0; i < 25 && context == "unknown"; i++) {
    auto parents = Result.Context->getParents(*current);
    if (parents.empty()) break;
    const Stmt *ps = parents[0].get<Stmt>();
    if (!ps) break;

    // Skip transparent wrapper nodes
    if (isa<ImplicitCastExpr>(ps) || isa<ExprWithCleanups>(ps) ||
        isa<ParenExpr>(ps) || isa<CStyleCastExpr>(ps)) {
        current = ps; continue;
    }

    // Identify the meaningful parent
    if (isa<ForStmt>(ps) || isa<WhileStmt>(ps) || isa<DoStmt>(ps))
        context = "loop_condition";
    else if (isa<IfStmt>(ps))
        context = "if_condition";
    else if (isa<ReturnStmt>(ps))
        context = "return_value";
    else if (isa<CallExpr>(ps))
        context = "function_argument";
    else if (isa<CompoundAssignOperator>(ps))
        context = "compound_assignment";
    else if (isa<ArraySubscriptExpr>(ps))
        context = "array_subscript";
    // ... etc.
}
```

**Key challenge**: Many AST parents are "transparent" (they just propagate the
value up). We must skip these to find the semantically meaningful parent. The
loop has a 25-iteration safety limit.

We also check for `VarDecl` as a parent (for variable initializations), since
`VarDecl` is not a `Stmt`:

```cpp
if (par[0].get<VarDecl>()) { context = "variable_initialization"; break; }
```

### 2.5 Source Snippet Extraction

Uses `SourceManager` to extract the raw source line and compute a caret:

```cpp
static void getSourceSnippet(SourceManager &SM, SourceLocation loc,
                              std::string &lineOut, std::string &caretOut) {
    loc = SM.getSpellingLoc(loc);
    FileID   fid     = SM.getFileID(loc);
    unsigned lineNum = SM.getSpellingLineNumber(loc);
    unsigned colNum  = SM.getSpellingColumnNumber(loc);

    bool invalid = false;
    llvm::StringRef buf = SM.getBufferData(fid, &invalid);

    // Find start of the line in the raw buffer
    SourceLocation lineStartLoc = SM.translateLineCol(fid, lineNum, 1);
    unsigned startOff = SM.getFileOffset(lineStartLoc);

    // Scan to end of line
    unsigned endOff = startOff;
    while (endOff < buf.size() &&
           buf[endOff] != '\n' && buf[endOff] != '\r')
        ++endOff;

    lineOut  = buf.substr(startOff, endOff - startOff).str();
    caretOut = std::string(colNum - 1, ' ') + "^~~~";
}
```

**APIs used**:
- `SM.getSpellingLoc(loc)` — resolves macro expansions to actual source
- `SM.getBufferData(fid)` — raw buffer access to the source file
- `SM.translateLineCol(fid, line, col)` — convert line/col to `SourceLocation`
- `SM.getFileOffset()` — convert `SourceLocation` to byte offset in buffer
- `SM.getSpellingLineNumber()` / `getSpellingColumnNumber()` — line/col numbers

### 2.6 `Expr::EvaluateAsFloat()` — Float Constant Folding

When the source expression is a floating-point constant, Clang can evaluate it:

```cpp
llvm::APFloat floatVal(0.0);  // IEEEdouble initial
if (sub->EvaluateAsFloat(floatVal, ctx)) {
    // Convert to double for display
    bool lostInfo;
    floatVal.convert(llvm::APFloat::IEEEdouble(),
                     llvm::APFloat::rmNearestTiesToEven, &lostInfo);
    double d = floatVal.convertToDouble();

    long long ival = (long long)d;      // C truncation
    double loss = d - (double)ival;
    if (std::fabs(loss) > 1e-15) {
        // "3.7 → 3 (fractional loss: +0.7)"
    }
}
```

**`APFloat` operations used**:
- `APFloat::convert()` — convert between IEEEsingle / IEEEdouble / x87DoubleExtended
- `APFloat::convertToDouble()` — extract as native C `double`
- `APFloat::rmNearestTiesToEven` — IEEE round-to-nearest rounding mode

### 2.7 `Expr::EvaluateAsInt()` — Integer Constant Folding

```cpp
Expr::EvalResult evalRes;
if (sub->EvaluateAsInt(evalRes, ctx)) {
    llvm::APSInt val = evalRes.Val.getInt();

    // For a short target (16-bit signed):
    int64_t orig = val.getSExtValue();       // sign-extended 64-bit value
    int64_t tval = (int64_t)(int16_t)orig;  // truncate to 16 bits

    if (orig != tval) {
        // "40000 → -25536 (overflow/wrap!)"
    }

    // For negative→unsigned:
    if (val.isSigned() && val.isNegative()) {
        uint64_t wrapped = (uint64_t)(int64_t)orig;
        // "-5 → 4294967291 (negative→unsigned wrap!)"
    }
}
```

**`APSInt` operations used**:
- `val.getSExtValue()` — extract as sign-extended `int64_t`
- `val.getZExtValue()` — extract as zero-extended `uint64_t`
- `val.isSigned()` / `val.isNegative()` — sign checks

---

## 3. Type Classification Engine

### TypeCat Enum

```cpp
enum class TypeCat {
    Bool,         // _Bool
    UnsignedInt,  // unsigned char … ull, size_t, uint8_t …
    SignedInt,     // signed char … long long, ptrdiff_t, int8_t …
    Float,        // float, double, long double
    Other         // pointer, enum, struct — filtered out
};
```

### TypeDesc Struct

```cpp
struct TypeDesc {
    TypeCat cat;
    int     rank;  // 1=narrowest, 5=widest within category
};
```

### normalise() Function

Clang produces many equivalent spellings for the same type:
- `"signed short int"`, `"short int"`, `"signed short"` → `"short"`
- `"long int"`, `"signed long"` → `"long"`
- `"unsigned long long int"` → `"unsigned long long"`

`normalise()` maps all spellings to a canonical form.

### classify() Function — All Types Covered

```cpp
// Bool
if (t == "_Bool")                 return { TypeCat::Bool,        0 };

// Float (rank 1–3)
if (t == "float")                 return { TypeCat::Float,       1 };
if (t == "double")                return { TypeCat::Float,       2 };
if (t == "long double")           return { TypeCat::Float,       3 };

// Unsigned (rank 1–5)
if (t == "unsigned char"  || t == "uint8_t")   return { TypeCat::UnsignedInt, 1 };
if (t == "unsigned short" || t == "uint16_t")  return { TypeCat::UnsignedInt, 2 };
if (t == "unsigned int"   || t == "uint32_t")  return { TypeCat::UnsignedInt, 3 };
if (t == "unsigned long"  || t == "size_t" ||
    t == "uint64_t" || t == "uintptr_t")       return { TypeCat::UnsignedInt, 4 };
if (t == "unsigned long long")                 return { TypeCat::UnsignedInt, 5 };

// Signed (rank 1–5)
if (t == "signed char" || t == "int8_t")       return { TypeCat::SignedInt,   1 };
if (t == "short"       || t == "int16_t" ||
    t == "wchar_t")                            return { TypeCat::SignedInt,   2 };
if (t == "int"         || t == "int32_t")      return { TypeCat::SignedInt,   3 };
if (t == "long"        || t == "int64_t" ||
    t == "ptrdiff_t"   || t == "ssize_t" ||
    t == "intptr_t")                           return { TypeCat::SignedInt,   4 };
if (t == "long long")                          return { TypeCat::SignedInt,   5 };
```

---

## 4. baseRiskScore() Algorithm

```cpp
static int baseRiskScore(const TypeDesc &F, const TypeDesc &T) {
    using C = TypeCat;

    // Float → Bool (implicit truthiness with FP): always risky
    if (F.cat == C::Float && T.cat == C::Bool) return 3;

    // Float → Float: risky only if narrowing
    if (F.cat == C::Float && T.cat == C::Float)
        return (F.rank <= T.rank) ? -1   // widening → suppress
             : (F.rank - T.rank >= 2) ? 3 : 2;

    // Float → Integer: always risky (truncation, NaN/Inf undefined)
    if (F.cat == C::Float && (T.cat == C::SignedInt || T.cat == C::UnsignedInt))
        return (F.rank == 3) ? 5 : 4;   // long double → int is extra risky

    // Int → Bool: implicit truthiness
    if ((F.cat == C::SignedInt || F.cat == C::UnsignedInt) && T.cat == C::Bool)
        return 2;

    // Signed → Signed: risky only if narrowing
    if (F.cat == C::SignedInt && T.cat == C::SignedInt)
        return (F.rank <= T.rank) ? -1
             : (F.rank - T.rank >= 2) ? 3 : 2;

    // Unsigned → Unsigned: risky only if narrowing
    if (F.cat == C::UnsignedInt && T.cat == C::UnsignedInt)
        return (F.rank <= T.rank) ? -1
             : (F.rank - T.rank >= 2) ? 3 : 2;

    // Signed → Unsigned: always risky (sign wrap even if wider dest)
    if (F.cat == C::SignedInt && T.cat == C::UnsignedInt)
        return (T.rank >= F.rank) ? 2 : 3;

    // Unsigned → Signed: always risky (may exceed signed max)
    if (F.cat == C::UnsignedInt && T.cat == C::SignedInt)
        return (F.rank <= T.rank) ? 2 : 3;

    return -1;  // suppress
}
```

**Return -1 = suppress** means the conversion is considered safe (widening).
This is the key to achieving zero false positives on safe widenings.

---

## 5. Output Pipeline

```
CastHandler::run()
    │
    ├─ Type classification (classify, normalise)
    ├─ baseRiskScore() + contextBonus → total score
    ├─ getSourceSnippet() → line + caret
    ├─ analyseLiteralLoss() → value_loss string (may be "")
    ├─ fixSuggestion() → human fix string
    │
    └─► push_back(Finding{...}) → gFindings vector
                                       │
                        ┌──────────────┴──────────────┐
                   printText()                    printJson()
                  (boxed format)              (machine-readable)
                  printSummaryText()          (with summary block)
```

---

## 6. Build System

### CMakeLists.txt Key Components

```cmake
cmake_minimum_required(VERSION 3.16)
project(ImplicitConversionAnalyzer CXX C)

find_package(LLVM REQUIRED CONFIG)
find_package(Clang REQUIRED CONFIG)

include_directories(
    ${LLVM_INCLUDE_DIRS}
    ${CLANG_INCLUDE_DIRS}
)

add_executable(analyzer main.cpp)

target_link_libraries(analyzer
    clangTooling
    clangASTMatchers
    clangFrontend
    clangSerialization
    clangDriver
    clangParse
    clangSema
    clangEdit
    clangAnalysis
    clangAST
    clangLex
    clangBasic
    LLVMSupport
    LLVMOption
)
```

### macOS-Specific Build Note

Apple's bundled Clang (`/usr/bin/clang++`) does **not** include LibTooling
headers. The Homebrew LLVM package must be used:

```bash
CC=/opt/homebrew/opt/llvm/bin/clang \
CXX=/opt/homebrew/opt/llvm/bin/clang++ \
cmake -B build -DCMAKE_PREFIX_PATH=/opt/homebrew/opt/llvm ..
```

Additionally, at **run time**, the macOS SDK path must be passed explicitly so
the analyzer can resolve system headers (`<stdio.h>`, `<stdint.h>`) in the
analyzed file:

```bash
./build/analyzer file.cpp -- -std=c++17 -isysroot $(xcrun --show-sdk-path)
```

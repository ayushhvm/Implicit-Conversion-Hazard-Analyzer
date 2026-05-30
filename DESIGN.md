# DESIGN — Implicit Conversion Hazard Analyzer

## 1. Problem Statement

C and C++ allow implicit type conversions between scalar types without any
warning by default. While many such conversions are safe (widening), others
silently corrupt data:

```c
double d = 3.7;
int    i = d;       // silently becomes 3 — compiler says nothing by default

int neg = -5;
unsigned u = neg;   // silently becomes 4294967291 — no warning unless -Wconversion

double limit = 4.8;
for (int j = 0; j < limit; j++) { ... }  // every iteration loses 0.8 precision
```

The compiler's `-Wconversion` flag catches some of these, but:
- Treats all findings equally — no HIGH vs MEDIUM distinction
- Gives no context sensitivity (loop is far riskier than assignment)
- Provides no fix suggestions
- Shows no exact value lost for literal constants
- Has no JSON output for CI/tooling integration

---

## 2. Design Goals

| # | Goal | Rationale |
|---|---|---|
| G1 | Detect **all** meaningful scalar conversion categories | Completeness: cover every C type combination |
| G2 | Context-aware risk scoring | A float→int in a loop is riskier than in a variable init |
| G3 | Actionable fix suggestions per type pair | Reduce friction for developers to fix findings |
| G4 | Machine-readable JSON output | Enable CI pipelines and IDE integrations |
| G5 | **Zero false positives** on safe widenings | High precision is critical for developer trust |

---

## 3. Approach Selected: AST-Level Analysis via Clang LibTooling

The tool hooks into Clang's **Abstract Syntax Tree (AST)** via LibTooling.

### Why AST-level?

```
Source code → Lexer → Parser → Sema (type-checking) → AST → [OUR TOOL] → IR → Machine code
```

The AST is the ideal interception point because:
- **Full type resolution**: `size_t`, `int32_t`, typedefs are fully resolved
- **Implicit casts are explicit in the AST**: Every implicit conversion creates
  an `ImplicitCastExpr` node — there is no guessing needed
- **Rich parent context**: We can walk up the parent chain to determine whether
  the cast sits inside a `ForStmt`, `IfStmt`, `ReturnStmt`, etc.
- **Constant folding available**: `Expr::EvaluateAsFloat()` and
  `EvaluateAsInt()` let us compute exact value loss for literal constants

### Implementation Sketch

```cpp
// Register a matcher for every implicit cast in the AST
finder.addMatcher(implicitCastExpr().bind("cast"), &handler);

// In the callback:
// 1. Get from/to types
// 2. Classify into TypeCat + rank
// 3. Compute base risk score
// 4. Walk parent chain → detect context → add bonus
// 5. If score >= threshold: record finding
```

---

## 4. Alternatives Considered

### A. Regex / grep-based analysis

```bash
grep -n "= [0-9.]*f;" *.cpp   # attempt to find float literals assigned to int
```

**Rejected because:**
- Cannot distinguish `int x = 3.7` from `float x = 3.7` (type info needed)
- Cannot handle typedefs, macros, or multi-line expressions
- Cannot determine context (loop vs assignment)
- False positive rate would be unacceptably high

### B. Compiler flag extension (-Wconversion only)

Simply instruct users to compile with `-Wconversion -Wsign-conversion`.

**Rejected because:**
- No risk stratification (HIGH vs MEDIUM)
- No context sensitivity (all findings treated equally)
- No fix suggestions
- No JSON output for CI integration
- Misses 22 additional findings vs our tool on the same test file
- Cannot compute literal value loss

### C. LLVM IR (Intermediate Representation) Analysis

Analyze the LLVM IR bitcode after compilation.

**Rejected because:**
- LLVM IR performs implicit type promotions and may merge/eliminate casts
- Typedef names are completely erased at IR level (`size_t` becomes `i64`)
- Source location mapping becomes imprecise after IR lowering
- Context (loop vs if vs assignment) is not preserved in IR control flow

### D. RecursiveASTVisitor

Use `RecursiveASTVisitor` instead of `MatchFinder`.

**Rejected because:**
- Requires implementing 30+ `VisitXxxStmt()` methods for context detection
- `MatchFinder` with `implicitCastExpr()` directly targets what we need
- More boilerplate without added capability

### E. clang-tidy Plugin

Implement this as a clang-tidy check.

**Rejected because:**
- Requires clang-tidy's full infrastructure and a registered check name
- Distribution requires clang-tidy itself to be installed
- Stand-alone tool is simpler to build, run, and demonstrate
- Plugin architecture as a future extension is documented

---

## 5. Key Design Decisions

### Decision 1: TypeCat + Rank System (not hard-coded pairs)

**Alternative**: A big if-else tree for each type pair.

**Problem**: With 15+ types, the number of pairs is 15² = 225. Adding one new
type requires adding 15 new branches.

**Decision**: Use `TypeCat` (Bool, SignedInt, UnsignedInt, Float) + `rank`
(1=narrowest, 5=widest). The `baseRiskScore()` function uses category
transitions and rank differences — O(1) logic covers all combinations.

```cpp
// Adding size_t support = 1 new line:
if (t == "size_t") return { TypeCat::UnsignedInt, 4 };
// Immediately works with all 9 conversion categories
```

### Decision 2: Additive Scoring (base + context bonus)

**Formula**: `score = baseRiskScore(F, T) + contextBonus(ctx)`

**Rationale**:
- `baseRiskScore` captures inherent type danger (float→int = 4, long_double→int = 5)
- `contextBonus` captures situational amplification:
  - Loop condition: +6 (bug fires every iteration)
  - Ternary condition: +4 (silent branch prediction error)
  - Array subscript: +3 (buffer overread/overwrite risk)
  - Function argument: +2 (callee gets wrong value)
- Threshold: HIGH ≥ 8, MEDIUM ≥ 4

**Example**: `double → int` in a loop:
```
base = 4 (float→signed_int)
loop_condition bonus = +6
total = 10 → HIGH
```

Same conversion in a variable init:
```
base = 4 + var_init bonus = +2 → 6 → MEDIUM
```

### Decision 3: Collect Findings Before Output

All findings are stored in `vector<Finding>` before any output is printed.

**Benefits**:
- Enables both text and JSON output from the same data
- Enables future sorting by risk, file, or line
- Separates analysis from presentation (single responsibility)

### Decision 4: `EvaluateAsFloat` / `EvaluateAsInt` for Literal Loss

When the source expression is a compile-time constant, Clang can fold it to
an `APFloat` or `APSInt`. We then compute the target-typed value in C++ and
show the exact difference — something no other tool does automatically.

```
int x = 3.7;
→ "Value Loss: 3.7 → 3 (fractional loss: +0.7)"

short s = 40000;
→ "Value Loss: 40000 → -25536 (overflow/wrap!)"
```

### Decision 5: typedef Name Preservation

Using `ASTContext::getPrintingPolicy()` when calling `getAsString()` preserves
user-visible typedef names:

```cpp
// With getPrintingPolicy():
"size_t → int"   ← human readable

// Without (canonical type):
"unsigned long → int"   ← less informative
```

---

## 6. Risk Scoring Design

### Base Risk Score Table

| From ↓ \ To → | Bool | Float | Signed Int | Unsigned Int |
|---|:---:|:---:|:---:|:---:|
| **Float** | 3 | rank_diff (1–3) | 4–5 | 4–5 |
| **Signed Int** | 2 | −1 (widening) | rank_diff (1–3) | 2–3 |
| **Unsigned Int** | 2 | −1 (widening) | 2–3 | rank_diff (1–3) |
| **Bool** | — | −1 (widening) | −1 (widening) | −1 (widening) |

> −1 = suppress (widening is safe)

### Context Bonus Table

| Context | Bonus | Rationale |
|---|:---:|---|
| `loop_condition` | +6 | Bug fires repeatedly, hard to detect at runtime |
| `ternary_condition` | +4 | Wrong branch selected silently |
| `array_subscript` | +3 | Off-by-one or buffer overread |
| `if_condition` | +3 | Wrong branch taken |
| `switch_condition` | +3 | Wrong case matched |
| `return_value` | +3 | Caller receives corrupted value |
| `function_argument` | +2 | Callee gets wrong value |
| `binary_expression` | +2 | Arithmetic result silently wrong |
| `compound_assignment` | +2 | `+=` / `-=` silently truncates |
| `variable_initialization` | +2 | Variable starts with wrong value |
| `ternary_branch` | +1 | Result silently narrowed |

### Risk Thresholds

| Level | Score | Meaning |
|---|:---:|---|
| HIGH | ≥ 8 | Very likely to produce data loss or logic bugs |
| MEDIUM | 4–7 | May hide bugs; explicit cast strongly recommended |
| LOW | < 4 | Suppressed (e.g., safe widenings incorrectly matched) |

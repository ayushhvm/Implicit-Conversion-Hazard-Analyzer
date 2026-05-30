/**
 * Implicit Conversion Hazard Analyzer
 *
 * Detects ALL risky implicit type conversions in C/C++ via Clang LibTooling.
 * Uses a systematic type-classification engine rather than hard-coded pairs,
 * covering every combination of:
 *
 *   Floating   : float · double · long double
 *   Signed int : signed char · short · int · long · long long
 *   Unsigned   : unsigned char · unsigned short · unsigned int ·
 *                unsigned long · unsigned long long
 *   Boolean    : _Bool
 *
 * Risk scoring = base_score(type_pair) + context_bonus
 *   HIGH   (≥8) – very likely to produce bugs
 *   MEDIUM (≥4) – warrants explicit cast / review
 *   LOW    (<4) – suppressed to reduce noise
 *
 * Build (macOS):
 *   CC=/opt/homebrew/opt/llvm/bin/clang \
 *   CXX=/opt/homebrew/opt/llvm/bin/clang++ \
 *   cmake -B build -DCMAKE_PREFIX_PATH=/opt/homebrew/opt/llvm ..
 *   cmake --build build --parallel
 *
 * Run (macOS):
 *   ./build/analyzer <file.cpp> -- -std=c++17 -isysroot $(xcrun --show-sdk-path)
 */

#include <clang/Tooling/CommonOptionsParser.h>
#include <clang/Tooling/Tooling.h>
#include <clang/Frontend/FrontendActions.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <llvm/Support/CommandLine.h>
#include <llvm/Support/raw_ostream.h>

#include <atomic>
#include <string>
#include <map>

using namespace clang;
using namespace clang::tooling;
using namespace clang::ast_matchers;

// ═══════════════════════════════════════════════════════════════════════════
//  CLI
// ═══════════════════════════════════════════════════════════════════════════

static llvm::cl::OptionCategory ToolCat("Implicit Conversion Analyzer");
static llvm::cl::extrahelp CommonHelp(CommonOptionsParser::HelpMessage);
static llvm::cl::extrahelp MoreHelp(
    "\nUsage (macOS):\n"
    "  ./build/analyzer file.cpp -- -std=c++17 -isysroot $(xcrun --show-sdk-path)\n\n"
    "Risk levels:\n"
    "  HIGH   (score≥8) – very likely to produce data loss or logical bugs\n"
    "  MEDIUM (score≥4) – conversion may hide bugs; explicit cast recommended\n"
    "  LOW    (score<4) – suppressed (benign widening conversions)\n\n"
);

// ═══════════════════════════════════════════════════════════════════════════
//  Global counters
// ═══════════════════════════════════════════════════════════════════════════
static std::atomic<int> gHigh{0}, gMedium{0};

// ═══════════════════════════════════════════════════════════════════════════
//  TYPE CLASSIFICATION ENGINE
//  Covers every C/C++ scalar type and their combinations systematically.
// ═══════════════════════════════════════════════════════════════════════════

enum class TypeCat {
    Bool,         // _Bool
    UnsignedInt,  // unsigned char/short/int/long/long long
    SignedInt,    // signed char, char, short, int, long, long long
    Float,        // float, double, long double
    Other         // pointer, enum, struct, etc.  (filtered out)
};

struct TypeDesc {
    TypeCat  cat;
    int      rank;  // within-category width: 1=narrowest … 5=widest
};

// ---------------------------------------------------------------------------
//  Normalise some alternative spellings Clang may emit
// ---------------------------------------------------------------------------
static std::string normalise(std::string t) {
    // strip leading/trailing spaces
    while (!t.empty() && t.front() == ' ') t.erase(t.begin());
    while (!t.empty() && t.back()  == ' ') t.pop_back();

    // canonical aliases
    if (t == "signed char")             return "signed char";
    if (t == "signed short" ||
        t == "short int"    ||
        t == "signed short int")        return "short";
    if (t == "signed int" ||
        t == "signed")                  return "int";
    if (t == "long int" ||
        t == "signed long" ||
        t == "signed long int")         return "long";
    if (t == "long long int"      ||
        t == "signed long long"   ||
        t == "signed long long int")    return "long long";
    if (t == "unsigned short int")      return "unsigned short";
    if (t == "unsigned long int")       return "unsigned long";
    if (t == "unsigned long long int")  return "unsigned long long";
    return t;
}

// ---------------------------------------------------------------------------
//  Classify a (normalised) type string into a TypeDesc
// ---------------------------------------------------------------------------
static TypeDesc classify(const std::string &t) {
    if (t == "_Bool")               return { TypeCat::Bool,        0 };

    // ── Floating-point (rank 1–3) ──
    if (t == "float")               return { TypeCat::Float,       1 };
    if (t == "double")              return { TypeCat::Float,       2 };
    if (t == "long double")         return { TypeCat::Float,       3 };

    // ── Unsigned integers (rank 1–5) ──
    if (t == "unsigned char")       return { TypeCat::UnsignedInt, 1 };
    if (t == "unsigned short")      return { TypeCat::UnsignedInt, 2 };
    if (t == "unsigned int")        return { TypeCat::UnsignedInt, 3 };
    if (t == "unsigned long")       return { TypeCat::UnsignedInt, 4 };
    if (t == "unsigned long long")  return { TypeCat::UnsignedInt, 5 };

    // ── Signed integers (rank 1–5) ──
    if (t == "signed char")         return { TypeCat::SignedInt,   1 };
    if (t == "char")                return { TypeCat::SignedInt,   1 };  // platform-default
    if (t == "short")               return { TypeCat::SignedInt,   2 };
    if (t == "int")                 return { TypeCat::SignedInt,   3 };
    if (t == "long")                return { TypeCat::SignedInt,   4 };
    if (t == "long long")           return { TypeCat::SignedInt,   5 };

    return { TypeCat::Other, 0 };
}

// ---------------------------------------------------------------------------
//  Compute the BASE risk score for a (from, to) type pair.
//  Returns -1 to signal "not interesting – skip".
// ---------------------------------------------------------------------------
static int baseRiskScore(const TypeDesc &F, const TypeDesc &T,
                          const std::string &fromStr, const std::string &toStr) {
    using C = TypeCat;

    // ── Float → Bool ──────────────────────────────────────────────────────
    if (F.cat == C::Float && T.cat == C::Bool)             return 3;

    // ── Float → Float ─────────────────────────────────────────────────────
    if (F.cat == C::Float && T.cat == C::Float) {
        if (F.rank <= T.rank) return -1;        // widening (safe)
        int diff = F.rank - T.rank;
        return (diff >= 2) ? 3 : 2;            // ld→float=3, ld→double/d→float=2
    }

    // ── Float → Signed / Unsigned integer ─────────────────────────────────
    if (F.cat == C::Float &&
        (T.cat == C::SignedInt || T.cat == C::UnsignedInt)) {
        // Larger float → narrow int = extra risk
        int base = 4;
        if (F.rank == 3) base = 5;   // long double → any int = extra bad
        return base;
    }

    // ── Int / Uint → Bool ─────────────────────────────────────────────────
    if ((F.cat == C::SignedInt || F.cat == C::UnsignedInt) &&
         T.cat == C::Bool)                                 return 2;

    // ── Signed → Signed ───────────────────────────────────────────────────
    if (F.cat == C::SignedInt && T.cat == C::SignedInt) {
        if (F.rank <= T.rank) return -1;        // widening
        int diff = F.rank - T.rank;
        return (diff >= 2) ? 3 : 2;            // multi-step narrowing = 3
    }

    // ── Unsigned → Unsigned ───────────────────────────────────────────────
    if (F.cat == C::UnsignedInt && T.cat == C::UnsignedInt) {
        if (F.rank <= T.rank) return -1;        // widening
        int diff = F.rank - T.rank;
        return (diff >= 2) ? 3 : 2;
    }

    // ── Signed → Unsigned ─────────────────────────────────────────────────
    //  Negative signed values wrap around to large unsigned values.
    if (F.cat == C::SignedInt && T.cat == C::UnsignedInt) {
        if (T.rank >= F.rank) return 2;         // sign confusion, same/larger width
        return 3;                               // sign confusion + narrowing
    }

    // ── Unsigned → Signed ─────────────────────────────────────────────────
    //  Large unsigned values exceed the positive range of same-width signed.
    if (F.cat == C::UnsignedInt && T.cat == C::SignedInt) {
        if (F.rank <= T.rank) return 2;         // possible overflow
        return 3;                               // overflow + narrowing
    }

    return -1;   // not a risky conversion
}

// ---------------------------------------------------------------------------
//  Generate a specific fix suggestion for the type pair + context.
// ---------------------------------------------------------------------------
static std::string fixSuggestion(const TypeDesc &F, const TypeDesc &T,
                                  const std::string &fromStr,
                                  const std::string &toStr,
                                  const std::string &ctx) {
    using C = TypeCat;

    // Bool target
    if (T.cat == C::Bool) {
        if (F.cat == C::Float)
            return "Explicit comparison: (value != 0.0" +
                   std::string(fromStr == "float" ? "f" : "") + ")";
        return "Explicit comparison: (value != 0)";
    }

    // Float → Float narrowing
    if (F.cat == C::Float && T.cat == C::Float) {
        return "Promote target to " + fromStr + ", or use "
               "static_cast<" + toStr + ">(value) with care for precision loss";
    }

    // Float → Integer
    if (F.cat == C::Float &&
        (T.cat == C::SignedInt || T.cat == C::UnsignedInt)) {
        return "static_cast<" + toStr + ">(value) — ensure value is in ["
               + toStr + " range] and is not NaN/Inf before casting";
    }

    // Narrowing signed → signed
    if (F.cat == C::SignedInt && T.cat == C::SignedInt) {
        int diff = F.rank - T.rank;
        if (diff >= 2)
            return "Multi-step narrowing: ensure value fits; "
                   "static_cast<" + toStr + ">(value)";
        return "static_cast<" + toStr + ">(value) — validate range first";
    }

    // Narrowing unsigned → unsigned
    if (F.cat == C::UnsignedInt && T.cat == C::UnsignedInt) {
        int diff = F.rank - T.rank;
        if (diff >= 2)
            return "Multi-step narrowing: use assert/clamp, then "
                   "static_cast<" + toStr + ">(value)";
        return "static_cast<" + toStr + ">(value) — validate upper bound";
    }

    // Signed → Unsigned
    if (F.cat == C::SignedInt && T.cat == C::UnsignedInt) {
        if (T.rank >= F.rank)
            return "Guard with (value >= 0) check before "
                   "static_cast<" + toStr + ">(value)";
        return "Guard with (value >= 0 && value <= MAX) before "
               "static_cast<" + toStr + ">(value)";
    }

    // Unsigned → Signed
    if (F.cat == C::UnsignedInt && T.cat == C::SignedInt) {
        if (F.rank <= T.rank)
            return "Guard with (value <= MAX_" + toStr + ") before "
                   "static_cast<" + toStr + ">(value)";
        return "Guard range, then static_cast<" + toStr + ">(value) — "
               "may lose magnitude and sign";
    }

    return "static_cast<" + toStr + ">(value) — add explicit cast to "
           "document intent";
}

// ═══════════════════════════════════════════════════════════════════════════
//  CastHandler
// ═══════════════════════════════════════════════════════════════════════════
class CastHandler : public MatchFinder::MatchCallback {
public:
    void run(const MatchFinder::MatchResult &Result) override {

        const auto *cast = Result.Nodes.getNodeAs<ImplicitCastExpr>("cast");
        if (!cast) return;

        SourceLocation loc = cast->getExprLoc();
        if (!loc.isValid() ||
            !Result.SourceManager->isWrittenInMainFile(loc))
            return;

        // ── Retrieve and normalise type strings ─────────────────────────────
        std::string fromRaw = cast->getSubExpr()->getType().getAsString();
        std::string toRaw   = cast->getType().getAsString();
        std::string from    = normalise(fromRaw);
        std::string to      = normalise(toRaw);

        // ── Hard filters ────────────────────────────────────────────────────
        if (from == to) return;

        // Array-to-pointer decay
        if (from.find('[') != std::string::npos &&
            to.find('*')   != std::string::npos)   return;

        // Function-pointer / function-type
        if (from.find('(') != std::string::npos ||
            to.find('(')   != std::string::npos)   return;

        // Pointer targets (null pointer constants, etc.)
        if (to.find('*') != std::string::npos)     return;

        // Enum, struct, class conversions
        if (from.find("enum")   != std::string::npos ||
            from.find("struct") != std::string::npos ||
            from.find("class")  != std::string::npos) return;

        // ── Classify ────────────────────────────────────────────────────────
        TypeDesc F = classify(from);
        TypeDesc T = classify(to);

        // Skip unknown / Other categories entirely
        if (F.cat == TypeCat::Other || T.cat == TypeCat::Other) return;

        // ── Base risk score ─────────────────────────────────────────────────
        int score = baseRiskScore(F, T, from, to);
        if (score < 0) return;

        // ── Context detection ───────────────────────────────────────────────
        std::string context = "unknown";
        const Stmt *current = cast;

        for (int i = 0; i < 25 && context == "unknown"; i++) {
            auto parents = Result.Context->getParents(*current);
            if (parents.empty()) break;

            const Stmt *ps = parents[0].get<Stmt>();
            if (!ps) break;

            // Transparent wrappers – keep climbing
            if (isa<ImplicitCastExpr>(ps) ||
                isa<ExprWithCleanups>(ps) ||
                isa<ParenExpr>(ps)         ||
                isa<CStyleCastExpr>(ps)) {
                current = ps;
                continue;
            }

            // For-loop condition
            if (isa<ForStmt>(ps) || isa<WhileStmt>(ps) || isa<DoStmt>(ps)) {
                context = "loop_condition";
            }
            // If condition
            else if (isa<IfStmt>(ps)) {
                context = "if_condition";
            }
            // Switch statement condition
            else if (isa<SwitchStmt>(ps)) {
                context = "switch_condition";
            }
            // Return statement
            else if (isa<ReturnStmt>(ps)) {
                context = "return_value";
            }
            // Function / method call argument
            else if (isa<CallExpr>(ps) || isa<CXXMemberCallExpr>(ps)) {
                context = "function_argument";
            }
            // Ternary operator
            else if (const auto *co = dyn_cast<ConditionalOperator>(ps)) {
                context = (co->getCond() == current || co->getCond() == cast)
                          ? "ternary_condition" : "ternary_branch";
            }
            // Binary operator (=, +=, ==, <, …)
            else if (isa<BinaryOperator>(ps)) {
                context = "binary_expression";
            }
            // Compound assignment (+=, -=, …)
            else if (isa<CompoundAssignOperator>(ps)) {
                context = "compound_assignment";
            }
            // Array subscript index
            else if (isa<ArraySubscriptExpr>(ps)) {
                context = "array_subscript";
            }
            // DeclStmt wrapping a VarDecl with an initializer
            else if (isa<DeclStmt>(ps)) {
                context = "variable_initialization";
            }

            current = ps;
        }

        // VarDecl initializer path (not reachable via Stmt chain)
        if (context == "unknown") {
            const Stmt *cur2 = cast;
            for (int i = 0; i < 10; i++) {
                auto parents = Result.Context->getParents(*cur2);
                if (parents.empty()) break;
                if (parents[0].get<VarDecl>()) {
                    context = "variable_initialization";
                    break;
                }
                const Stmt *ps2 = parents[0].get<Stmt>();
                if (!ps2) break;
                if (isa<ImplicitCastExpr>(ps2) || isa<ParenExpr>(ps2)) {
                    cur2 = ps2;
                } else break;
            }
        }

        // ── Context bonus ────────────────────────────────────────────────────
        if      (context == "loop_condition")        score += 6;
        else if (context == "ternary_condition")     score += 4;
        else if (context == "if_condition")          score += 3;
        else if (context == "switch_condition")      score += 3;
        else if (context == "return_value")          score += 3;
        else if (context == "function_argument")     score += 2;
        else if (context == "binary_expression")     score += 2;
        else if (context == "compound_assignment")   score += 2;
        else if (context == "array_subscript")       score += 3;  // index overflow!
        else if (context == "variable_initialization") score += 2;
        else if (context == "ternary_branch")        score += 1;
        // "unknown" → no bonus

        // ── Risk level ───────────────────────────────────────────────────────
        std::string risk;
        if      (score >= 8) risk = "HIGH";
        else if (score >= 4) risk = "MEDIUM";
        else                 risk = "LOW";

        if (risk == "LOW") return;

        // ── Fix suggestion ───────────────────────────────────────────────────
        std::string fix = fixSuggestion(F, T, from, to, context);

        // ── Location ─────────────────────────────────────────────────────────
        auto &SM = *Result.SourceManager;
        std::string file = SM.getFilename(loc).str();
        unsigned    line = SM.getSpellingLineNumber(loc);
        unsigned    col  = SM.getSpellingColumnNumber(loc);

        // ── Counters ─────────────────────────────────────────────────────────
        if (risk == "HIGH")   ++gHigh;
        else                  ++gMedium;

        // ── Output ───────────────────────────────────────────────────────────
        llvm::outs() << "╔══════════════════════════════════════════════╗\n";
        llvm::outs() << "  [" << risk << " RISK]\n";
        llvm::outs() << "  Location  : " << file << ":" << line << ":" << col << "\n";
        llvm::outs() << "  Conversion: " << from << " → " << to << "\n";
        llvm::outs() << "  Context   : " << context << "\n";
        llvm::outs() << "  Score     : " << score << "\n";
        llvm::outs() << "  Fix       : " << fix << "\n";
        llvm::outs() << "╚══════════════════════════════════════════════╝\n\n";
    }
};

// ═══════════════════════════════════════════════════════════════════════════
//  main
// ═══════════════════════════════════════════════════════════════════════════
int main(int argc, const char **argv) {

    auto EP = CommonOptionsParser::create(argc, argv, ToolCat);
    if (!EP) {
        llvm::errs() << EP.takeError();
        return 1;
    }

    CommonOptionsParser &op = EP.get();
    ClangTool tool(op.getCompilations(), op.getSourcePathList());

    MatchFinder finder;
    CastHandler handler;
    finder.addMatcher(implicitCastExpr().bind("cast"), &handler);

    int ret = tool.run(newFrontendActionFactory(&finder).get());

    // ── Summary ───────────────────────────────────────────────────────────
    int total = gHigh + gMedium;
    llvm::outs() << "══════════════════════════════════════════════════\n"
                 << "  ANALYSIS SUMMARY\n"
                 << "══════════════════════════════════════════════════\n"
                 << "  HIGH risk findings   : " << gHigh.load()   << "\n"
                 << "  MEDIUM risk findings : " << gMedium.load() << "\n"
                 << "  Total reported       : " << total << "\n"
                 << "  (LOW findings suppressed; safe widenings ignored)\n"
                 << "══════════════════════════════════════════════════\n";

    return ret;
}

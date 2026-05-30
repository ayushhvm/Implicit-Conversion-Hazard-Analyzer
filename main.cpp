/**
 * Implicit Conversion Hazard Analyzer  v2.0
 *
 * A Clang LibTooling-based static analysis tool that detects risky implicit
 * type conversions in C/C++ source files.
 *
 * NEW in v2.0:
 *   - Source code snippet printed with compiler-style ^ caret
 *   - Literal value-loss computation  (e.g. "3.7 → 3, loss: 0.7")
 *   - size_t / ptrdiff_t / wchar_t / fixed-width (int8_t–int64_t) support
 *   - --output-format=json  for tool/CI integration
 *   - --min-risk=HIGH|MEDIUM  to filter noise
 *   - Per-category breakdown in summary
 *
 * Build (macOS):
 *   CC=/opt/homebrew/opt/llvm/bin/clang \
 *   CXX=/opt/homebrew/opt/llvm/bin/clang++ \
 *   cmake -B build -DCMAKE_PREFIX_PATH=/opt/homebrew/opt/llvm ..
 *   cmake --build build --parallel
 *
 * Run (macOS):
 *   ./build/analyzer <file.cpp> -- -std=c++17 -isysroot $(xcrun --show-sdk-path)
 * Run with JSON output:
 *   ./build/analyzer <file.cpp> --output-format=json -- -std=c++17 ...
 * Run showing only HIGH:
 *   ./build/analyzer <file.cpp> --min-risk=HIGH -- -std=c++17 ...
 */

#include <clang/Tooling/CommonOptionsParser.h>
#include <clang/Tooling/Tooling.h>
#include <clang/Frontend/FrontendActions.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/APValue.h>
#include <llvm/Support/CommandLine.h>
#include <llvm/Support/raw_ostream.h>
#include <llvm/ADT/APFloat.h>
#include <llvm/ADT/APSInt.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace clang;
using namespace clang::tooling;
using namespace clang::ast_matchers;

// ═══════════════════════════════════════════════════════════════════════════
//  CLI
// ═══════════════════════════════════════════════════════════════════════════

static llvm::cl::OptionCategory ToolCat("Implicit Conversion Analyzer");

static llvm::cl::opt<std::string> OptFormat(
    "output-format",
    llvm::cl::desc("Output format: text (default) | json"),
    llvm::cl::init("text"),
    llvm::cl::cat(ToolCat));

static llvm::cl::opt<std::string> OptMinRisk(
    "min-risk",
    llvm::cl::desc("Minimum risk level to report: HIGH | MEDIUM (default)"),
    llvm::cl::init("MEDIUM"),
    llvm::cl::cat(ToolCat));

static llvm::cl::extrahelp CommonHelp(CommonOptionsParser::HelpMessage);
static llvm::cl::extrahelp MoreHelp(
    "\nExamples:\n"
    "  ./build/analyzer file.cpp -- -std=c++17\n"
    "  ./build/analyzer file.cpp --output-format=json -- -std=c++17 | python3 -m json.tool\n"
    "  ./build/analyzer file.cpp --min-risk=HIGH -- -std=c++17\n\n"
    "Risk levels:\n"
    "  HIGH   (score>=8) – very likely to produce data loss / logical bugs\n"
    "  MEDIUM (score>=4) – conversion may hide bugs; explicit cast recommended\n"
    "  LOW    (score<4)  – suppressed (benign widening)\n\n"
);

// ═══════════════════════════════════════════════════════════════════════════
//  TYPE CLASSIFICATION ENGINE
// ═══════════════════════════════════════════════════════════════════════════

enum class TypeCat {
    Bool,        // _Bool
    UnsignedInt, // unsigned char … unsigned long long, size_t, uint8_t …
    SignedInt,   // signed char … long long, ptrdiff_t, int8_t …
    Float,       // float, double, long double
    Other        // pointer, enum, struct, … (filtered out)
};

struct TypeDesc {
    TypeCat cat;
    int     rank; // within-category width: 1=narrowest … 5=widest
};

// ---------------------------------------------------------------------------
//  Normalise alternate Clang spellings of the same type
// ---------------------------------------------------------------------------
static std::string normalise(std::string t) {
    while (!t.empty() && t.front() == ' ') t.erase(t.begin());
    while (!t.empty() && t.back()  == ' ') t.pop_back();

    if (t == "signed char")                                   return "signed char";
    if (t == "signed short" || t == "short int" ||
        t == "signed short int")                              return "short";
    if (t == "signed int"   || t == "signed")                 return "int";
    if (t == "long int"     || t == "signed long" ||
        t == "signed long int")                               return "long";
    if (t == "long long int" || t == "signed long long" ||
        t == "signed long long int")                          return "long long";
    if (t == "unsigned short int")                            return "unsigned short";
    if (t == "unsigned long int")                             return "unsigned long";
    if (t == "unsigned long long int")                        return "unsigned long long";
    return t;
}

// ---------------------------------------------------------------------------
//  Classify a (normalised) type string into a TypeDesc
//  Covers all standard C types + common platform/fixed-width types
// ---------------------------------------------------------------------------
static TypeDesc classify(const std::string &t) {
    // ── Bool ──────────────────────────────────────────────────────────────
    if (t == "_Bool" || t == "bool")  return { TypeCat::Bool,        0 };

    // ── Floating-point (rank 1–3) ──────────────────────────────────────────
    if (t == "float")                 return { TypeCat::Float,       1 };
    if (t == "double")                return { TypeCat::Float,       2 };
    if (t == "long double")           return { TypeCat::Float,       3 };

    // ── Unsigned integers (rank 1–5) ───────────────────────────────────────
    if (t == "unsigned char"  || t == "uint8_t")
                                      return { TypeCat::UnsignedInt, 1 };
    if (t == "unsigned short" || t == "uint16_t")
                                      return { TypeCat::UnsignedInt, 2 };
    if (t == "unsigned int"   || t == "uint32_t")
                                      return { TypeCat::UnsignedInt, 3 };
    if (t == "unsigned long"  || t == "uint64_t" ||
        t == "size_t"         || t == "uintptr_t")
                                      return { TypeCat::UnsignedInt, 4 };
    if (t == "unsigned long long")    return { TypeCat::UnsignedInt, 5 };

    // ── Signed integers (rank 1–5) ─────────────────────────────────────────
    if (t == "signed char"  || t == "int8_t")
                                      return { TypeCat::SignedInt,   1 };
    if (t == "char")                  return { TypeCat::SignedInt,   1 }; // default signed
    if (t == "short"        || t == "int16_t" || t == "wchar_t")
                                      return { TypeCat::SignedInt,   2 };
    if (t == "int"          || t == "int32_t")
                                      return { TypeCat::SignedInt,   3 };
    if (t == "long"         || t == "int64_t" ||
        t == "ptrdiff_t"    || t == "intptr_t" || t == "ssize_t")
                                      return { TypeCat::SignedInt,   4 };
    if (t == "long long")             return { TypeCat::SignedInt,   5 };

    return { TypeCat::Other, 0 };
}

// ---------------------------------------------------------------------------
//  Compute base risk score for a (from, to) type pair.
//  Returns -1 to signal "skip – not interesting".
// ---------------------------------------------------------------------------
static int baseRiskScore(const TypeDesc &F, const TypeDesc &T) {
    using C = TypeCat;

    if (F.cat == C::Float && T.cat == C::Bool)              return 3;

    if (F.cat == C::Float && T.cat == C::Float)
        return (F.rank <= T.rank) ? -1 : (F.rank - T.rank >= 2) ? 3 : 2;

    if (F.cat == C::Float &&
        (T.cat == C::SignedInt || T.cat == C::UnsignedInt))
        return (F.rank == 3) ? 5 : 4;   // long double → int = extra risky

    if ((F.cat == C::SignedInt || F.cat == C::UnsignedInt) && T.cat == C::Bool)
        return 2;

    if (F.cat == C::SignedInt && T.cat == C::SignedInt)
        return (F.rank <= T.rank) ? -1 : (F.rank - T.rank >= 2) ? 3 : 2;

    if (F.cat == C::UnsignedInt && T.cat == C::UnsignedInt)
        return (F.rank <= T.rank) ? -1 : (F.rank - T.rank >= 2) ? 3 : 2;

    if (F.cat == C::SignedInt && T.cat == C::UnsignedInt)
        return (T.rank >= F.rank) ? 2 : 3;    // sign confusion [+ narrowing]

    if (F.cat == C::UnsignedInt && T.cat == C::SignedInt)
        return (F.rank <= T.rank) ? 2 : 3;    // overflow [+ narrowing]

    return -1;
}

// ---------------------------------------------------------------------------
//  Fix suggestion per type-pair
// ---------------------------------------------------------------------------
static std::string fixSuggestion(const TypeDesc &F, const TypeDesc &T,
                                  const std::string &fromStr,
                                  const std::string &toStr) {
    using C = TypeCat;

    if (T.cat == C::Bool) {
        if (F.cat == C::Float)
            return "Explicit comparison: (value != 0.0" +
                   std::string(fromStr == "float" ? "f" : "") + ")";
        return "Explicit comparison: (value != 0)";
    }

    if (F.cat == C::Float && T.cat == C::Float)
        return "Promote target to " + fromStr + ", or: static_cast<"
               + toStr + ">(value)  [caution: precision lost]";

    if (F.cat == C::Float)
        return "static_cast<" + toStr + ">(value)"
               "  — validate !isnan/!isinf and value is in [" + toStr + " range]";

    if (F.cat == C::SignedInt && T.cat == C::SignedInt) {
        if (F.rank - T.rank >= 2)
            return "Multi-step narrowing: assert/clamp, then static_cast<"
                   + toStr + ">(value)";
        return "static_cast<" + toStr + ">(value)  — validate range first";
    }

    if (F.cat == C::UnsignedInt && T.cat == C::UnsignedInt) {
        if (F.rank - T.rank >= 2)
            return "Multi-step narrowing: assert upper bound, then static_cast<"
                   + toStr + ">(value)";
        return "static_cast<" + toStr + ">(value)  — validate upper bound";
    }

    if (F.cat == C::SignedInt && T.cat == C::UnsignedInt) {
        if (T.rank >= F.rank)
            return "Guard: assert(value >= 0), then static_cast<" + toStr + ">(value)";
        return "Guard: assert(value >= 0 && value <= MAX), then static_cast<"
               + toStr + ">(value)";
    }

    if (F.cat == C::UnsignedInt && T.cat == C::SignedInt) {
        if (F.rank <= T.rank)
            return "Guard: assert(value <= (unsigned)" + toStr + "_MAX), then static_cast<"
                   + toStr + ">(value)";
        return "Guard range, then static_cast<" + toStr
               + ">(value)  [magnitude + sign may be lost]";
    }

    return "static_cast<" + toStr + ">(value)  — add explicit cast to document intent";
}

// ---------------------------------------------------------------------------
//  Conversion category string (for summary breakdown)
// ---------------------------------------------------------------------------
static std::string convCategoryName(const TypeDesc &F, const TypeDesc &T) {
    using C = TypeCat;
    if (F.cat == C::Float && T.cat == C::Float)         return "Float → Float";
    if (F.cat == C::Float && T.cat == C::SignedInt)     return "Float → Signed Int";
    if (F.cat == C::Float && T.cat == C::UnsignedInt)   return "Float → Unsigned Int";
    if (F.cat == C::Float && T.cat == C::Bool)          return "Float → Bool";
    if (F.cat == C::SignedInt && T.cat == C::SignedInt)  return "Signed → Signed (narrow)";
    if (F.cat == C::UnsignedInt && T.cat == C::UnsignedInt) return "Unsigned → Unsigned (narrow)";
    if (F.cat == C::SignedInt && T.cat == C::UnsignedInt)return "Signed → Unsigned (sign confusion)";
    if (F.cat == C::UnsignedInt && T.cat == C::SignedInt)return "Unsigned → Signed (overflow risk)";
    if (T.cat == C::Bool)                               return "Int → Bool";
    return "Other";
}

// ═══════════════════════════════════════════════════════════════════════════
//  SOURCE SNIPPET EXTRACTION
//  Returns the source line content and a caret string, compiler-style.
// ═══════════════════════════════════════════════════════════════════════════
static void getSourceSnippet(SourceManager &SM, SourceLocation loc,
                              std::string &lineOut, std::string &caretOut) {
    lineOut = "";
    caretOut = "";
    if (!loc.isValid()) return;

    loc = SM.getSpellingLoc(loc);
    FileID   fid     = SM.getFileID(loc);
    unsigned lineNum = SM.getSpellingLineNumber(loc);
    unsigned colNum  = SM.getSpellingColumnNumber(loc);

    bool invalid = false;
    llvm::StringRef buf = SM.getBufferData(fid, &invalid);
    if (invalid || buf.empty()) return;

    SourceLocation lineStartLoc = SM.translateLineCol(fid, lineNum, 1);
    if (!lineStartLoc.isValid()) return;
    unsigned startOff = SM.getFileOffset(lineStartLoc);
    if (startOff >= buf.size()) return;

    unsigned endOff = startOff;
    while (endOff < buf.size() &&
           buf[endOff] != '\n' && buf[endOff] != '\r')
        ++endOff;

    lineOut  = buf.substr(startOff, endOff - startOff).str();
    caretOut = (colNum > 0) ? std::string(colNum - 1, ' ') + "^~~~" : "^~~~";
}

// ═══════════════════════════════════════════════════════════════════════════
//  LITERAL VALUE-LOSS ANALYSIS
//  When the source expression is a compile-time constant, compute the actual
//  data that would be lost during the conversion and return a human-readable
//  description.  Returns "" when the expression is not a constant.
// ═══════════════════════════════════════════════════════════════════════════
static std::string analyseLiteralLoss(const ImplicitCastExpr *cast,
                                       const ASTContext &ctx,
                                       const TypeDesc &F, const TypeDesc &T) {
    using C = TypeCat;
    const Expr *sub = cast->getSubExpr();
    char buf[256];

    // ── Float → Integer  (truncation) ─────────────────────────────────────
    if (F.cat == C::Float &&
        (T.cat == C::SignedInt || T.cat == C::UnsignedInt)) {

        llvm::APFloat floatVal(0.0);
        if (!sub->EvaluateAsFloat(floatVal, ctx)) return "";

        // Convert to double for display
        bool lostInfo;
        floatVal.convert(llvm::APFloat::IEEEdouble(),
                         llvm::APFloat::rmNearestTiesToEven, &lostInfo);
        double d = floatVal.convertToDouble();

        if (T.cat == C::UnsignedInt) {
            unsigned long long uval = (unsigned long long)(d >= 0.0 ? d : 0.0);
            double loss = d - (double)uval;
            if (std::fabs(loss) > 1e-15) {
                std::snprintf(buf, sizeof(buf),
                    "%.10g → %llu (fractional loss: %+.6g)", d, uval, loss);
                return buf;
            }
        } else {
            long long ival = (long long)d;
            double loss = d - (double)ival;
            if (std::fabs(loss) > 1e-15) {
                std::snprintf(buf, sizeof(buf),
                    "%.10g → %lld (fractional loss: %+.6g)", d, ival, loss);
                return buf;
            }
        }
        return "";
    }

    // ── Float → Float  (precision loss) ───────────────────────────────────
    if (F.cat == C::Float && T.cat == C::Float && F.rank > T.rank) {
        llvm::APFloat floatVal(0.0);
        if (!sub->EvaluateAsFloat(floatVal, ctx)) return "";

        bool lostInfo = false;
        llvm::APFloat narrowed = floatVal;
        const llvm::fltSemantics &targetSem =
            (T.rank == 1) ? llvm::APFloat::IEEEsingle()
                          : llvm::APFloat::IEEEdouble();
        narrowed.convert(targetSem, llvm::APFloat::rmNearestTiesToEven, &lostInfo);

        if (lostInfo) {
            // Display both as double
            bool li2;
            llvm::APFloat origD  = floatVal;
            llvm::APFloat narrD  = narrowed;
            origD.convert(llvm::APFloat::IEEEdouble(),
                          llvm::APFloat::rmNearestTiesToEven, &li2);
            narrD.convert(llvm::APFloat::IEEEdouble(),
                          llvm::APFloat::rmNearestTiesToEven, &li2);
            double ov = origD.convertToDouble();
            double nv = narrD.convertToDouble();
            std::snprintf(buf, sizeof(buf), "%.15g → %.7g (precision lost)", ov, nv);
            return buf;
        }
        return "";
    }

    // ── Integer → Integer  (overflow / wrap / sign) ───────────────────────
    if ((F.cat == C::SignedInt || F.cat == C::UnsignedInt) &&
        (T.cat == C::SignedInt || T.cat == C::UnsignedInt)) {

        Expr::EvalResult evalRes;
        if (!sub->EvaluateAsInt(evalRes, ctx)) return "";

        llvm::APSInt val = evalRes.Val.getInt();

        // Target bit width
        static const int widths[] = {0, 8, 16, 32, 64, 64}; // rank → bits
        int tbits = (T.rank >= 1 && T.rank <= 5) ? widths[T.rank] : 0;
        if (tbits == 0) return "";

        if (T.cat == C::SignedInt) {
            int64_t orig = val.getSExtValue();
            int64_t tval;
            switch (tbits) {
                case  8: tval = (int64_t)(int8_t)orig;  break;
                case 16: tval = (int64_t)(int16_t)orig; break;
                case 32: tval = (int64_t)(int32_t)orig; break;
                default: tval = orig; break;
            }
            if (orig != tval) {
                std::snprintf(buf, sizeof(buf), "%lld → %lld (overflow/wrap!)",
                              (long long)orig, (long long)tval);
                return buf;
            }
            // Sign conversion without narrowing: negative → unsigned target
            if (F.cat == C::UnsignedInt && val.isNegative()) {
                // Already handled above
            }
        } else {
            // Unsigned target
            int64_t signedOrig = val.isSigned() ? val.getSExtValue() : 0;
            uint64_t orig = val.getZExtValue();
            uint64_t tval;
            switch (tbits) {
                case  8: tval = (uint64_t)(uint8_t)orig;  break;
                case 16: tval = (uint64_t)(uint16_t)orig; break;
                case 32: tval = (uint64_t)(uint32_t)orig; break;
                default: tval = orig; break;
            }
            // Negative signed → unsigned: sign wrap
            if (val.isSigned() && val.isNegative()) {
                std::snprintf(buf, sizeof(buf),
                              "%lld → %llu (negative→unsigned wrap!)",
                              (long long)signedOrig, (unsigned long long)tval);
                return buf;
            }
            // Positive overflow
            if (orig != tval) {
                std::snprintf(buf, sizeof(buf), "%llu → %llu (truncated!)",
                              (unsigned long long)orig, (unsigned long long)tval);
                return buf;
            }
        }
    }

    return "";
}

// ═══════════════════════════════════════════════════════════════════════════
//  FINDING structure  (collected before output)
// ═══════════════════════════════════════════════════════════════════════════
struct Finding {
    std::string risk;
    int         score;
    std::string file;
    unsigned    line{}, col{};
    std::string from, to;
    std::string category;
    std::string context;
    std::string snippet;
    std::string caret;
    std::string literalLoss;
    std::string fix;
};

static std::vector<Finding> gFindings;

// ── Per-category counters ──────────────────────────────────────────────────
static std::atomic<int>
    cFloatToFloat{0}, cFloatToSigned{0}, cFloatToUnsigned{0}, cFloatToBool{0},
    cSignedToSigned{0}, cUnsignedToUnsigned{0},
    cSignedToUnsigned{0}, cUnsignedToSigned{0},
    cIntToBool{0};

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

        // ── Type strings (preserve typedef names via printing policy) ───────
        const PrintingPolicy &PP = Result.Context->getPrintingPolicy();
        std::string fromRaw = cast->getSubExpr()->getType().getAsString(PP);
        std::string toRaw   = cast->getType().getAsString(PP);
        std::string from    = normalise(fromRaw);
        std::string to      = normalise(toRaw);

        // ── Hard filters ──────────────────────────────────────────────────
        if (from == to) return;
        if (from.find('[') != std::string::npos &&
            to.find('*')   != std::string::npos)   return; // array decay
        if (from.find('(') != std::string::npos ||
            to.find('(')   != std::string::npos)   return; // function ptr
        if (to.find('*')   != std::string::npos)   return; // pointer target
        if (from.find("enum")   != std::string::npos ||
            from.find("struct") != std::string::npos ||
            from.find("class")  != std::string::npos) return;

        // ── Classify ────────────────────────────────────────────────────
        TypeDesc F = classify(from);
        TypeDesc T = classify(to);
        if (F.cat == TypeCat::Other || T.cat == TypeCat::Other) return;

        int score = baseRiskScore(F, T);
        if (score < 0) return;

        // ── Context detection ─────────────────────────────────────────────
        std::string context = "unknown";
        const Stmt *current = cast;

        for (int i = 0; i < 25 && context == "unknown"; i++) {
            auto parents = Result.Context->getParents(*current);
            if (parents.empty()) break;
            const Stmt *ps = parents[0].get<Stmt>();
            if (!ps) break;

            // Skip transparent wrappers
            if (isa<ImplicitCastExpr>(ps) || isa<ExprWithCleanups>(ps) ||
                isa<ParenExpr>(ps) || isa<CStyleCastExpr>(ps)) {
                current = ps; continue;
            }

            if (isa<ForStmt>(ps) || isa<WhileStmt>(ps) || isa<DoStmt>(ps))
                context = "loop_condition";
            else if (isa<IfStmt>(ps))
                context = "if_condition";
            else if (isa<SwitchStmt>(ps))
                context = "switch_condition";
            else if (isa<ReturnStmt>(ps))
                context = "return_value";
            else if (isa<CallExpr>(ps) || isa<CXXMemberCallExpr>(ps))
                context = "function_argument";
            else if (const auto *co = dyn_cast<ConditionalOperator>(ps))
                context = (co->getCond() == current || co->getCond() == cast)
                          ? "ternary_condition" : "ternary_branch";
            else if (isa<CompoundAssignOperator>(ps))
                context = "compound_assignment";
            else if (isa<BinaryOperator>(ps))
                context = "binary_expression";
            else if (isa<ArraySubscriptExpr>(ps))
                context = "array_subscript";
            else if (isa<DeclStmt>(ps))
                context = "variable_initialization";
            else
                current = ps;
        }
        // VarDecl parent path
        if (context == "unknown") {
            const Stmt *cur2 = cast;
            for (int i = 0; i < 10; i++) {
                auto par = Result.Context->getParents(*cur2);
                if (par.empty()) break;
                if (par[0].get<VarDecl>()) { context = "variable_initialization"; break; }
                const Stmt *ps2 = par[0].get<Stmt>();
                if (!ps2 || (!isa<ImplicitCastExpr>(ps2) && !isa<ParenExpr>(ps2))) break;
                cur2 = ps2;
            }
        }

        // ── Context bonus ─────────────────────────────────────────────────
        if      (context == "loop_condition")       score += 6;
        else if (context == "ternary_condition")    score += 4;
        else if (context == "array_subscript")      score += 3;
        else if (context == "if_condition")         score += 3;
        else if (context == "switch_condition")     score += 3;
        else if (context == "return_value")         score += 3;
        else if (context == "function_argument")    score += 2;
        else if (context == "binary_expression")    score += 2;
        else if (context == "compound_assignment")  score += 2;
        else if (context == "variable_initialization") score += 2;
        else if (context == "ternary_branch")       score += 1;

        // ── Risk level ────────────────────────────────────────────────────
        std::string risk;
        if      (score >= 8) risk = "HIGH";
        else if (score >= 4) risk = "MEDIUM";
        else                 risk = "LOW";
        if (risk == "LOW") return;

        // ── Source snippet ─────────────────────────────────────────────────
        std::string snippet, caret;
        getSourceSnippet(*Result.SourceManager, loc, snippet, caret);

        // ── Literal value-loss ─────────────────────────────────────────────
        std::string literalLoss =
            analyseLiteralLoss(cast, *Result.Context, F, T);

        // ── Fix suggestion ────────────────────────────────────────────────
        std::string fix = fixSuggestion(F, T, from, to);

        // ── Location ──────────────────────────────────────────────────────
        auto &SM = *Result.SourceManager;
        std::string file = SM.getFilename(loc).str();
        unsigned    line = SM.getSpellingLineNumber(loc);
        unsigned    col  = SM.getSpellingColumnNumber(loc);

        // ── Category counters (always, regardless of --min-risk) ──────────
        std::string cat = convCategoryName(F, T);
        using C = TypeCat;
        if      (F.cat==C::Float && T.cat==C::Float)             ++cFloatToFloat;
        else if (F.cat==C::Float && T.cat==C::SignedInt)         ++cFloatToSigned;
        else if (F.cat==C::Float && T.cat==C::UnsignedInt)       ++cFloatToUnsigned;
        else if (F.cat==C::Float && T.cat==C::Bool)              ++cFloatToBool;
        else if (F.cat==C::SignedInt && T.cat==C::SignedInt)      ++cSignedToSigned;
        else if (F.cat==C::UnsignedInt && T.cat==C::UnsignedInt) ++cUnsignedToUnsigned;
        else if (F.cat==C::SignedInt && T.cat==C::UnsignedInt)   ++cSignedToUnsigned;
        else if (F.cat==C::UnsignedInt && T.cat==C::SignedInt)   ++cUnsignedToSigned;
        else if (T.cat==C::Bool)                                 ++cIntToBool;

        // ── Apply --min-risk filter (after counters) ──────────────────────
        if (OptMinRisk.getValue() == "HIGH" && risk != "HIGH") return;

        // ── Store finding ─────────────────────────────────────────────────
        gFindings.push_back({risk, score, file, line, col,
                             from, to, cat, context,
                             snippet, caret, literalLoss, fix});
    }
};

// ═══════════════════════════════════════════════════════════════════════════
//  OUTPUT FORMATTERS
// ═══════════════════════════════════════════════════════════════════════════

static std::string jsonEscape(const std::string &s) {
    std::string out;
    for (char c : s) {
        if      (c == '"')  out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else                out += c;
    }
    return out;
}

static void printText(const std::vector<Finding> &findings) {
    for (const auto &f : findings) {
        // Line number prefix padding
        std::string lineStr = std::to_string(f.line);
        std::string pad(lineStr.size(), ' ');

        llvm::outs() << "╔══════════════════════════════════════════════╗\n";
        llvm::outs() << "  [" << f.risk << " RISK]  "
                     << f.from << " → " << f.to
                     << "  │  " << f.context << "  │  score " << f.score << "\n";
        llvm::outs() << "  ─────────────────────────────────────────────\n";
        llvm::outs() << "  File      : " << f.file
                     << ":" << f.line << ":" << f.col << "\n";

        // Source snippet
        if (!f.snippet.empty()) {
            llvm::outs() << "  " << lineStr << " │" << f.snippet << "\n";
            llvm::outs() << "  " << pad  << " │" << f.caret    << "\n";
        }

        llvm::outs() << "  Category  : " << f.category << "\n";

        // Literal loss (only if found)
        if (!f.literalLoss.empty())
            llvm::outs() << "  Value Loss: " << f.literalLoss << "\n";

        llvm::outs() << "  Fix       : " << f.fix << "\n";
        llvm::outs() << "╚══════════════════════════════════════════════╝\n\n";
    }
}

static void printJson(const std::vector<Finding> &findings) {
    int high   = 0, medium = 0;
    for (const auto &f : findings) {
        if (f.risk == "HIGH") ++high; else ++medium;
    }

    llvm::outs() << "{\n"
                 << "  \"tool\": \"Implicit Conversion Analyzer\",\n"
                 << "  \"version\": \"2.0\",\n"
                 << "  \"findings\": [\n";

    for (size_t i = 0; i < findings.size(); ++i) {
        const auto &f = findings[i];
        llvm::outs()
            << "    {\n"
            << "      \"risk\": \""    << f.risk   << "\",\n"
            << "      \"score\": "     << f.score  << ",\n"
            << "      \"file\": \""    << jsonEscape(f.file) << "\",\n"
            << "      \"line\": "      << f.line   << ",\n"
            << "      \"col\": "       << f.col    << ",\n"
            << "      \"from\": \""    << jsonEscape(f.from) << "\",\n"
            << "      \"to\": \""      << jsonEscape(f.to)   << "\",\n"
            << "      \"category\": \"" << jsonEscape(f.category) << "\",\n"
            << "      \"context\": \"" << jsonEscape(f.context)  << "\",\n"
            << "      \"snippet\": \"" << jsonEscape(f.snippet)  << "\",\n"
            << "      \"value_loss\": " << (f.literalLoss.empty()
                                             ? "null"
                                             : "\"" + jsonEscape(f.literalLoss) + "\"")
            << ",\n"
            << "      \"fix\": \""     << jsonEscape(f.fix) << "\"\n"
            << "    }" << (i + 1 < findings.size() ? "," : "") << "\n";
    }

    // Summary with category breakdown
    llvm::outs()
        << "  ],\n"
        << "  \"summary\": {\n"
        << "    \"high\": "   << high   << ",\n"
        << "    \"medium\": " << medium << ",\n"
        << "    \"total\": "  << (high + medium) << ",\n"
        << "    \"by_category\": {\n"
        << "      \"Float to Float\":              " << cFloatToFloat.load()       << ",\n"
        << "      \"Float to Signed Int\":         " << cFloatToSigned.load()      << ",\n"
        << "      \"Float to Unsigned Int\":       " << cFloatToUnsigned.load()    << ",\n"
        << "      \"Float to Bool\":               " << cFloatToBool.load()        << ",\n"
        << "      \"Signed to Signed (narrow)\":   " << cSignedToSigned.load()     << ",\n"
        << "      \"Unsigned to Unsigned (narrow)\":" << cUnsignedToUnsigned.load()<< ",\n"
        << "      \"Signed to Unsigned\":          " << cSignedToUnsigned.load()   << ",\n"
        << "      \"Unsigned to Signed\":          " << cUnsignedToSigned.load()   << ",\n"
        << "      \"Int to Bool\":                 " << cIntToBool.load()          << "\n"
        << "    }\n"
        << "  }\n"
        << "}\n";
}

static void printSummaryText() {
    int high   = 0, medium = 0;
    for (const auto &f : gFindings)
        if (f.risk == "HIGH") ++high; else ++medium;
    int total = high + medium;

    llvm::outs()
        << "══════════════════════════════════════════════════\n"
        << "  ANALYSIS SUMMARY\n"
        << "══════════════════════════════════════════════════\n"
        << "  HIGH risk findings   : " << high   << "\n"
        << "  MEDIUM risk findings : " << medium << "\n"
        << "  Total reported       : " << total  << "\n"
        << "  (LOW findings suppressed; safe widenings ignored)\n"
        << "\n"
        << "  CONVERSION CATEGORY BREAKDOWN\n"
        << "  ─────────────────────────────────────────────────\n"
        << "  Float → Float (precision)   : " << cFloatToFloat.load()        << "\n"
        << "  Float → Signed Int          : " << cFloatToSigned.load()       << "\n"
        << "  Float → Unsigned Int        : " << cFloatToUnsigned.load()     << "\n"
        << "  Float → Bool                : " << cFloatToBool.load()         << "\n"
        << "  Signed → Signed (narrow)    : " << cSignedToSigned.load()      << "\n"
        << "  Unsigned → Unsigned (narrow): " << cUnsignedToUnsigned.load()  << "\n"
        << "  Signed → Unsigned           : " << cSignedToUnsigned.load()    << "\n"
        << "  Unsigned → Signed           : " << cUnsignedToSigned.load()    << "\n"
        << "  Int/Uint → Bool             : " << cIntToBool.load()           << "\n"
        << "══════════════════════════════════════════════════\n";
}

// ═══════════════════════════════════════════════════════════════════════════
//  main
// ═══════════════════════════════════════════════════════════════════════════
int main(int argc, const char **argv) {

    auto EP = CommonOptionsParser::create(argc, argv, ToolCat);
    if (!EP) { llvm::errs() << EP.takeError(); return 1; }

    CommonOptionsParser &op = EP.get();
    ClangTool tool(op.getCompilations(), op.getSourcePathList());

    MatchFinder finder;
    CastHandler handler;
    finder.addMatcher(implicitCastExpr().bind("cast"), &handler);

    int ret = tool.run(newFrontendActionFactory(&finder).get());

    // Output all findings in chosen format
    bool jsonMode = (OptFormat.getValue() == "json");

    if (jsonMode) {
        printJson(gFindings);
    } else {
        printText(gFindings);
        printSummaryText();
    }

    return ret;
}

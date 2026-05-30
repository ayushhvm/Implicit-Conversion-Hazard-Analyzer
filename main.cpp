/**
 * Implicit Conversion Hazard Analyzer
 *
 * A Clang LibTooling-based static analysis tool that detects risky implicit
 * type conversions in C/C++ source files and classifies them by risk level.
 *
 * Risk Levels:
 *   HIGH   (score >= 8) – e.g. double→int in a loop condition
 *   MEDIUM (score >= 4) – e.g. double→_Bool in an if condition
 *   LOW    (score < 4)  – typically harmless widening conversions (suppressed)
 *
 * Build:
 *   mkdir build && cd build
 *   cmake -DCMAKE_PREFIX_PATH="$(brew --prefix llvm)" ..
 *   make -j$(nproc)
 *
 * Usage:
 *   ./build/analyzer <source.cpp> -- -std=c++17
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

using namespace clang;
using namespace clang::tooling;
using namespace clang::ast_matchers;

// ---------------------------------------------------------------------------
// CLI category
// ---------------------------------------------------------------------------

static llvm::cl::OptionCategory MyToolCategory("Implicit Conversion Analyzer Options");
static llvm::cl::extrahelp CommonHelp(CommonOptionsParser::HelpMessage);
static llvm::cl::extrahelp MoreHelp(
    "\nExample usage:\n"
    "  ./build/analyzer test.cpp -- -std=c++17\n\n"
    "Risk levels:\n"
    "  HIGH   - Conversion likely to cause data loss or logical bugs\n"
    "  MEDIUM - Conversion may hide bugs; explicit cast recommended\n"
    "  LOW    - Benign widening conversions (suppressed by default)\n\n"
);

// ---------------------------------------------------------------------------
// Global summary counters (thread-safe)
// ---------------------------------------------------------------------------
static std::atomic<int> gHighCount{0};
static std::atomic<int> gMediumCount{0};

// ---------------------------------------------------------------------------
// Helper: check if a type string represents a floating-point type
// ---------------------------------------------------------------------------
static bool isFloatingType(const std::string &t) {
    return t == "double" || t == "float" || t == "long double";
}

// ---------------------------------------------------------------------------
// Helper: check if a type string represents an integer type
// ---------------------------------------------------------------------------
static bool isIntegerType(const std::string &t) {
    return t == "int" || t == "unsigned int" || t == "long" || t == "long long"
        || t == "unsigned long" || t == "unsigned long long" || t == "short"
        || t == "unsigned short" || t == "char" || t == "unsigned char"
        || t == "signed char" || t == "_Bool";
}

// ---------------------------------------------------------------------------
// Helper: determine base risk score for a type pair
//   Returns -1 if the conversion is not considered risky (should be filtered)
// ---------------------------------------------------------------------------
static int baseRiskScore(const std::string &from, const std::string &to) {
    // Floating-point → integer: precision loss
    if (isFloatingType(from) && isIntegerType(to) && to != "_Bool") return 4;

    // Floating-point / integer → _Bool: implicit truthiness check
    if (to == "_Bool") return 3;

    // Narrowing integer conversions
    if ((from == "long long" || from == "long") && to == "int")  return 3;
    if ((from == "long long" || from == "long") && to == "short") return 3;
    if (from == "int" && to == "short")  return 2;
    if (from == "int" && to == "char")   return 3;
    if (from == "short" && to == "char") return 2;

    // double → float: precision loss
    if (from == "double" && to == "float") return 2;

    // Signed ↔ Unsigned of same width: sign confusion
    if (from == "int" && to == "unsigned int")   return 2;
    if (from == "unsigned int" && to == "int")   return 2;
    if (from == "long" && to == "unsigned long") return 2;
    if (from == "unsigned long" && to == "long") return 2;

    // Not interesting
    return -1;
}

// ---------------------------------------------------------------------------
// Helper: produce a fix suggestion for a type pair
// ---------------------------------------------------------------------------
static std::string fixSuggestion(const std::string &from,
                                 const std::string &to,
                                 const std::string &context) {
    if (to == "_Bool") {
        if (isFloatingType(from))
            return "Use explicit comparison: (" + from + "_var != 0.0)";
        return "Use explicit comparison: (value != 0)";
    }
    if (isFloatingType(from) && isIntegerType(to)) {
        return "Use explicit cast: static_cast<" + to + ">(value), "
               "or change loop bound to integer type";
    }
    if (from == "double" && to == "float") {
        return "Use explicit cast: static_cast<float>(value) — "
               "or promote variable to double";
    }
    if ((from == "long long" || from == "long") &&
        (to == "int" || to == "short")) {
        return "Ensure value fits in " + to + "; use explicit cast: "
               "static_cast<" + to + ">(value)";
    }
    if (from == "int" && to == "char") {
        return "Ensure value is in [-128, 127]; use explicit cast: "
               "static_cast<char>(value)";
    }
    if ((from == "unsigned int" && to == "int") ||
        (from == "int" && to == "unsigned int")) {
        return "Use same signedness or add a bounds check before conversion";
    }
    return "Use explicit cast to make intent clear";
}

// ---------------------------------------------------------------------------
// CastHandler – MatchFinder callback
// ---------------------------------------------------------------------------
class CastHandler : public MatchFinder::MatchCallback {
public:
    void run(const MatchFinder::MatchResult &Result) override {

        const auto *cast = Result.Nodes.getNodeAs<ImplicitCastExpr>("cast");
        if (!cast) return;

        SourceLocation loc = cast->getExprLoc();

        // Only analyze the main user file, skip system headers
        if (!loc.isValid() ||
            !Result.SourceManager->isWrittenInMainFile(loc))
            return;

        QualType fromType = cast->getSubExpr()->getType();
        QualType toType   = cast->getType();

        std::string from = fromType.getAsString();
        std::string to   = toType.getAsString();

        // ----------------------------------------------------------------
        // FILTERS – skip noise
        // ----------------------------------------------------------------

        // Same type after canonicalization
        if (from == to) return;

        // Array-to-pointer decay
        if (from.find('[') != std::string::npos &&
            to.find('*') != std::string::npos)
            return;

        // Function pointer conversions
        if (from.find('(') != std::string::npos ||
            to.find('(') != std::string::npos)
            return;

        // Pure widening: int/short/char → double/long/long long  (safe)
        if (from == "int" && to == "double")      return;
        if (from == "int" && to == "long")        return;
        if (from == "int" && to == "long long")   return;
        if (from == "float" && to == "double")    return;
        if (from == "short" && to == "int")       return;
        if (from == "char" && to == "int")        return;

        // Pointer / enum / other non-scalar conversions
        if (to.find('*') != std::string::npos) return;
        if (from.find("enum") != std::string::npos) return;

        // ----------------------------------------------------------------
        // BASE RISK SCORE from type pair
        // ----------------------------------------------------------------
        int score = baseRiskScore(from, to);
        if (score < 0) return;   // not a risky pair

        // ----------------------------------------------------------------
        // CONTEXT DETECTION – walk up the parent chain
        // ----------------------------------------------------------------
        std::string context = "unknown";

        const Stmt *current = cast;
        for (int i = 0; i < 25; i++) {

            auto parents = Result.Context->getParents(*current);
            if (parents.empty()) break;

            const Stmt *parentStmt = parents[0].get<Stmt>();
            if (!parentStmt) break;

            // Skip transparent wrappers
            if (isa<ImplicitCastExpr>(parentStmt) ||
                isa<ExprWithCleanups>(parentStmt) ||
                isa<ParenExpr>(parentStmt)         ||
                isa<CStyleCastExpr>(parentStmt)) {
                current = parentStmt;
                continue;
            }

            // For-loop condition
            if (const ForStmt *fs = dyn_cast<ForStmt>(parentStmt)) {
                const Expr *cond = fs->getCond();
                // Cast is in the condition if cond subtree contains it
                if (cond) {
                    context = "loop_condition";
                    break;
                }
            }

            // While-loop condition
            if (const WhileStmt *ws = dyn_cast<WhileStmt>(parentStmt)) {
                const Expr *cond = ws->getCond();
                if (cond) {
                    context = "loop_condition";
                    break;
                }
            }

            // Do-while condition
            if (const DoStmt *ds = dyn_cast<DoStmt>(parentStmt)) {
                const Expr *cond = ds->getCond();
                if (cond) {
                    context = "loop_condition";
                    break;
                }
            }

            // If condition
            if (const IfStmt *ifs = dyn_cast<IfStmt>(parentStmt)) {
                const Expr *cond = ifs->getCond();
                if (cond) {
                    context = "if_condition";
                    break;
                }
            }

            // Return statement
            if (isa<ReturnStmt>(parentStmt)) {
                context = "return_value";
                break;
            }

            // Function call argument
            if (isa<CallExpr>(parentStmt)) {
                context = "function_argument";
                break;
            }

            // Ternary operator condition
            if (const ConditionalOperator *co =
                    dyn_cast<ConditionalOperator>(parentStmt)) {
                // If the cast is the condition, it's riskier
                if (co->getCond() == current || co->getCond() == cast) {
                    context = "ternary_condition";
                    break;
                }
                context = "ternary_branch";
                break;
            }

            // Assignment or binary expression
            if (isa<BinaryOperator>(parentStmt)) {
                context = "assignment_or_expression";
                break;        // ← BUG FIX: was missing break in original
            }

            // Variable declaration initializer (DeclStmt wraps VarDecl)
            if (isa<DeclStmt>(parentStmt)) {
                context = "variable_initialization";
                break;
            }

            current = parentStmt;
        }

        // Also check Decl parents (VarDecl initializer: `int x = 3.7`)
        // VarDecl is not a Stmt so it won't appear in the Stmt parent chain
        if (context == "unknown") {
            const Stmt *cur2 = cast;
            for (int i = 0; i < 10; i++) {
                auto parents = Result.Context->getParents(*cur2);
                if (parents.empty()) break;
                // Check if parent is a VarDecl
                if (const VarDecl *vd = parents[0].get<VarDecl>()) {
                    (void)vd;
                    context = "variable_initialization";
                    break;
                }
                // Keep walking through Stmt wrappers
                const Stmt *ps = parents[0].get<Stmt>();
                if (!ps) break;
                if (isa<ImplicitCastExpr>(ps) || isa<ParenExpr>(ps)) {
                    cur2 = ps;
                    continue;
                }
                break;
            }
        }

        // ----------------------------------------------------------------
        // CONTEXT SCORE MODIFIER
        // ----------------------------------------------------------------
        if (context == "loop_condition")          score += 6;
        else if (context == "if_condition")       score += 3;
        else if (context == "ternary_condition")  score += 4;
        else if (context == "return_value")       score += 3;
        else if (context == "function_argument")  score += 2;
        else if (context == "assignment_or_expression")  score += 2;
        else if (context == "variable_initialization")   score += 2;
        // "unknown" gets no bonus

        // ----------------------------------------------------------------
        // RISK LEVEL
        // ----------------------------------------------------------------
        std::string risk;
        if      (score >= 8) risk = "HIGH";
        else if (score >= 4) risk = "MEDIUM";
        else                 risk = "LOW";

        // Suppress LOW findings to reduce noise
        if (risk == "LOW") return;

        // ----------------------------------------------------------------
        // FIX SUGGESTION
        // ----------------------------------------------------------------
        std::string fix = fixSuggestion(from, to, context);

        // ----------------------------------------------------------------
        // LOCATION (file:line:col)
        // ----------------------------------------------------------------
        auto &SM     = *Result.SourceManager;
        unsigned line = SM.getSpellingLineNumber(loc);
        unsigned col  = SM.getSpellingColumnNumber(loc);
        std::string file = SM.getFilename(loc).str();

        // ----------------------------------------------------------------
        // UPDATE COUNTERS
        // ----------------------------------------------------------------
        if (risk == "HIGH")   ++gHighCount;
        else if (risk == "MEDIUM") ++gMediumCount;

        // ----------------------------------------------------------------
        // OUTPUT
        // ----------------------------------------------------------------
        llvm::outs() << "╔══════════════════════════════════════════════╗\n";
        llvm::outs() << "  [" << risk << " RISK]\n";
        llvm::outs() << "  Location : " << file << ":" << line << ":" << col << "\n";
        llvm::outs() << "  Conversion: " << from << " → " << to << "\n";
        llvm::outs() << "  Context  : " << context << "\n";
        llvm::outs() << "  Score    : " << score << "\n";
        llvm::outs() << "  Fix      : " << fix << "\n";
        llvm::outs() << "╚══════════════════════════════════════════════╝\n\n";
    }
};

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main(int argc, const char **argv) {

    auto ExpectedParser =
        CommonOptionsParser::create(argc, argv, MyToolCategory);

    if (!ExpectedParser) {
        llvm::errs() << ExpectedParser.takeError();
        return 1;
    }

    CommonOptionsParser &optionsParser = ExpectedParser.get();

    ClangTool tool(optionsParser.getCompilations(),
                   optionsParser.getSourcePathList());

    MatchFinder finder;
    CastHandler handler;

    // Match every ImplicitCastExpr in the translation unit
    finder.addMatcher(
        implicitCastExpr().bind("cast"),
        &handler
    );

    int result = tool.run(newFrontendActionFactory(&finder).get());

    // -----------------------------------------------------------------------
    // SUMMARY REPORT
    // -----------------------------------------------------------------------
    int total = gHighCount + gMediumCount;
    llvm::outs() << "══════════════════════════════════════════════════\n";
    llvm::outs() << "  ANALYSIS SUMMARY\n";
    llvm::outs() << "══════════════════════════════════════════════════\n";
    llvm::outs() << "  HIGH risk findings   : " << gHighCount.load() << "\n";
    llvm::outs() << "  MEDIUM risk findings : " << gMediumCount.load() << "\n";
    llvm::outs() << "  Total reported       : " << total << "\n";
    llvm::outs() << "  (LOW risk findings are suppressed)\n";
    llvm::outs() << "══════════════════════════════════════════════════\n";

    return result;
}

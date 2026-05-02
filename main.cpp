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

using namespace clang;
using namespace clang::tooling;
using namespace clang::ast_matchers;

static llvm::cl::OptionCategory MyToolCategory("Implicit Analyzer");

class CastHandler : public MatchFinder::MatchCallback {
public:
    void run(const MatchFinder::MatchResult &Result) override {

        const auto *cast = Result.Nodes.getNodeAs<ImplicitCastExpr>("cast");
        if (!cast) return;

        SourceLocation loc = cast->getExprLoc();

        // Only analyze user file
        if (!loc.isValid() ||
            !Result.SourceManager->isWrittenInMainFile(loc))
            return;

        QualType fromType = cast->getSubExpr()->getType();
        QualType toType = cast->getType();

        std::string from = fromType.getAsString();
        std::string to = toType.getAsString();

        // ---------------- FILTER ----------------

        if (from == to) return;

        if (from.find("[") != std::string::npos && to.find("*") != std::string::npos)
            return;

        if (from.find("(") != std::string::npos || to.find("(") != std::string::npos)
            return;

        if (from == "int" && to == "double") return;

        // ---------------- CONTEXT DETECTION ----------------

std::string context = "unknown";

const Stmt *current = cast;

for (int i = 0; i < 20; i++) {

    auto parents = Result.Context->getParents(*current);
    if (parents.empty()) break;

    const Stmt *parentStmt = parents[0].get<Stmt>();
    if (!parentStmt) break;

    // Skip wrappers
    if (isa<ImplicitCastExpr>(parentStmt) ||
        isa<ExprWithCleanups>(parentStmt) ||
        isa<ParenExpr>(parentStmt)) {
        current = parentStmt;
        continue;
    }

    // 🔥 CRITICAL: check loop CONDITION specifically
    if (const ForStmt *fs = dyn_cast<ForStmt>(parentStmt)) {
        const Expr *cond = fs->getCond();
        if (cond && cond->IgnoreParenImpCasts()->contains(cast)) {
            context = "loop";
            break;
        }
    }

    if (const WhileStmt *ws = dyn_cast<WhileStmt>(parentStmt)) {
        const Expr *cond = ws->getCond();
        if (cond && cond->IgnoreParenImpCasts()->contains(cast)) {
            context = "loop";
            break;
        }
    }

    // If condition
    if (const IfStmt *ifs = dyn_cast<IfStmt>(parentStmt)) {
        const Expr *cond = ifs->getCond();
        if (cond && cond->IgnoreParenImpCasts()->contains(cast)) {
            context = "if_condition";
            break;
        }
    }

    // Function argument
    if (isa<CallExpr>(parentStmt)) {
        context = "function_argument";
        break;
    }

    // Assignment
    if (isa<BinaryOperator>(parentStmt)) {
        context = "assignment_or_expression";
    }

    current = parentStmt;
}
        // ---------------- RISK SCORING ----------------

        int score = 0;

        if (from == "double" && to == "int") score += 4;
        if (to == "_Bool") score += 3;

        if (context == "loop") score += 6;
        else if (context == "if_condition") score += 3;
        else if (context == "function_argument") score += 2;
        else if (context == "assignment_or_expression") score += 2;

        std::string risk;
        if (score >= 8) risk = "HIGH";
        else if (score >= 4) risk = "MEDIUM";
        else risk = "LOW";

        // ---------------- FIX ----------------

        std::string fix = "No suggestion";

        if (from == "double" && to == "int") {
            fix = "Use explicit cast: static_cast<int>(value)";
        }
        else if (to == "_Bool") {
            fix = "Use explicit comparison (value != 0)";
        }

        // ---------------- LOCATION ----------------

        auto &SM = *Result.SourceManager;
        unsigned line = SM.getSpellingLineNumber(loc);
        std::string file = SM.getFilename(loc).str();

        // ---------------- OUTPUT ----------------

        if (risk == "LOW") return;

        llvm::outs() << "====================================\n";
        llvm::outs() << "[" << risk << " RISK]\n";
        llvm::outs() << "Location: " << file << ":" << line << "\n";
        llvm::outs() << "Conversion: " << from << " → " << to << "\n";
        llvm::outs() << "Context: " << context << "\n";
        llvm::outs() << "Fix: " << fix << "\n";
        llvm::outs() << "====================================\n\n";
    }
};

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

    finder.addMatcher(
        implicitCastExpr().bind("cast"),
        &handler
    );

    return tool.run(newFrontendActionFactory(&finder).get());
}

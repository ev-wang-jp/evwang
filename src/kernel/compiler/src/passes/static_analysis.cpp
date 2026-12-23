#include "static_analysis.h"
#include <unordered_set>
#include <iostream>
#include <functional>

namespace wlang {

struct VarInfo {
    std::string name;
    int line;
    bool read = false;
};

static void collectReadVars(const Expr* e, std::unordered_set<std::string>& reads) {
    if (!e) return;
    if (e->kind == ExprKind::Var) reads.insert(e->name);
    collectReadVars(e->lhs.get(), reads);
    collectReadVars(e->rhs.get(), reads);
    collectReadVars(e->operand.get(), reads);
    for (auto& a : e->args) collectReadVars(a.get(), reads);
    collectReadVars(e->target.get(), reads);
    collectReadVars(e->castSrc.get(), reads);
    collectReadVars(e->base.get(), reads);
    collectReadVars(e->index.get(), reads);
    collectReadVars(e->object.get(), reads);
    for (auto& a : e->allocArgs) collectReadVars(a.get(), reads);
    collectReadVars(e->chanCap.get(), reads);
    collectReadVars(e->recvChan.get(), reads);
}

static void analyzeStmt(const Stmt* s, std::unordered_set<std::string>& reads) {
    if (!s) return;
    collectReadVars(s->expr.get(), reads);
    collectReadVars(s->init.get(), reads);
    for (auto& it : s->printItems) collectReadVars(it.get(), reads);
    collectReadVars(s->retExpr.get(), reads);
    collectReadVars(s->cond.get(), reads);
    analyzeStmt(s->thenBranch.get(), reads);
    analyzeStmt(s->elseBranch.get(), reads);
    collectReadVars(s->loopCond.get(), reads);
    analyzeStmt(s->loopBody.get(), reads);
    analyzeStmt(s->forInit.get(), reads);
    collectReadVars(s->forUpdate.get(), reads);
    for (auto& it : s->body) analyzeStmt(it.get(), reads);
    collectReadVars(s->throwCode.get(), reads);
    collectReadVars(s->throwValue.get(), reads);
    analyzeStmt(s->tryBody.get(), reads);
    for (auto& it : s->catchBodies) analyzeStmt(it.get(), reads);
    analyzeStmt(s->finallyBody.get(), reads);
    analyzeStmt(s->unsafeBody.get(), reads);
    collectReadVars(s->sendChan.get(), reads);
    collectReadVars(s->sendValue.get(), reads);
    for (auto& it : s->goArgs) collectReadVars(it.get(), reads);
    collectReadVars(s->gcExpr.get(), reads);
}

static void analyzeFn(const FnDecl& fn) {
    if (fn.isExtern || !fn.body) return;

    std::unordered_set<std::string> reads;
    analyzeStmt(fn.body.get(), reads);

    std::vector<VarInfo> locals;
    std::function<void(const Stmt*)> collectLets = [&](const Stmt* s) {
        if (!s) return;
        if (s->kind == StmtKind::LetStmt) {
            locals.push_back({s->letName, s->line});
        }
        collectLets(s->thenBranch.get());
        collectLets(s->elseBranch.get());
        collectLets(s->loopBody.get());
        collectLets(s->forInit.get());
        for (auto& it : s->body) collectLets(it.get());
        collectLets(s->tryBody.get());
        for (auto& it : s->catchBodies) collectLets(it.get());
        collectLets(s->finallyBody.get());
        collectLets(s->unsafeBody.get());
    };
    collectLets(fn.body.get());

    for (auto& lv : locals) {
        if (!reads.count(lv.name)) {
            std::cerr << "[warn] " << fn.name << ":" << lv.line
                      << " variable '" << lv.name << "' is assigned but never used\n";
        }
    }
}

void staticAnalysis(Module& m) {
    for (auto& fn : m.funcs) {
        analyzeFn(fn);
    }
}

} // namespace wlang
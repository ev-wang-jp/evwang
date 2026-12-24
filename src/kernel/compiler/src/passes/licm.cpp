#include "licm.h"
#include <unordered_set>

namespace wlang {

static void collectModifiedVars(const Stmt* s, std::unordered_set<std::string>& vars) {
    if (!s) return;
    if (s->kind == StmtKind::LetStmt) {
        vars.insert(s->letName);
    }
    if (s->kind == StmtKind::ExprStmt && s->expr && s->expr->kind == ExprKind::Assign) {
        if (s->expr->target && s->expr->target->kind == ExprKind::Var) {
            vars.insert(s->expr->target->name);
        }
    }
    collectModifiedVars(s->thenBranch.get(), vars);
    collectModifiedVars(s->elseBranch.get(), vars);
    collectModifiedVars(s->loopBody.get(), vars);
    for (auto& it : s->body) collectModifiedVars(it.get(), vars);
    collectModifiedVars(s->tryBody.get(), vars);
    for (auto& it : s->catchBodies) collectModifiedVars(it.get(), vars);
    collectModifiedVars(s->finallyBody.get(), vars);
    collectModifiedVars(s->unsafeBody.get(), vars);
}

static bool exprDependsOn(const Expr* e, const std::unordered_set<std::string>& vars) {
    if (!e) return false;
    if (e->kind == ExprKind::Var && vars.count(e->name)) return true;
    if (exprDependsOn(e->lhs.get(), vars)) return true;
    if (exprDependsOn(e->rhs.get(), vars)) return true;
    if (exprDependsOn(e->operand.get(), vars)) return true;
    for (auto& a : e->args) if (exprDependsOn(a.get(), vars)) return true;
    if (exprDependsOn(e->target.get(), vars)) return true;
    if (exprDependsOn(e->castSrc.get(), vars)) return true;
    if (exprDependsOn(e->base.get(), vars)) return true;
    if (exprDependsOn(e->index.get(), vars)) return true;
    if (exprDependsOn(e->object.get(), vars)) return true;
    if (exprDependsOn(e->ternCond.get(), vars)) return true;
    if (exprDependsOn(e->ternThen.get(), vars)) return true;
    if (exprDependsOn(e->ternElse.get(), vars)) return true;
    for (auto& a : e->allocArgs) if (exprDependsOn(a.get(), vars)) return true;
    if (exprDependsOn(e->chanCap.get(), vars)) return true;
    if (exprDependsOn(e->recvChan.get(), vars)) return true;
    return false;
}

static void processStmt(Stmt* s, std::vector<StmtPtr>* parentBody) {
    if (!s) return;

    processStmt(s->thenBranch.get(), nullptr);
    processStmt(s->elseBranch.get(), nullptr);

    if (s->kind == StmtKind::WhileStmt || s->kind == StmtKind::ForStmt) {
        Stmt* loopBody = s->kind == StmtKind::WhileStmt ? s->loopBody.get() : s->loopBody.get();
        Expr* loopCond = s->kind == StmtKind::WhileStmt ? s->loopCond.get() : s->loopCond.get();

        std::unordered_set<std::string> modified;
        collectModifiedVars(loopBody, modified);
        if (loopCond) {
            if (loopCond->kind == ExprKind::Var) modified.insert(loopCond->name);
        }

        if (loopBody && loopBody->kind == StmtKind::Block && parentBody) {
            std::vector<StmtPtr> invariantStmts;
            std::vector<StmtPtr> remaining;
            for (auto& st : loopBody->body) {
                if (st->kind == StmtKind::LetStmt && st->init &&
                    !exprDependsOn(st->init.get(), modified)) {
                    invariantStmts.push_back(std::move(st));
                } else {
                    remaining.push_back(std::move(st));
                }
            }
            if (!invariantStmts.empty()) {
                int insertPos = 0;
                for (auto& st : *parentBody) {
                    if (st.get() == s) break;
                    insertPos++;
                }
                for (auto& inv : invariantStmts) {
                    parentBody->insert(parentBody->begin() + insertPos, std::move(inv));
                    insertPos++;
                }
                loopBody->body = std::move(remaining);
            }
        }
    }

    if (s->kind == StmtKind::Block) {
        size_t n = s->body.size();
        for (size_t i = 0; i < n; i++) {
            if (i >= s->body.size()) break;
            processStmt(s->body[i].get(), &s->body);
            n = s->body.size();
        }
    }
}

void loopInvariantCodeMotion(Module& m) {
    for (auto& fn : m.funcs) {
        if (fn.isExtern || !fn.body) continue;
        processStmt(fn.body.get(), nullptr);
    }
}

} // namespace wlang
#include "deadstore.h"
#include <set>
#include <string>

namespace wlang {

static void collectReadVars(Expr* e, std::set<std::string>& reads) {
    if (!e) return;
    switch (e->kind) {
        case ExprKind::Var:
            reads.insert(e->name);
            break;
        case ExprKind::Bin:
            collectReadVars(e->lhs.get(), reads);
            collectReadVars(e->rhs.get(), reads);
            break;
        case ExprKind::Unary:
            collectReadVars(e->operand.get(), reads);
            break;
        case ExprKind::Index:
            collectReadVars(e->base.get(), reads);
            collectReadVars(e->index.get(), reads);
            break;
        case ExprKind::Cast:
            collectReadVars(e->castSrc.get(), reads);
            break;
        case ExprKind::Call:
            for (auto& a : e->args) collectReadVars(a.get(), reads);
            break;
        case ExprKind::Assign:
            collectReadVars(e->rhs.get(), reads);
            if (e->target && e->target->kind != ExprKind::Var) {
                collectReadVars(e->target.get(), reads);
            }
            break;
        case ExprKind::Member:
            collectReadVars(e->object.get(), reads);
            break;
        case ExprKind::MethodCall:
            collectReadVars(e->object.get(), reads);
            for (auto& a : e->args) collectReadVars(a.get(), reads);
            break;
        case ExprKind::GcNew:
            for (auto& a : e->allocArgs) collectReadVars(a.get(), reads);
            break;
        case ExprKind::ChanRecv:
            collectReadVars(e->base.get(), reads);
            break;
        case ExprKind::GoCall:
            for (auto& a : e->args) collectReadVars(a.get(), reads);
            break;
        default: break;
    }
}

static void collectBlockReads(std::vector<StmtPtr>& stmts, std::set<std::string>& reads) {
    for (auto& s : stmts) {
        if (!s) continue;
        switch (s->kind) {
            case StmtKind::Block:
                collectBlockReads(s->body, reads);
                break;
            case StmtKind::IfStmt:
                if (s->cond) collectReadVars(s->cond.get(), reads);
                if (s->thenBranch) collectBlockReads(s->thenBranch->body, reads);
                if (s->elseBranch) collectBlockReads(s->elseBranch->body, reads);
                break;
            case StmtKind::WhileStmt:
                if (s->loopCond) collectReadVars(s->loopCond.get(), reads);
                if (s->loopBody) collectBlockReads(s->loopBody->body, reads);
                break;
            case StmtKind::ForStmt:
                if (s->forInit) collectBlockReads(s->forInit->body, reads);
                if (s->loopCond) collectReadVars(s->loopCond.get(), reads);
                if (s->forUpdate) collectReadVars(s->forUpdate.get(), reads);
                if (s->loopBody) collectBlockReads(s->loopBody->body, reads);
                break;
            case StmtKind::LetStmt:
                if (s->init) collectReadVars(s->init.get(), reads);
                break;
            case StmtKind::ExprStmt:
                if (s->expr) collectReadVars(s->expr.get(), reads);
                break;
            case StmtKind::ReturnStmt:
                if (s->retExpr) collectReadVars(s->retExpr.get(), reads);
                break;
            case StmtKind::ChanSendStmt:
                if (s->sendChan) collectReadVars(s->sendChan.get(), reads);
                if (s->sendValue) collectReadVars(s->sendValue.get(), reads);
                break;
            case StmtKind::TryStmt:
                if (s->tryBody) collectBlockReads(s->tryBody->body, reads);
                for (auto& c : s->catchBodies) {
                    if (c) collectBlockReads(c->body, reads);
                }
                if (s->finallyBody) collectBlockReads(s->finallyBody->body, reads);
                break;
            case StmtKind::ThrowStmt:
                if (s->throwCode) collectReadVars(s->throwCode.get(), reads);
                if (s->throwValue) collectReadVars(s->throwValue.get(), reads);
                break;
            case StmtKind::GoStmt:
                for (auto& a : s->goArgs) collectReadVars(a.get(), reads);
                break;
            case StmtKind::GcStmt:
                if (s->gcExpr) collectReadVars(s->gcExpr.get(), reads);
                break;
            case StmtKind::UnsafeStmt:
                if (s->unsafeBody) collectBlockReads(s->unsafeBody->body, reads);
                break;
            default: break;
        }
    }
}

static void cleanBlock(std::vector<StmtPtr>& stmts, std::set<std::string>& allReads) {
    for (size_t i = 0; i < stmts.size(); i++) {
        Stmt* s = stmts[i].get();
        if (!s) continue;

        switch (s->kind) {
            case StmtKind::Block:
                cleanBlock(s->body, allReads);
                break;
            case StmtKind::IfStmt:
                if (s->thenBranch) cleanBlock(s->thenBranch->body, allReads);
                if (s->elseBranch) cleanBlock(s->elseBranch->body, allReads);
                break;
            case StmtKind::WhileStmt:
                if (s->loopBody) cleanBlock(s->loopBody->body, allReads);
                break;
            case StmtKind::ForStmt:
                if (s->loopBody) cleanBlock(s->loopBody->body, allReads);
                break;
            case StmtKind::LetStmt: {
                if (s->arraySize > 0) break;
                if (!s->init) break;
                if (allReads.count(s->letName) == 0) {
                    s->init.reset();
                }
                break;
            }
            case StmtKind::TryStmt:
                if (s->tryBody) cleanBlock(s->tryBody->body, allReads);
                for (auto& c : s->catchBodies) {
                    if (c) cleanBlock(c->body, allReads);
                }
                if (s->finallyBody) cleanBlock(s->finallyBody->body, allReads);
                break;
            case StmtKind::UnsafeStmt:
                if (s->unsafeBody) cleanBlock(s->unsafeBody->body, allReads);
                break;
            default: break;
        }
    }
}

void eliminateDeadStores(Module& m) {
    for (auto& fn : m.funcs) {
        if (!fn.body) continue;
        std::set<std::string> allReads;
        collectBlockReads(fn.body->body, allReads);
        cleanBlock(fn.body->body, allReads);
    }
}

} // namespace wlang
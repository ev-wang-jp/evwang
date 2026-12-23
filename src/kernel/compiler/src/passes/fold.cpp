#include "fold.h"

namespace wlang {

static Expr* foldBin(Expr* e) {
    if (e->kind != ExprKind::Bin) return e;
    if (!e->lhs || !e->rhs) return e;
    if (e->lhs->kind != ExprKind::IntLit || e->rhs->kind != ExprKind::IntLit) return e;

    long long a = (long long)e->lhs->ival;
    long long b = (long long)e->rhs->ival;
    long long r = 0;

    switch (e->op) {
        case Tok::Plus:  r = a + b; break;
        case Tok::Minus: r = a - b; break;
        case Tok::Star2:  r = a * b; break;
        case Tok::Slash: if (b != 0) r = a / b; break;
        case Tok::Percent: if (b != 0) r = a % b; break;
        case Tok::Shl: r = a << b; break;
        case Tok::Shr: r = a >> b; break;
        case Tok::Amp:   r = a & b; break;
        case Tok::BitOr:  r = a | b; break;
        case Tok::BitXor: r = a ^ b; break;
        case Tok::EqEq:  r = (a == b) ? 1 : 0; break;
        case Tok::NotEq: r = (a != b) ? 1 : 0; break;
        case Tok::Lt:    r = (a < b) ? 1 : 0; break;
        case Tok::Gt:    r = (a > b) ? 1 : 0; break;
        case Tok::Le:    r = (a <= b) ? 1 : 0; break;
        case Tok::Ge:    r = (a >= b) ? 1 : 0; break;
        default: return e;
    }

    e->kind = ExprKind::IntLit;
    e->ival = (unsigned long long)r;
    e->str.clear();
    e->lhs.reset();
    e->rhs.reset();
    e->op = Tok::Unk;
    return e;
}

static void foldExpr(Expr* e) {
    if (!e) return;
    switch (e->kind) {
        case ExprKind::Bin:
            foldExpr(e->lhs.get());
            foldExpr(e->rhs.get());
            foldBin(e);
            break;
        case ExprKind::Index:
            foldExpr(e->base.get());
            foldExpr(e->index.get());
            break;
        case ExprKind::Call:
            for (auto& a : e->args) foldExpr(a.get());
            break;
        case ExprKind::Cast:
            foldExpr(e->castSrc.get());
            break;
        case ExprKind::Member:
            foldExpr(e->object.get());
            break;
        case ExprKind::GoCall:
            for (auto& a : e->goArgs) foldExpr(a.get());
            break;
        default: break;
    }
}

static void foldStmt(Stmt* s) {
    if (!s) return;
    switch (s->kind) {
        case StmtKind::LetStmt:
            if (s->init) foldExpr(s->init.get());
            break;
        case StmtKind::ReturnStmt:
            if (s->retExpr) foldExpr(s->retExpr.get());
            break;
        case StmtKind::IfStmt:
            foldExpr(s->cond.get());
            foldStmt(s->thenBranch.get());
            foldStmt(s->elseBranch.get());
            break;
        case StmtKind::WhileStmt:
            foldExpr(s->loopCond.get());
            foldStmt(s->loopBody.get());
            break;
        case StmtKind::ForStmt:
            if (s->forInit) foldStmt(s->forInit.get());
            if (s->loopCond) foldExpr(s->loopCond.get());
            if (s->forUpdate) foldExpr(s->forUpdate.get());
            foldStmt(s->loopBody.get());
            break;
        case StmtKind::ExprStmt:
            if (s->expr) foldExpr(s->expr.get());
            break;
        case StmtKind::Block:
            for (auto& st : s->body) foldStmt(st.get());
            break;
        case StmtKind::TryStmt:
            if (s->tryBody) foldStmt(s->tryBody.get());
            for (auto& c : s->catchBodies) foldStmt(c.get());
            if (s->finallyBody) foldStmt(s->finallyBody.get());
            break;
        case StmtKind::ThrowStmt:
            if (s->throwCode) foldExpr(s->throwCode.get());
            if (s->throwValue) foldExpr(s->throwValue.get());
            break;
        case StmtKind::ChanSendStmt:
            if (s->sendChan) foldExpr(s->sendChan.get());
            if (s->sendValue) foldExpr(s->sendValue.get());
            break;
        case StmtKind::GoStmt:
            for (auto& a : s->goArgs) foldExpr(a.get());
            break;
        case StmtKind::GcStmt:
            if (s->gcExpr) foldExpr(s->gcExpr.get());
            break;
        default: break;
    }
}

void foldConstants(Module& m) {
    for (auto& fn : m.funcs) {
        if (fn.body) foldStmt(fn.body.get());
    }
}

} // namespace wlang
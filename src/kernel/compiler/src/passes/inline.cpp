#include "inline.h"
#include <unordered_map>

namespace wlang {

using SubstMap = std::unordered_map<std::string, const Expr*>;

static ExprPtr cloneExpr(const Expr* e, const SubstMap& sm);
static ExprPtr cloneExprPtr(const ExprPtr& p, const SubstMap& sm) {
    return p ? cloneExpr(p.get(), sm) : nullptr;
}

static ExprPtr cloneExpr(const Expr* e, const SubstMap& sm) {
    auto r = std::make_unique<Expr>();
    r->kind = e->kind;
    r->ival = e->ival;
    r->dval = e->dval;
    r->isFloatLit = e->isFloatLit;
    r->str = e->str;
    r->name = e->name;
    r->op = e->op;
    r->lhs = cloneExprPtr(e->lhs, sm);
    r->rhs = cloneExprPtr(e->rhs, sm);
    r->operand = cloneExprPtr(e->operand, sm);
    r->callee = e->callee;
    for (auto& a : e->args) r->args.push_back(cloneExprPtr(a, sm));
    r->isExtern = e->isExtern;
    r->target = cloneExprPtr(e->target, sm);
    r->castType = e->castType;
    r->castSrc = cloneExprPtr(e->castSrc, sm);
    r->base = cloneExprPtr(e->base, sm);
    r->index = cloneExprPtr(e->index, sm);
    r->object = cloneExprPtr(e->object, sm);
    r->member = e->member;
    r->allocType = e->allocType;
    for (auto& a : e->allocArgs) r->allocArgs.push_back(cloneExprPtr(a, sm));
    r->chanElemType = e->chanElemType;
    r->chanCap = cloneExprPtr(e->chanCap, sm);
    r->recvChan = cloneExprPtr(e->recvChan, sm);
    r->goCallee = e->goCallee;
    for (auto& a : e->goArgs) r->goArgs.push_back(cloneExprPtr(a, sm));

    if (e->kind == ExprKind::Var) {
        auto it = sm.find(e->name);
        if (it != sm.end()) {
            return cloneExpr(it->second, {});
        }
    }
    return r;
}

static bool isTrivialFn(const FnDecl& fn) {
    if (fn.isExtern || fn.typeParams.size() > 0) return false;
    if (!fn.body) return false;
    if (fn.body->kind != StmtKind::Block) return false;
    if (fn.body->body.size() != 1) return false;
    auto& st = fn.body->body[0];
    if (st->kind != StmtKind::ReturnStmt) return false;
    if (!st->retExpr) return false;
    return true;
}

static void processExpr(Expr* e, const std::unordered_map<std::string, const FnDecl*>& trivialFns) {
    if (!e) return;

    processExpr(e->lhs.get(), trivialFns);
    processExpr(e->rhs.get(), trivialFns);
    processExpr(e->operand.get(), trivialFns);
    for (auto& a : e->args) processExpr(a.get(), trivialFns);
    processExpr(e->target.get(), trivialFns);
    processExpr(e->castSrc.get(), trivialFns);
    processExpr(e->base.get(), trivialFns);
    processExpr(e->index.get(), trivialFns);
    processExpr(e->object.get(), trivialFns);
    for (auto& a : e->allocArgs) processExpr(a.get(), trivialFns);
    processExpr(e->chanCap.get(), trivialFns);
    processExpr(e->recvChan.get(), trivialFns);
    for (auto& a : e->goArgs) processExpr(a.get(), trivialFns);

    if (e->kind == ExprKind::Call) {
        auto it = trivialFns.find(e->callee);
        if (it != trivialFns.end()) {
            const FnDecl* fn = it->second;
            SubstMap sm;
            for (size_t i = 0; i < fn->params.size() && i < e->args.size(); i++) {
                sm[fn->params[i].name] = e->args[i].get();
            }
            Expr* retExpr = fn->body->body[0]->retExpr.get();
            auto cloned = cloneExpr(retExpr, sm);
            e->kind = cloned->kind;
            e->ival = cloned->ival;
            e->dval = cloned->dval;
            e->isFloatLit = cloned->isFloatLit;
            e->str = cloned->str;
            e->name = cloned->name;
            e->op = cloned->op;
            e->lhs = std::move(cloned->lhs);
            e->rhs = std::move(cloned->rhs);
            e->operand = std::move(cloned->operand);
            e->callee = cloned->callee;
            e->args = std::move(cloned->args);
            e->isExtern = cloned->isExtern;
            e->target = std::move(cloned->target);
            e->castType = cloned->castType;
            e->castSrc = std::move(cloned->castSrc);
            e->base = std::move(cloned->base);
            e->index = std::move(cloned->index);
            e->object = std::move(cloned->object);
            e->member = cloned->member;
            e->allocType = cloned->allocType;
            e->allocArgs = std::move(cloned->allocArgs);
            e->chanElemType = cloned->chanElemType;
            e->chanCap = std::move(cloned->chanCap);
            e->recvChan = std::move(cloned->recvChan);
            e->goCallee = cloned->goCallee;
            e->goArgs = std::move(cloned->goArgs);
        }
    }
}

static void processStmt(Stmt* s, const std::unordered_map<std::string, const FnDecl*>& trivialFns) {
    if (!s) return;
    processExpr(s->expr.get(), trivialFns);
    processExpr(s->init.get(), trivialFns);
    for (auto& it : s->printItems) processExpr(it.get(), trivialFns);
    processExpr(s->retExpr.get(), trivialFns);
    processExpr(s->cond.get(), trivialFns);
    processStmt(s->thenBranch.get(), trivialFns);
    processStmt(s->elseBranch.get(), trivialFns);
    processExpr(s->loopCond.get(), trivialFns);
    processStmt(s->loopBody.get(), trivialFns);
    processStmt(s->forInit.get(), trivialFns);
    processExpr(s->forUpdate.get(), trivialFns);
    for (auto& it : s->body) processStmt(it.get(), trivialFns);
    processExpr(s->throwCode.get(), trivialFns);
    processExpr(s->throwValue.get(), trivialFns);
    processStmt(s->tryBody.get(), trivialFns);
    for (auto& it : s->catchBodies) processStmt(it.get(), trivialFns);
    processStmt(s->finallyBody.get(), trivialFns);
    processStmt(s->unsafeBody.get(), trivialFns);
    processExpr(s->sendChan.get(), trivialFns);
    processExpr(s->sendValue.get(), trivialFns);
    for (auto& it : s->goArgs) processExpr(it.get(), trivialFns);
    processExpr(s->gcExpr.get(), trivialFns);
}

void inlineFunctions(Module& m) {
    std::unordered_map<std::string, const FnDecl*> trivialFns;
    for (auto& fn : m.funcs) {
        if (isTrivialFn(fn)) {
            trivialFns[fn.name] = &fn;
        }
    }
    if (trivialFns.empty()) return;

    for (auto& fn : m.funcs) {
        if (fn.isExtern) continue;
        processStmt(fn.body.get(), trivialFns);
    }
    for (auto& init : m.globalInit) {
        processStmt(init.get(), trivialFns);
    }
}

} // namespace wlang
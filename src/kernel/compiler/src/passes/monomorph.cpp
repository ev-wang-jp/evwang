#include "monomorph.h"
#include <unordered_map>
#include <functional>

namespace wlang {

using SubstMap = std::unordered_map<std::string, Type>;

static Type substType(const Type& t, const SubstMap& sm) {
    if (t.kind == TypeKind::Obj) {
        auto it = sm.find(t.objName);
        if (it != sm.end()) return it->second;
    }
    return t;
}

static ExprPtr cloneExpr(const Expr* e, const SubstMap& sm);

static ExprPtr cloneExprPtr(const ExprPtr& p, const SubstMap& sm) {
    return p ? cloneExpr(p.get(), sm) : nullptr;
}

static ExprPtr cloneExpr(const Expr* e, const SubstMap& sm) {
    if (!e) return nullptr;
    auto r = std::make_unique<Expr>();
    r->kind = e->kind;
    r->type = substType(e->type, sm);
    r->line = e->line;
    r->ival = e->ival;
    r->str = e->str;
    r->name = e->name;
    r->op = e->op;
    r->lhs = cloneExprPtr(e->lhs, sm);
    r->rhs = cloneExprPtr(e->rhs, sm);
    r->unop = e->unop;
    r->operand = cloneExprPtr(e->operand, sm);
    r->callee = e->callee;
    for (auto& a : e->args) r->args.push_back(cloneExprPtr(a, sm));
    r->isExtern = e->isExtern;
    r->target = cloneExprPtr(e->target, sm);
    r->castType = substType(e->castType, sm);
    r->castSrc = cloneExprPtr(e->castSrc, sm);
    r->base = cloneExprPtr(e->base, sm);
    r->index = cloneExprPtr(e->index, sm);
    r->object = cloneExprPtr(e->object, sm);
    r->member = e->member;
    r->allocType = substType(e->allocType, sm);
    for (auto& a : e->allocArgs) r->allocArgs.push_back(cloneExprPtr(a, sm));
    r->chanElemType = e->chanElemType;
    r->chanCap = cloneExprPtr(e->chanCap, sm);
    r->recvChan = cloneExprPtr(e->recvChan, sm);
    r->goCallee = e->goCallee;
    for (auto& a : e->goArgs) r->goArgs.push_back(cloneExprPtr(a, sm));
    return r;
}

static StmtPtr cloneStmt(const Stmt* s, const SubstMap& sm);

static StmtPtr cloneStmtPtr(const StmtPtr& p, const SubstMap& sm) {
    return p ? cloneStmt(p.get(), sm) : nullptr;
}

static StmtPtr cloneStmt(const Stmt* s, const SubstMap& sm) {
    if (!s) return nullptr;
    auto r = std::make_unique<Stmt>();
    r->kind = s->kind;
    r->line = s->line;
    r->expr = cloneExprPtr(s->expr, sm);
    r->letType = substType(s->letType, sm);
    r->hasType = s->hasType;
    r->letName = s->letName;
    r->init = cloneExprPtr(s->init, sm);
    r->arraySize = s->arraySize;
    for (auto& it : s->printItems) r->printItems.push_back(cloneExprPtr(it, sm));
    r->retExpr = cloneExprPtr(s->retExpr, sm);
    r->cond = cloneExprPtr(s->cond, sm);
    r->thenBranch = cloneStmtPtr(s->thenBranch, sm);
    r->elseBranch = cloneStmtPtr(s->elseBranch, sm);
    r->loopCond = cloneExprPtr(s->loopCond, sm);
    r->loopBody = cloneStmtPtr(s->loopBody, sm);
    r->forInit = cloneStmtPtr(s->forInit, sm);
    r->forUpdate = cloneExprPtr(s->forUpdate, sm);
    for (auto& it : s->body) r->body.push_back(cloneStmtPtr(it, sm));
    r->isForInitExpr = s->isForInitExpr;
    r->throwCode = cloneExprPtr(s->throwCode, sm);
    r->throwValue = cloneExprPtr(s->throwValue, sm);
    r->tryBody = cloneStmtPtr(s->tryBody, sm);
    r->catchVarNames = s->catchVarNames;
    for (auto& it : s->catchCodeFilter) r->catchCodeFilter.push_back(cloneExprPtr(it, sm));
    for (auto& it : s->catchBodies) r->catchBodies.push_back(cloneStmtPtr(it, sm));
    r->finallyBody = cloneStmtPtr(s->finallyBody, sm);
    r->unsafeBody = cloneStmtPtr(s->unsafeBody, sm);
    r->sendChan = cloneExprPtr(s->sendChan, sm);
    r->sendValue = cloneExprPtr(s->sendValue, sm);
    r->goCallee = s->goCallee;
    for (auto& it : s->goArgs) r->goArgs.push_back(cloneExprPtr(it, sm));
    r->gcSub = s->gcSub;
    r->gcExpr = cloneExprPtr(s->gcExpr, sm);
    return r;
}

static std::string mangle(const std::string& name, const std::vector<Type>& concrete) {
    std::string n = name;
    for (auto& t : concrete) {
        n += "@";
        n += t.name();
    }
    return n;
}

void monomorphize(Module& m) {
    // 索引泛型函数
    std::unordered_map<std::string, FnDecl*> genericFns;
    for (auto& fn : m.funcs) {
        if (!fn.typeParams.empty()) genericFns[fn.name] = &fn;
    }
    if (genericFns.empty()) return;

    std::vector<FnDecl> additions;

    // 遍历所有函数体内的调用点
    for (auto& fn : m.funcs) {
        // 递归收集并替换调用
        std::function<void(Expr*)> fixExpr = [&](Expr* e) {
            if (!e) return;
            switch (e->kind) {
                case ExprKind::Call: {
                    auto it = genericFns.find(e->callee);
                    if (it != genericFns.end()) {
                        FnDecl* proto = it->second;
                        // 用实参类型推断类型实参
                        SubstMap sm;
                        std::vector<Type> concrete;
                        for (size_t i = 0; i < proto->typeParams.size(); i++) {
                            Type ct;
                            if (i < e->args.size()) ct = e->args[i]->type;
                            sm[proto->typeParams[i]] = ct;
                            concrete.push_back(ct);
                        }
                        std::string mangled = mangle(proto->name, concrete);
                        // 克隆函数
                        FnDecl inst;
                        inst.name = mangled;
                        inst.isExport = false;
                        inst.isExtern = false;
                        inst.variadic = proto->variadic;
                        inst.retType = substType(proto->retType, sm);
                        inst.retDeclared = proto->retDeclared;
                        for (auto& p : proto->params) {
                            Param np;
                            np.type = substType(p.type, sm);
                            np.name = p.name;
                            np.isArray = p.isArray;
                            inst.params.push_back(np);
                        }
                        inst.body = cloneStmtPtr(proto->body, sm);
                        inst.line = proto->line;
                        additions.push_back(std::move(inst));
                        e->callee = mangled;
                    }
                    for (auto& a : e->args) fixExpr(a.get());
                    break;
                }
                case ExprKind::Bin:
                    fixExpr(e->lhs.get()); fixExpr(e->rhs.get()); break;
                case ExprKind::Unary: fixExpr(e->operand.get()); break;
                case ExprKind::Index: fixExpr(e->base.get()); fixExpr(e->index.get()); break;
                case ExprKind::Cast: fixExpr(e->castSrc.get()); break;
                case ExprKind::Member: fixExpr(e->object.get()); break;
                case ExprKind::GoCall: for (auto& a : e->goArgs) fixExpr(a.get()); break;
                default: break;
            }
        };
        std::function<void(Stmt*)> fixStmt = [&](Stmt* s) {
            if (!s) return;
            switch (s->kind) {
                case StmtKind::LetStmt: if (s->init) fixExpr(s->init.get()); break;
                case StmtKind::ReturnStmt: if (s->retExpr) fixExpr(s->retExpr.get()); break;
                case StmtKind::IfStmt: fixExpr(s->cond.get()); fixStmt(s->thenBranch.get()); fixStmt(s->elseBranch.get()); break;
                case StmtKind::WhileStmt: fixExpr(s->loopCond.get()); fixStmt(s->loopBody.get()); break;
                case StmtKind::ForStmt:
                    if (s->forInit) fixStmt(s->forInit.get());
                    if (s->loopCond) fixExpr(s->loopCond.get());
                    if (s->forUpdate) fixExpr(s->forUpdate.get());
                    fixStmt(s->loopBody.get());
                    break;
                case StmtKind::ExprStmt: if (s->expr) fixExpr(s->expr.get()); break;
                case StmtKind::Block: for (auto& st : s->body) fixStmt(st.get()); break;
                case StmtKind::TryStmt:
                    if (s->tryBody) fixStmt(s->tryBody.get());
                    for (auto& c : s->catchBodies) fixStmt(c.get());
                    if (s->finallyBody) fixStmt(s->finallyBody.get());
                    break;
                case StmtKind::ThrowStmt: if (s->throwCode) fixExpr(s->throwCode.get()); if (s->throwValue) fixExpr(s->throwValue.get()); break;
                case StmtKind::ChanSendStmt: if (s->sendChan) fixExpr(s->sendChan.get()); if (s->sendValue) fixExpr(s->sendValue.get()); break;
                case StmtKind::GoStmt: for (auto& a : s->goArgs) fixExpr(a.get()); break;
                case StmtKind::GcStmt: if (s->gcExpr) fixExpr(s->gcExpr.get()); break;
                default: break;
            }
        };
        if (fn.body) fixStmt(fn.body.get());
    }

    for (auto& a : additions) m.funcs.push_back(std::move(a));
}

} // namespace wlang
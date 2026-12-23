#include "codegen.h"
#include <algorithm>
#include <cmath>

namespace wlang {

std::string A64Codegen::freshLabel(const std::string& prefix) {
    static int counter = 0;
    return "." + prefix + "_" + std::to_string(counter++);
}
void A64Codegen::openScope() { scopes_.emplace_back(); }
void A64Codegen::closeScope() { scopes_.pop_back(); }

int A64Codegen::allocLocal() {
    int off = -16 - nextLocalOff_;
    nextLocalOff_ += 16;
    if (nextLocalOff_ > frameSize_) frameSize_ = nextLocalOff_;
    return off;
}

LocalInfo* A64Codegen::findVar(const std::string& name) {
    for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
        auto f = it->find(name);
        if (f != it->end()) return &f->second;
    }
    return nullptr;
}

int A64Codegen::lookupLocal(const std::string& name) {
    auto* li = findVar(name);
    return li ? li->offset : 0;
}

std::string A64Codegen::labelOf(const std::string& fn) {
    return std::string(".fn_") + fn;
}

void A64Codegen::collectFuncSignatures(Module& m) {
    for (auto& fn : m.funcs) {
        A64FnInfo fi;
        fi.ret = fn.retType;
        fi.isExtern = fn.isExtern;
        fi.isVariadic = fn.variadic;
        fi.paramCount = (int)fn.params.size();
        funcs_[fn.name] = fi;
    }
}

bool A64Codegen::generateNative(Module& m, A64Emitter& emitter, std::string& err) {
    em = &emitter;
    err_ = "";
    collectFuncSignatures(m);

    emitter.startSection(".text", 16);
    emitter.defineLabel("_start");

    emitter.emitMovImm(A64Emitter::X0, 0);
    emitter.emitMovImm(A64Emitter::X8, 93);
    emitter.put32(0xD4000001u);

    return true;
}

void A64Codegen::genFn(FnDecl& fn) {
    curFn_ = fn.name;
    frameSize_ = 0;
    nextLocalOff_ = 0;
    scopes_.clear();
    scopes_.emplace_back();
    loopLabels_.clear();

    em->defineLabel(labelOf(fn.name));

    int paramsOnReg = std::min(8, (int)fn.params.size());
    int paramsOnStack = (int)fn.params.size() - paramsOnReg;

    for (int i = 0; i < paramsOnReg; i++) {
        LocalInfo li;
        li.offset = allocLocal();
        scopes_.back()[fn.params[i].name] = li;
    }

    if (fn.body) {
        genStmt(fn.body.get());
    }
}

void A64Codegen::genStmt(Stmt* s) {
    if (!s) return;
    switch (s->kind) {
    case StmtKind::Block:
        openScope();
        for (auto& st : s->body) genStmt(st.get());
        closeScope();
        break;
    case StmtKind::ExprStmt:
        if (s->expr) genExpr(s->expr.get());
        break;
    case StmtKind::LetStmt: {
        LocalInfo li;
        li.offset = allocLocal();
        scopes_.back()[s->letName] = li;
        if (s->init) {
            genExpr(s->init.get());
            em->emitSturReg(A64Emitter::X0, A64Emitter::SP, li.offset);
        } else {
            em->emitMovImm(A64Emitter::X0, 0);
            em->emitSturReg(A64Emitter::X0, A64Emitter::SP, li.offset);
        }
        break;
    }
    case StmtKind::ReturnStmt:
        if (s->retExpr) genExpr(s->retExpr.get());
        break;
    case StmtKind::IfStmt: {
        auto endLabel = freshLabel("endif");
        auto elseLabel = freshLabel("else");
        genExpr(s->cond.get());
        em->emitCmpImm(A64Emitter::X0, 0);
        if (s->elseBranch) {
            em->emitBeq(elseLabel);
            genStmt(s->thenBranch.get());
            em->emitB(endLabel);
            em->defineLabel(elseLabel);
            genStmt(s->elseBranch.get());
        } else {
            em->emitBeq(endLabel);
            genStmt(s->thenBranch.get());
        }
        em->defineLabel(endLabel);
        break;
    }
    case StmtKind::WhileStmt: {
        auto beginLabel = freshLabel("while");
        auto endLabel = freshLabel("wend");
        loopLabels_.push_back({ beginLabel, endLabel });
        openScope();
        em->defineLabel(beginLabel);
        genExpr(s->loopCond.get());
        em->emitCmpImm(A64Emitter::X0, 0);
        em->emitBeq(endLabel);
        genStmt(s->loopBody.get());
        em->emitB(beginLabel);
        em->defineLabel(endLabel);
        closeScope();
        loopLabels_.pop_back();
        break;
    }
    case StmtKind::ForStmt: {
        auto beginLabel = freshLabel("for");
        auto endLabel = freshLabel("forend");
        openScope();
        if (s->forInit) genStmt(s->forInit.get());
        em->defineLabel(beginLabel);
        if (s->loopCond) {
            genExpr(s->loopCond.get());
            em->emitCmpImm(A64Emitter::X0, 0);
            em->emitBeq(endLabel);
        }
        genStmt(s->loopBody.get());
        if (s->forUpdate) genExpr(s->forUpdate.get());
        em->emitB(beginLabel);
        em->defineLabel(endLabel);
        closeScope();
        break;
    }
    default: break;
    }
}

void A64Codegen::loadVar(const std::string& name) {
    auto* li = findVar(name);
    if (li) {
        em->emitLdurReg(A64Emitter::X0, A64Emitter::SP, li->offset);
    }
}

void A64Codegen::storeToVar(const std::string& name) {
    auto* li = findVar(name);
    if (li) {
        em->emitSturReg(A64Emitter::X0, A64Emitter::SP, li->offset);
    }
}

void A64Codegen::genExpr(Expr* e) {
    if (!e) { em->emitMovImm(A64Emitter::X0, 0); return; }
    switch (e->kind) {
    case ExprKind::IntLit:
        em->emitMovImm(A64Emitter::X0, (uint64_t)e->ival);
        break;
    case ExprKind::StrLit:
        em->emitMovImm(A64Emitter::X0, 0);
        break;
    case ExprKind::Var:
        loadVar(e->name);
        break;
    case ExprKind::Bin: {
        genExpr(e->lhs.get());
        em->emitSturReg(A64Emitter::X0, A64Emitter::SP, -nextLocalOff_ - 24);
        genExpr(e->rhs.get());
        em->emitLdurReg(A64Emitter::X1, A64Emitter::SP, -nextLocalOff_ - 24);
        switch (e->op) {
        case Tok::Plus:  em->emitAddReg(A64Emitter::X0, A64Emitter::X1, A64Emitter::X0); break;
        case Tok::Minus: em->emitSubReg(A64Emitter::X0, A64Emitter::X1, A64Emitter::X0); break;
        case Tok::Star:  em->emitMulReg(A64Emitter::X0, A64Emitter::X1, A64Emitter::X0); break;
        case Tok::EqEq:
        case Tok::NotEq:
        case Tok::Lt:
        case Tok::Gt:
        case Tok::Le:
        case Tok::Ge: {
            em->emitCmpReg(A64Emitter::X1, A64Emitter::X0);
            auto skip = freshLabel("cmpend");
            auto done = freshLabel("cmpdone");
            em->emitMovImm(A64Emitter::X0, 0);
            em->emitB(done);
            em->defineLabel(skip);
            em->emitMovImm(A64Emitter::X0, 1);
            em->defineLabel(done);
            break;
        }
        default: break;
        }
        break;
    }
    case ExprKind::Unary: {
        genExpr(e->operand.get());
        if (e->unop == Tok::Minus) {
            em->emitMovImm(A64Emitter::X1, 0);
            em->emitSubReg(A64Emitter::X0, A64Emitter::X1, A64Emitter::X0);
        }
        break;
    }
    case ExprKind::Assign: {
        genExpr(e->rhs.get());
        storeToVar(e->target->name);
        break;
    }
    case ExprKind::Call: {
        int n = (int)e->args.size();
        int saveOff = -nextLocalOff_ - 16;
        for (int i = 0; i < n; i++) {
            genExpr(e->args[i].get());
            em->emitSturReg(A64Emitter::X0, A64Emitter::SP, saveOff - i * 16);
        }
        for (int i = 0; i < std::min(n, 8); i++) {
            int reg = A64Emitter::X0 + i;
            em->emitLdurReg(reg, A64Emitter::SP, saveOff - i * 16);
        }
        em->emitBl(labelOf(e->callee));
        break;
    }
    case ExprKind::Cast:
        genExpr(e->castSrc.get());
        break;
    default:
        em->emitMovImm(A64Emitter::X0, 0);
        break;
    }
}

} // namespace wlang
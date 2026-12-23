#include "codegen.h"
#include "../../frontend/lexer.h"  // TEMP: remove if unused
#include <cstdlib>
#include <cstdio>
#include <iostream>
#include <functional>
#include <set>
#include <algorithm>


namespace wlang {

std::string Codegen::freshLabel(const std::string& prefix) {
    return ".L" + prefix + "_" + std::to_string(scratch_++);
}

void Codegen::openScope() { scopes_.emplace_back(); }
void Codegen::closeScope() { scopes_.pop_back(); }

int Codegen::allocLocal() {
    nextLocalOff_ -= 8;
    return nextLocalOff_;
}

void Codegen::collectFuncSignatures(Module& m) {
    for (auto& fn : m.funcs) {
        FnInfo f;
        f.ret = fn.retType;
        f.isExtern = fn.isExtern;
        f.isVariadic = fn.variadic;
        f.paramCount = (int)fn.params.size();
        funcs_[fn.name] = f;
    }
    auto ensure = [&](const char* n) {
        if (funcs_.count(n) == 0) { FnInfo f; f.isExtern = true; funcs_[n] = f; }
    };
    ensure("printf"); ensure("puts"); ensure("malloc"); ensure("free");
    ensure("exit"); ensure("memset"); ensure("strlen"); ensure("strcmp");
    ensure("memcpy"); ensure("sprintf"); ensure("snprintf");
}

LocalInfo* Codegen::findVar(const std::string& name) {
    for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
        auto f = it->find(name);
        if (f != it->end()) return &f->second;
    }
    return nullptr;
}

std::string Codegen::labelOf(const std::string& fn) { return fn; }

static bool isMainArgcArgv(const FnDecl& fn) {
    return fn.name == "main" && !fn.isExtern &&
           fn.params.size() == 2 &&
           fn.params[0].type.kind == TypeKind::W32 &&
           fn.params[1].type.kind == TypeKind::Ptr;
}

static int countLetStmts(Stmt* s) {
    if (!s) return 0;
    switch (s->kind) {
        case StmtKind::Block: {
            int n = 0;
            for (auto& st : s->body) n += countLetStmts(st.get());
            return n;
        }
        case StmtKind::IfStmt: {
            int n = countLetStmts(s->thenBranch.get());
            if (s->elseBranch) n += countLetStmts(s->elseBranch.get());
            return n;
        }
        case StmtKind::WhileStmt:
            return countLetStmts(s->loopBody.get());
        case StmtKind::ForStmt: {
            int n = 0;
            if (s->forInit) n += countLetStmts(s->forInit.get());
            n += countLetStmts(s->loopBody.get());
            return n;
        }
        case StmtKind::LetStmt:
            return 1;
        default:
            return 0;
    }
}

void Codegen::genFn(FnDecl& fn) {
    curFn_ = fn.name;
    curFnUnsigned_ = fn.retType.isUnsigned();
    frameSize_ = 0;
    nextLocalOff_ = 0;
    scopes_.clear();
    loopLabels_.clear();
    openScope();

    int preLets = fn.body ? countLetStmts(fn.body.get()) : 0;

    if (win64_ && fn.name == "main" && isMainArgcArgv(fn)) {
        stringLits_.push_back({".LmainCRT_main", ""});
    }

    em->defineLabel(labelOf(fn.name));
    em->emitPush(RBP);
    em->emitMovRegReg(RBP, RSP);

    const char* argregsSysV[6] = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};
    const char* argregsWin64[4] = {"rcx", "rdx", "r8", "r9"};
    const int nReg = win64_ ? 4 : 6;
    const char* const* argregs = win64_ ? (const char* const*)argregsWin64 : (const char* const*)argregsSysV;

    std::vector<int> paramOffsets;
    for (size_t i = 0; i < fn.params.size(); i++) {
        int off;
        if (win64_ && i >= (size_t)nReg) {
            off = 8 * (int)i + 16;
        } else {
            off = allocLocal();
        }
        LocalInfo info; info.offset = off; info.isParam = true;
        info.type = fn.params[i].type;
        scopes_.back()[fn.params[i].name] = info;
        paramOffsets.push_back(off);
    }

    int letStartOff = nextLocalOff_;

    nextLocalOff_ -= (preLets * 8);
    frameSize_ = -nextLocalOff_;
    frameSize_ = (frameSize_ + MAX_CALL_DEPTH * CALL_BUF_SIZE + 15) & ~15;

    nextLocalOff_ = letStartOff;

    if (frameSize_ > 0) {
        em->emitSubRegImm64(RSP, frameSize_);
    }

    for (size_t i = 0; i < fn.params.size() && i < (size_t)nReg; i++) {
        int srcReg = McEmitter::regNum(argregs[i]);
        em->emitMovMemReg64(RBP, paramOffsets[i], srcReg);
    }

    if (fn.body) genStmt(fn.body.get());

    std::string retLabel = ".Lret_" + curFn_;
    em->defineLabel(retLabel);

    if (win64_ && fn.name == "main") {
        em->emitMovRegReg(RSP, RBP);
        em->emitPop(RBP);
        em->emitRet();
    } else {
        em->emitMovRegReg(RSP, RBP);
        em->emitPop(RBP);
        em->emitRet();
    }
}

void Codegen::genStmt(Stmt* s) {
    if (!s) return;
    switch (s->kind) {
        case StmtKind::Block: {
            openScope();
            for (auto& st : s->body) genStmt(st.get());
            closeScope();
            break;
        }
        case StmtKind::ExprStmt:
            if (s->expr) genExpr(s->expr.get());
            break;
        case StmtKind::LetStmt: {
            int off = allocLocal();
            LocalInfo info; info.offset = off;
            info.type = s->letType;
            info.isArray = s->arraySize > 0;
            scopes_.back()[s->letName] = info;
            if (s->init) {
                genExpr(s->init.get());
                em->emitMovMemReg64(RBP, off, RAX);
            } else {
                em->emitMovEaxImm(0);
                em->emitMovMemReg64(RBP, off, RAX);
            }
            break;
        }
        case StmtKind::ReturnStmt: {
            if (s->retExpr) genExpr(s->retExpr.get());
            else em->emitXorEaxEax();
            em->emitJmp(".Lret_" + curFn_);
            break;
        }
        case StmtKind::IfStmt: {
            std::string lElse = freshLabel("else");
            std::string lEnd = freshLabel("endif");
            genExpr(s->cond.get());
            em->emitTestRegReg64(RAX, RAX);
            em->emitJz(lElse);
            genStmt(s->thenBranch.get());
            em->emitJmp(lEnd);
            em->defineLabel(lElse);
            if (s->elseBranch) genStmt(s->elseBranch.get());
            em->defineLabel(lEnd);
            break;
        }
        case StmtKind::WhileStmt: {
            std::string lTop = freshLabel("while_top");
            std::string lEnd = freshLabel("while_end");
            openScope();
            loopLabels_.push_back({lEnd, lTop});
            em->defineLabel(lTop);
            genExpr(s->loopCond.get());
            em->emitTestRegReg64(RAX, RAX);
            em->emitJz(lEnd);
            genStmt(s->loopBody.get());
            em->emitJmp(lTop);
            em->defineLabel(lEnd);
            loopLabels_.pop_back();
            closeScope();
            break;
        }
        case StmtKind::ForStmt: {
            std::string lTop = freshLabel("for_top");
            std::string lEnd = freshLabel("for_end");
            std::string lUpd = freshLabel("for_upd");
            openScope();
            if (s->forInit) genStmt(s->forInit.get());
            loopLabels_.push_back({lEnd, lUpd});
            em->defineLabel(lTop);
            if (s->loopCond) {
                genExpr(s->loopCond.get());
                em->emitTestRegReg64(RAX, RAX);
                em->emitJz(lEnd);
            }
            genStmt(s->loopBody.get());
            em->defineLabel(lUpd);
            if (s->forUpdate) genExpr(s->forUpdate.get());
            em->emitJmp(lTop);
            em->defineLabel(lEnd);
            loopLabels_.pop_back();
            closeScope();
            break;
        }
        case StmtKind::BreakStmt: {
            if (!loopLabels_.empty()) em->emitJmp(loopLabels_.back().first);
            break;
        }
        case StmtKind::ContinueStmt: {
            if (!loopLabels_.empty()) em->emitJmp(loopLabels_.back().second);
            break;
        }
        case StmtKind::PrintStmt: genPrint(s); break;
        default: break;
    }
}

void Codegen::genPrint(Stmt* s) {
    for (auto& item : s->printItems) {
        if (item->kind == ExprKind::StrLit) {
            std::string lab = ".Lstr" + std::to_string(rdata_++);
            stringLits_.push_back({lab, item->str});
            em->emitLeaRipRel(RAX, lab);
            if (win64_) {
                em->emitMovRegReg(RCX, RAX);
                em->emitSubRegImm64(RSP, 32);
                em->emitCallIndirect("puts");
                em->emitAddRegImm64(RSP, 32);
            } else {
                em->emitMovRegReg(RDI, RAX);
                em->emitCall("puts");
            }
        } else {
            if (intFmt_.empty()) intFmt_ = ".Lfmt_int" + std::to_string(rdata_++);
            genExpr(item.get());
            if (win64_) {
                em->emitMovRegReg(RDX, RAX);
                em->emitLeaRipRel(RAX, intFmt_);
                em->emitMovRegReg(RCX, RAX);
                em->emitSubRegImm64(RSP, 32);
                em->emitCallIndirect("printf");
                em->emitAddRegImm64(RSP, 32);
            } else {
                em->emitMovRegReg(RSI, RAX);
                em->emitLeaRipRel(RAX, intFmt_);
                em->emitMovRegReg(RDI, RAX);
                em->emitXorEaxEax();
                em->emitCall("printf");
            }
        }
    }
}

void Codegen::loadVar(const std::string& name) {
    LocalInfo* li = findVar(name);
    if (li) {
        if (li->isArray) em->emitLeaRegMem(RAX, RBP, li->offset);
        else em->emitMovRegMem64(RAX, RBP, li->offset);
        return;
    }
    auto it = globals_.find(name);
    if (it != globals_.end()) {
        em->emitLeaRipRel(RAX, it->second.label);
        if (!it->second.isArray) {
            em->emitMovRegMem64(RAX, RAX, 0);
        }
        return;
    }
    if (err_.empty()) err_ = "undefined variable '" + name + "' in fn '" + curFn_ + "'";
    em->emitXorEaxEax();
}

void Codegen::storeToVar(const std::string& name) {
    LocalInfo* li = findVar(name);
    if (li) {
        em->emitMovMemReg64(RBP, li->offset, RAX);
        return;
    }
    auto it = globals_.find(name);
    if (it != globals_.end()) {
        em->emitPush(RAX);
        em->emitLeaRipRel(RAX, it->second.label);
        em->emitMovRegReg(RCX, RAX);
        em->emitPop(RAX);
        em->emitMovMemReg64(RCX, 0, RAX);
        return;
    }
    if (err_.empty()) err_ = "undefined variable '" + name + "' in fn '" + curFn_ + "'";
    em->emitNop();
}

Type Codegen::elemTypeOf(Expr* base) {
    if (!base) return Type{};
    Type t;
    if (base->kind == ExprKind::Var) {
        LocalInfo* li = findVar(base->name);
        if (li) t = li->type;
        else {
            auto it = globals_.find(base->name);
            if (it != globals_.end()) t = it->second.type;
            else return Type{};
        }
    } else if (base->kind == ExprKind::Index) {
        t = base->type;
    } else {
        return Type{};
    }
    // 指针/字符串下标访问：wstring/wptr 指向的元素按单字节处理
    if (t.kind == TypeKind::Str || t.kind == TypeKind::Ptr) {
        t.kind = TypeKind::U8;
        t.objName.clear();
    }
    return t;
}

int Codegen::elemSizeOf(const Type& t) {
    int s = t.size();
    return s <= 0 ? 4 : s;
}

void Codegen::genExpr(Expr* e) {
    if (!e) { em->emitXorEaxEax(); return; }
    switch (e->kind) {
        case ExprKind::IntLit:
            em->emitMovRegImm64(RAX, (uint64_t)e->ival);
            break;
        case ExprKind::StrLit: {
            std::string lab = ".Lstr" + std::to_string(rdata_++);
            stringLits_.push_back({lab, e->str});
            em->emitLeaRipRel(RAX, lab);
            break;
        }
        case ExprKind::Var:
            loadVar(e->name);
            break;
        case ExprKind::Index: {
            int es = elemSizeOf(elemTypeOf(e->base.get()));
            genExpr(e->base.get());
            em->emitPush(RAX);
            genExpr(e->index.get());
            if (es != 1) em->emitImulRegImm64(RAX, es);
            em->emitPop(R10);
            em->emitAddRegReg64(RAX, R10);
            if (es == 1) {
                em->emitMovRegMem8(RAX, RAX, 0);
                em->emitMovzxEaxAl();
            } else if (es == 2) {
                em->emitMovRegMem16(RAX, RAX, 0);
                em->emitMovzxEaxAx();
            } else if (es == 4) {
                em->emitMovRegMem32(RAX, RAX, 0);
            } else {
                em->emitMovRegMem64(RAX, RAX, 0);
            }
            break;
        }
        case ExprKind::Bin: {
            // 逻辑与/或：短路求值，结果 0 或 1
            if (e->op == Tok::And || e->op == Tok::Or) {
                std::string lFalse = freshLabel("boolF");
                std::string lEnd = freshLabel("boolE");
                if (e->op == Tok::And) {
                    genExpr(e->lhs.get());
                    em->emitTestRegReg64(RAX, RAX);
                    em->emitJz(lFalse);
                    genExpr(e->rhs.get());
                    em->emitTestRegReg64(RAX, RAX);
                    em->emitJz(lFalse);
                    em->emitMovRegImm64(RAX, 1);
                    em->emitJmp(lEnd);
                    em->defineLabel(lFalse);
                    em->emitXorEaxEax();
                } else {
                    std::string lTrue = freshLabel("boolT");
                    genExpr(e->lhs.get());
                    em->emitTestRegReg64(RAX, RAX);
                    em->emitJnz(lTrue);
                    genExpr(e->rhs.get());
                    em->emitTestRegReg64(RAX, RAX);
                    em->emitJnz(lTrue);
                    em->emitXorEaxEax();
                    em->emitJmp(lEnd);
                    em->defineLabel(lTrue);
                    em->emitMovRegImm64(RAX, 1);
                }
                em->defineLabel(lEnd);
                break;
            }
            genExpr(e->lhs.get());
            em->emitPush(RAX);
            genExpr(e->rhs.get());
            em->emitMovRegReg(RCX, RAX);
            em->emitPop(RAX);
            switch (e->op) {
                case Tok::Plus:  em->emitAddRegReg64(RAX, RCX); break;
                case Tok::Minus: em->emitSubRegReg64(RAX, RCX); break;
                case Tok::Star:  em->emitImulRegReg64(RAX, RCX); break;
                case Tok::Slash:
                    em->emitCqo(); em->emitIdiv64(RCX); break;
                case Tok::Percent:
                    em->emitCqo(); em->emitIdiv64(RCX); em->emitMovRegReg(RAX, RDX); break;
                case Tok::EqEq:
                    em->emitCmpRegReg64(RAX, RCX);
                    em->emitSetE(); em->emitMovzxEaxAl(); break;
                case Tok::NotEq:
                    em->emitCmpRegReg64(RAX, RCX);
                    em->emitSetNE(); em->emitMovzxEaxAl(); break;
                case Tok::Lt:
                    em->emitCmpRegReg64(RAX, RCX);
                    if (curFnUnsigned_) em->emitSetB(); else em->emitSetL();
                    em->emitMovzxEaxAl(); break;
                case Tok::Gt:
                    em->emitCmpRegReg64(RAX, RCX);
                    if (curFnUnsigned_) em->emitSetA(); else em->emitSetG();
                    em->emitMovzxEaxAl(); break;
                case Tok::Le:
                    em->emitCmpRegReg64(RAX, RCX);
                    if (curFnUnsigned_) em->emitSetBE(); else em->emitSetLE();
                    em->emitMovzxEaxAl(); break;
                case Tok::Ge:
                    em->emitCmpRegReg64(RAX, RCX);
                    if (curFnUnsigned_) em->emitSetAE(); else em->emitSetGE();
                    em->emitMovzxEaxAl(); break;
                case Tok::Shl:
                    em->emitMovRegReg(RDX, RCX);
                    em->emitShl64(RAX); break;
                case Tok::Shr:
                    em->emitMovRegReg(RDX, RCX);
                    em->emitShr64(RAX); break;
                case Tok::Amp:  em->emitAndRegReg64(RAX, RCX); break;
                case Tok::BitOr: em->emitOrRegReg64(RAX, RCX); break;
                case Tok::BitXor: em->emitXorRegReg64(RAX, RCX); break;
                default: break;
            }
            break;
        }
        case ExprKind::Unary: {
            if (e->unop == Tok::Minus) {
                genExpr(e->operand.get());
                em->emitNeg64(RAX);
            } else if (e->unop == Tok::Not) {
                genExpr(e->operand.get());
                em->emitTestRegReg64(RAX, RAX);
                em->emitSetE(); em->emitMovzxEaxAl();
            } else if (e->unop == Tok::BitNot) {
                genExpr(e->operand.get());
                em->emitNot64(RAX);
            } else if (e->unop == Tok::Amp) {
                if (e->operand->kind == ExprKind::Var) {
                    LocalInfo* li = findVar(e->operand->name);
                    if (li) em->emitLeaRegMem(RAX, RBP, li->offset);
                    else em->emitXorEaxEax();
                } else em->emitXorEaxEax();
            } else {
                genExpr(e->operand.get());
            }
            break;
        }
        case ExprKind::Assign: {
            if (e->target->kind == ExprKind::Var) {
                genExpr(e->rhs.get());
                storeToVar(e->target->name);
            } else if (e->target->kind == ExprKind::Index) {
                Expr* t = e->target.get();
                int es = elemSizeOf(elemTypeOf(t->base.get()));
                genExpr(e->rhs.get());
                em->emitPush(RAX);
                genExpr(t->base.get());
                em->emitPush(RAX);
                genExpr(t->index.get());
                if (es != 1) em->emitImulRegImm64(RAX, es);
                em->emitPop(R10);
                em->emitAddRegReg64(RAX, R10);
                em->emitPop(R11);
                if (es == 1) em->emitMovMemReg8(RAX, 0, R11);
                else if (es == 2) em->emitMovMemReg16(RAX, 0, R11);
                else if (es == 4) em->emitMovMemReg32(RAX, 0, R11);
                else em->emitMovMemReg64(RAX, 0, R11);
                em->emitMovRegReg(RAX, R11);
            } else {
                genExpr(e->rhs.get());
            }
            break;
        }
        case ExprKind::Cast:
            if (e->castSrc) genExpr(e->castSrc.get());
            else em->emitXorEaxEax();
            break;
        case ExprKind::Call: {
            std::string callee = e->callee;
            int n = (int)e->args.size();
            if (callee == "println") {
                callee = "puts";
                if (n >= 1 && e->args[0]->kind == ExprKind::StrLit) {
                    e->args[0]->str += "\n";
                }
            }
            int memWidth = 0;
            if (callee == "mem8") memWidth = 8;
            else if (callee == "mem16") memWidth = 16;
            else if (callee == "mem32") memWidth = 32;
            else if (callee == "mem64") memWidth = 64;
            if (memWidth > 0) {
                if (n >= 1) genExpr(e->args[0].get());
                else em->emitXorEaxEax();
                if (memWidth == 8) {
                    em->emitMovRegMem8(RAX, RAX, 0);
                    em->emitMovzxEaxAl();
                } else if (memWidth == 16) {
                    em->emitMovRegMem16(RAX, RAX, 0);
                    em->emitMovzxEaxAx();
                } else if (memWidth == 32) {
                    em->emitMovRegMem32(RAX, RAX, 0);
                } else {
                    em->emitMovRegMem64(RAX, RAX, 0);
                }
                break;
            }
            bool isExternCall = false;
            auto fi = funcs_.find(callee);
            if (fi != funcs_.end()) { isExternCall = fi->second.isExtern; }
            else { isExternCall = true; }
            if (win64_) {
                int stackCount = n > 4 ? n - 4 : 0;
                int shadowAlign = (32 + (stackCount > 0 ? stackCount * 8 : 0) + 15) & ~15;
                callDepth_++;
                int callBufOff = -(frameSize_ - (callDepth_ - 1) * CALL_BUF_SIZE);
                for (int i = n - 1; i >= 0; i--) {
                    genExpr(e->args[i].get());
                    em->emitMovMemReg64(RBP, callBufOff + i * 8, RAX);
                }
                em->emitSubRegImm64(RSP, shadowAlign);
                for (int k = 0; k < stackCount; k++) {
                    em->emitMovRegMem64(R10, RBP, callBufOff + (4 + k) * 8);
                    em->emitMovMemReg64(RSP, 32 + k * 8, R10);
                }
                if (n >= 1) em->emitMovRegMem64(RCX, RBP, callBufOff + 0);
                if (n >= 2) em->emitMovRegMem64(RDX, RBP, callBufOff + 8);
                if (n >= 3) em->emitMovRegMem64(R8, RBP, callBufOff + 16);
                if (n >= 4) em->emitMovRegMem64(R9, RBP, callBufOff + 24);
                bool variadic = (fi != funcs_.end() && fi->second.isVariadic);
                if (variadic) em->emitMovEaxImm(0);
                if (win64_ && isExternCall) em->emitCallIndirect(callee);
                else em->emitCall(callee);
                em->emitAddRegImm64(RSP, shadowAlign);
                callDepth_--;
            } else {
                int maxArgs = 6;
                if (n > maxArgs) {
                    if (err_.empty())
                        err_ = "call to '" + callee + "' has " + std::to_string(n) +
                               " args; sysv limit is " + std::to_string(maxArgs);
                    n = maxArgs;
                }
                for (int i = 0; i < n; i++) {
                    genExpr(e->args[i].get());
                    em->emitPush(RAX);
                }
                const char* regs[6] = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};
                for (int i = n - 1; i >= 0; i--) {
                    int reg = McEmitter::regNum(regs[i]);
                    em->emitPop(reg);
                }
                bool variadic = (fi != funcs_.end() && fi->second.isVariadic);
                if (variadic) em->emitMovEaxImm(0);
                em->emitCall(callee);
            }
            break;
        }
        default:
            em->emitXorEaxEax();
            break;
    }
}

bool Codegen::generateNative(Module& m, McEmitter& emitter, std::string& err) {
    err_ = "";
    em = &emitter;
    globals_.clear();
    collectFuncSignatures(m);

    for (auto& gn : m.globalInit) {
        if (!gn || gn->kind != StmtKind::LetStmt) continue;
        std::string label = ".Lg_" + gn->letName;
        globals_[gn->letName] = {label, gn->arraySize > 0, gn->letType};
    }

    em->startSection(".data");
    for (auto& kv : globals_) {
        em->defineLabel(kv.second.label);
        if (kv.second.isArray) {
            auto it = std::find_if(m.globalInit.begin(), m.globalInit.end(),
                [&](StmtPtr& s) { return s && s->kind == StmtKind::LetStmt && s->letName == kv.first; });
            if (it != m.globalInit.end()) {
                int elemSize = (*it)->letType.size();
                int total = (*it)->arraySize * elemSize;
                for (int i = 0; i < total; i++) em->put8(0);
            } else {
                for (int i = 0; i < 8; i++) em->put8(0);
            }
        } else {
            for (int i = 0; i < 8; i++) em->put8(0);
        }
    }

    for (auto& fn : m.funcs) {
        if (fn.isExtern) {
            em->setExtern(fn.name);
            em->addImport(fn.name);
        }
    }

    em->defineLabel(".Largv");
    for (int i = 0; i < 1024; i++) em->put8(0);

    em->startSection(".text");
    {
        std::string mainName;
        bool hasMain = false;
        for (auto& fn : m.funcs) {
            if (fn.isExtern) continue;
            if (fn.name == "wmain") { mainName = "wmain"; hasMain = true; break; }
            if (fn.name == "main") { if (mainName.empty()) { mainName = "main"; hasMain = true; } }
        }
        if (!hasMain) mainName = "main";

        std::string lSkip = freshLabel("cmd_skip");
        std::string lWs = freshLabel("cmd_ws");
        std::string lTok = freshLabel("cmd_tok");
        std::string lQuoted = freshLabel("cmd_quoted");
        std::string lQloop = freshLabel("cmd_qloop");
        std::string lUnq = freshLabel("cmd_unq");
        std::string lEndTok = freshLabel("cmd_endtok");
        std::string lDone = freshLabel("cmd_done");

        em->defineLabel("__entry");
        em->emitSubRegImm64(RSP, 0x28);
        em->emitCallIndirect("GetCommandLineA");

        em->emitMovRegReg(RSI, RAX);
        em->emitLeaRipRel(RDI, ".Largv");
        em->emitXorRegReg(RBX, RBX);

        em->defineLabel(lSkip);
        em->emitMovRegMem8(RAX, RSI, 0);
        em->put8(0x84); em->put8(0xc0);
        em->emitJz(lDone);
        em->put8(0x3c); em->put8(0x20);
        em->emitJe(lWs);
        em->put8(0x3c); em->put8(0x09);
        em->emitJe(lWs);
        em->emitJmp(lTok);

        em->defineLabel(lWs);
        em->emitAddRegImm64(RSI, 1);
        em->emitJmp(lSkip);

        em->defineLabel(lTok);
        em->emitMovRegMem8(RAX, RSI, 0);
        em->put8(0x3c); em->put8(0x22);
        em->emitJe(lQuoted);
        em->emitMovMemReg64(RDI, 0, RSI);
        em->emitAddRegImm64(RDI, 8);
        em->emitAddRegImm64(RBX, 1);
        em->emitJmp(lUnq);

        em->defineLabel(lQuoted);
        em->emitAddRegImm64(RSI, 1);
        em->emitMovMemReg64(RDI, 0, RSI);
        em->emitAddRegImm64(RDI, 8);
        em->emitAddRegImm64(RBX, 1);
        em->emitJmp(lQloop);

        em->defineLabel(lQloop);
        em->emitMovRegMem8(RAX, RSI, 0);
        em->put8(0x84); em->put8(0xc0);
        em->emitJz(lEndTok);
        em->put8(0x3c); em->put8(0x22);
        em->emitJe(lEndTok);
        em->emitAddRegImm64(RSI, 1);
        em->emitJmp(lQloop);

        em->defineLabel(lUnq);
        em->emitMovRegMem8(RAX, RSI, 0);
        em->put8(0x84); em->put8(0xc0);
        em->emitJz(lEndTok);
        em->put8(0x3c); em->put8(0x20);
        em->emitJe(lEndTok);
        em->put8(0x3c); em->put8(0x09);
        em->emitJe(lEndTok);
        em->emitAddRegImm64(RSI, 1);
        em->emitJmp(lUnq);

        em->defineLabel(lEndTok);
        em->put8(0xc6); em->put8(0x06); em->put8(0x00);
        em->emitAddRegImm64(RSI, 1);
        em->emitJmp(lSkip);

        em->defineLabel(lDone);
        if (hasMain) {
            em->emitMovRegReg(RCX, RBX);
            em->emitLeaRipRel(RDX, ".Largv");
            em->emitCall(mainName);
            em->emitMovRegReg(RCX, RAX);
        } else {
            em->emitXorEaxEax();
            em->emitMovRegReg(RCX, RAX);
        }
        em->emitCallIndirect("ExitProcess");
    }
    for (auto& fn : m.funcs) {
        if (fn.isExtern) continue;
        genFn(fn);
        if (!err_.empty()) { err = err_; return false; }
    }

    em->startSection(".rodata");
    for (auto& pr : stringLits_) {
        em->defineLabel(pr.first);
        em->emitString(pr.second);
    }
    if (!intFmt_.empty()) {
        em->defineLabel(intFmt_);
        em->emitString("%lld\n");
    }

    em->finalizeSections();

    err = err_;
    return err.empty();
}

// ================ C Backend ================

static const char* cOp(Tok op) {
    switch (op) {
        case Tok::Plus: return "+"; case Tok::Minus: return "-";
        case Tok::Star: return "*"; case Tok::Slash: return "/";
        case Tok::Percent: return "%"; case Tok::Shl: return "<<";
        case Tok::Shr: return ">>";
        case Tok::EqEq: return "=="; case Tok::NotEq: return "!=";
        case Tok::Lt: return "<"; case Tok::Gt: return ">";
        case Tok::Le: return "<="; case Tok::Ge: return ">=";
        case Tok::And: return "&&"; case Tok::Or: return "||";
        case Tok::Amp: return "&"; case Tok::BitOr: return "|";
        case Tok::BitXor: return "^";
        default: return "";
    }
}

static std::string escCStr(const std::string& s) {
    std::string r;
    for (char c : s) {
        switch (c) {
            case '\n': r += "\\n"; break;
            case '\t': r += "\\t"; break;
            case '\r': r += "\\r"; break;
            case '\\': r += "\\\\"; break;
            case '"':  r += "\\\""; break;
            default:   r += c;
        }
    }
    return r;
}

static bool isCRTName(const std::string& n) {
    static const char* names[] = {
        "printf","puts","malloc","free","exit","memset","strlen",
        "strcmp","memcpy","sprintf","snprintf",
        "fopen","fread","fwrite","fclose",
        "putchar","getchar","fseek","ftell","remove","rename",
        "getenv","setenv","unsetenv",
    };
    for (auto s : names) if (n == s) return true;
    return false;
}


} // namespace wlang
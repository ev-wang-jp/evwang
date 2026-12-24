#include "codegen.h"
#include <algorithm>
#include <cmath>

namespace wlang {

static int s_labelCounter = 0;

std::string A64Codegen::freshLabel(const std::string& prefix) {
    return "." + prefix + "_" + std::to_string(s_labelCounter++);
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

std::string A64Codegen::labelOf(const std::string& fn) {
    return std::string(".fn_") + fn;
}

void A64Codegen::collectFuncSignatures(Module& m) {
    for (auto& fn : m.funcs) {
        A64FnInfo fi;
        fi.ret = fn.retType;
        fi.isExtern = fn.isExtern;
        fi.paramCount = (int)fn.params.size();
        funcs_[fn.name] = fi;
    }
}

void A64Codegen::collectObjDecls(Module& m) {
    for (auto& obj : m.objs) {
        ObjInfo oi;
        int off = 0;
        for (auto& f : obj.fields) {
            FieldInfo fi;
            fi.name = f.name;
            fi.offset = off;
            fi.type = f.type;
            oi.fields.push_back(fi);
            off += 8;
        }
        oi.totalSize = off;
        objs_[obj.name] = oi;
    }
}

int A64Codegen::elemSizeOf(const Type& t) {
    int s = t.size();
    return s <= 0 ? 8 : s;
}

Type A64Codegen::elemTypeOf(Expr* base) {
    if (!base) return Type{};
    return base->type;
}

bool A64Codegen::generateNative(Module& m, A64Emitter& emitter, std::string& err) {
    em = &emitter;
    err_ = "";
    collectFuncSignatures(m);
    collectObjDecls(m);

    emitter.startSection(".text", 16);

    emitter.defineLabel("_start");

    std::string mainName = "main";
    for (auto& fn : m.funcs) {
        if (fn.name == "wmain" || fn.name == "main") { mainName = fn.name; break; }
    }
    emitter.emitBl(labelOf(mainName));

    emitter.emitMovImm(A64Emitter::X8, 93);
    emitter.put32(0xD4000001u);

    for (auto& fn : m.funcs) {
        if (fn.isExtern) continue;
        genFn(fn);
    }

    if (!strLits_.empty()) {
        em->startSection(".rodata", 16);
        for (auto& [lbl, str] : strLits_) {
            em->defineLabel(lbl);
            for (char c : str) em->put8((uint8_t)c);
            em->put8(0);
        }
    }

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

    em->emitSubImm(A64Emitter::SP, A64Emitter::SP, 16);
    em->emitSturReg(A64Emitter::FP, A64Emitter::SP, 0);
    em->emitSturReg(A64Emitter::LR, A64Emitter::SP, 8);
    em->emitMovReg(A64Emitter::FP, A64Emitter::SP);

    int paramsOnReg = std::min(8, (int)fn.params.size());
    for (int i = 0; i < paramsOnReg; i++) {
        LocalInfo li;
        li.offset = allocLocal();
        li.isParam = true;
        scopes_.back()[fn.params[i].name] = li;
        em->emitSturReg(A64Emitter::X0 + i, A64Emitter::FP, li.offset);
    }

    int callBuf = 16 * 256;
    frameSize_ = (frameSize_ + callBuf + 15) & ~15;
    if (frameSize_ > 0) {
        em->emitSubImm(A64Emitter::SP, A64Emitter::SP, frameSize_);
    }

    if (fn.body) {
        genStmt(fn.body.get());
    }

    std::string retLabel = ".Lret_" + curFn_;
    em->defineLabel(retLabel);
    em->emitMovReg(A64Emitter::SP, A64Emitter::FP);
    em->emitLdurReg(A64Emitter::FP, A64Emitter::SP, 0);
    em->emitLdurReg(A64Emitter::LR, A64Emitter::SP, 8);
    em->emitAddImm(A64Emitter::SP, A64Emitter::SP, 16);
    em->emitRet();
}

void A64Codegen::genArrayDecl(std::vector<int>& sizes) {
    (void)sizes;
}

void A64Codegen::genPrint(Stmt* s) {
    for (auto& item : s->printItems) {
        genExpr(item.get());
    }
    em->emitMovImm(A64Emitter::X0, 0);
}

void A64Codegen::genStmt(Stmt* s) {
    if (!s) return;
    if (s->line > 0) {
        em->emitComment(".line " + std::to_string(s->line));
    }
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
        } else {
            em->emitMovImm(A64Emitter::X0, 0);
        }
        em->emitSturReg(A64Emitter::X0, A64Emitter::FP, li.offset);
        break;
    }
    case StmtKind::ReturnStmt:
        if (s->retExpr) genExpr(s->retExpr.get());
        em->emitB(".Lret_" + curFn_);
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
        loopLabels_.push_back({ beginLabel, endLabel });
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
        loopLabels_.pop_back();
        break;
    }
    case StmtKind::BreakStmt:
        if (!loopLabels_.empty()) em->emitB(loopLabels_.back().second);
        break;
    case StmtKind::ContinueStmt:
        if (!loopLabels_.empty()) em->emitB(loopLabels_.back().first);
        break;
    case StmtKind::PrintStmt:
        genPrint(s);
        break;
    case StmtKind::ThrowStmt:
        if (s->throwCode) genExpr(s->throwCode.get());
        em->emitMovReg(A64Emitter::X1, A64Emitter::X0);
        em->emitMovReg(A64Emitter::X0, A64Emitter::X19);
        em->emitBl("longjmp");
        break;
    case StmtKind::TryStmt: {
        int jmpBufOff = nextLocalOff_;
        nextLocalOff_ += 32;
        frameSize_ += 32;
        em->emitAddImm(A64Emitter::X0, A64Emitter::FP, jmpBufOff);
        em->emitMovReg(A64Emitter::X19, A64Emitter::X0);
        em->emitBl("setjmp");
        std::string lCatch = freshLabel("catch");
        std::string lEnd = freshLabel("try_end");
        em->emitCmpImm(A64Emitter::X0, 0);
        em->emitBne(lCatch);
        if (s->tryBody) genStmt(s->tryBody.get());
        em->emitB(lEnd);
        em->defineLabel(lCatch);
        for (auto& cb : s->catchBodies) genStmt(cb.get());
        em->defineLabel(lEnd);
        if (s->finallyBody) genStmt(s->finallyBody.get());
        break;
    }
    case StmtKind::GcStmt:
        if (s->gcSub == Stmt::Collect) {
            em->emitBl("w_gc_collect");
        } else if (s->gcExpr) {
            genExpr(s->gcExpr.get());
        }
        break;
    case StmtKind::ChanSendStmt: {
        em->emitComment("chan send (val->X0, chan->X1, w_chan_send)");
        if (s->sendChan) genExpr(s->sendChan.get());
        em->emitMovReg(A64Emitter::X9, A64Emitter::X0);
        if (s->sendValue) genExpr(s->sendValue.get());
        em->emitMovReg(A64Emitter::X1, A64Emitter::X0);
        em->emitMovReg(A64Emitter::X0, A64Emitter::X9);
        em->emitBl("w_chan_send");
        break;
    }
    case StmtKind::GoStmt: {
        em->emitMovImm(A64Emitter::X0, 0);
        em->emitStrReg(A64Emitter::X0, A64Emitter::SP, -16);
        em->emitMovImm(A64Emitter::X1, 0);
        em->emitMovImm(A64Emitter::X2, 0);
        em->emitMovImm(A64Emitter::X3, 0);
        em->emitAddImm(A64Emitter::X0, A64Emitter::SP, -16);
        em->emitBl("pthread_create");
        break;
    }
    case StmtKind::MutexStmt:
    case StmtKind::WgStmt:
        em->emitComment("mutex/wg: no-op in single-threaded mode");
        break;
    case StmtKind::SelectStmt: {
        em->emitComment("select (poll chan_try)");
        std::string lEnd = freshLabel("select_end");
        std::string lRetry = freshLabel("select_retry");
        std::vector<std::string> caseLabels;
        for (size_t i = 0; i < s->selectBodies.size(); i++) caseLabels.push_back(freshLabel("select_case"));
        em->defineLabel(lRetry);
        for (size_t i = 0; i < s->selectBodies.size(); i++) {
            if (s->selectRecvChans[i]) {
                genExpr(s->selectRecvChans[i].get());
                em->emitBl("w_chan_recv_try");
                em->emitCmpImm(A64Emitter::X0, 0);
                em->emitBne(caseLabels[i]);
            } else if (s->selectSendChans[i]) {
                genExpr(s->selectSendChans[i].get());
                em->emitMovReg(A64Emitter::X9, A64Emitter::X0);
                if (s->selectSendValues[i]) genExpr(s->selectSendValues[i].get());
                else em->emitMovImm(A64Emitter::X0, 0);
                em->emitMovReg(A64Emitter::X1, A64Emitter::X0);
                em->emitMovReg(A64Emitter::X0, A64Emitter::X9);
                em->emitBl("w_chan_send_try");
                em->emitCmpImm(A64Emitter::X0, 0);
                em->emitBne(caseLabels[i]);
            }
        }
        if (s->selectDefault) {
            genStmt(s->selectDefault.get());
        } else {
            em->emitComment("select retry (busy-wait, pending nanosleep)");
            em->emitB(lRetry);
        }
        em->emitB(lEnd);
        for (size_t i = 0; i < s->selectBodies.size(); i++) {
            em->defineLabel(caseLabels[i]);
            genStmt(s->selectBodies[i].get());
            em->emitB(lEnd);
        }
        em->defineLabel(lEnd);
        break;
    }
    case StmtKind::AtomicStmt: {
        if (s->atomicSub == Stmt::FetchAdd) {
            genExpr(s->atomicPtr.get());
            em->emitMovReg(A64Emitter::X1, A64Emitter::X0);
            genExpr(s->atomicDelta.get());
            em->emitMovReg(A64Emitter::X2, A64Emitter::X0);
            std::string retry = freshLabel("atomic_retry");
            std::string done = freshLabel("atomic_done");
            em->emitLdxr(3, A64Emitter::X1);
            em->emitAddReg(4, 3, A64Emitter::X2);
            em->emitStxr(5, 4, A64Emitter::X1);
            em->emitCmpImm(5, 0);
            em->emitBne(retry);
            em->emitMovReg(A64Emitter::X0, 3);
            em->emitB(done);
            em->defineLabel(retry);
            em->emitB(retry);
            em->defineLabel(done);
        } else if (s->atomicSub == Stmt::Load) {
            genExpr(s->atomicPtr.get());
            em->emitLdar(A64Emitter::X0, A64Emitter::X0);
        } else if (s->atomicSub == Stmt::Store) {
            genExpr(s->atomicPtr.get());
            em->emitMovReg(A64Emitter::X1, A64Emitter::X0);
            genExpr(s->atomicDelta.get());
            em->emitStlr(A64Emitter::X0, A64Emitter::X1);
        }
        break;
    }
    case StmtKind::YieldStmt:
        em->emitBl("sched_yield");
        break;
    case StmtKind::SleepStmt:
        if (s->sleepMs) genExpr(s->sleepMs.get());
        em->emitMovReg(A64Emitter::X1, A64Emitter::X0);
        em->emitMovImm(A64Emitter::X0, 0);
        em->emitStrReg(A64Emitter::X1, A64Emitter::SP, 0);
        em->emitMovImm(A64Emitter::X1, 0);
        em->emitBl("nanosleep");
        break;
    case StmtKind::UnsafeStmt:
        if (s->unsafeBody) genStmt(s->unsafeBody.get());
        break;
    default: break;
    }
}

void A64Codegen::loadVar(const std::string& name) {
    auto* li = findVar(name);
    if (li) {
        em->emitLdurReg(A64Emitter::X0, A64Emitter::FP, li->offset);
    }
}

void A64Codegen::storeToVar(const std::string& name) {
    auto* li = findVar(name);
    if (li) {
        em->emitSturReg(A64Emitter::X0, A64Emitter::FP, li->offset);
    }
}

void A64Codegen::genExpr(Expr* e) {
    if (!e) { em->emitMovImm(A64Emitter::X0, 0); return; }
    switch (e->kind) {
    case ExprKind::IntLit:
        em->emitMovImm(A64Emitter::X0, (uint64_t)e->ival);
        break;
    case ExprKind::StrLit: {
        std::string lbl = freshLabel("str");
        strLits_.push_back({lbl, e->str});
        em->emitAdrp(A64Emitter::X0, lbl);
        em->emitAddLo12(A64Emitter::X0, A64Emitter::X0, lbl);
        break;
    }
    case ExprKind::Var:
        loadVar(e->name);
        break;
    case ExprKind::Bin: {
        genExpr(e->lhs.get());
        int saveOff = allocLocal();
        em->emitSturReg(A64Emitter::X0, A64Emitter::FP, saveOff);
        genExpr(e->rhs.get());
        em->emitLdurReg(A64Emitter::X1, A64Emitter::FP, saveOff);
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
            auto skip = freshLabel("cmptrue");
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
        if (e->target && e->target->kind == ExprKind::Var) {
            storeToVar(e->target->name);
        }
        break;
    }
    case ExprKind::Call: {
        int n = (int)e->args.size();
        int saveOff = allocLocal();
        for (int i = 0; i < n; i++) {
            genExpr(e->args[i].get());
            em->emitSturReg(A64Emitter::X0, A64Emitter::FP, saveOff + i * 16);
        }
        for (int i = 0; i < std::min(n, 8); i++) {
            int reg = A64Emitter::X0 + i;
            em->emitLdurReg(reg, A64Emitter::FP, saveOff + i * 16);
        }
        em->emitBl(labelOf(e->callee));
        break;
    }
    case ExprKind::Cast:
        genExpr(e->castSrc.get());
        break;
    case ExprKind::Index: {
        genExpr(e->base.get());
        em->emitMovReg(A64Emitter::X1, A64Emitter::X0);
        genExpr(e->index.get());
        int esz = elemSizeOf(e->base->type);
        if (esz != 8) {
            em->emitMovImm(A64Emitter::X2, (uint64_t)esz);
            em->emitMulReg(A64Emitter::X0, A64Emitter::X0, A64Emitter::X2);
        }
        em->emitAddReg(A64Emitter::X0, A64Emitter::X1, A64Emitter::X0);
        em->emitLdurReg(A64Emitter::X0, A64Emitter::X0, 0);
        break;
    }
    case ExprKind::Member: {
        genExpr(e->object.get());
        int fieldOff = 0;
        auto it = objs_.find(e->object->type.objName);
        if (it != objs_.end()) {
            for (auto& f : it->second.fields) {
                if (f.name == e->member) { fieldOff = f.offset; break; }
            }
        }
        if (fieldOff != 0) em->emitAddImm(A64Emitter::X0, A64Emitter::X0, fieldOff);
        break;
    }
    case ExprKind::Star: {
        genExpr(e->operand.get());
        em->emitLdurReg(A64Emitter::X0, A64Emitter::X0, 0);
        break;
    }
    case ExprKind::MethodCall: {
        int n = (int)e->args.size();
        int saveOff = allocLocal();
        for (int i = 0; i < n; i++) {
            genExpr(e->args[i].get());
            em->emitSturReg(A64Emitter::X0, A64Emitter::FP, saveOff + i * 16);
        }
        for (int i = 0; i < std::min(n, 8); i++) {
            int reg = A64Emitter::X0 + i;
            em->emitLdurReg(reg, A64Emitter::FP, saveOff + i * 16);
        }
        em->emitBl(labelOf(e->member));
        break;
    }
    case ExprKind::GcNew: {
        int sz = e->allocType.size();
        if (sz <= 0) sz = 8;
        em->emitMovImm(A64Emitter::X0, (uint64_t)sz);
        em->emitBl("w_gc_alloc");
        break;
    }
    case ExprKind::StackNew: {
        int sz = e->allocType.size();
        if (sz <= 0) sz = 8;
        em->emitSubImm(A64Emitter::SP, A64Emitter::SP, sz);
        em->emitMovReg(A64Emitter::X0, A64Emitter::SP);
        break;
    }
    case ExprKind::ChanMake:
        em->emitBl("w_chan_make");
        break;
    case ExprKind::ChanRecv: {
        if (e->recvChan) genExpr(e->recvChan.get());
        em->emitBl("w_chan_recv");
        break;
    }
    case ExprKind::GoCall: {
        em->emitComment("go call (simplified: direct call)");
        for (auto& arg : e->goArgs) genExpr(arg.get());
        em->emitBl(e->goCallee);
        break;
    }
    default:
        em->emitMovImm(A64Emitter::X0, 0);
        break;
    }
}

} // namespace wlang
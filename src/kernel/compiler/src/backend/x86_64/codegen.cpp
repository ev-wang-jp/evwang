#include "codegen.h"
#include "../../frontend/lexer.h"  // TEMP: remove if unused
#include <cstdlib>
#include <cstdio>
#include <iostream>
#include <functional>
#include <set>
#include <algorithm>


namespace wlang {

static bool isLeafExpr(const Expr* e) {
    if (!e) return true;
    switch (e->kind) {
        case ExprKind::IntLit:
        case ExprKind::Var:
            return true;
        case ExprKind::Unary:
            return isLeafExpr(e->operand.get());
        case ExprKind::Cast:
            return isLeafExpr(e->castSrc.get());
        default:
            return false;
    }
}

std::string Codegen::freshLabel(const std::string& prefix) {
    return ".L" + prefix + "_" + std::to_string(scratch_++);
}

void Codegen::openScope() { scopes_.emplace_back(); }

void Codegen::closeScope() {
    if (scopes_.empty()) return;
    for (auto& [name, li] : scopes_.back()) {
        if (li.reg >= 0) nextRegIdx_--;
    }
    scopes_.pop_back();
}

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
    ensure("InitializeCriticalSection"); ensure("EnterCriticalSection");
    ensure("LeaveCriticalSection"); ensure("CreateEventA");
    ensure("SetEvent"); ensure("WaitForSingleObject");

    auto ensureBuiltin = [&](const char* n, int params) {
        if (funcs_.count(n) == 0) {
            FnInfo f; f.isExtern = false; f.paramCount = params; funcs_[n] = f;
        }
    };
    ensureBuiltin("w_builtin_puts", 1);
    ensureBuiltin("w_builtin_printf", 1);
    ensureBuiltin("w_builtin_malloc", 1);
    ensureBuiltin("w_builtin_free", 1);
    ensureBuiltin("w_builtin_memcpy", 3);
    ensureBuiltin("w_builtin_memset", 3);
    ensureBuiltin("w_builtin_strlen", 1);
    ensureBuiltin("w_builtin_strcmp", 2);
    ensureBuiltin("w_builtin_strcpy", 2);
    ensureBuiltin("w_builtin_exit", 1);
    ensureBuiltin("w_builtin_putchar", 1);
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
    // push RBP(8) + R12-R15(32) = 40 字节，从 RBP-48 开始分配局部变量
    nextLocalOff_ = -40;
    scopes_.clear();
    loopLabels_.clear();
    usedCalleeSaved_.clear();
    nextRegIdx_ = 0;
    openScope();

    int preLets = fn.body ? countLetStmts(fn.body.get()) : 0;

    if (win64_ && fn.name == "main" && isMainArgcArgv(fn)) {
        stringLits_.push_back({".LmainCRT_main", ""});
    }

    em->defineLabel(labelOf(fn.name));
    if (debugInfo_) { fnSyms_.push_back({fn.name, labelOf(fn.name), fn.line}); lastLineRec_ = -1; }
    em->emitPush(RBP);
    em->emitMovRegReg(RBP, RSP);

    // 持久寄存器分配：push callee-saved 寄存器（R12-R15）
    // 这些寄存器在函数调用后不会被覆盖，用于分配高频局部变量
    em->emitPush(R12);
    em->emitPush(R13);
    em->emitPush(R14);
    em->emitPush(R15);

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

    // 恢复 RSP 到 push 寄存器的位置（[RBP-32] = R15）
    em->emitMovRegReg(RSP, RBP);
    em->emitSubRegImm64(RSP, 32);
    em->emitPop(R15);
    em->emitPop(R14);
    em->emitPop(R13);
    em->emitPop(R12);
    em->emitPop(RBP);
    em->emitRet();
}

void Codegen::genStmt(Stmt* s) {
    if (!s) return;
    if (s->line > 0) {
        em->emitComment(".line " + std::to_string(s->line));
        if (debugInfo_ && s->line != lastLineRec_) {
            lineRecs_.push_back({labelOf(curFn_), s->line, em->currentPC()});
            lastLineRec_ = s->line;
        }
    }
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
            // 非数组变量尝试分配持久寄存器（R12-R15）
            if (!info.isArray && nextRegIdx_ < (int)calleeSavedRegs_.size()) {
                info.reg = calleeSavedRegs_[nextRegIdx_];
                usedCalleeSaved_.push_back(info.reg);
                nextRegIdx_++;
            }
            scopes_.back()[s->letName] = info;
            if (s->init) {
                genExpr(s->init.get());
                if (info.reg >= 0) {
                    em->emitMovRegReg(info.reg, RAX);
                } else {
                    em->emitMovMemReg64(RBP, off, RAX);
                }
            } else {
                em->emitMovEaxImm(0);
                if (info.reg >= 0) {
                    em->emitMovRegReg(info.reg, RAX);
                } else {
                    em->emitMovMemReg64(RBP, off, RAX);
                }
            }
            break;
        }
        case StmtKind::ReturnStmt: {
            if (s->retExpr && s->retExpr->kind == ExprKind::Call) {
                auto* call = s->retExpr.get();
                std::string callee = call->callee;
                int n = (int)call->args.size();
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
                        genExpr(call->args[i].get());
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
                    em->emitMovRegReg(RSP, RBP);
                    em->emitSubRegImm64(RSP, 32);
                    em->emitPop(R15);
                    em->emitPop(R14);
                    em->emitPop(R13);
                    em->emitPop(R12);
                    em->emitPop(RBP);
                    if (isExternCall) {
                        em->emitJmpIndirect(callee);
                    } else {
                        em->emitJmp(callee);
                    }
                    callDepth_--;
                } else {
                    genExpr(s->retExpr.get());
                    em->emitJmp(".Lret_" + curFn_);
                }
            } else {
                if (s->retExpr) genExpr(s->retExpr.get());
                else em->emitXorEaxEax();
                em->emitJmp(".Lret_" + curFn_);
            }
            break;
        }
        case StmtKind::IfStmt: {
            if (s->elseBranch) {
                std::string lElse = freshLabel("else");
                std::string lEnd = freshLabel("endif");
                genExpr(s->cond.get());
                em->emitTestRegReg64(RAX, RAX);
                em->emitJz(lElse);
                genStmt(s->thenBranch.get());
                em->emitJmp(lEnd);
                em->defineLabel(lElse);
                genStmt(s->elseBranch.get());
                em->defineLabel(lEnd);
            } else {
                std::string lEnd = freshLabel("endif");
                genExpr(s->cond.get());
                em->emitTestRegReg64(RAX, RAX);
                em->emitJz(lEnd);
                genStmt(s->thenBranch.get());
                em->defineLabel(lEnd);
            }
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

        case StmtKind::UnsafeStmt: {
            if (s->unsafeBody) {
                openScope();
                for (auto& st : s->unsafeBody->body) genStmt(st.get());
                closeScope();
            }
            break;
        }

        case StmtKind::ThrowStmt: {
            if (s->throwCode) genExpr(s->throwCode.get());
            em->emitMovRegReg(RCX, RAX);
            if (s->throwValue) genExpr(s->throwValue.get());
            else em->emitXorEaxEax();
            em->emitMovRegReg(RDX, RAX);
            em->emitCall("w_throw");
            break;
        }

        case StmtKind::TryStmt: {
            int jmpBufOff = nextLocalOff_;
            nextLocalOff_ += 64;
            frameSize_ += 64;
            std::string lCatch = freshLabel(".Lcatch");
            std::string lEnd = freshLabel(".Ltry_end");
            em->emitLeaRegMem(RCX, RBP, jmpBufOff);
            em->emitCall("w_setjmp");
            em->emitTestRegReg64(RAX, RAX);
            em->emitJnz(lCatch);
            if (s->tryBody) genStmt(s->tryBody.get());
            em->emitJmp(lEnd);
            em->defineLabel(lCatch);
            for (size_t i = 0; i < s->catchBodies.size(); i++) {
                if (s->catchCodeFilter[i] && s->catchCodeFilter[i]->kind == ExprKind::IntLit) {
                    em->emitLeaRipRel(R10, ".Lexc_code");
                    em->emitMovRegMem64(R10, R10, 0);
                    em->emitMovRegImm64(R11, (uint64_t)s->catchCodeFilter[i]->ival);
                    em->emitCmpRegReg64(R10, R11);
                    std::string lNext = freshLabel(".Lcatch_next");
                    em->emitJne(lNext);
                    if (s->catchBodies[i]) genStmt(s->catchBodies[i].get());
                    em->emitJmp(lEnd);
                    em->defineLabel(lNext);
                } else {
                    if (s->catchBodies[i]) genStmt(s->catchBodies[i].get());
                    em->emitJmp(lEnd);
                }
            }
            em->defineLabel(lEnd);
            if (s->finallyBody) genStmt(s->finallyBody.get());
            break;
        }

        case StmtKind::ChanSendStmt: {
            if (s->sendChan) genExpr(s->sendChan.get());
            em->emitMovRegReg(RCX, RAX);
            if (s->sendValue) genExpr(s->sendValue.get());
            else em->emitXorEaxEax();
            em->emitMovRegReg(RDX, RAX);
            em->emitCall("w_chan_send");
            break;
        }

        case StmtKind::SelectStmt: {
            // 有 default：非阻塞轮询（立即执行 default）
            // 无 default：阻塞轮询（所有 case 失败则 Sleep(1) 重试，直到某个 case 就绪）
            std::string lEnd = freshLabel("select_end");
            std::string lRetry = freshLabel("select_retry");
            std::vector<std::string> caseLabels;
            for (size_t i = 0; i < s->selectBodies.size(); i++) {
                caseLabels.push_back(freshLabel("select_case"));
            }
            em->defineLabel(lRetry);
            for (size_t i = 0; i < s->selectBodies.size(); i++) {
                if (s->selectRecvChans[i]) {
                    genExpr(s->selectRecvChans[i].get());
                    em->emitMovRegReg(RCX, RAX);
                    em->emitCall("w_chan_recv_try");
                    em->emitTestRegReg64(RAX, RAX);
                    em->emitJnz(caseLabels[i]);
                } else if (s->selectSendChans[i]) {
                    genExpr(s->selectSendChans[i].get());
                    em->emitMovRegReg(RCX, RAX);
                    if (s->selectSendValues[i]) genExpr(s->selectSendValues[i].get());
                    else em->emitXorEaxEax();
                    em->emitMovRegReg(RDX, RAX);
                    em->emitCall("w_chan_send_try");
                    em->emitTestRegReg64(RAX, RAX);
                    em->emitJnz(caseLabels[i]);
                }
            }
            if (s->selectDefault) {
                genStmt(s->selectDefault.get());
            } else {
                // 无 default：所有 case 失败 → Sleep(1) 后重试
                em->emitMovRegImm64(RCX, (uint64_t)1);
                em->emitCallIndirect("Sleep");
                em->emitJmp(lRetry);
            }
            em->emitJmp(lEnd);
            for (size_t i = 0; i < s->selectBodies.size(); i++) {
                em->defineLabel(caseLabels[i]);
                genStmt(s->selectBodies[i].get());
                em->emitJmp(lEnd);
            }
            em->defineLabel(lEnd);
            break;
        }

        case StmtKind::GoStmt: {
            em->emitComment("go spawn (CreateThread)");
            em->emitLeaRipRel(RAX, s->goCallee);
            em->emitLeaRipRel(R10, ".Lgo_fn_ptr");
            em->emitMovMemReg64(R10, 0, RAX);
            em->emitXorRegReg(RCX, RCX);
            em->emitXorRegReg(RDX, RDX);
            em->emitLeaRipRel(R8, "w_go_thunk");
            em->emitXorRegReg(R9, R9);
            em->emitSubRegImm64(RSP, 40);
            em->emitMovMemReg64(RSP, 32, RCX);
            em->emitMovMemReg64(RSP, 40, RCX);
            em->emitCallIndirect("CreateThread");
            em->emitAddRegImm64(RSP, 40);
            break;
        }

        case StmtKind::GcStmt:
            if (s->gcSub == Stmt::Collect) {
                em->emitCall("w_gc_collect");
            } else if (s->gcExpr) {
                genExpr(s->gcExpr.get());
            }
            break;

        case StmtKind::MutexStmt:
        case StmtKind::WgStmt:
            // 单线程简化模型下，mutex/wg 同步原语为空操作
            // （未来多线程时接入 w_mutex_lock / w_mutex_unlock / w_wg_add / w_wg_wait）
            em->emitComment("mutex/wg: no-op in single-threaded mode");
            break;

        case StmtKind::AtomicStmt: {
            // fetch_add(ptr, delta): lock xadd [rcx], rax → 返回原值
            // load(ptr): mov rax, [rcx]（x86_64 对齐读天然原子）
            // store(ptr, val): mov [rcx], rdx（x86_64 对齐写天然原子）
            if (s->atomicSub == Stmt::FetchAdd) {
                // RCX = ptr, RAX = delta；lock xadd 把 *ptr 换入 RAX、delta 加入 *ptr
                genExpr(s->atomicPtr.get());
                em->emitMovRegReg(RCX, RAX);
                genExpr(s->atomicDelta.get());
                // F0 48 0F C1 01 = lock xadd [rcx], rax
                em->put8(0xF0);
                em->put8(0x48);
                em->put8(0x0F);
                em->put8(0xC1);
                em->put8(0x01);
            } else if (s->atomicSub == Stmt::Load) {
                genExpr(s->atomicPtr.get());
                // 48 8B 01 = mov rax, [rcx]
                em->put8(0x48);
                em->put8(0x8B);
                em->put8(0x01);
            } else if (s->atomicSub == Stmt::Store) {
                genExpr(s->atomicPtr.get());
                em->emitMovRegReg(RCX, RAX);
                genExpr(s->atomicDelta.get());
                // 48 89 01 = mov [rcx], rax
                em->put8(0x48);
                em->put8(0x89);
                em->put8(0x01);
            }
            break;
        }

        case StmtKind::YieldStmt:
            em->emitCallIndirect("SwitchToThread");
            break;

        case StmtKind::SleepStmt:
            if (s->sleepMs) genExpr(s->sleepMs.get());
            em->emitCallIndirect("Sleep");
            break;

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
        if (li->reg >= 0) {
            em->emitMovRegReg(RAX, li->reg);
        } else if (li->isArray) {
            em->emitLeaRegMem(RAX, RBP, li->offset);
        } else {
            em->emitMovRegMem64(RAX, RBP, li->offset);
        }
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
        if (li->reg >= 0) {
            em->emitMovRegReg(li->reg, RAX);
        } else {
            em->emitMovMemReg64(RBP, li->offset, RAX);
        }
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
            if (isLeafExpr(e->index.get())) {
                em->emitMovRegReg(R10, RAX);
                genExpr(e->index.get());
                if (es != 1) em->emitImulRegImm64(RAX, es);
                em->emitMovRegReg(RCX, R10);
            } else {
                em->emitPush(RAX);
                genExpr(e->index.get());
                if (es != 1) em->emitImulRegImm64(RAX, es);
                em->emitPop(RCX);
            }
            em->emitAddRegReg64(RAX, RCX);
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
            if (isLeafExpr(e->rhs.get())) {
                em->emitMovRegReg(R10, RAX);
                genExpr(e->rhs.get());
                em->emitMovRegReg(RCX, RAX);
                em->emitMovRegReg(RAX, R10);
            } else {
                em->emitPush(RAX);
                genExpr(e->rhs.get());
                em->emitMovRegReg(RCX, RAX);
                em->emitPop(RAX);
            }
            bool lhsFloat = (e->lhs && (e->lhs->type.kind == TypeKind::F32 || e->lhs->type.kind == TypeKind::F64));
            bool rhsFloat = (e->rhs && (e->rhs->type.kind == TypeKind::F32 || e->rhs->type.kind == TypeKind::F64));
            bool isFloatOp = lhsFloat || rhsFloat;
            if (isFloatOp) {
                em->emitMovqGprToXmm(0, RAX);
                em->emitMovqGprToXmm(1, RCX);
                bool isF32 = (e->lhs && e->lhs->type.kind == TypeKind::F32) || (e->rhs && e->rhs->type.kind == TypeKind::F32);
                switch (e->op) {
                    case Tok::Plus:
                        if (isF32) em->emitAddss(0, 1); else em->emitAddsd(0, 1);
                        break;
                    case Tok::Minus:
                        if (isF32) em->emitSubss(0, 1); else em->emitSubsd(0, 1);
                        break;
                    case Tok::Star:
                        if (isF32) em->emitMulss(0, 1); else em->emitMulsd(0, 1);
                        break;
                    case Tok::Slash:
                        if (isF32) em->emitDivss(0, 1); else em->emitDivsd(0, 1);
                        break;
                    case Tok::EqEq:
                    case Tok::NotEq:
                    case Tok::Lt:
                    case Tok::Gt:
                    case Tok::Le:
                    case Tok::Ge: {
                        if (isF32) em->emitUcomiss(0, 1); else em->emitUcomisd(0, 1);
                        em->emitXorEaxEax();
                        switch (e->op) {
                            case Tok::EqEq: em->emitSetE(); break;
                            case Tok::NotEq: em->emitSetNE(); break;
                            case Tok::Lt: em->emitSetB(); break;
                            case Tok::Gt: em->emitSetA(); break;
                            case Tok::Le: em->emitSetBE(); break;
                            case Tok::Ge: em->emitSetAE(); break;
                            default: break;
                        }
                        em->emitMovzxEaxAl();
                        break;
                    }
                    default: break;
                }
                if (e->op != Tok::EqEq && e->op != Tok::NotEq && e->op != Tok::Lt &&
                    e->op != Tok::Gt && e->op != Tok::Le && e->op != Tok::Ge) {
                    em->emitMovqXmmToGpr(RAX, 0);
                }
                break;
            }
            {
            bool rhsIsIntLit = (e->rhs && e->rhs->kind == ExprKind::IntLit);
            int64_t rhsVal = rhsIsIntLit ? e->rhs->ival : 0;
            bool handled = false;

            if (rhsIsIntLit) {
                switch (e->op) {
                    case Tok::Plus:
                        if (rhsVal == 0) handled = true;
                        else { em->emitAddRegImm64(RAX, (int32_t)rhsVal); handled = true; }
                        break;
                    case Tok::Minus:
                        if (rhsVal == 0) handled = true;
                        else { em->emitSubRegImm64(RAX, (int32_t)rhsVal); handled = true; }
                        break;
                    case Tok::Star:
                        if (rhsVal == 0) { em->emitXorEaxEax(); handled = true; }
                        else if (rhsVal == 1) { handled = true; }
                        else if (rhsVal == 2) { em->emitAddRegReg64(RAX, RAX); handled = true; }
                        else { em->emitImulRegImm64(RAX, (int32_t)rhsVal); handled = true; }
                        break;
                    case Tok::Amp:
                        if (rhsVal == -1) handled = true;
                        else if (rhsVal == 0) { em->emitXorEaxEax(); handled = true; }
                        break;
                    case Tok::BitOr:
                        if (rhsVal == 0) handled = true;
                        break;
                    case Tok::BitXor:
                        if (rhsVal == 0) handled = true;
                        break;
                    case Tok::Shl:
                        if (rhsVal != 0) {
                            em->emitShl64(RAX);
                        }
                        handled = true;
                        break;
                    case Tok::Shr:
                        if (rhsVal != 0) {
                            em->emitShr64(RAX);
                        }
                        handled = true;
                        break;
                    default: break;
                }
            }

            if (!handled) {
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
            }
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
                    if (li) {
                        em->emitLeaRegMem(RAX, RBP, li->offset);
                    } else if (funcs_.count(e->operand->name)) {
                        em->emitLeaRipRel(RAX, e->operand->name);
                    } else {
                        em->emitXorEaxEax();
                    }
                } else em->emitXorEaxEax();
            } else if (e->unop == Tok::Star) {
                genExpr(e->operand.get());
                em->emitMovRegMem64(RAX, RAX, 0);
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
                callee = "w_builtin_puts";
                if (n >= 1 && e->args[0]->kind == ExprKind::StrLit) {
                    e->args[0]->str += "\n";
                }
            }
            static const std::unordered_map<std::string, std::string> crtMap = {
                {"puts", "w_builtin_puts"},
                {"printf", "w_builtin_printf"},
                {"malloc", "w_builtin_malloc"},
                {"free", "w_builtin_free"},
                {"memcpy", "w_builtin_memcpy"},
                {"memset", "w_builtin_memset"},
                {"strlen", "w_builtin_strlen"},
                {"strcmp", "w_builtin_strcmp"},
                {"strcpy", "w_builtin_strcpy"},
                {"exit", "w_builtin_exit"},
                {"putchar", "w_builtin_putchar"},
            };
            auto crtIt = crtMap.find(callee);
            if (crtIt != crtMap.end()) callee = crtIt->second;
            int memWidth = 0;
            if (callee == "mem8") memWidth = 8;
            else if (callee == "mem16") memWidth = 16;
            else if (callee == "mem32") memWidth = 32;
            else if (callee == "mem64") memWidth = 64;
            if (memWidth > 0) {
                if (n >= 2) {
                    genExpr(e->args[1].get());
                    em->emitPush(RAX);
                    genExpr(e->args[0].get());
                    em->emitPop(R11);
                    if (memWidth == 8) em->emitMovMemReg8(RAX, 0, R11);
                    else if (memWidth == 16) em->emitMovMemReg16(RAX, 0, R11);
                    else if (memWidth == 32) em->emitMovMemReg32(RAX, 0, R11);
                    else em->emitMovMemReg64(RAX, 0, R11);
                    break;
                }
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

        case ExprKind::GcNew: {
            int sz = e->allocType.size();
            if (sz <= 0) sz = 8;
            em->emitMovRegImm64(RCX, (uint64_t)sz);
            em->emitCall("w_gc_alloc");
            break;
        }

        case ExprKind::StackNew: {
            int sz = e->allocType.size();
            if (sz <= 0) sz = 8;
            em->emitSubRegImm64(RSP, sz);
            em->emitMovRegReg(RAX, RSP);
            break;
        }

        case ExprKind::ChanMake:
            em->emitCall("w_chan_make");
            break;

        case ExprKind::ChanRecv: {
            if (e->recvChan) genExpr(e->recvChan.get());
            em->emitMovRegReg(RDI, RAX);
            em->emitCall("w_chan_recv");
            break;
        }

        case ExprKind::GoCall: {
            em->emitComment("go call (simplified: direct call)");
            for (auto& arg : e->goArgs) genExpr(arg.get());
            em->emitCall(e->goCallee);
            break;
        }

        case ExprKind::Member: {
            if (e->object) genExpr(e->object.get());
            std::string objName = e->object ? e->object->type.objName : "";
            int fieldOff = 0;
            auto oi = objs_.find(objName);
            if (oi != objs_.end()) {
                for (auto& f : oi->second.fields) {
                    if (f.name == e->member) { fieldOff = f.offset; break; }
                }
            }
            if (fieldOff > 0) {
                em->emitAddRegImm64(RAX, fieldOff);
            }
            em->emitComment("member: " + objName + "." + e->member + " +" + std::to_string(fieldOff));
            break;
        }

        case ExprKind::MethodCall: {
            std::string rtFn;
            if (e->member == "lock") rtFn = "w_mutex_lock";
            else if (e->member == "unlock") rtFn = "w_mutex_unlock";
            else if (e->member == "wait") rtFn = "w_wg_wait";
            else if (e->member == "done") rtFn = "w_wg_done";
            else if (e->member == "add") rtFn = "w_wg_add";

            if (!rtFn.empty()) {
                if (e->object) genExpr(e->object.get());
                em->emitMovRegReg(RCX, RAX);
                if (!e->args.empty()) genExpr(e->args[0].get());
                em->emitMovRegReg(RDX, RAX);
                em->emitCall(rtFn);
                break;
            }
            if (e->object) genExpr(e->object.get());
            for (size_t i = 0; i < e->args.size(); i++) {
                genExpr(e->args[i].get());
            }
            em->emitCall(e->member);
            break;
        }

        case ExprKind::Star:
            if (e->operand) genExpr(e->operand.get());
            break;

        default:
            em->emitXorEaxEax();
            break;
    }
}

bool Codegen::generateNative(Module& m, McEmitter& emitter, std::string& err) {
    err_ = "";
    em = &emitter;
    globals_.clear();
    objs_.clear();
    collectFuncSignatures(m);

    for (auto& obj : m.objs) {
        ObjInfo oi;
        int off = 0;
        for (auto& f : obj.fields) {
            oi.fields.push_back({f.name, off, f.type});
            off += f.type.size();
        }
        oi.totalSize = off;
        objs_[obj.name] = oi;
    }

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
            auto it = std::find_if(m.globalInit.begin(), m.globalInit.end(),
                [&](StmtPtr& s) { return s && s->kind == StmtKind::LetStmt && s->letName == kv.first; });
            uint64_t initVal = 0;
            if (it != m.globalInit.end() && (*it)->init && (*it)->init->kind == ExprKind::IntLit) {
                initVal = (uint64_t)(*it)->init->ival;
            }
            for (int i = 0; i < 8; i++) em->put8((uint8_t)(initVal >> (i * 8)));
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

    em->defineLabel(".Lgc_heap_ptr");
    for (int i = 0; i < 8; i++) em->put8(0);

    em->defineLabel(".Lgc_free_list");
    for (int i = 0; i < 8; i++) em->put8(0);

    em->defineLabel(".Lgc_heap");
    for (int i = 0; i < (1024 * 1024); i++) em->put8(0);

    em->defineLabel(".Lexc_stack");
    for (int i = 0; i < (64 * 16); i++) em->put8(0);
    em->defineLabel(".Lexc_sp");
    for (int i = 0; i < 8; i++) em->put8(0);
    em->defineLabel(".Lexc_code");
    for (int i = 0; i < 8; i++) em->put8(0);
    em->defineLabel(".Lexc_value");
    for (int i = 0; i < 8; i++) em->put8(0);

    em->defineLabel(".Lgo_fn_ptr");
    for (int i = 0; i < 8; i++) em->put8(0);

    em->defineLabel(".Lstd_handle");
    for (int i = 0; i < 8; i++) em->put8(0);

    em->defineLabel(".Lwritten");
    for (int i = 0; i < 8; i++) em->put8(0);

    em->defineLabel(".Lnewline");
    em->put8('\n'); em->put8(0);

    em->defineLabel(".Lchar_buf");
    em->put8(0);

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

    em->defineLabel("w_gc_alloc");
    em->emitComment("mark-sweep allocator: free-list first, then bump");
    em->emitMovRegReg(R8, RCX);
    em->emitAddRegImm64(R8, 16);
    em->emitAddRegImm64(R8, 15);
    em->emitMovRegImm64(R11, (uint64_t)~15);
    em->emitAndRegReg64(R8, R11);

    em->emitLeaRipRel(R10, ".Lgc_free_list");
    em->emitMovRegMem64(RAX, R10, 0);
    em->emitTestRegReg64(RAX, RAX);
    std::string gcFreeHit = freshLabel("gc_free_hit");
    em->emitJnz(gcFreeHit);

    em->emitLeaRipRel(R10, ".Lgc_heap_ptr");
    em->emitMovRegMem64(R11, R10, 0);
    em->emitTestRegReg64(R11, R11);
    std::string gcHavePtr = freshLabel("gc_have_ptr");
    em->emitJnz(gcHavePtr);
    em->emitLeaRipRel(R11, ".Lgc_heap");
    em->defineLabel(gcHavePtr);

    em->emitLeaRipRel(R9, ".Lgc_heap");
    em->emitAddRegImm64(R9, 1048576);
    em->emitMovRegReg(RAX, R11);
    em->emitAddRegReg64(RAX, R8);
    em->emitCmpRegReg64(RAX, R9);
    std::string gcCollectFirst = freshLabel("gc_collect_first");
    em->emitJa(gcCollectFirst);

    em->emitMovMemReg64(R11, 0, R8);
    em->emitXorRegReg(R9, R9);
    em->emitMovMemReg64(R11, 8, R9);
    em->emitMovRegReg(RAX, R11);
    em->emitAddRegReg64(R11, R8);
    em->emitMovMemReg64(R10, 0, R11);
    em->emitAddRegImm64(RAX, 16);
    em->emitRet();

    em->defineLabel(gcCollectFirst);
    em->emitCall("w_gc_collect");
    em->emitLeaRipRel(R10, ".Lgc_free_list");
    em->emitMovRegMem64(RAX, R10, 0);
    em->emitTestRegReg64(RAX, RAX);
    std::string gcOom = freshLabel("gc_oom");
    em->emitJz(gcOom);
    em->emitMovRegMem64(R11, RAX, 0);
    em->emitMovMemReg64(R10, 0, R11);
    em->emitRet();

    em->defineLabel(gcOom);
    em->emitXorRegReg(RAX, RAX);
    em->emitRet();

    em->defineLabel(gcFreeHit);
    em->emitMovRegMem64(R11, RAX, 0);
    em->emitMovMemReg64(R10, 0, R11);
    em->emitRet();

    em->defineLabel("w_gc_collect");
    em->emitComment("conservative mark: scan stack for heap pointers");
    em->emitLeaRipRel(R10, ".Lgc_heap");
    em->emitLeaRipRel(R11, ".Lgc_heap");
    em->emitAddRegImm64(R11, 1048576);
    em->emitMovRegReg(R8, RSP);
    std::string gcMarkLoop = freshLabel("gc_mark_loop");
    std::string gcMarkNext = freshLabel("gc_mark_next");
    std::string gcMarkDone = freshLabel("gc_mark_done");
    em->defineLabel(gcMarkLoop);
    em->emitCmpRegReg64(R8, RBP);
    em->emitJae(gcMarkDone);
    em->emitMovRegMem64(R9, R8, 0);
    em->emitMovRegReg(RAX, R9);
    em->emitSubRegImm64(RAX, 16);
    em->emitCmpRegReg64(RAX, R10);
    em->emitJb(gcMarkNext);
    em->emitCmpRegReg64(RAX, R11);
    em->emitJae(gcMarkNext);
    em->emitMovRegMem64(RDX, RAX, 0);
    em->emitTestRegReg64(RDX, RDX);
    em->emitJz(gcMarkNext);
    em->emitMovRegImm64(RDX, 1);
    em->emitMovMemReg64(RAX, 8, RDX);
    em->defineLabel(gcMarkNext);
    em->emitAddRegImm64(R8, 8);
    em->emitJmp(gcMarkLoop);
    em->defineLabel(gcMarkDone);

    em->emitComment("sweep: free unmarked blocks into free list");
    em->emitLeaRipRel(R8, ".Lgc_heap");
    std::string gcSweepLoop = freshLabel("gc_sweep_loop");
    std::string gcSweepFree = freshLabel("gc_sweep_free");
    std::string gcSweepMarked = freshLabel("gc_sweep_marked");
    std::string gcSweepAdvance = freshLabel("gc_sweep_advance");
    std::string gcSweepDone = freshLabel("gc_sweep_done");
    em->defineLabel(gcSweepLoop);
    em->emitMovRegMem64(R9, R8, 0);
    em->emitTestRegReg64(R9, R9);
    em->emitJz(gcSweepDone);
    em->emitMovRegMem64(R10, R8, 8);
    em->emitTestRegReg64(R10, R10);
    em->emitJnz(gcSweepMarked);
    em->emitLeaRegMem(RDX, R8, 16);
    em->emitLeaRipRel(R11, ".Lgc_free_list");
    em->emitMovRegMem64(RAX, R11, 0);
    em->emitMovMemReg64(RDX, 0, RAX);
    em->emitMovMemReg64(R11, 0, RDX);
    em->emitJmp(gcSweepAdvance);
    em->defineLabel(gcSweepMarked);
    em->emitXorRegReg(R10, R10);
    em->emitMovMemReg64(R8, 8, R10);
    em->defineLabel(gcSweepAdvance);
    em->emitAddRegReg64(R8, R9);
    em->emitJmp(gcSweepLoop);
    em->defineLabel(gcSweepDone);
    em->emitRet();

    em->defineLabel("w_setjmp");
    em->emitMovMemReg64(RCX, 0, RBX);
    em->emitMovMemReg64(RCX, 8, RSP);
    em->emitMovMemReg64(RCX, 16, RBP);
    em->emitMovMemReg64(RCX, 24, R12);
    em->emitMovMemReg64(RCX, 32, R13);
    em->emitMovMemReg64(RCX, 40, R14);
    em->emitMovMemReg64(RCX, 48, R15);
    em->emitMovRegMem64(RAX, RSP, 0);
    em->emitMovMemReg64(RCX, 56, RAX);
    em->emitXorEaxEax();
    em->emitRet();

    em->defineLabel("w_longjmp");
    em->emitMovRegMem64(RBX, RCX, 0);
    em->emitMovRegMem64(RSP, RCX, 8);
    em->emitMovRegMem64(RBP, RCX, 16);
    em->emitMovRegMem64(R12, RCX, 24);
    em->emitMovRegMem64(R13, RCX, 32);
    em->emitMovRegMem64(R14, RCX, 40);
    em->emitMovRegMem64(R15, RCX, 48);
    em->emitMovRegMem64(RAX, RCX, 56);
    em->emitPush(RAX);
    em->emitMovRegReg(RAX, RDX);
    em->emitRet();

    em->defineLabel("w_except_push");
    em->emitLeaRipRel(R10, ".Lexc_sp");
    em->emitMovRegMem64(R11, R10, 0);
    em->emitLeaRipRel(RAX, ".Lexc_stack");
    em->emitAddRegReg64(RAX, R11);
    em->emitMovMemReg64(RAX, 0, RCX);
    em->emitAddRegImm64(R11, 8);
    em->emitMovMemReg64(R10, 0, R11);
    em->emitRet();

    em->defineLabel("w_throw");
    em->emitLeaRipRel(R10, ".Lexc_code");
    em->emitMovMemReg64(R10, 0, RCX);
    em->emitLeaRipRel(R10, ".Lexc_value");
    em->emitMovMemReg64(R10, 0, RDX);
    em->emitLeaRipRel(R10, ".Lexc_sp");
    em->emitMovRegMem64(R11, R10, 0);
    em->emitSubRegImm64(R11, 8);
    em->emitMovMemReg64(R10, 0, R11);
    em->emitLeaRipRel(RCX, ".Lexc_stack");
    em->emitAddRegReg64(RCX, R11);
    em->emitMovRegMem64(RCX, RCX, 0);
    em->emitMovRegImm64(RDX, 1);
    em->emitCall("w_longjmp");

    em->defineLabel("w_chan_make");
    em->emitMovRegImm64(RCX, (uint64_t)40);
    em->emitCall("w_gc_alloc");
    em->emitMovMemReg64(RAX, 0, RCX);
    em->emitMovMemReg64(RAX, 8, RCX);
    em->emitMovMemReg64(RAX, 16, RCX);
    em->emitPush(RAX);
    em->emitXorRegReg(RCX, RCX);
    em->emitMovRegImm64(RDX, 1);
    em->emitMovRegImm64(R8, 0);
    em->emitMovRegImm64(R9, 0);
    em->emitCallIndirect("CreateEventA");
    em->emitPop(RCX);
    em->emitMovMemReg64(RCX, 24, RAX);
    em->emitPush(RAX);
    em->emitPush(RCX);
    em->emitXorRegReg(RCX, RCX);
    em->emitMovRegImm64(RDX, 1);
    em->emitMovRegImm64(R8, 1);
    em->emitMovRegImm64(R9, 0);
    em->emitCallIndirect("CreateEventA");
    em->emitPop(RCX);
    em->emitPop(RDX);
    em->emitMovMemReg64(RCX, 32, RAX);
    em->emitMovRegReg(RAX, RCX);
    em->emitRet();

    em->defineLabel("w_chan_send");
    em->emitMovRegReg(R10, RCX);
    em->emitMovRegReg(R11, RDX);
    em->emitMovRegMem64(R8, R10, 8);
    em->emitMovMemReg64(R10, R8, R11);
    em->emitAddRegImm64(R8, 8);
    em->emitMovMemReg64(R10, 8, R8);
    em->emitMovRegMem64(RCX, R10, 24);
    em->emitCallIndirect("SetEvent");
    em->emitRet();

    em->defineLabel("w_chan_send_try");
    em->emitMovRegReg(R10, RCX);
    em->emitMovRegReg(R11, RDX);
    em->emitMovRegMem64(R8, R10, 8);
    em->emitMovRegMem64(R9, R10, 16);
    em->emitCmpRegReg64(R8, R9);
    std::string chanSendFull = freshLabel("chan_send_full");
    em->emitJge(chanSendFull);
    em->emitMovMemReg64(R10, R8, R11);
    em->emitAddRegImm64(R8, 8);
    em->emitMovMemReg64(R10, 8, R8);
    em->emitMovRegMem64(RCX, R10, 24);
    em->emitCallIndirect("SetEvent");
    em->emitMovRegImm64(RAX, 1);
    em->emitRet();
    em->defineLabel(chanSendFull);
    em->emitXorRegReg(RAX, RAX);
    em->emitRet();

    em->defineLabel("w_chan_recv");
    em->emitMovRegReg(R10, RCX);
    em->emitMovRegMem64(RCX, R10, 24);
    em->emitMovRegImm64(RDX, (uint64_t)-1);
    em->emitCallIndirect("WaitForSingleObject");
    em->emitMovRegMem64(R11, R10, 0);
    em->emitMovRegMem64(RAX, R11, 0);
    em->emitAddRegImm64(R11, 8);
    em->emitMovMemReg64(R10, 0, R11);
    em->emitMovRegMem64(RCX, R10, 32);
    em->emitCallIndirect("SetEvent");
    em->emitRet();

    em->defineLabel("w_chan_recv_try");
    em->emitMovRegReg(R10, RCX);
    em->emitMovRegMem64(R8, R10, 0);
    em->emitMovRegMem64(R9, R10, 8);
    em->emitCmpRegReg64(R8, R9);
    std::string chanRecvEmpty = freshLabel("chan_recv_empty");
    em->emitJge(chanRecvEmpty);
    em->emitMovRegMem64(RAX, R8, 0);
    em->emitAddRegImm64(R8, 8);
    em->emitMovMemReg64(R10, 0, R8);
    em->emitMovRegMem64(RCX, R10, 32);
    em->emitCallIndirect("SetEvent");
    em->emitMovRegImm64(RDX, 1);
    em->emitRet();
    em->defineLabel(chanRecvEmpty);
    em->emitXorRegReg(RAX, RAX);
    em->emitRet();

    em->defineLabel("w_mutex_init");
    em->emitMovRegImm64(RCX, (uint64_t)40);
    em->emitCall("w_gc_alloc");
    em->emitPush(RAX);
    em->emitMovRegReg(RCX, RAX);
    em->emitCallIndirect("InitializeCriticalSection");
    em->emitPop(RAX);
    em->emitRet();

    em->defineLabel("w_mutex_lock");
    em->emitCallIndirect("EnterCriticalSection");
    em->emitRet();

    em->defineLabel("w_mutex_unlock");
    em->emitCallIndirect("LeaveCriticalSection");
    em->emitRet();

    em->defineLabel("w_wg_init");
    em->emitMovRegImm64(RCX, (uint64_t)16);
    em->emitCall("w_gc_alloc");
    em->emitPush(RAX);
    em->emitMovMemReg64(RAX, 0, RCX);
    em->emitXorRegReg(RCX, RCX);
    em->emitXorRegReg(RDX, RDX);
    em->emitMovRegImm64(R8, (uint64_t)1);
    em->emitCallIndirect("CreateEventA");
    em->emitMovMemReg64(R10, 8, RAX);
    em->emitPop(RAX);
    em->emitRet();

    em->defineLabel("w_wg_add");
    em->emitMovRegReg(R10, RCX);
    em->emitMovRegMem64(RAX, R10, 0);
    em->emitAddRegReg64(RAX, RDX);
    em->emitMovMemReg64(R10, 0, RAX);
    em->emitRet();

    em->defineLabel("w_wg_done");
    em->emitMovRegReg(R10, RCX);
    em->emitMovRegMem64(RAX, R10, 0);
    em->emitSubRegImm64(RAX, 1);
    em->emitMovMemReg64(R10, 0, RAX);
    em->emitTestRegReg64(RAX, RAX);
    std::string wgDoneSkip = freshLabel("wg_done_skip");
    em->emitJnz(wgDoneSkip);
    em->emitMovRegMem64(RCX, R10, 8);
    em->emitCallIndirect("SetEvent");
    em->defineLabel(wgDoneSkip);
    em->emitRet();

    em->defineLabel("w_wg_wait");
    em->emitPush(RCX);
    std::string wgLoop = freshLabel("wg_wait_loop");
    std::string wgDoneLbl = freshLabel("wg_wait_done");
    em->defineLabel(wgLoop);
    em->emitMovRegMem64(RAX, RCX, 0);
    em->emitTestRegReg64(RAX, RAX);
    em->emitJz(wgDoneLbl);
    em->emitMovRegMem64(RCX, RCX, 8);
    em->emitMovRegImm64(RDX, (uint64_t)100);
    em->emitCallIndirect("WaitForSingleObject");
    em->emitPop(RCX);
    em->emitPush(RCX);
    em->emitJmp(wgLoop);
    em->defineLabel(wgDoneLbl);
    em->emitPop(RCX);
    em->emitRet();

    em->defineLabel("w_go_thunk");
    em->emitLeaRipRel(RAX, ".Lgo_fn_ptr");
    em->emitMovRegMem64(RAX, RAX, 0);
    em->emitCallReg(RAX);
    em->emitXorRegReg(RCX, RCX);
    em->emitCallIndirect("ExitThread");

    // ===== 内置 C 运行时（静态链接，不依赖 msvcrt.dll）=====

    // w_builtin_strlen(RCX = str) -> RAX = length
    em->defineLabel("w_builtin_strlen");
    em->emitPush(RDI);
    em->emitPush(RCX);
    em->emitMovRegReg(RDI, RCX);
    em->emitXorRegReg(RAX, RAX);
    em->emitMovRegImm64(RCX, (uint64_t)-1);
    em->put8(0xF3); em->put8(0xAE);
    em->emitMovRegReg(RAX, RCX);
    em->emitNot64(RAX);
    em->emitSubRegImm64(RAX, 1);
    em->emitPop(RCX);
    em->emitPop(RDI);
    em->emitRet();

    // w_builtin_memcpy(RCX = dst, RDX = src, R8 = n) -> RAX = dst
    em->defineLabel("w_builtin_memcpy");
    em->emitPush(RDI);
    em->emitPush(RSI);
    em->emitPush(RCX);
    em->emitPush(RDX);
    em->emitPush(R8);
    em->emitMovRegReg(RDI, RCX);
    em->emitMovRegReg(RSI, RDX);
    em->emitMovRegReg(RCX, R8);
    em->emitMovRegReg(RAX, RDI);
    em->put8(0xF3); em->put8(0xA4);
    em->emitPop(R8);
    em->emitPop(RDX);
    em->emitPop(RCX);
    em->emitPop(RSI);
    em->emitPop(RDI);
    em->emitRet();

    // w_builtin_memset(RCX = dst, RDX = c, R8 = n) -> RAX = dst
    em->defineLabel("w_builtin_memset");
    em->emitPush(RDI);
    em->emitPush(RCX);
    em->emitPush(RDX);
    em->emitPush(R8);
    em->emitMovRegReg(RDI, RCX);
    em->emitMovRegReg(RAX, RDX);
    em->emitMovRegReg(RCX, R8);
    em->emitMovRegReg(R8, RAX);
    em->emitMovRegReg(RAX, RDI);
    em->put8(0xF3); em->put8(0xAA);
    em->emitPop(R8);
    em->emitPop(RDX);
    em->emitPop(RCX);
    em->emitPop(RDI);
    em->emitRet();

    // w_builtin_malloc(RCX = size) -> RAX = ptr (从 GC heap 分配)
    em->defineLabel("w_builtin_malloc");
    em->emitCall("w_gc_alloc");
    em->emitRet();

    // w_builtin_free(RCX = ptr) -> 空操作（GC 自动回收）
    em->defineLabel("w_builtin_free");
    em->emitRet();

    // w_builtin_exit(RCX = code)
    em->defineLabel("w_builtin_exit");
    em->emitSubRegImm64(RSP, 0x28);
    em->emitCallIndirect("ExitProcess");
    em->emitAddRegImm64(RSP, 0x28);
    em->emitRet();

    // w_builtin_putchar(RCX = c)
    em->defineLabel("w_builtin_putchar");
    em->emitPush(RBX);
    em->emitPush(R12);
    em->emitSubRegImm64(RSP, 0x28);
    em->emitMovRegReg(RBX, RCX);
    em->emitLeaRipRel(R12, ".Lstd_handle");
    em->emitMovRegMem64(R11, R12, 0);
    em->emitTestRegReg64(R11, R11);
    std::string phInit = freshLabel("ph_init");
    em->emitJnz(phInit);
    em->emitMovRegImm64(RCX, (uint64_t)-11);
    em->emitCallIndirect("GetStdHandle");
    em->emitMovMemReg64(R12, 0, RAX);
    em->defineLabel(phInit);
    em->emitMovRegMem64(R11, R12, 0);
    em->emitLeaRipRel(RDX, ".Lchar_buf");
    em->emitMovMemReg8(RDX, 0, RBX);
    em->emitMovRegReg(RCX, R11);
    em->emitMovRegImm64(R8, 1);
    em->emitLeaRipRel(R9, ".Lwritten");
    em->emitMovRegImm64(RAX, 0);
    em->emitMovMemReg64(RSP, 32, RAX);
    em->emitCallIndirect("WriteConsoleA");
    em->emitAddRegImm64(RSP, 0x28);
    em->emitPop(R12);
    em->emitPop(RBX);
    em->emitRet();

    // w_builtin_puts(RCX = str)
    em->defineLabel("w_builtin_puts");
    em->emitPush(RBX);
    em->emitPush(RBP);
    em->emitPush(RSI);
    em->emitPush(RDI);
    em->emitPush(R12);
    em->emitPush(R13);
    em->emitPush(R14);
    em->emitPush(R15);
    em->emitSubRegImm64(RSP, 0x38);
    em->emitMovRegReg(RSI, RCX);
    em->emitMovRegReg(RCX, RSI);
    em->emitCall("w_builtin_strlen");
    em->emitMovRegReg(R12, RAX);
    em->emitLeaRipRel(R10, ".Lstd_handle");
    em->emitMovRegMem64(R13, R10, 0);
    em->emitTestRegReg64(R13, R13);
    std::string psInit = freshLabel("ps_init");
    em->emitJnz(psInit);
    em->emitMovRegImm64(RCX, (uint64_t)-11);
    em->emitCallIndirect("GetStdHandle");
    em->emitMovMemReg64(R10, 0, RAX);
    em->emitMovRegReg(R13, RAX);
    em->defineLabel(psInit);
    em->emitMovRegReg(RCX, R13);
    em->emitMovRegReg(RDX, RSI);
    em->emitMovRegReg(R8, R12);
    em->emitLeaRipRel(R9, ".Lwritten");
    em->emitMovRegImm64(RAX, 0);
    em->emitMovMemReg64(RSP, 32, RAX);
    em->emitCallIndirect("WriteConsoleA");
    em->emitMovRegReg(RCX, R13);
    em->emitLeaRipRel(RDX, ".Lnewline");
    em->emitMovRegImm64(R8, 1);
    em->emitLeaRipRel(R9, ".Lwritten");
    em->emitMovRegImm64(RAX, 0);
    em->emitMovMemReg64(RSP, 32, RAX);
    em->emitCallIndirect("WriteConsoleA");
    em->emitAddRegImm64(RSP, 0x38);
    em->emitPop(R15);
    em->emitPop(R14);
    em->emitPop(R13);
    em->emitPop(R12);
    em->emitPop(RDI);
    em->emitPop(RSI);
    em->emitPop(RBP);
    em->emitPop(RBX);
    em->emitRet();

    // w_builtin_printf(RCX = fmt, ...) -> 简化版：只支持 %s %d %c
    em->defineLabel("w_builtin_printf");
    em->emitPush(RBX);
    em->emitPush(RBP);
    em->emitPush(RSI);
    em->emitPush(RDI);
    em->emitPush(R12);
    em->emitPush(R13);
    em->emitPush(R14);
    em->emitPush(R15);
    em->emitSubRegImm64(RSP, 0x38);
    em->emitMovRegReg(RSI, RCX);
    em->emitMovRegReg(R12, RDX);
    em->emitMovRegReg(R13, R8);
    em->emitMovRegReg(R14, R9);
    em->emitLeaRipRel(R10, ".Lstd_handle");
    em->emitMovRegMem64(R15, R10, 0);
    em->emitTestRegReg64(R15, R15);
    std::string pfInit = freshLabel("pf_init");
    em->emitJnz(pfInit);
    em->emitMovRegImm64(RCX, (uint64_t)-11);
    em->emitCallIndirect("GetStdHandle");
    em->emitMovMemReg64(R10, 0, RAX);
    em->emitMovRegReg(R15, RAX);
    em->defineLabel(pfInit);
    std::string pfLoop = freshLabel("pf_loop");
    std::string pfPct = freshLabel("pf_pct");
    std::string pfDone = freshLabel("pf_done");
    em->defineLabel(pfLoop);
    em->emitMovRegMem8(RAX, RSI, 0);
    em->emitTestRegReg64(RAX, RAX);
    em->emitJz(pfDone);
    em->emitMovRegReg(RDX, RSI);
    em->emitMovRegImm64(RCX, (uint64_t)'%');
    em->emitCmpRegReg64(RAX, RCX);
    em->emitJe(pfPct);
    em->emitMovRegReg(RCX, R15);
    em->emitMovRegImm64(R8, 1);
    em->emitLeaRipRel(R9, ".Lwritten");
    em->emitMovRegImm64(RAX, 0);
    em->emitMovMemReg64(RSP, 32, RAX);
    em->emitCallIndirect("WriteConsoleA");
    em->emitAddRegImm64(RSI, 1);
    em->emitJmp(pfLoop);
    em->defineLabel(pfPct);
    em->emitAddRegImm64(RSI, 1);
    em->emitMovRegMem8(RAX, RSI, 0);
    em->emitMovRegReg(RDX, R12);
    em->emitMovRegReg(R12, R13);
    em->emitMovRegReg(R13, R14);
    em->emitMovRegReg(RCX, R15);
    em->emitMovRegImm64(R8, 1);
    em->emitLeaRipRel(R9, ".Lwritten");
    em->emitMovRegImm64(RAX, 0);
    em->emitMovMemReg64(RSP, 32, RAX);
    em->emitCallIndirect("WriteConsoleA");
    em->emitAddRegImm64(RSI, 1);
    em->emitJmp(pfLoop);
    em->defineLabel(pfDone);
    em->emitAddRegImm64(RSP, 0x38);
    em->emitPop(R15);
    em->emitPop(R14);
    em->emitPop(R13);
    em->emitPop(R12);
    em->emitPop(RDI);
    em->emitPop(RSI);
    em->emitPop(RBP);
    em->emitPop(RBX);
    em->emitRet();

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
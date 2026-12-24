#include "typecheck.h"
#include <sstream>

namespace wlang {

void TypeChecker::openScope() { scopes_.emplace_back(); }

void TypeChecker::closeScope() {
    if (!scopes_.empty()) scopes_.pop_back();
}

void TypeChecker::declareVar(const std::string& name, Type t) {
    if (!scopes_.empty()) scopes_.back()[name] = t;
}

Type* TypeChecker::lookupVar(const std::string& name) {
    for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
        auto f = it->find(name);
        if (f != it->end()) return &f->second;
    }
    return nullptr;
}

bool TypeChecker::isIntKind(TypeKind k) {
    return k == TypeKind::U8 || k == TypeKind::U16 || k == TypeKind::U32 || k == TypeKind::U64 ||
           k == TypeKind::W8 || k == TypeKind::W16 || k == TypeKind::W32 || k == TypeKind::W64 ||
           k == TypeKind::F32 || k == TypeKind::F64;
}

bool TypeChecker::isNumeric(const Type& t) {
    return isIntKind(t.kind);
}

const char* TypeChecker::kindName(TypeKind k) {
    switch (k) {
        case TypeKind::U8:  return "u8";
        case TypeKind::U16: return "u16";
        case TypeKind::U32: return "u32";
        case TypeKind::U64: return "u64";
        case TypeKind::W8:  return "w8";
        case TypeKind::W16: return "w16";
        case TypeKind::W32: return "w32";
        case TypeKind::W64: return "w64";
        case TypeKind::F32: return "f32";
        case TypeKind::F64: return "f64";
        case TypeKind::Str:  return "wstring";
        case TypeKind::Ptr:  return "wptr";
        case TypeKind::Obj:  return "obj";
        case TypeKind::Void: return "void";
    }
    return "?";
}

bool TypeChecker::isCompatible(const Type& expected, const Type& actual) {
    // 抽象泛型类型形参（T）在具体化前与任何类型兼容
    bool expAbstract = expected.kind == TypeKind::Obj && genericTypeParams_.count(expected.objName) > 0;
    bool actAbstract = actual.kind == TypeKind::Obj && genericTypeParams_.count(actual.objName) > 0;
    if (expAbstract || actAbstract) return true;
    if (expected.kind == actual.kind) return true;
    if (isIntKind(expected.kind) && isIntKind(actual.kind)) return true;
    // 整数 0 可赋值给指针（null）
    if (expected.kind == TypeKind::Ptr && isIntKind(actual.kind)) return true;
    if (isIntKind(expected.kind) && actual.kind == TypeKind::Ptr) return true;
    // Str（wstring）接受整数（0 = null string）
    if (expected.kind == TypeKind::Str && isIntKind(actual.kind)) return true;
    if (isIntKind(expected.kind) && actual.kind == TypeKind::Str) return true;
    if ((expected.kind == TypeKind::Str && actual.kind == TypeKind::Ptr) ||
        (expected.kind == TypeKind::Ptr && actual.kind == TypeKind::Str)) return true;
    // u8 数组作为字符串缓冲时，u8 和 wptr/wstring 兼容（简化数组类型系统）
    if ((expected.kind == TypeKind::U8 && actual.kind == TypeKind::Ptr) ||
        (expected.kind == TypeKind::Ptr && actual.kind == TypeKind::U8)) return true;
    if ((expected.kind == TypeKind::U8 && actual.kind == TypeKind::Str) ||
        (expected.kind == TypeKind::Str && actual.kind == TypeKind::U8)) return true;
    return false;
}

void TypeChecker::report(Expr* e, const std::string& msg) {
    if (hasError_) return;
    hasError_ = true;
    std::ostringstream ss;
    ss << "line " << e->line << ": " << msg;
    err_ = ss.str();
}

void TypeChecker::report(Stmt* s, const std::string& msg) {
    if (hasError_) return;
    hasError_ = true;
    std::ostringstream ss;
    ss << "line " << s->line << ": " << msg;
    err_ = ss.str();
}

Type TypeChecker::checkExpr(Expr* e) {
    if (!e) return Type{};
    if (hasError_) return e->type;

    switch (e->kind) {
        case ExprKind::IntLit:
            if (e->type.kind == TypeKind::U32) e->type.kind = TypeKind::W32;
            return e->type;

        case ExprKind::StrLit:
            e->type.kind = TypeKind::Str;
            return e->type;

        case ExprKind::Var: {
            Type* t = lookupVar(e->name);
            if (!t) {
                auto fi = funcSig_.find(e->name);
                if (fi != funcSig_.end()) {
                    Type ptrT; ptrT.kind = TypeKind::Ptr;
                    e->type = ptrT;
                    return ptrT;
                }
                std::ostringstream ss;
                ss << "undefined variable '" << e->name << "'";
                report(e, ss.str());
                return Type{};
            }
            e->type = *t;
            return *t;
        }

        case ExprKind::Bin: {
            Type lt = checkExpr(e->lhs.get());
            Type rt = checkExpr(e->rhs.get());

            if (e->op == Tok::Plus || e->op == Tok::Minus || e->op == Tok::Star ||
                e->op == Tok::Slash || e->op == Tok::Percent ||
                e->op == Tok::Shl || e->op == Tok::Shr ||
                e->op == Tok::Amp || e->op == Tok::BitOr || e->op == Tok::BitXor) {
                bool ptrArith =
                    ((lt.kind == TypeKind::Ptr && isIntKind(rt.kind)) ||
                     (rt.kind == TypeKind::Ptr && isIntKind(lt.kind)) ||
                     (lt.kind == TypeKind::Str && isIntKind(rt.kind)) ||
                     (rt.kind == TypeKind::Str && isIntKind(lt.kind)));
                if (!ptrArith && (!isNumeric(lt) || !isNumeric(rt))) {
                    std::ostringstream ss;
                    ss << "arithmetic operator requires numeric operands, got "
                       << kindName(lt.kind) << " and " << kindName(rt.kind);
                    report(e, ss.str());
                }
            }

            if (e->op == Tok::EqEq || e->op == Tok::NotEq || e->op == Tok::Lt ||
                e->op == Tok::Gt || e->op == Tok::Le || e->op == Tok::Ge ||
                e->op == Tok::And || e->op == Tok::Or) {
                Type r; r.kind = TypeKind::W32;
                e->type = r;
                return r;
            }

            e->type = lt;
            return lt;
        }

        case ExprKind::Unary: {
            Type t = checkExpr(e->operand.get());
            e->type = t;
            return t;
        }

        case ExprKind::Assign: {
            Type rt = checkExpr(e->rhs.get());
            if (e->target->kind == ExprKind::Var) {
                Type* lt = lookupVar(e->target->name);
                if (lt) {
                    if (!isCompatible(*lt, rt)) {
                        std::ostringstream ss;
                        ss << "cannot assign " << kindName(rt.kind)
                           << " to variable of type " << kindName(lt->kind);
                        report(e, ss.str());
                    }
                    e->type = *lt;
                    return *lt;
                }
            }
            if (e->target) checkExpr(e->target.get());
            e->type = rt;
            return rt;
        }

        case ExprKind::Cast: {
            if (e->castSrc) checkExpr(e->castSrc.get());
            e->type = e->castType;
            return e->castType;
        }

        case ExprKind::Call: {
            auto fi = funcSig_.find(e->callee);
            if (fi != funcSig_.end()) {
                if ((int)e->args.size() != (int)fi->second.params.size() && !fi->second.variadic) {
                    std::ostringstream ss;
                    ss << "function '" << e->callee << "' expects "
                       << fi->second.params.size() << " args, got " << e->args.size();
                    report(e, ss.str());
                }
                size_t checkCount = std::min(e->args.size(), fi->second.params.size());
                bool isGeneric = genericFnNames_.count(e->callee) > 0;
                for (size_t i = 0; i < checkCount; i++) {
                    Type at = checkExpr(e->args[i].get());
                    // 泛型函数的形参是抽象类型 T，调用点放宽兼容检查（由 monomorphize 具体化）
                    if (!isGeneric && !isCompatible(fi->second.params[i].type, at)) {
                        std::ostringstream ss;
                        ss << "arg " << (i + 1) << " of '" << e->callee
                           << "' expects " << kindName(fi->second.params[i].type.kind)
                           << ", got " << kindName(at.kind);
                        report(e, ss.str());
                    }
                }
                for (size_t i = checkCount; i < e->args.size(); i++) checkExpr(e->args[i].get());
                e->type = fi->second.retType;
                return fi->second.retType;
            }
            for (auto& a : e->args) checkExpr(a.get());
            return Type{};
        }

        case ExprKind::Index: {
            Type bt = checkExpr(e->base.get());
            checkExpr(e->index.get());
            // wstring / wptr 索引返回 u8（字节）
            if (bt.kind == TypeKind::Str || bt.kind == TypeKind::Ptr) {
                e->type = Type{TypeKind::U8};
                return e->type;
            }
            e->type = bt;
            return bt;
        }

        case ExprKind::Member: {
            checkExpr(e->object.get());
            e->type = Type{};
            return e->type;
        }

        case ExprKind::MethodCall: {
            checkExpr(e->object.get());
            for (auto& a : e->args) checkExpr(a.get());
            e->type = Type{};
            return e->type;
        }

        case ExprKind::Star: {
            Type t = checkExpr(e->operand.get());
            e->type = t;
            return t;
        }

        case ExprKind::Ternary: {
            checkExpr(e->ternCond.get());
            Type tt = checkExpr(e->ternThen.get());
            Type et = checkExpr(e->ternElse.get());
            e->type = tt;
            return tt;
        }
        case ExprKind::ArrayInit: {
            Type elemType;
            for (auto& a : e->args) elemType = checkExpr(a.get());
            e->type = elemType;
            return elemType;
        }

        case ExprKind::GcNew:
        case ExprKind::StackNew: {
            for (auto& a : e->allocArgs) checkExpr(a.get());
            e->type.kind = TypeKind::Ptr;
            if (e->allocType.kind == TypeKind::Obj) {
                e->type.objName = e->allocType.objName;
            }
            return e->type;
        }

        case ExprKind::ChanMake: {
            if (e->chanCap) checkExpr(e->chanCap.get());
            e->type.kind = TypeKind::Ptr;
            return e->type;
        }

        case ExprKind::ChanRecv: {
            if (e->recvChan) checkExpr(e->recvChan.get());
            e->type.kind = TypeKind::W32;
            return e->type;
        }

        case ExprKind::GoCall: {
            for (auto& a : e->goArgs) checkExpr(a.get());
            e->type.kind = TypeKind::Void;
            return e->type;
        }
    }
    return e->type;
}

void TypeChecker::checkStmt(Stmt* s) {
    if (!s || hasError_) return;

    switch (s->kind) {
        case StmtKind::Block: {
            openScope();
            for (auto& st : s->body) checkStmt(st.get());
            closeScope();
            break;
        }

        case StmtKind::LetStmt: {
            Type t = s->letType;
            // 数组变量 decay 为指针类型
            if (s->arraySize > 0) {
                Type ptrT; ptrT.kind = TypeKind::Ptr;
                declareVar(s->letName, ptrT);
                break;
            }
            if (s->init) {
                Type it = checkExpr(s->init.get());
                if (!s->hasType) {
                    t = it;
                    s->letType = it;
                } else if (!isCompatible(t, it)) {
                    std::ostringstream ss;
                    ss << "cannot initialize variable '" << s->letName
                       << "' of type " << kindName(t.kind)
                       << " with " << kindName(it.kind);
                    report(s, ss.str());
                }
                if (it.kind == TypeKind::Ptr && !it.objName.empty()) {
                    t.objName = it.objName;
                    s->letType = t;
                }
            }
            declareVar(s->letName, t);
            break;
        }

        case StmtKind::ReturnStmt: {
            if (s->retExpr) {
                Type rt = checkExpr(s->retExpr.get());
                if (curFnRetType_.kind != TypeKind::Void) {
                    if (!isCompatible(curFnRetType_, rt)) {
                        std::ostringstream ss;
                        ss << "return type mismatch: function '" << curFnName_
                           << "' expects " << kindName(curFnRetType_.kind)
                           << ", got " << kindName(rt.kind);
                        report(s, ss.str());
                    }
                }
            } else {
                if (curFnRetType_.kind != TypeKind::Void) {
                    std::ostringstream ss;
                    ss << "function '" << curFnName_ << "' expects "
                       << kindName(curFnRetType_.kind) << " return value";
                    report(s, ss.str());
                }
            }
            break;
        }

        case StmtKind::IfStmt: {
            if (s->cond) checkExpr(s->cond.get());
            checkStmt(s->thenBranch.get());
            if (s->elseBranch) checkStmt(s->elseBranch.get());
            break;
        }

        case StmtKind::WhileStmt:
        case StmtKind::ForStmt: {
            if (s->forInit) checkStmt(s->forInit.get());
            if (s->loopCond) checkExpr(s->loopCond.get());
            if (s->forUpdate) checkExpr(s->forUpdate.get());
            checkStmt(s->loopBody.get());
            break;
        }

        case StmtKind::ExprStmt:
            if (s->expr) checkExpr(s->expr.get());
            break;

        case StmtKind::PrintStmt:
            for (auto& item : s->printItems) checkExpr(item.get());
            break;

        case StmtKind::BreakStmt:
        case StmtKind::ContinueStmt:
            break;

        case StmtKind::ThrowStmt:
            if (s->throwCode) checkExpr(s->throwCode.get());
            if (s->throwValue) checkExpr(s->throwValue.get());
            break;

        case StmtKind::TryStmt: {
            checkStmt(s->tryBody.get());
            for (auto& cb : s->catchBodies) checkStmt(cb.get());
            if (s->finallyBody) checkStmt(s->finallyBody.get());
            break;
        }

        case StmtKind::ChanSendStmt:
            if (s->sendChan) checkExpr(s->sendChan.get());
            if (s->sendValue) checkExpr(s->sendValue.get());
            break;

        case StmtKind::GoStmt:
            for (auto& a : s->goArgs) checkExpr(a.get());
            break;

        case StmtKind::GcStmt:
            if (s->gcExpr) checkExpr(s->gcExpr.get());
            break;

        case StmtKind::UnsafeStmt:
            checkStmt(s->unsafeBody.get());
            break;

        case StmtKind::MutexStmt:
        case StmtKind::WgStmt:
            break;
    }
}

void TypeChecker::checkFn(FnDecl& fn) {
    curFnName_ = fn.name;
    curFnRetType_ = fn.retType;
    openScope();
    for (auto& p : fn.params) declareVar(p.name, p.type);
    // 泛型函数体含抽象类型形参（T），无法严格检查；跳过节体，
    // 待 monomorphize 克隆出具体类型版本后再检查。
    if (fn.typeParams.empty() && fn.body) checkStmt(fn.body.get());
    closeScope();
}

bool TypeChecker::check(Module& m, std::string& err) {
    err_ = "";
    hasError_ = false;
    funcSig_.clear();
    genericFnNames_.clear();
    genericTypeParams_.clear();
    scopes_.clear();

    for (auto& fn : m.funcs) {
        FnSig sig;
        sig.name = fn.name;
        sig.isExtern = fn.isExtern;
        sig.isExport = fn.isExport;
        sig.variadic = fn.variadic;
        sig.retType = fn.retType;
        for (auto& p : fn.params) sig.params.push_back(p);
        funcSig_[fn.name] = sig;
        if (!fn.typeParams.empty()) {
            genericFnNames_.insert(fn.name);
            for (auto& tp : fn.typeParams) genericTypeParams_.insert(tp);
        }
    }
    for (auto& s : m.exports) {
        if (funcSig_.count(s.name) == 0) funcSig_[s.name] = s;
    }

    // 注册内置函数
    auto addBuiltin = [&](const std::string& name, Type ret, std::vector<Type> params, bool variadic = false) {
        if (funcSig_.count(name) == 0) {
            FnSig sig; sig.name = name; sig.retType = ret; sig.variadic = variadic;
            for (size_t i = 0; i < params.size(); i++) {
                Param p; p.type = params[i]; p.name = "arg" + std::to_string(i);
                sig.params.push_back(p);
            }
            funcSig_[name] = sig;
        }
    };
    Type voidT; voidT.kind = TypeKind::Void;
    Type strT; strT.kind = TypeKind::Str;
    Type ptrT; ptrT.kind = TypeKind::Ptr;
    Type w32T; w32T.kind = TypeKind::W32;
    Type w64T; w64T.kind = TypeKind::W64;
    addBuiltin("println", voidT, {strT});
    addBuiltin("print", voidT, {strT});
    addBuiltin("puts", w32T, {strT});
    addBuiltin("printf", w32T, {strT}, true);
    addBuiltin("malloc", ptrT, {w64T});
    addBuiltin("free", voidT, {ptrT});
    addBuiltin("memcpy", ptrT, {ptrT, ptrT, w64T});
    addBuiltin("memset", ptrT, {ptrT, w32T, w64T});
    addBuiltin("strlen", w64T, {strT});
    addBuiltin("strcmp", w32T, {strT, strT});
    addBuiltin("strcpy", ptrT, {ptrT, strT});
    addBuiltin("strcat", ptrT, {ptrT, strT});
    addBuiltin("exit", voidT, {w32T});
    addBuiltin("abort", voidT, {});
    addBuiltin("open", w32T, {strT, w32T});
    addBuiltin("read", w64T, {w32T, ptrT, w64T});
    addBuiltin("write", w64T, {w32T, ptrT, w64T});
    addBuiltin("close", w32T, {w32T});
    addBuiltin("lseek", w64T, {w32T, w64T, w32T});
    addBuiltin("mkdir", w32T, {strT, w32T});
    addBuiltin("mkdir_r", w32T, {strT});
    addBuiltin("file_read_all", w32T, {strT, ptrT, w32T});
    addBuiltin("file_write_all", w32T, {strT, ptrT, w32T});
    addBuiltin("file_exists", w32T, {strT});
    addBuiltin("getcwd", ptrT, {ptrT, w64T});
    addBuiltin("chdir", w32T, {strT});
    addBuiltin("rename", w32T, {strT, strT});
    addBuiltin("unlink", w32T, {strT});
    addBuiltin("spawn", w32T, {ptrT});
    addBuiltin("waitpid", w32T, {w32T, ptrT, w32T});
    addBuiltin("pipe", w32T, {ptrT});
    addBuiltin("fork", w32T, {});
    addBuiltin("execvp", w32T, {strT, ptrT});
    addBuiltin("signal", ptrT, {w32T, ptrT});
    addBuiltin("alarm", w32T, {w32T});
    addBuiltin("time", w64T, {ptrT});
    addBuiltin("clock", w64T, {});
    addBuiltin("system", w32T, {strT});
    addBuiltin("getpid", w32T, {});
    addBuiltin("getppid", w32T, {});
    addBuiltin("isatty", w32T, {w32T});
    addBuiltin("access", w32T, {strT, w32T});
    addBuiltin("stat", w32T, {strT, ptrT});
    addBuiltin("opendir", ptrT, {strT});
    addBuiltin("readdir", ptrT, {ptrT});
    addBuiltin("closedir", w32T, {ptrT});
    addBuiltin("getenv", ptrT, {strT});
    addBuiltin("setenv", w32T, {strT, strT, w32T});
    addBuiltin("htonl", w32T, {w32T});
    addBuiltin("htons", w32T, {w32T});
    addBuiltin("ntohl", w32T, {w32T});
    addBuiltin("ntohs", w32T, {w32T});
    addBuiltin("socket", w32T, {w32T, w32T, w32T});
    addBuiltin("connect", w32T, {w32T, ptrT, w32T});
    addBuiltin("bind", w32T, {w32T, ptrT, w32T});
    addBuiltin("listen", w32T, {w32T, w32T});
    addBuiltin("accept", w32T, {w32T, ptrT, ptrT});
    addBuiltin("send", w64T, {w32T, ptrT, w64T, w32T});
    addBuiltin("recv", w64T, {w32T, ptrT, w64T, w32T});
    addBuiltin("setsockopt", w32T, {w32T, w32T, w32T, ptrT, w32T});
    addBuiltin("inet_pton", w32T, {w32T, strT, ptrT});
    addBuiltin("inet_ntop", ptrT, {w32T, ptrT, ptrT, w64T});
    addBuiltin("gethostbyname", ptrT, {strT});
    addBuiltin("sleep", voidT, {w32T});
    addBuiltin("usleep", w32T, {w64T});

    openScope();
    for (auto& g : m.globalInit) {
        if (g && g->kind == StmtKind::LetStmt) {
            // 数组变量 decay 为指针类型
            if (g->arraySize > 0) {
                Type ptrT; ptrT.kind = TypeKind::Ptr;
                declareVar(g->letName, ptrT);
            } else {
                declareVar(g->letName, g->letType);
            }
        }
    }

    for (auto& fn : m.funcs) {
        if (fn.isExtern) continue;
        checkFn(fn);
        if (hasError_) { err = err_; return false; }
    }

    err = err_;
    return true;
}

} // namespace wlang
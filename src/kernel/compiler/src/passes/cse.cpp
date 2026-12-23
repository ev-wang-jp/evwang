#include "cse.h"
#include <unordered_map>
#include <string>

namespace wlang {

namespace {

// 生成表达式的唯一签名（用于 CSE 匹配）
std::string exprSig(const Expr* e) {
    if (!e) return "";
    switch (e->kind) {
        case ExprKind::IntLit:
            return "i:" + std::to_string(e->ival);
        case ExprKind::Var:
            return "v:" + e->name;
        case ExprKind::Bin: {
            std::string l = exprSig(e->lhs.get());
            std::string r = exprSig(e->rhs.get());
            return "b:" + std::to_string((int)e->op) + ":" + l + ":" + r;
        }
        case ExprKind::Index: {
            std::string b = exprSig(e->base.get());
            std::string i = exprSig(e->index.get());
            return "idx:" + b + ":" + i;
        }
        case ExprKind::Member: {
            std::string o = exprSig(e->object.get());
            return "m:" + o + ":" + e->member;
        }
        case ExprKind::Unary:
            return "u:" + std::to_string((int)e->unop) + ":" + exprSig(e->operand.get());
        case ExprKind::Cast:
            return "c:" + std::to_string((int)e->castType.kind) + ":" + exprSig(e->castSrc.get());
        default:
            return "";
    }
}

// 判断表达式是否为"纯"（无副作用，可安全复用）
bool isPure(const Expr* e) {
    if (!e) return false;
    switch (e->kind) {
        case ExprKind::IntLit:
        case ExprKind::Var:
        case ExprKind::Bin:
        case ExprKind::Index:
        case ExprKind::Member:
        case ExprKind::Unary:
        case ExprKind::Cast:
            return true;
        default:
            return false;
    }
}

// 收集表达式中引用的所有变量名
void collectVars(const Expr* e, std::unordered_map<std::string, bool>& vars) {
    if (!e) return;
    switch (e->kind) {
        case ExprKind::Var:
            vars[e->name] = true;
            break;
        case ExprKind::Bin:
            collectVars(e->lhs.get(), vars);
            collectVars(e->rhs.get(), vars);
            break;
        case ExprKind::Index:
            collectVars(e->base.get(), vars);
            collectVars(e->index.get(), vars);
            break;
        case ExprKind::Member:
            collectVars(e->object.get(), vars);
            break;
        case ExprKind::Unary:
            collectVars(e->operand.get(), vars);
            break;
        case ExprKind::Cast:
            collectVars(e->castSrc.get(), vars);
            break;
        default:
            break;
    }
}

// 块内 CSE：在一个块内消除公共子表达式
class BlockCSE {
public:
    // 已计算表达式签名 -> 变量名（复用源）
    std::unordered_map<std::string, std::string> computed;

    // 变量 -> 依赖该变量的所有表达式签名（用于失效）
    std::unordered_map<std::string, std::unordered_map<std::string, bool>> dependents;

    void invalidateVar(const std::string& var) {
        auto it = dependents.find(var);
        if (it == dependents.end()) return;
        for (auto& sigPair : it->second) {
            computed.erase(sigPair.first);
        }
        dependents.erase(it);
    }

    void processStmt(Stmt* s) {
        if (!s) return;
        switch (s->kind) {
            case StmtKind::LetStmt: {
                if (s->init && isPure(s->init.get())) {
                    std::string sig = exprSig(s->init.get());
                    if (!sig.empty()) {
                        auto it = computed.find(sig);
                        if (it != computed.end()) {
                            // 复用：将 init 替换为变量引用
                            auto varExpr = std::make_unique<Expr>();
                            varExpr->kind = ExprKind::Var;
                            varExpr->name = it->second;
                            varExpr->type = s->init->type;
                            s->init = std::move(varExpr);
                        } else {
                            // 记录：(sig) -> letName
                            computed[sig] = s->letName;
                            // 记录依赖
                            std::unordered_map<std::string, bool> vars;
                            collectVars(s->init.get(), vars);
                            for (auto& v : vars) {
                                dependents[v.first][sig] = true;
                            }
                        }
                    }
                }
                invalidateVar(s->letName);
                break;
            }
            case StmtKind::ExprStmt: {
                // 处理赋值表达式（ExprKind::Assign）
                if (s->expr && s->expr->kind == ExprKind::Assign) {
                    if (s->expr->target) {
                        std::unordered_map<std::string, bool> vars;
                        collectVars(s->expr->target.get(), vars);
                        for (auto& v : vars) {
                            invalidateVar(v.first);
                        }
                    }
                }
                break;
            }
            case StmtKind::Block: {
                BlockCSE child;
                for (auto& st : s->body) {
                    child.processStmt(st.get());
                }
                break;
            }
            case StmtKind::IfStmt: {
                if (s->thenBranch) {
                    BlockCSE thenBlock;
                    thenBlock.processStmt(s->thenBranch.get());
                }
                if (s->elseBranch) {
                    BlockCSE elseBlock;
                    elseBlock.processStmt(s->elseBranch.get());
                }
                break;
            }
            case StmtKind::WhileStmt: {
                if (s->loopBody) {
                    BlockCSE bodyBlock;
                    bodyBlock.processStmt(s->loopBody.get());
                }
                break;
            }
            default:
                break;
        }
    }
};

} // namespace

void eliminateCommonSubexpressions(Module& m) {
    for (auto& fn : m.funcs) {
        if (!fn.body) continue;
        BlockCSE cse;
        cse.processStmt(fn.body.get());
    }
}

} // namespace wlang
#include "deadcode.h"

namespace wlang {

// 判断表达式是否有副作用（无副作用的纯计算结果若未被使用可安全删除）
static bool hasSideEffect(Expr* e) {
    if (!e) return false;
    switch (e->kind) {
        case ExprKind::Call:     // 函数调用（可能改全局/IO）
        case ExprKind::Assign:   // 赋值（修改存储）
        case ExprKind::GcNew:    // 内存分配
        case ExprKind::GoCall:   // goroutine 启动
        case ExprKind::MethodCall: // 方法调用
            return true;
        default:
            return false;
    }
}

// 递归清理语句列表中的死代码
static void cleanStmts(std::vector<StmtPtr>& stmts) {
    for (auto it = stmts.begin(); it != stmts.end(); ) {
        Stmt* s = it->get();
        if (!s) { it = stmts.erase(it); continue; }

        switch (s->kind) {
            case StmtKind::ExprStmt:
                // 纯表达式语句且无副作用 => 死代码，删除
                if (s->expr && !hasSideEffect(s->expr.get())) {
                    it = stmts.erase(it);
                    continue;
                }
                break;
            case StmtKind::Block:
                cleanStmts(s->body);
                break;
            case StmtKind::IfStmt:
                if (s->thenBranch) cleanStmts(s->thenBranch->body);
                if (s->elseBranch) cleanStmts(s->elseBranch->body);
                break;
            case StmtKind::WhileStmt:
                if (s->loopBody) cleanStmts(s->loopBody->body);
                break;
            case StmtKind::ForStmt:
                if (s->loopBody) cleanStmts(s->loopBody->body);
                break;
            case StmtKind::TryStmt:
                if (s->tryBody) cleanStmts(s->tryBody->body);
                for (auto& cb : s->catchBodies) if (cb) cleanStmts(cb->body);
                if (s->finallyBody) cleanStmts(s->finallyBody->body);
                break;
            case StmtKind::UnsafeStmt:
                if (s->unsafeBody) cleanStmts(s->unsafeBody->body);
                break;
            default:
                break;
        }
        ++it;
    }
}

void eliminateDeadCode(Module& m) {
    for (auto& fn : m.funcs) {
        if (fn.body) cleanStmts(fn.body->body);
    }
}

} // namespace wlang
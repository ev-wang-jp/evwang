#ifndef EVWANG_SQL_RUNTIME_H
#define EVWANG_SQL_RUNTIME_H

#include <string>
#include <vector>

#include "db/engine.h"

namespace evwang::db {

// ---- 词法 token ----
enum class Tk { Id, Num, Str, Sym, Kw, End };

struct Token {
    Tk kind = Tk::End;
    std::string text;     // Id/Kw/Num: 原文本; Str: 去引号后
    bool quoted = false;  // Str 字面量
};

// ---- 受限 SQL 表达式 AST ----
enum class ExprKind { Lit, Col, Bin, Call };

struct Expr {
    ExprKind kind = ExprKind::Lit;
    std::string lit;            // Lit 字符串 / Col 列名 / Call 函数名
    char op = 0;                // Bin: 算术运算符；CMP 用 Call
    std::vector<Expr> args;
    bool star = false;          // COUNT(*)
    bool distinct = false;      // 聚合 DISTINCT / ISNULL 取反
};

// ---- 值 ----
struct Val {
    std::string s;
    bool nul = false;           // 是否为 NULL
};

// ---- 关系：列头 + 行 ----
struct Relation {
    std::vector<std::string> cols;   // 列名（可带 qual. 前缀）
    std::vector<std::vector<std::string>> rows;
};

// ---- 解析游标 ----
struct Cur {
    const std::vector<Token>& ts;
    size_t pos = 0;
    size_t end = 0;   // 0 = 无界（读到语句 End）
};

// ---- 接口（跨编译单元共享） ----
std::string upS(const std::string& s);
std::vector<Token> tokenize(const std::string& sql);

Expr parseExpr(Engine& eng, Cur& c);
bool truthy(const Val& v);
Val evalExpr(const Expr& e, const Relation& rel, const std::vector<std::vector<std::string>>& rows);
int resolveRelCol(const Relation& rel, const std::string& ref);
std::string cellAt(const Relation& rel, const std::vector<std::string>& row, const std::string& ref);

// 执行一条 SQL，SELECT 结果写入 rows，返回受影响/查询行数；失败 -1
int64_t execSql(Engine& eng, const std::string& sql,
                std::vector<std::vector<std::string>>& rows);

// 执行一条 SELECT，列名写入 cols，结果写入 rows，返回行数；失败 -1
int64_t execSqlCols(Engine& eng, const std::string& sql,
                    std::vector<std::string>& cols,
                    std::vector<std::vector<std::string>>& rows);

}  // namespace evwang::db

#endif  // EVWANG_SQL_RUNTIME_H
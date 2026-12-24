#pragma once
#include "ast.h"
#include "lexer.h"
#include <set>

namespace wlang {

// 递归下降语法分析器
class Parser {
public:
    Parser(std::vector<Token> toks, const std::string& src);
    // 解析整个 .w 文件，产出 Module
    Module parse();
    const std::string& error() const { return err_; }
    bool ok() const { return err_.empty(); }

private:
    std::vector<Token> toks_;
    size_t pos_ = 0;
    const std::string& src_;
    std::string err_;
    int loopDepth_ = 0;
    std::set<std::string> objTypes_;   // 已声明的 obj 类型名（可作为类型使用）
    std::set<std::string> genericParams_; // 当前函数的泛型形参名（仅函数体解析期有效）

    const Token& peek(int off = 0) const;
    const Token& cur() const { return toks_[pos_]; }
    bool at(Tok k) const;
    bool atIdent() const { return cur().kind == Tok::Ident; }
    const Token& consume(Tok k, const char* what);
    bool tryConsume(Tok k);

    // 顶层
    void parseImport(Module& m);
    void parseObj(Module& m);
    FnDecl parseFn(bool isExport, bool isExtern);

    // 语句
    StmtPtr parseStatement();
    StmtPtr parseBlock();
    StmtPtr parseVarDecl();
    StmtPtr parseIf();
    StmtPtr parseWhile();
    StmtPtr parseFor();
    StmtPtr parseReturn();
    StmtPtr parseOut();
    StmtPtr parseThrow();
    StmtPtr parseTry();
    StmtPtr parseUnsafe();
    StmtPtr parseChanSend();
    StmtPtr parseGoStmt();
    StmtPtr parseGcStmt();
    StmtPtr parseSelect();
    StmtPtr parseAtomicStmt();
    StmtPtr parseYieldStmt();
    StmtPtr parseSleepStmt();

    // 表达式（优先级爬升）
    ExprPtr parseExpr();
    ExprPtr parseAssign();
    ExprPtr parseTernary();
    ExprPtr parseOr();
    ExprPtr parseAnd();
    ExprPtr parseBitOr();
    ExprPtr parseBitXor();
    ExprPtr parseBitAnd();
    ExprPtr parseEquality();
    ExprPtr parseRelational();
    ExprPtr parseShift();
    ExprPtr parseAdditive();
    ExprPtr parseMultiplicative();
    ExprPtr parseUnary();
    ExprPtr parsePostfix();
    ExprPtr parsePrimary();
    ExprPtr parseGcNew();
    ExprPtr parseStackNew();
    ExprPtr parseChanMake();
    ExprPtr parseChanRecv();
    ExprPtr parseGoCall();

    bool isTypeToken(const Token& t) const;
    Type parseType();
    void fail(const std::string& msg, const Token& t);
};

} // namespace wlang
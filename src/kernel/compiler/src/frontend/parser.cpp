#include "parser.h"

namespace wlang {

Parser::Parser(std::vector<Token> toks, const std::string& src)
    : toks_(std::move(toks)), src_(src) {}

const Token& Parser::peek(int off) const {
    size_t p = pos_ + (size_t)off;
    if (p >= toks_.size()) return toks_.back();
    return toks_[p];
}

bool Parser::at(Tok k) const { return cur().kind == k; }

const Token& Parser::consume(Tok k, const char* what) {
    if (cur().kind != k) {
        fail(std::string("expected '") + what + "'", cur());
    }
    return toks_[pos_++];
}

bool Parser::tryConsume(Tok k) {
    if (at(k)) { pos_++; return true; }
    return false;
}

void Parser::fail(const std::string& msg, const Token& t) {
    if (err_.empty()) {
        err_ = "syntax error at line " + std::to_string(t.line)
             + ", near '" + (t.text.empty() ? "?" : t.text)
             + "': " + msg;
    }
}

static long long evalConstExpr(const Expr* e) {
    if (!e) return 0;
    if (e->kind == ExprKind::IntLit) return (long long)e->ival;
    if (e->kind == ExprKind::Bin) {
        long long l = evalConstExpr(e->lhs.get());
        long long r = evalConstExpr(e->rhs.get());
        switch (e->op) {
            case Tok::Plus: return l + r;
            case Tok::Minus: return l - r;
            case Tok::Star2: return l * r;
            case Tok::Slash: return r != 0 ? l / r : 0;
            case Tok::Percent: return r != 0 ? l % r : 0;
            case Tok::Shl: return l << r;
            case Tok::Shr: return l >> r;
            case Tok::Amp: return l & r;
            case Tok::BitOr: return l | r;
            case Tok::BitXor: return l ^ r;
            default: return 0;
        }
    }
    return 0;
}

bool Parser::isTypeToken(const Token& t) const {
    Type dummy;
    return t.kind == Tok::Ident && (parseTypeName(t.text, dummy) || objTypes_.count(t.text) || genericParams_.count(t.text));
}

Type Parser::parseType() {
    if (!atIdent()) { fail("expected a type", cur()); return Type{}; }
    Type t;
    if (parseTypeName(cur().text, t)) { pos_++; return t; }
    if (objTypes_.count(cur().text) || genericParams_.count(cur().text)) {
        t.kind = TypeKind::Obj;
        t.objName = cur().text;
        pos_++;
        return t;
    }
    fail("unknown type '" + cur().text + "'", cur());
    return Type{};
}

void Parser::parseImport(Module& m) {
    consume(Tok::KImport, "import");
    // 模块名允许是关键字（如 import stack; 中 stack 是关键字）
    if (cur().kind == Tok::End || cur().kind == Tok::Semicolon) {
        fail("expected module name after import", cur());
        return;
    }
    ImportDecl d;
    d.module = cur().text;
    m.imports.push_back(std::move(d));
    pos_++;
    if (cur().kind == Tok::Dot) {
        // 支持 import path: 简单拼接 module 名（示例 import std.io; 暂串接为 std.io）
        while (tryConsume(Tok::Dot) && atIdent()) {
            m.imports.back().module += "." + cur().text;
            pos_++;
        }
    }
    consume(Tok::Semicolon, ";");
}

Module Parser::parse() {
    Module m;
    while (!at(Tok::End)) {
        if (at(Tok::KImport)) { parseImport(m); continue; }

        bool isExport = false, isExtern = false;
        if (at(Tok::KAtExport)) { isExport = true; consume(Tok::KAtExport, "@export"); }
        else if (at(Tok::KAtExtern)) { isExtern = true; consume(Tok::KAtExtern, "@extern"); }
        else if (at(Tok::At)) { pos_++; continue; } // 跳过未知 @属性（如 @interrupt）
        else if (cur().kind == Tok::Ident && cur().text == "extern" && peek(1).kind != Tok::LParen) {
            // 裸 extern 全局变量声明：extern w32 _argc;
            pos_++;
            StmtPtr g = parseVarDecl();
            m.globalInit.push_back(std::move(g));
            continue;
        }

        if (at(Tok::KObj)) { parseObj(m); continue; }

        if (at(Tok::KFn) || isTypeToken(cur())) {
            // 区分函数与全局变量/数组：返回类型后跟 名称(关键字也允许，如 sleep/stack) 且再后是 '(' 才算函数
            bool isFn = at(Tok::KFn) ||
                        (peek(1).kind != Tok::End && peek(1).kind != Tok::Semicolon && peek(2).kind == Tok::LParen);
            if (isFn) {
                FnDecl fn = parseFn(isExport, isExtern);
                if (isExtern || isExport) {
                    FnSig sig;
                    sig.name = fn.name;
                    sig.isExtern = fn.isExtern;
                    sig.isExport = fn.isExport;
                    sig.variadic = fn.variadic;
                    sig.retType = fn.retType;
                    sig.params = fn.params;
                    sig.line = fn.line;
                    m.exports.push_back(std::move(sig));
                }
                m.funcs.push_back(std::move(fn));
                continue;
            }
            // 全局变量/数组：编译为 C 文件级静态变量（自举需要超大静态池，避免栈溢出）
            StmtPtr g = parseVarDecl();
            m.globalInit.push_back(std::move(g));
            continue;
        }
        fail("expected function declaration at top level", cur());
        break;
    }
    if (!err_.empty()) return m;
    return m;
}

void Parser::parseObj(Module& m) {
    consume(Tok::KObj, "obj");
    ObjDecl obj;
    obj.line = cur().line;
    if (!atIdent()) { fail("expected object name", cur()); return; }
    obj.name = cur().text;
    pos_++;
    consume(Tok::LBrace, "{");
    while (!at(Tok::RBrace) && !at(Tok::End)) {
        if (at(Tok::RBrace)) break;
        Type ft = parseType();
        if (!atIdent()) { fail("expected member name", cur()); break; }
        std::string mem = cur().text;
        int ml = cur().line;
        pos_++;
        if (at(Tok::LParen)) {
            // 方法：ret name(params) { body }，C 风格
            FnDecl meth;
            meth.isExtern = false; meth.isExport = false;
            meth.line = ml;
            meth.name = mem;
            meth.retType = ft; meth.retDeclared = true;
            consume(Tok::LParen, "(");
            if (!at(Tok::RParen)) {
                while (true) {
                    Param p;
                    p.type = parseType();
                    if (!atIdent()) { fail("expected parameter name", cur()); break; }
                    p.name = cur().text; pos_++;
                    meth.params.push_back(std::move(p));
                    if (!tryConsume(Tok::Comma)) break;
                }
            }
            consume(Tok::RParen, ")");
            meth.body = parseBlock();
            obj.methods.push_back(std::move(meth));
        } else {
            ObjField f; f.type = ft; f.name = mem;
            consume(Tok::Semicolon, ";");
            obj.fields.push_back(f);
        }
    }
    consume(Tok::RBrace, "}");
    objTypes_.insert(obj.name);
    m.objs.push_back(std::move(obj));
}

FnDecl Parser::parseFn(bool isExport, bool isExtern) {
    FnDecl fn;
    fn.isExport = isExport;
    fn.isExtern = isExtern;
    fn.line = cur().line;

    bool rustStyle = at(Tok::KFn);
    if (rustStyle) {
        consume(Tok::KFn, "fn");
        if (cur().kind == Tok::End || cur().kind == Tok::LParen) { fail("expected function name", cur()); return fn; }
        fn.name = cur().text;
        fn.line = cur().line;
        pos_++;
        fn.retDeclared = false;
    } else {
        fn.retType = parseType();
        fn.retDeclared = true;
        // C 风格指针返回类型：type*
        while (cur().kind == Tok::Star) {
            fn.retType.kind = TypeKind::Ptr;
            pos_++;
        }
        if (cur().kind == Tok::End || cur().kind == Tok::LParen) { fail("expected function name", cur()); }
        fn.name = cur().text;
        fn.line = cur().line;
        pos_++;
    }

    // 泛型形参：fn foo<T>(...)  （仅当名字后紧跟 < 时识别）
    std::set<std::string> savedGeneric;
    savedGeneric.swap(genericParams_);  // 进入函数前保存旧作用域并清空

    if (at(Tok::Lt)) {
        pos_++;
        while (true) {
            if (!atIdent()) { fail("expected generic type parameter", cur()); break; }
            fn.typeParams.push_back(cur().text);
            genericParams_.insert(cur().text);
            pos_++;
            if (!tryConsume(Tok::Comma)) break;
        }
        consume(Tok::Gt, ">");
    }

    consume(Tok::LParen, "(");
    if (!at(Tok::RParen)) {
        while (true) {
            if (at(Tok::Dot) && peek(1).kind == Tok::Dot && peek(2).kind == Tok::Dot) {
                fn.variadic = true;
                pos_ += 3;
                break;
            }
            Param p;
            {
                bool looksLikeType = isTypeToken(cur());

                if (looksLikeType) {
                    p.type = parseType();
                    // C 风格指针参数：type* name
                    while (cur().kind == Tok::Star) {
                        p.type.kind = TypeKind::Ptr;
                        pos_++;
                    }
                    // 参数名可以是标识符或关键字（如 stack/sleep 等）
                    if (cur().kind == Tok::RParen || cur().kind == Tok::Comma) {
                        fail("expected parameter name", cur()); break;
                    }
                    p.name = cur().text;
                    pos_++;
                } else if (atIdent() && peek(1).kind == Tok::Colon) {
                    p.name = cur().text;
                    pos_++;
                    tryConsume(Tok::Colon);
                    p.type = parseType();
                } else if (atIdent()) {
                    p.name = cur().text;
                    pos_++;
                    p.type = Type{};
                } else {
                    fail("expected parameter", cur()); break;
                }
            }
            if (tryConsume(Tok::LBracket)) {
                if (cur().kind == Tok::Number) pos_++;
                consume(Tok::RBracket, "]");
                p.isArray = true;
            }
            fn.params.push_back(std::move(p));
            if (!tryConsume(Tok::Comma)) break;
        }
    }
    consume(Tok::RParen, ")");

    if (rustStyle) {
        if (tryConsume(Tok::Arrow)) {
            fn.retType = parseType();
            fn.retDeclared = true;
        } else {
            fn.retType = Type{};
            fn.retDeclared = false;
        }
    }

    if (fn.isExtern) {
        consume(Tok::Semicolon, ";");
        genericParams_.swap(savedGeneric);
        return fn;
    }
    if (at(Tok::Semicolon)) {
        pos_++;
        genericParams_.swap(savedGeneric);
        return fn;
    }
    fn.body = parseBlock();
    genericParams_.swap(savedGeneric);
    return fn;
}

StmtPtr Parser::parseStatement() {
    // gc collect; / gc pin x; / gc unpin x;
    if (at(Tok::KGc) && (peek(1).kind == Tok::KCollect || peek(1).kind == Tok::KPin || peek(1).kind == Tok::KUnpin)) {
        return parseGcStmt();
    }
    // static 局部变量：static w32 x = 0;（跳过 static 前缀，按普通变量处理）
    if (cur().kind == Tok::Ident && cur().text == "static"
        && peek(1).kind == Tok::Ident && isTypeToken(peek(1))) {
        pos_++; // 跳过 static
        return parseVarDecl();
    }
    // C 风格变量声明：类型 名字 [= 值]; （w32 a = 6; wstring msg = "hi"; w32 arr[10]; Point p;）
    if (cur().kind == Tok::Ident && isTypeToken(cur())
        && peek(1).kind == Tok::Ident
        && (peek(2).kind == Tok::Eq || peek(2).kind == Tok::LBracket
            || peek(2).kind == Tok::Semicolon)) {
        return parseVarDecl();
    }
    // chan_send：expr <- expr;  （在 parseAssign 之前拦截，因为 <- 不是普通二元）
    // 简化：先尝试 parseExpr，如果后面是 LArrowChan 则重走 parseChanSend 不合适
    // 所以这里用专门 case 处理 go / throw / try / unsafe / chan_send
    switch (cur().kind) {
        case Tok::LBrace: return parseBlock();
        case Tok::KIf:    return parseIf();
        case Tok::KWhile: return parseWhile();
        case Tok::KFor:   return parseFor();
        case Tok::KReturn: return parseReturn();
        case Tok::KOut:   return parseOut();
        case Tok::KThrow: return parseThrow();
        case Tok::KTry:   return parseTry();
        case Tok::KUnsafe: return parseUnsafe();
        case Tok::KGo:    return parseGoStmt();
        case Tok::KSelect: return parseSelect();
        case Tok::KAtomic: return parseAtomicStmt();
        case Tok::KYield:  return parseYieldStmt();
        case Tok::KSleep:  return parseSleepStmt();
        case Tok::KBreak: {
            auto s = std::make_unique<Stmt>();
            s->kind = StmtKind::BreakStmt; s->line = cur().line;
            pos_++; consume(Tok::Semicolon, ";"); return s;
        }
        case Tok::KContinue: {
            auto s = std::make_unique<Stmt>();
            s->kind = StmtKind::ContinueStmt; s->line = cur().line;
            pos_++; consume(Tok::Semicolon, ";"); return s;
        }
        case Tok::Semicolon: pos_++; return nullptr;
        default: {
            // 先 parseExpr，再判断后面是否是 <-（chan send）
            size_t save = pos_;
            ExprPtr first = parseExpr();
            if (cur().kind == Tok::LArrowChan) {
                // 回退，走 parseChanSend（更干净）
                pos_ = save;
                return parseChanSend();
            }
            auto s = std::make_unique<Stmt>();
            s->kind = StmtKind::ExprStmt;
            s->line = cur().line;
            s->expr = std::move(first);
            consume(Tok::Semicolon, ";");
            return s;
        }
    }
}

StmtPtr Parser::parseBlock() {
    consume(Tok::LBrace, "{");
    auto block = std::make_unique<Stmt>();
    block->kind = StmtKind::Block;
    block->line = cur().line;
    while (!at(Tok::RBrace) && !at(Tok::End)) {
        StmtPtr s = parseStatement();
        if (s) block->body.push_back(std::move(s));
    }
    consume(Tok::RBrace, "}");
    return block;
}

// C 风格变量声明：类型 名字 = 值; （w32 a = 6; wstring msg = "hi";）
StmtPtr Parser::parseVarDecl() {
    auto s = std::make_unique<Stmt>();
    s->kind = StmtKind::LetStmt;
    s->line = cur().line;
    s->letType = parseType();
    s->hasType = true;
    // C 风格指针声明：type* name
    while (cur().kind == Tok::Star) {
        s->letType.kind = TypeKind::Ptr;
        pos_++;
    }
    if (!atIdent()) { fail("expected variable name", cur()); return s; }
    s->letName = cur().text;
    pos_++;
    // 数组声明：类型 名字 [N] [M] ...（支持多维数组，大小可为数字、标识符、表达式，[] 表示从初始化器推断）
    while (tryConsume(Tok::LBracket)) {
        if (cur().kind == Tok::RBracket) {
            // 空数组大小：从初始化器推断（如 w8 digits[] = {...}）
            s->arraySizes.push_back(0);
            s->arraySizeNames.push_back("__infer__");
        } else if (cur().kind == Tok::Number && peek(1).kind == Tok::RBracket) {
            int sz = (int)cur().ival;
            s->arraySizes.push_back(sz);
            s->arraySizeNames.push_back("");
            if (s->arraySize == 0) s->arraySize = sz;
            pos_++;
        } else if (cur().kind == Tok::Ident && peek(1).kind == Tok::RBracket) {
            s->arraySizes.push_back(0);
            s->arraySizeNames.push_back(cur().text);
            if (s->arraySize == 0) s->arraySize = 1;
            pos_++;
        } else {
            // 表达式形式的数组大小（如 128 * 16），解析并求值
            auto expr = parseExpr();
            if (cur().kind != Tok::RBracket) {
                fail("expected ']'", cur());
                return s;
            }
            long long sz = evalConstExpr(expr.get());
            s->arraySizes.push_back((int)sz);
            s->arraySizeNames.push_back("");
            if (s->arraySize == 0) s->arraySize = (int)sz;
            pos_++; // consume ']'
            continue;
        }
        consume(Tok::RBracket, "]");
    }
    // 可选初始值
    if (tryConsume(Tok::Eq)) {
        s->init = parseExpr();
    }
    consume(Tok::Semicolon, ";");
    return s;
}

StmtPtr Parser::parseIf() {
    consume(Tok::KIf, "if");
    auto s = std::make_unique<Stmt>();
    s->kind = StmtKind::IfStmt;
    s->line = cur().line;
    consume(Tok::LParen, "(");
    s->cond = parseExpr();
    consume(Tok::RParen, ")");
    s->thenBranch = parseStatement();
    if (tryConsume(Tok::KElse)) {
        s->elseBranch = parseStatement();
    }
    return s;
}

StmtPtr Parser::parseWhile() {
    consume(Tok::KWhile, "while");
    auto s = std::make_unique<Stmt>();
    s->kind = StmtKind::WhileStmt;
    s->line = cur().line;
    consume(Tok::LParen, "(");
    s->loopCond = parseExpr();
    consume(Tok::RParen, ")");
    loopDepth_++;
    s->loopBody = parseStatement();
    loopDepth_--;
    return s;
}

StmtPtr Parser::parseFor() {
    consume(Tok::KFor, "for");
    auto s = std::make_unique<Stmt>();
    s->kind = StmtKind::ForStmt;
    s->line = cur().line;
    consume(Tok::LParen, "(");
    // for (init; cond; update) body
    loopDepth_++;
    // init 语句（C 风格类型声明、或 表达式）
    if (cur().kind == Tok::Ident && isTypeToken(cur())
        && peek(1).kind == Tok::Ident && peek(2).kind == Tok::Eq) {
        s->forInit = parseVarDecl();
    } else {
        auto initE = std::make_unique<Stmt>();
        initE->kind = StmtKind::ExprStmt;
        initE->line = cur().line;
        if (!at(Tok::Semicolon)) initE->expr = parseExpr();
        s->forInit = std::move(initE);
        consume(Tok::Semicolon, ";");
    }
    if (!at(Tok::Semicolon)) s->loopCond = parseExpr();
    consume(Tok::Semicolon, ";");
    if (!at(Tok::RParen)) s->forUpdate = parseExpr();
    consume(Tok::RParen, ")");
    s->loopBody = parseStatement();
    loopDepth_--;
    return s;
}

StmtPtr Parser::parseReturn() {
    consume(Tok::KReturn, "return");
    auto s = std::make_unique<Stmt>();
    s->kind = StmtKind::ReturnStmt;
    s->line = cur().line;
    if (!at(Tok::Semicolon)) {
        s->retExpr = parseExpr();
    }
    consume(Tok::Semicolon, ";");
    return s;
}

// out << a << b << ...;
StmtPtr Parser::parseOut() {
    consume(Tok::KOut, "out");
    auto s = std::make_unique<Stmt>();
    s->kind = StmtKind::PrintStmt;
    s->line = cur().line;
    while (tryConsume(Tok::Shl)) {
        s->printItems.push_back(parseExpr());
    }
    consume(Tok::Semicolon, ";");
    return s;
}

// ---- 表达式 ----
ExprPtr Parser::parseExpr() { return parseAssign(); }

ExprPtr Parser::parseAssign() {
    ExprPtr left = parseTernary();
    if (at(Tok::Eq)) {
        pos_++;
        ExprPtr right = parseAssign();
        auto e = std::make_unique<Expr>();
        e->kind = ExprKind::Assign;
        e->line = left->line;
        e->target = std::move(left);
        e->rhs = std::move(right);
        e->type = e->rhs->type;
        return e;
    }
    return left;
}

ExprPtr Parser::parseTernary() {
    ExprPtr cond = parseOr();
    if (at(Tok::Question)) {
        pos_++;
        ExprPtr thenE = parseExpr();
        consume(Tok::Colon, ":");
        ExprPtr elseE = parseTernary();
        auto e = std::make_unique<Expr>();
        e->kind = ExprKind::Ternary;
        e->line = cond->line;
        e->ternCond = std::move(cond);
        e->ternThen = std::move(thenE);
        e->ternElse = std::move(elseE);
        return e;
    }
    return cond;
}

ExprPtr Parser::parseOr() {
    ExprPtr left = parseAnd();
    while (at(Tok::Or)) {
        Tok op = cur().kind; pos_++;
        auto right = parseAnd();
        auto e = std::make_unique<Expr>();
        e->kind = ExprKind::Bin; e->op = op; e->line = left->line;
        e->lhs = std::move(left); e->rhs = std::move(right);
        e->type = Type{}; // uw32
        left = std::move(e);
    }
    return left;
}

ExprPtr Parser::parseAnd() {
    ExprPtr left = parseBitOr();
    while (at(Tok::And)) {
        Tok op = cur().kind; pos_++;
        auto right = parseBitOr();
        auto e = std::make_unique<Expr>();
        e->kind = ExprKind::Bin; e->op = op; e->line = left->line;
        e->lhs = std::move(left); e->rhs = std::move(right);
        left = std::move(e);
    }
    return left;
}

ExprPtr Parser::parseBitOr() {
    ExprPtr left = parseBitXor();
    while (at(Tok::BitOr)) {
        Tok op = cur().kind; pos_++;
        auto right = parseBitXor();
        auto e = std::make_unique<Expr>();
        e->kind = ExprKind::Bin; e->op = op; e->line = left->line;
        e->lhs = std::move(left); e->rhs = std::move(right);
        left = std::move(e);
    }
    return left;
}

ExprPtr Parser::parseBitXor() {
    ExprPtr left = parseBitAnd();
    while (at(Tok::BitXor)) {
        Tok op = cur().kind; pos_++;
        auto right = parseBitAnd();
        auto e = std::make_unique<Expr>();
        e->kind = ExprKind::Bin; e->op = op; e->line = left->line;
        e->lhs = std::move(left); e->rhs = std::move(right);
        left = std::move(e);
    }
    return left;
}

ExprPtr Parser::parseBitAnd() {
    ExprPtr left = parseEquality();
    while (at(Tok::Amp)) {
        Tok op = cur().kind; pos_++;
        auto right = parseEquality();
        auto e = std::make_unique<Expr>();
        e->kind = ExprKind::Bin; e->op = op; e->line = left->line;
        e->lhs = std::move(left); e->rhs = std::move(right);
        left = std::move(e);
    }
    return left;
}

ExprPtr Parser::parseEquality() {
    ExprPtr left = parseRelational();
    while (at(Tok::EqEq) || at(Tok::NotEq)) {
        Tok op = cur().kind; pos_++;
        auto right = parseRelational();
        auto e = std::make_unique<Expr>();
        e->kind = ExprKind::Bin; e->op = op; e->line = left->line;
        e->lhs = std::move(left); e->rhs = std::move(right);
        left = std::move(e);
    }
    return left;
}

ExprPtr Parser::parseRelational() {
    ExprPtr left = parseShift();
    while (at(Tok::Lt) || at(Tok::Gt) || at(Tok::Le) || at(Tok::Ge)) {
        Tok op = cur().kind; pos_++;
        auto right = parseShift();
        auto e = std::make_unique<Expr>();
        e->kind = ExprKind::Bin; e->op = op; e->line = left->line;
        e->lhs = std::move(left); e->rhs = std::move(right);
        left = std::move(e);
    }
    return left;
}

ExprPtr Parser::parseShift() {
    ExprPtr left = parseAdditive();
    while (at(Tok::Shl) || at(Tok::Shr)) {
        Tok op = cur().kind; pos_++;
        auto right = parseAdditive();
        auto e = std::make_unique<Expr>();
        e->kind = ExprKind::Bin; e->op = op; e->line = left->line;
        e->lhs = std::move(left); e->rhs = std::move(right);
        left = std::move(e);
    }
    return left;
}

ExprPtr Parser::parseAdditive() {
    ExprPtr left = parseMultiplicative();
    while (at(Tok::Plus) || at(Tok::Minus)) {
        Tok op = cur().kind; pos_++;
        auto right = parseMultiplicative();
        auto e = std::make_unique<Expr>();
        e->kind = ExprKind::Bin; e->op = op; e->line = left->line;
        e->lhs = std::move(left); e->rhs = std::move(right);
        e->type = e->lhs->type;
        left = std::move(e);
    }
    return left;
}

ExprPtr Parser::parseMultiplicative() {
    ExprPtr left = parseUnary();
    while (at(Tok::Star) || at(Tok::Slash) || at(Tok::Percent)) {
        Tok op = cur().kind; pos_++;
        auto right = parseUnary();
        auto e = std::make_unique<Expr>();
        e->kind = ExprKind::Bin; e->op = op; e->line = left->line;
        e->lhs = std::move(left); e->rhs = std::move(right);
        e->type = e->lhs->type;
        left = std::move(e);
    }
    return left;
}

ExprPtr Parser::parseUnary() {
    if (at(Tok::Minus) || at(Tok::Not) || at(Tok::BitNot) || at(Tok::Amp) || at(Tok::Star)) {
        Tok op = cur().kind; pos_++;
        auto operand = parseUnary();
        auto e = std::make_unique<Expr>();
        e->kind = ExprKind::Unary; e->unop = op; e->line = operand->line;
        e->operand = std::move(operand);
        e->type = Type{}; // uw32
        return e;
    }
    if (at(Tok::LArrowChan)) {
        return parseChanRecv();
    }
    return parsePostfix();
}

ExprPtr Parser::parsePostfix() {
    ExprPtr e = parsePrimary();
    while (true) {
        if (at(Tok::LBracket)) {
            pos_++;
            auto idx = parseExpr();
            consume(Tok::RBracket, "]");
            auto ne = std::make_unique<Expr>();
            ne->kind = ExprKind::Index;
            ne->line = e->line;
            ne->base = std::move(e);
            ne->index = std::move(idx);
            ne->type = Type{}; // 待推断：按基类型
            e = std::move(ne);
        } else if (at(Tok::LParen)) {
            // 函数调用 / 方法调用
            if (e->kind == ExprKind::Var) {
                std::string callee = e->name;
                pos_++;
                auto call = std::make_unique<Expr>();
                call->kind = ExprKind::Call;
                call->callee = callee;
                call->line = e->line;
                if (!at(Tok::RParen)) {
                    do { call->args.push_back(parseExpr()); }
                    while (tryConsume(Tok::Comma));
                }
                consume(Tok::RParen, ")");
                call->type = Type{};
                e = std::move(call);
            } else if (e->kind == ExprKind::Member) {
                // obj.method(args) → 方法调用
                auto mc = std::make_unique<Expr>();
                mc->kind = ExprKind::MethodCall;
                mc->line = e->line;
                mc->object = std::move(e->object);
                mc->member = e->member;
                pos_++;
                if (!at(Tok::RParen)) {
                    do { mc->args.push_back(parseExpr()); }
                    while (tryConsume(Tok::Comma));
                }
                consume(Tok::RParen, ")");
                mc->type = Type{};
                e = std::move(mc);
            } else {
                fail("call target must be an identifier or member", cur());
            }
        } else if (at(Tok::Dot)) {
            pos_++;
            if (!atIdent()) { fail("expected member name after '.'", cur()); }
            auto ne = std::make_unique<Expr>();
            ne->kind = ExprKind::Member;
            ne->line = e->line;
            ne->object = std::move(e);
            ne->member = cur().text;
            pos_++;
            ne->type = Type{};
            e = std::move(ne);
        } else {
            break;
        }
    }
    return e;
}

ExprPtr Parser::parsePrimary() {
    const Token& t = cur();
    if (t.kind == Tok::Number) {
        auto e = std::make_unique<Expr>();
        e->kind = ExprKind::IntLit;
        e->line = t.line;
        e->ival = t.ival;
        if (t.isFloat) {
            e->isFloatLit = true;
            e->dval = t.dval;
            e->type.kind = TypeKind::F64;
        } else {
            e->type.kind = TypeKind::W32;
        }
        pos_++;
        return e;
    }
    if (t.kind == Tok::String) {
        auto e = std::make_unique<Expr>();
        e->kind = ExprKind::StrLit;
        e->line = t.line;
        e->str = t.text;
        e->type.kind = TypeKind::Str;
        pos_++;
        return e;
    }
    if (t.kind == Tok::Ident) {
        // 若为类型关键字且后面跟 ( 则可能是 cast（C风格）
        Type castT;
        if (parseTypeName(t.text, castT) && peek(1).kind == Tok::LParen) {
            pos_++; // type
            consume(Tok::LParen, "(");
            auto e = std::make_unique<Expr>();
            e->kind = ExprKind::Cast;
            e->line = t.line;
            e->castType = castT;
            e->castSrc = parseExpr();
            consume(Tok::RParen, ")");
            e->type = castT;
            return e;
        }
        auto e = std::make_unique<Expr>();
        e->kind = ExprKind::Var;
        e->line = t.line;
        e->name = t.text;
        e->type = Type{};
        pos_++;
        return e;
    }
    if (t.kind == Tok::LParen) {
        pos_++;
        // C 风格 cast：(type)expr
        Type castT;
        if (cur().kind == Tok::Ident && parseTypeName(cur().text, castT) && peek(1).kind == Tok::RParen) {
            pos_++; // type
            consume(Tok::RParen, ")");
            auto e = std::make_unique<Expr>();
            e->kind = ExprKind::Cast;
            e->line = t.line;
            e->castType = castT;
            e->castSrc = parseExpr();
            e->type = castT;
            return e;
        }
        ExprPtr e = parseExpr();
        consume(Tok::RParen, ")");
        return e;
    }
    if (t.kind == Tok::LBrace) {
        // 数组初始化列表 {elem1, elem2, ...}
        pos_++;
        auto e = std::make_unique<Expr>();
        e->kind = ExprKind::ArrayInit;
        e->line = t.line;
        if (!at(Tok::RBrace)) {
            e->args.push_back(parseExpr());
            while (tryConsume(Tok::Comma)) {
                if (at(Tok::RBrace)) break;
                e->args.push_back(parseExpr());
            }
        }
        consume(Tok::RBrace, "}");
        return e;
    }
    // gc new Type  （primary 级）
    if (t.kind == Tok::KGc) {
        if (peek(1).kind == Tok::KNew) {
            return parseGcNew();
        }
    }
    // stack new Type
    if (t.kind == Tok::KStack) {
        if (peek(1).kind == Tok::KNew) {
            return parseStackNew();
        }
        // 否则 stack 作为变量名使用
        auto e = std::make_unique<Expr>();
        e->kind = ExprKind::Var;
        e->line = t.line;
        e->name = t.text;
        e->type = Type{};
        pos_++;
        return e;
    }
    // chan(elemSize, cap)  —— chan 在这里若不是关键字保留（而是 chan 关键字），检查一下
    if (t.kind == Tok::KChan) {
        if (peek(1).kind == Tok::LParen) {
            return parseChanMake();
        }
    }
    // go fn(args...) 作为表达式（返回 void/ptr）
    if (t.kind == Tok::KGo) {
        if (peek(1).kind == Tok::Ident && peek(2).kind == Tok::LParen) {
            return parseGoCall();
        }
    }
    fail("unexpected token in expression", t);
    pos_++;
    return std::make_unique<Expr>();
}

// ---------- 新语法：语句 ----------

StmtPtr Parser::parseThrow() {
    consume(Tok::KThrow, "throw");
    auto s = std::make_unique<Stmt>();
    s->kind = StmtKind::ThrowStmt;
    s->line = cur().line;
    s->throwCode = parseExpr();
    if (cur().kind == Tok::LParen) {
        consume(Tok::LParen, "(");
        if (!at(Tok::RParen)) s->throwValue = parseExpr();
        consume(Tok::RParen, ")");
    }
    consume(Tok::Semicolon, ";");
    return s;
}

StmtPtr Parser::parseTry() {
    consume(Tok::KTry, "try");
    auto s = std::make_unique<Stmt>();
    s->kind = StmtKind::TryStmt;
    s->line = cur().line;
    s->tryBody = parseBlock();
    // catch (零个或多个)
    while (at(Tok::KCatch)) {
        pos_++;
        std::string varName;
        ExprPtr codeFilter;
        // catch e: Error.code { ... }  或  catch { ... }  或  catch e { ... }
        if (at(Tok::Ident)) {
            varName = cur().text;
            pos_++;
        }
        if (at(Tok::Colon)) {
            pos_++;
            codeFilter = parseExpr();
        }
        auto body = parseBlock();
        s->catchVarNames.push_back(varName);
        s->catchCodeFilter.push_back(std::move(codeFilter));
        s->catchBodies.push_back(std::move(body));
    }
    if (at(Tok::KFinally)) {
        pos_++;
        s->finallyBody = parseBlock();
    }
    return s;
}

StmtPtr Parser::parseUnsafe() {
    consume(Tok::KUnsafe, "unsafe");
    auto s = std::make_unique<Stmt>();
    s->kind = StmtKind::UnsafeStmt;
    s->line = cur().line;
    s->unsafeBody = parseBlock();
    return s;
}

StmtPtr Parser::parseChanSend() {
    auto s = std::make_unique<Stmt>();
    s->kind = StmtKind::ChanSendStmt;
    s->line = cur().line;
    s->sendChan = parseExpr();
    consume(Tok::LArrowChan, "<-");
    s->sendValue = parseExpr();
    consume(Tok::Semicolon, ";");
    return s;
}

StmtPtr Parser::parseGoStmt() {
    consume(Tok::KGo, "go");
    auto s = std::make_unique<Stmt>();
    s->kind = StmtKind::GoStmt;
    s->line = cur().line;
    if (!atIdent()) { fail("expected function name after 'go'", cur()); return s; }
    s->goCallee = cur().text;
    pos_++;
    consume(Tok::LParen, "(");
    if (!at(Tok::RParen)) {
        do { s->goArgs.push_back(parseExpr()); }
        while (tryConsume(Tok::Comma));
    }
    consume(Tok::RParen, ")");
    consume(Tok::Semicolon, ";");
    return s;
}

StmtPtr Parser::parseSelect() {
    consume(Tok::KSelect, "select");
    auto s = std::make_unique<Stmt>();
    s->kind = StmtKind::SelectStmt;
    s->line = cur().line;
    consume(Tok::LBrace, "{");
    while (!at(Tok::RBrace)) {
        if (at(Tok::KDefault)) {
            pos_++;
            consume(Tok::Colon, ":");
            s->selectDefault = parseBlock();
            continue;
        }
        consume(Tok::KCase, "case");
        if (at(Tok::LArrowChan)) {
            pos_++;
            s->selectRecvChans.push_back(parseExpr());
            s->selectSendChans.push_back(nullptr);
            s->selectSendValues.push_back(nullptr);
        } else {
            auto chanExpr = parseExpr();
            if (at(Tok::LArrowChan)) {
                pos_++;
                s->selectRecvChans.push_back(nullptr);
                s->selectSendChans.push_back(std::move(chanExpr));
                s->selectSendValues.push_back(parseExpr());
            } else {
                s->selectRecvChans.push_back(std::move(chanExpr));
                s->selectSendChans.push_back(nullptr);
                s->selectSendValues.push_back(nullptr);
            }
        }
        consume(Tok::Colon, ":");
        s->selectBodies.push_back(parseBlock());
    }
    consume(Tok::RBrace, "}");
    return s;
}

StmtPtr Parser::parseGcStmt() {
    consume(Tok::KGc, "gc");
    auto s = std::make_unique<Stmt>();
    s->kind = StmtKind::GcStmt;
    s->line = cur().line;
    if (at(Tok::KCollect)) {
        pos_++;
        s->gcSub = Stmt::Collect;
    } else if (at(Tok::KPin)) {
        pos_++;
        s->gcSub = Stmt::Pin;
        s->gcExpr = parseExpr();
    } else if (at(Tok::KUnpin)) {
        pos_++;
        s->gcSub = Stmt::Unpin;
        s->gcExpr = parseExpr();
    } else {
        fail("expected collect/pin/unpin after gc", cur());
    }
    consume(Tok::Semicolon, ";");
    return s;
}

StmtPtr Parser::parseAtomicStmt() {
    consume(Tok::KAtomic, "atomic");
    auto s = std::make_unique<Stmt>();
    s->kind = StmtKind::AtomicStmt;
    s->line = cur().line;
    consume(Tok::Dot, ".");
    if (!atIdent()) { fail("expected fetch_add/load/store after atomic.", cur()); return s; }
    std::string sub = cur().text;
    pos_++;
    consume(Tok::LParen, "(");
    if (sub == "fetch_add") {
        s->atomicSub = Stmt::FetchAdd;
        s->atomicPtr = parseExpr();
        consume(Tok::Comma, ",");
        s->atomicDelta = parseExpr();
    } else if (sub == "load") {
        s->atomicSub = Stmt::Load;
        s->atomicPtr = parseExpr();
    } else if (sub == "store") {
        s->atomicSub = Stmt::Store;
        s->atomicPtr = parseExpr();
        consume(Tok::Comma, ",");
        s->atomicDelta = parseExpr();
    } else {
        fail("expected fetch_add/load/store after atomic.", cur());
    }
    consume(Tok::RParen, ")");
    consume(Tok::Semicolon, ";");
    return s;
}

StmtPtr Parser::parseYieldStmt() {
    consume(Tok::KYield, "yield");
    auto s = std::make_unique<Stmt>();
    s->kind = StmtKind::YieldStmt;
    s->line = cur().line;
    consume(Tok::Semicolon, ";");
    return s;
}

StmtPtr Parser::parseSleepStmt() {
    consume(Tok::KSleep, "sleep");
    auto s = std::make_unique<Stmt>();
    s->kind = StmtKind::SleepStmt;
    s->line = cur().line;
    consume(Tok::LParen, "(");
    s->sleepMs = parseExpr();
    consume(Tok::RParen, ")");
    consume(Tok::Semicolon, ";");
    return s;
}

// ---------- 新语法：表达式 ----------

ExprPtr Parser::parseGcNew() {
    consume(Tok::KGc, "gc");
    consume(Tok::KNew, "new");
    auto e = std::make_unique<Expr>();
    e->kind = ExprKind::GcNew;
    e->line = cur().line;
    e->allocType = parseType();
    if (at(Tok::LParen)) {
        consume(Tok::LParen, "(");
        if (!at(Tok::RParen)) {
            do { e->allocArgs.push_back(parseExpr()); }
            while (tryConsume(Tok::Comma));
        }
        consume(Tok::RParen, ")");
    }
    return e;
}

ExprPtr Parser::parseStackNew() {
    consume(Tok::KStack, "stack");
    consume(Tok::KNew, "new");
    auto e = std::make_unique<Expr>();
    e->kind = ExprKind::StackNew;
    e->line = cur().line;
    e->allocType = parseType();
    return e;
}

ExprPtr Parser::parseChanMake() {
    consume(Tok::KChan, "chan");
    consume(Tok::LParen, "(");
    auto e = std::make_unique<Expr>();
    e->kind = ExprKind::ChanMake;
    e->line = cur().line;
    // chan(elemType, cap) —— elemType 可以是类型关键字或 obj 名
    if (atIdent()) {
        e->chanElemType = cur().text;
        pos_++;
    }
    if (tryConsume(Tok::Comma)) {
        e->chanCap = parseExpr();
    }
    consume(Tok::RParen, ")");
    return e;
}

ExprPtr Parser::parseChanRecv() {
    // <- ch  （一元运算符，放在 parseUnary 里识别的话，见下）
    // 这里单独函数
    consume(Tok::LArrowChan, "<-");
    auto e = std::make_unique<Expr>();
    e->kind = ExprKind::ChanRecv;
    e->line = cur().line;
    e->recvChan = parseExpr();
    return e;
}

ExprPtr Parser::parseGoCall() {
    consume(Tok::KGo, "go");
    auto e = std::make_unique<Expr>();
    e->kind = ExprKind::GoCall;
    e->line = cur().line;
    if (!atIdent()) { fail("expected function name after 'go'", cur()); return e; }
    e->goCallee = cur().text;
    pos_++;
    consume(Tok::LParen, "(");
    if (!at(Tok::RParen)) {
        do { e->goArgs.push_back(parseExpr()); }
        while (tryConsume(Tok::Comma));
    }
    consume(Tok::RParen, ")");
    return e;
}

// 在 parseUnary 之前或之内，加入 <- chan 作为 unary 级 expr 入口
// 修改 parseUnary 函数：

} // namespace wlang
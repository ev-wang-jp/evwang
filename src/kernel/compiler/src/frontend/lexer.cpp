#include "lexer.h"
#include <cstdlib>
#include <cerrno>

namespace wlang {

bool parseTypeName(const std::string& text, Type& out) {
    if (text == "uw8")  { out.kind = TypeKind::U8;  return true; }
    if (text == "uw16") { out.kind = TypeKind::U16; return true; }
    if (text == "uw32") { out.kind = TypeKind::U32; return true; }
    if (text == "uw64") { out.kind = TypeKind::U64; return true; }
    if (text == "w8")  { out.kind = TypeKind::W8;  return true; }
    if (text == "w16") { out.kind = TypeKind::W16; return true; }
    if (text == "w32") { out.kind = TypeKind::W32; return true; }
    if (text == "w64") { out.kind = TypeKind::W64; return true; }
    if (text == "f32") { out.kind = TypeKind::F32; return true; }
    if (text == "f64") { out.kind = TypeKind::F64; return true; }
    if (text == "wstring") { out.kind = TypeKind::Str; return true; }
    if (text == "wptr") { out.kind = TypeKind::Ptr; return true; }
    if (text == "wvoid") { out.kind = TypeKind::Void; return true; }
    if (text == "void")  { out.kind = TypeKind::Void; return true; }
    if (text == "int")   { out.kind = TypeKind::W32; return true; }
    if (text == "uint")  { out.kind = TypeKind::U32; return true; }
    if (text == "char")  { out.kind = TypeKind::W8; return true; }
    if (text == "byte")  { out.kind = TypeKind::U8; return true; }
    return false;
}

Lexer::Lexer(const std::string& src) : src_(src) {}

char Lexer::peek(int off) const {
    size_t p = pos_ + (size_t)off;
    return p < src_.size() ? src_[p] : '\0';
}

char Lexer::advance() {
    char c = src_[pos_++];
    if (c == '\n') { line_++; col_ = 1; } else { col_++; }
    return c;
}

void Lexer::skipWhitespaceAndComments() {
    while (!eof()) {
        char c = peek();
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            advance();
        } else if (c == '/' && peek(1) == '/') {
            while (!eof() && peek() != '\n') advance();
        } else if (c == '/' && peek(1) == '*') {
            advance(); advance();
            while (!eof() && !(peek() == '*' && peek(1) == '/')) advance();
            if (!eof()) { advance(); advance(); }
        } else {
            break;
        }
    }
}

Token Lexer::makeTok(Tok k, int line, int col) {
    Token t; t.kind = k; t.line = line; t.col = col; return t;
}

Token Lexer::lexNumber() {
    Token t = makeTok(Tok::Number, line_, col_);
    size_t start = pos_;
    int base = 10;
    // 收集合法数字字符
    if (peek() == '0' && (peek(1) == 'x' || peek(1) == 'X')) { base = 16; }
    else if (peek() == '0' && (peek(1) == 'b' || peek(1) == 'B')) { base = 2; }
    if (base != 10) { advance(); advance(); start = pos_; }
    bool hasDot = false;
    while (!eof()) {
        char c = peek();
        bool digit = (c >= '0' && c <= '9');
        if (base == 16) digit = digit || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (base == 2) digit = (c == '0' || c == '1');
        if (base == 10 && c == '.' && !hasDot) {
            hasDot = true;
            advance();
            continue;
        }
        if (!digit) break;
        advance();
    }
    t.text = src_.substr(start, pos_ - start);
    if (hasDot) {
        t.isFloat = true;
        t.dval = strtod(t.text.c_str(), nullptr);
        union { double d; unsigned long long u; } u;
        u.d = t.dval;
        t.ival = u.u;
    } else {
        errno = 0;
        t.ival = strtoull(t.text.c_str(), nullptr, base);
    }
    return t;
}

Token Lexer::lexIdent() {
    Token t = makeTok(Tok::Ident, line_, col_);
    size_t start = pos_;
    while (!eof()) {
        char c = peek();
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '_') {
            advance();
        } else break;
    }
    t.text = src_.substr(start, pos_ - start);

    // 关键字映射
    if (t.text == "import")     t.kind = Tok::KImport;
    
    else if (t.text == "fn")    t.kind = Tok::KFn;
    else if (t.text == "if")    t.kind = Tok::KIf;
    else if (t.text == "else")  t.kind = Tok::KElse;
    else if (t.text == "while") t.kind = Tok::KWhile;
    else if (t.text == "for")   t.kind = Tok::KFor;
    else if (t.text == "return") t.kind = Tok::KReturn;
    else if (t.text == "break") t.kind = Tok::KBreak;
    else if (t.text == "continue") t.kind = Tok::KContinue;
    else if (t.text == "struct") t.kind = Tok::KStruct;
    else if (t.text == "obj")    t.kind = Tok::KObj;
    else if (t.text == "throw")  t.kind = Tok::KThrow;
    else if (t.text == "try")    t.kind = Tok::KTry;
    else if (t.text == "catch")  t.kind = Tok::KCatch;
    else if (t.text == "finally") t.kind = Tok::KFinally;
    else if (t.text == "go")     t.kind = Tok::KGo;
    else if (t.text == "chan")   t.kind = Tok::KChan;
    else if (t.text == "select") t.kind = Tok::KSelect;
    else if (t.text == "case") t.kind = Tok::KCase;
    else if (t.text == "default") t.kind = Tok::KDefault;
    else if (t.text == "mutex")  t.kind = Tok::KMutex;
    else if (t.text == "wg")     t.kind = Tok::KWg;
    else if (t.text == "atomic") t.kind = Tok::KAtomic;
    else if (t.text == "yield")  t.kind = Tok::KYield;
    else if (t.text == "sleep")  t.kind = Tok::KSleep;
    else if (t.text == "gc")     t.kind = Tok::KGc;
    else if (t.text == "stack")  t.kind = Tok::KStack;
    else if (t.text == "new")    t.kind = Tok::KNew;
    else if (t.text == "collect") t.kind = Tok::KCollect;
    else if (t.text == "pin")    t.kind = Tok::KPin;
    else if (t.text == "unpin")  t.kind = Tok::KUnpin;
    else if (t.text == "unsafe") t.kind = Tok::KUnsafe;
    else if (t.text == "@export") { /* 由 lexIdentAt 处理 */ }
    return t;
}

Token Lexer::lexString() {
    Token t = makeTok(Tok::String, line_, col_);
    advance(); // "
    std::string s;
    while (!eof()) {
        char c = advance();
        if (c == '"') break;
        if (c == '\\') {
            char e = advance();
            switch (e) {
                case 'n': s += '\n'; break;
                case 't': s += '\t'; break;
                case 'r': s += '\r'; break;
                case '0': s += '\0'; break;
                case '\\': s += '\\'; break;
                case '"': s += '"'; break;
                default: s += e; break;
            }
        } else {
            s += c;
        }
    }
    t.text = s;
    return t;
}

std::vector<Token> Lexer::tokenize() {
    std::vector<Token> out;
    while (!eof()) {
        skipWhitespaceAndComments();
        if (eof()) break;
        char c = peek();
        int line = line_, col = col_;
        if ((c >= '0' && c <= '9')) { out.push_back(lexNumber()); continue; }
        if (c == '"') { out.push_back(lexString()); continue; }
        if (c == '\'') {
            advance();
            int ch = 0;
            if (peek() == '\\') {
                advance();
                char e = advance();
                switch (e) {
                    case 'n': ch = '\n'; break;
                    case 't': ch = '\t'; break;
                    case 'r': ch = '\r'; break;
                    case '0': ch = '\0'; break;
                    case '\\': ch = '\\'; break;
                    case '\'': ch = '\''; break;
                    default: ch = (unsigned char)e; break;
                }
            } else {
                ch = (unsigned char)advance();
            }
            if (!eof() && peek() == '\'') advance();
            Token t = makeTok(Tok::Number, line, col);
            t.ival = (unsigned long long)ch;
            t.text = std::to_string(ch);
            out.push_back(t); continue;
        }
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_') {
            Token t = lexIdent();
            if (t.text == "@export") { t.kind = Tok::KAtExport; }
            else if (t.text == "@extern") { t.kind = Tok::KAtExtern; }
            out.push_back(t); continue;
        }
        if (c == '@') {
            // @export / @extern
            advance();
            Token t = makeTok(Tok::Ident, line, col);
            size_t start = pos_;
            while (!eof()) {
                char cc = peek();
                if ((cc >= 'a' && cc <= 'z') || (cc >= 'A' && cc <= 'Z') || cc == '_' || (cc >= '0' && cc <= '9')) advance();
                else break;
            }
            t.text = "@" + src_.substr(start, pos_ - start);
            if (t.text == "@export") t.kind = Tok::KAtExport;
            else if (t.text == "@extern") t.kind = Tok::KAtExtern;
            else { t.kind = Tok::At; }
            out.push_back(t); continue;
        }
        advance(); // 消耗该字符
        Token t = makeTok(Tok::Unk, line, col);
        switch (c) {
            case '(': t.kind = Tok::LParen; break;
            case ')': t.kind = Tok::RParen; break;
            case '{': t.kind = Tok::LBrace; break;
            case '}': t.kind = Tok::RBrace; break;
            case '[': t.kind = Tok::LBracket; break;
            case ']': t.kind = Tok::RBracket; break;
            case ',': t.kind = Tok::Comma; break;
            case ';': t.kind = Tok::Semicolon; break;
            case ':': t.kind = Tok::Colon; break;
            case '?': t.kind = Tok::Question; break;
            case '.': t.kind = Tok::Dot; break;
            case '*': t.kind = Tok::Star; break;
            case '+': t.kind = Tok::Plus; break;
            case '-':
                if (peek() == '>') { advance(); t.kind = Tok::Arrow; }
                else t.kind = Tok::Minus;
                break;
            case '/': t.kind = Tok::Slash; break;
            case '%': t.kind = Tok::Percent; break;
            case '!':
                if (peek() == '=') { advance(); t.kind = Tok::NotEq; }
                else t.kind = Tok::Not;
                break;
            case '=':
                if (peek() == '=') { advance(); t.kind = Tok::EqEq; }
                else t.kind = Tok::Eq;
                break;
            case '<':
                if (peek() == '=') { advance(); t.kind = Tok::Le; }
                else if (peek() == '<') { advance(); t.kind = Tok::Shl; }
                else if (peek() == '-') { advance(); t.kind = Tok::LArrowChan; }
                else t.kind = Tok::Lt;
                break;
            case '>':
                if (peek() == '=') { advance(); t.kind = Tok::Ge; }
                else if (peek() == '>') { advance(); t.kind = Tok::Shr; }
                else t.kind = Tok::Gt;
                break;
            case '&':
                if (peek() == '&') { advance(); t.kind = Tok::And; }
                else t.kind = Tok::Amp;
                break;
            case '|':
                if (peek() == '|') { advance(); t.kind = Tok::Or; }
                else t.kind = Tok::BitOr;
                break;
            case '^':
                if (peek() == '=') { advance(); t.kind = Tok::Unk; }  // ^= 暂不支持
                else t.kind = Tok::BitXor;
                break;
            case '~':
                t.kind = Tok::BitNot;
                break;
            default:
                t.kind = Tok::Unk;
                break;
        }
        out.push_back(t);
    }
    out.push_back(makeTok(Tok::End, line_, col_));
    return out;
}

} // namespace wlang
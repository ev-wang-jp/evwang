#include "db/runtime.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <sstream>
#include <utility>

#include "util/log.h"
#include "util/time.h"

namespace evwang::db {

// ================= 词法 =================
namespace {
bool isClauseKw(const std::string& w) {
    std::string up = upS(w);
    static const char* kws[] = {
        "AS","FROM","WHERE","JOIN","LEFT","INNER","RIGHT","ON","GROUP","BY","HAVING",
        "ORDER","LIMIT","DESC","ASC","AND","OR","NOT","IN","IS","NULL","LIKE",
        "DISTINCT","SELECT","INSERT","INTO","VALUES","UPDATE","SET","DELETE","IGNORE",
        "DUPLICATE","KEY","INTERVAL","CURRENT_TIMESTAMP","TRUE","FALSE","OFFSET",
        "CREATE","TABLE","DROP","ALTER","ADD","COLUMN","EXISTS","UNIQUE","PRIMARY",
        "AUTO_INCREMENT","DEFAULT","VARCHAR","CHAR","INT","INTEGER","BIGINT","DOUBLE",
        "REAL","FLOAT","TEXT","DATETIME","BOOLEAN","TIME","BLOB","CONSTRAINT","INDEX"
    };
    for (const char* k : kws) if (up == k) return true;
    return false;
}
bool isAlphaNumStart(char c) { return std::isalpha((unsigned char)c) || c == '_'; }
bool isAlphaNum(char c) { return std::isalnum((unsigned char)c) || c == '_' || c == '$'; }
}  // namespace

std::string upS(const std::string& s) {
    std::string r;
    for (char c : s) r += (char)std::toupper((unsigned char)c);
    return r;
}

std::vector<Token> tokenize(const std::string& sql) {
    std::vector<Token> out;
    size_t i = 0, n = sql.size();
    while (i < n) {
        char c = sql[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { ++i; continue; }
        if (c == '\'') {
            std::string v; ++i;
            while (i < n) {
                char ch = sql[i];
                if (ch == '\\' && i + 1 < n) {
                    char nx = sql[i + 1];
                    switch (nx) {
                        case 'n':  v += '\n';      i += 2; continue;
                        case 'r':  v += '\r';      i += 2; continue;
                        case 't':  v += '\t';      i += 2; continue;
                        case '0':  v += '\0';      i += 2; continue;
                        case 'Z':  v += (char)0x1a; i += 2; continue;
                        case '\\': v += '\\';      i += 2; continue;
                        case '\'': v += '\'';      i += 2; continue;
                        default:   v += ch;        ++i;      continue;
                    }
                }
                if (ch == '\'') {
                    if (i + 1 < n && sql[i + 1] == '\'') { v += '\''; i += 2; continue; }
                    ++i; break;
                }
                v += ch; ++i;
            }
            Token t; t.kind = Tk::Str; t.text = v; t.quoted = true;
            out.push_back(t); continue;
        }
        if (std::isdigit((unsigned char)c) ||
            (c == '-' && i + 1 < n && std::isdigit((unsigned char)sql[i + 1]) &&
             (out.empty() || out.back().kind != Tk::Num))) {
            size_t s = i;
            if (sql[i] == '-') ++i;
            while (i < n && (std::isdigit((unsigned char)sql[i]) || sql[i] == '.')) ++i;
            Token t; t.kind = Tk::Num; t.text = sql.substr(s, i - s);
            out.push_back(t); continue;
        }
        if (isAlphaNumStart(c) || c == '`') {
            size_t s = i;
            if (c == '`') { i++; while (i < n && sql[i] != '`') i++; i++; }
            else { while (i < n && isAlphaNum(sql[i])) ++i; }
            std::string w = sql.substr(s, i - s);
            if (w.size() >= 2 && w.front() == '`') w = w.substr(1, w.size() - 2);
            Token t;
            t.kind = isClauseKw(w) ? Tk::Kw : Tk::Id;
            t.text = w;
            while (i < n && sql[i] == '.') {
                ++i; size_t n0 = i;
                while (i < n && (std::isalnum((unsigned char)sql[i]) || sql[i] == '_')) ++i;
                t.text += "." + sql.substr(n0, i - n0);
                t.kind = Tk::Id;
            }
            out.push_back(t); continue;
        }
        if (c == '(' || c == ')' || c == ',' || c == '=') {
            Token t; t.kind = Tk::Sym; t.text = std::string(1, c); out.push_back(t); ++i; continue;
        }
        if (c == '<') {
            std::string s(1, c);
            if (i + 1 < n && (sql[i + 1] == '>' || sql[i + 1] == '=')) { s += sql[i + 1]; ++i; }
            Token t; t.kind = Tk::Sym; t.text = s; out.push_back(t); ++i; continue;
        }
        if (c == '>') {
            std::string s(1, c);
            if (i + 1 < n && sql[i + 1] == '=') { s += sql[i + 1]; ++i; }
            Token t; t.kind = Tk::Sym; t.text = s; out.push_back(t); ++i; continue;
        }
        if (c == '+' || c == '-' || c == '*' || c == '/') {
            Token t; t.kind = Tk::Sym; t.text = std::string(1, c); out.push_back(t); ++i; continue;
        }
        ++i;
    }
    Token e; e.kind = Tk::End; out.push_back(e);
    return out;
}

// ================= 游标工具（支持有界区间） =================
namespace {
const Token& eot() { static Token t = []{ Token x; x.kind = Tk::End; return x; }(); return t; }
bool atEnd(const Cur& c) {
    if (c.end && c.pos >= c.end) return true;
    return c.pos >= c.ts.size() || c.ts[c.pos].kind == Tk::End;
}
const Token& peek(const Cur& c) { return atEnd(c) ? eot() : c.ts[c.pos]; }
Token take(Cur& c) {
    if (atEnd(c)) return eot();
    Token t = c.ts[c.pos]; ++c.pos; return t;
}
bool mt(Cur& c, const char* k) {
    if (atEnd(c)) return false;
    if (peek(c).kind == Tk::Kw && upS(peek(c).text) == k) { ++c.pos; return true; }
    return false;
}
bool mtId(Cur& c, const char* k) {
    if (atEnd(c)) return false;
    if (peek(c).kind == Tk::Id && peek(c).text == k) { ++c.pos; return true; }
    return false;
}
bool mtSym(Cur& c, const char* s) {
    if (atEnd(c)) return false;
    if (peek(c).kind == Tk::Sym && peek(c).text == s) { ++c.pos; return true; }
    return false;
}
std::string takeIdent(Cur& c) {
    if (atEnd(c)) return "";
    const Token& t = peek(c);
    if (t.kind == Tk::Id || t.kind == Tk::Kw) { ++c.pos; return t.text; }
    return "";
}
// 从 from（'(' 之后的第一个 token）开始找匹配的右括号，返回其下标
size_t matchCloseParen(const std::vector<Token>& ts, size_t from) {
    int depth = 1; size_t i = from;
    while (i < ts.size() && depth > 0) {
        if (ts[i].kind == Tk::Sym && ts[i].text == "(") ++depth;
        else if (ts[i].kind == Tk::Sym && ts[i].text == ")") { --depth; if (depth == 0) break; }
        ++i;
    }
    return i;
}
}  // namespace

// ================= 数值 / 比较工具 =================
namespace {
bool canNum(const std::string& s) {
    if (s.empty()) return false;
    char* end = nullptr;
    std::strtod(s.c_str(), &end);
    return end != s.c_str() && *end == '\0';
}
int cmpCells(const std::string& a, const std::string& b) {
    bool na = canNum(a), nb = canNum(b);
    if (na && nb) {
        double x = std::strtod(a.c_str(), nullptr), y = std::strtod(b.c_str(), nullptr);
        if (x < y) return -1; if (x > y) return 1; return 0;
    }
    if (a < b) return -1; if (a > b) return 1; return 0;
}
bool likeMatch(const std::string& s, const std::string& p) {
    auto low = [](unsigned char ch){ return (char)std::tolower(ch); };
    size_t si = 0, pi = 0, star = std::string::npos, mark = 0;
    while (si < s.size()) {
        if (pi < p.size() && (p[pi] == '_' || low((unsigned char)p[pi]) == low((unsigned char)s[si]))) {
            ++si; ++pi;
        } else if (pi < p.size() && p[pi] == '%') {
            star = pi; ++pi; mark = si;
        } else if (star != std::string::npos) {
            pi = star + 1; ++mark; si = mark;
        } else {
            return false;
        }
    }
    while (pi < p.size() && p[pi] == '%') ++pi;
    return pi == p.size();
}
std::string numfmt(double x) {
    if (x == (long long)x && std::fabs(x) < 9.0e15) {
        std::ostringstream os; os << (long long)x; return os.str();
    }
    std::ostringstream os; os << x; return os.str();
}
double toNum(const std::string& s) {
    if (s.empty()) return 0;
    char* e = nullptr;
    double d = std::strtod(s.c_str(), &e);
    return std::isfinite(d) ? d : 0;
}
}  // namespace

// ================= 列解析 =================
int resolveRelCol(const Relation& rel, const std::string& ref) {
    std::string q, col;
    auto d = ref.find('.');
    if (d != std::string::npos) { q = ref.substr(0, d); col = ref.substr(d + 1); }
    else col = ref;
    for (size_t i = 0; i < rel.cols.size(); ++i) {
        if (rel.cols[i] == ref) return (int)i;
        auto dd = rel.cols[i].find('.');
        std::string lq = (dd == std::string::npos) ? std::string() : rel.cols[i].substr(0, dd);
        std::string lc = (dd == std::string::npos) ? rel.cols[i] : rel.cols[i].substr(dd + 1);
        if (!q.empty()) {
            if (lq == q && lc == col) return (int)i;
        } else {
            if (lc == col) return (int)i;
        }
    }
    if (!q.empty()) {
        int found = -1;
        for (size_t i = 0; i < rel.cols.size(); ++i) {
            auto dd = rel.cols[i].find('.');
            std::string lc = (dd == std::string::npos) ? rel.cols[i] : rel.cols[i].substr(dd + 1);
            if (lc == col) {
                if (found >= 0) return -1;
                found = (int)i;
            }
        }
        return found;
    }
    return -1;
}
std::string cellAt(const Relation& rel, const std::vector<std::string>& row, const std::string& ref) {
    int i = resolveRelCol(rel, ref);
    return (i >= 0 && (size_t)i < row.size()) ? row[i] : std::string();
}

// ================= 表达式解析 =================
namespace {
Expr mkLit(const std::string& v) { Expr e; e.kind = ExprKind::Lit; e.lit = v; return e; }
Expr mkCol(const std::string& v) { Expr e; e.kind = ExprKind::Col; e.lit = v; return e; }
Expr mkBin(char op, Expr&& l, Expr&& r) {
    Expr e; e.kind = ExprKind::Bin; e.op = op;
    e.args.push_back(std::move(l)); e.args.push_back(std::move(r)); return e;
}
Expr mkCall(const std::string& n) { Expr e; e.kind = ExprKind::Call; e.lit = n; return e; }

// 子查询执行（前向声明，定义见 SELECT 段）
Relation runSelectRange(Engine& eng, const std::vector<Token>& ts, size_t beg, size_t end);

Expr parseExprCore(Engine& eng, Cur& c);
Expr parseOrL(Engine& eng, Cur& c);
Expr parseAndL(Engine& eng, Cur& c);
Expr parseNotL(Engine& eng, Cur& c);
Expr parseCmpL(Engine& eng, Cur& c);
Expr parseAddL(Engine& eng, Cur& c);
Expr parseMulL(Engine& eng, Cur& c);
Expr parseUnaryL(Engine& eng, Cur& c);
Expr parsePrimL(Engine& eng, Cur& c);

Expr parsePrimL(Engine& eng, Cur& c) {
    if (atEnd(c)) return mkLit("0");
    const Token& t = peek(c);
    if (t.kind == Tk::Str) { ++c.pos; return mkLit(t.text); }
    if (t.kind == Tk::Num) { ++c.pos; return mkLit(t.text); }
    if (t.kind == Tk::Kw) {
        std::string u = upS(t.text);
        if (u == "NULL") { ++c.pos; return mkLit(""); }
        if (u == "TRUE") { ++c.pos; return mkLit("1"); }
        if (u == "FALSE") { ++c.pos; return mkLit("0"); }
        if (u == "CURRENT_TIMESTAMP") { ++c.pos; return mkCall("NOW"); }
    }
    if (t.kind == Tk::Sym && t.text == "(") {
        ++c.pos;
        // 子查询 ( SELECT ... )
        if (!atEnd(c) && peek(c).kind == Tk::Kw && upS(peek(c).text) == "SELECT") {
            size_t selStart = c.pos;
            size_t parenEnd = matchCloseParen(c.ts, selStart);
            Relation sub = runSelectRange(eng, c.ts, selStart, parenEnd);
            c.pos = parenEnd + 1;
            if (!sub.rows.empty() && !sub.rows[0].empty()) {
                Expr e = mkLit(sub.rows[0][0]);
                e.star = true;
                return e;
            }
            return mkLit("");
        }
        Expr inner = parseOrL(eng, c);
        mtSym(c, ")");
        return inner;
    }
    if (t.kind == Tk::Id) {
        ++c.pos;
        if (!atEnd(c) && peek(c).kind == Tk::Sym && peek(c).text == "(") {
            ++c.pos;
            Expr call = mkCall(upS(t.text));
            if (!atEnd(c) && peek(c).kind == Tk::Sym && peek(c).text == ")") {
                ++c.pos; call.star = true; return call;
            }
            if (!atEnd(c) && peek(c).kind == Tk::Kw && upS(peek(c).text) == "DISTINCT") {
                ++c.pos; call.distinct = true;
            }
            if (!atEnd(c) && peek(c).kind == Tk::Sym && peek(c).text == "*") {
                ++c.pos; call.star = true;
            } else {
                call.args.push_back(parseOrL(eng, c));
            }
            while (mtSym(c, ",")) call.args.push_back(parseOrL(eng, c));
            mtSym(c, ")");
            return call;
        }
        return mkCol(t.text);
    }
    return mkLit("0");
}

Expr parseUnaryL(Engine& eng, Cur& c) {
    if (!atEnd(c) && peek(c).kind == Tk::Sym && peek(c).text == "-") {
        ++c.pos;
        Expr inner = parseUnaryL(eng, c);
        return mkBin('-', mkLit("0"), std::move(inner));
    }
    return parsePrimL(eng, c);
}
Expr parseMulL(Engine& eng, Cur& c) {
    Expr l = parseUnaryL(eng, c);
    while (!atEnd(c)) {
        const Token& t = peek(c);
        if (t.kind == Tk::Sym && (t.text == "*" || t.text == "/")) {
            ++c.pos; Expr r = parseUnaryL(eng, c); l = mkBin(t.text[0], std::move(l), std::move(r));
        } else break;
    }
    return l;
}
Expr parseAddL(Engine& eng, Cur& c) {
    Expr l = parseMulL(eng, c);
    while (!atEnd(c)) {
        const Token& t = peek(c);
        if (t.kind == Tk::Sym && (t.text == "+" || t.text == "-")) {
            ++c.pos; Expr r = parseMulL(eng, c); l = mkBin(t.text[0], std::move(l), std::move(r));
        } else break;
    }
    return l;
}
Expr parseCmpL(Engine& eng, Cur& c) {
    Expr l = parseAddL(eng, c);
    if (atEnd(c)) return l;
    const Token& t = peek(c);
    if (t.kind == Tk::Sym && (t.text == "=" || t.text == "<" || t.text == ">" ||
                              t.text == "<=" || t.text == ">=" || t.text == "<>")) {
        ++c.pos;
        Expr r = parseAddL(eng, c);
        static const std::map<std::string, std::string> mp = {
            {"=","EQ"}, {"<","LT"}, {">","GT"}, {"<=","LE"}, {">=","GE"}, {"<>","NE"}
        };
        Expr cmp = mkCall(mp.at(t.text));
        cmp.args.push_back(std::move(l));
        cmp.args.push_back(std::move(r));
        return cmp;
    }
    if (t.kind == Tk::Kw) {
        std::string u = upS(t.text);
        if (u == "LIKE") {
            ++c.pos; Expr r = parseAddL(eng, c);
            Expr call = mkCall("LIKE");
            call.args.push_back(std::move(l));
            call.args.push_back(std::move(r));
            return call;
        }
        if (u == "IN") {
            ++c.pos; mtSym(c, "(");
            Expr call = mkCall("IN");
            call.args.push_back(std::move(l));
            if (!atEnd(c) && peek(c).kind == Tk::Kw && upS(peek(c).text) == "SELECT") {
                size_t selStart = c.pos;
                size_t parenEnd = matchCloseParen(c.ts, selStart);
                Relation sub = runSelectRange(eng, c.ts, selStart, parenEnd);
                c.pos = parenEnd + 1;
                for (auto& row : sub.rows) if (!row.empty()) call.args.push_back(mkLit(row[0]));
                call.lit = "IN_SUB";
                return call;
            }
            call.args.push_back(parseOrL(eng, c));
            while (mtSym(c, ",")) call.args.push_back(parseOrL(eng, c));
            mtSym(c, ")");
            call.lit = "IN_LIST";
            return call;
        }
        if (u == "IS") {
            ++c.pos;
            bool neg = false;
            if (!atEnd(c) && peek(c).kind == Tk::Kw && upS(peek(c).text) == "NOT") { neg = true; ++c.pos; }
            mt(c, "NULL");
            Expr call = mkCall("ISNULL");
            call.args.push_back(std::move(l));
            call.distinct = neg;
            return call;
        }
    }
    return l;
}
Expr parseNotL(Engine& eng, Cur& c) {
    if (!atEnd(c) && peek(c).kind == Tk::Kw && upS(peek(c).text) == "NOT") {
        ++c.pos;
        Expr inner = parseNotL(eng, c);
        Expr call = mkCall("NOT");
        call.args.push_back(std::move(inner));
        return call;
    }
    return parseCmpL(eng, c);
}
Expr parseAndL(Engine& eng, Cur& c) {
    Expr l = parseNotL(eng, c);
    while (!atEnd(c) && peek(c).kind == Tk::Kw && upS(peek(c).text) == "AND") {
        ++c.pos; Expr r = parseNotL(eng, c);
        Expr call = mkCall("AND");
        call.args.push_back(std::move(l));
        call.args.push_back(std::move(r));
        l = std::move(call);
    }
    return l;
}
Expr parseOrL(Engine& eng, Cur& c) {
    Expr l = parseAndL(eng, c);
    while (!atEnd(c) && peek(c).kind == Tk::Kw && upS(peek(c).text) == "OR") {
        ++c.pos; Expr r = parseAndL(eng, c);
        Expr call = mkCall("OR");
        call.args.push_back(std::move(l));
        call.args.push_back(std::move(r));
        l = std::move(call);
    }
    return l;
}
Expr parseExprCore(Engine& eng, Cur& c) { return parseOrL(eng, c); }
}  // namespace

Expr parseExpr(Engine& eng, Cur& c) { return parseExprCore(eng, c); }

// ================= 求值 =================
namespace {
bool isAggFn(const std::string& n) {
    return n == "COUNT" || n == "MAX" || n == "MIN" || n == "AVG" || n == "SUM" ||
           n == "GROUP_CONCAT";
}
bool hasAgg(const Expr& e) {
    if (e.kind == ExprKind::Call && isAggFn(e.lit)) return true;
    for (auto& a : e.args) if (hasAgg(a)) return true;
    return false;
}
Val evalAggFn(const std::string& fn, const Expr& call,
              const Relation& rel, const std::vector<std::vector<std::string>>& rows);
Val evalExprCore(const Expr& e, const Relation& rel,
                 const std::vector<std::vector<std::string>>& rows) {
    if (e.kind == ExprKind::Lit) return {e.lit, false};
    if (e.kind == ExprKind::Col) {
        if (rows.empty()) return {"", true};
        return {cellAt(rel, rows[0], e.lit), false};
    }
    if (e.kind == ExprKind::Bin) {
        Val l = evalExprCore(e.args[0], rel, rows);
        Val r = evalExprCore(e.args[1], rel, rows);
        if (l.nul || r.nul) return {"", true};
        double x = toNum(l.s), y = toNum(r.s);
        if (e.op == '+') return {numfmt(x + y), false};
        if (e.op == '-') return {numfmt(x - y), false};
        if (e.op == '*') return {numfmt(x * y), false};
        if (e.op == '/') return {y == 0 ? std::string() : numfmt(x / y), false};
        return {"", true};
    }
    if (e.kind == ExprKind::Call) {
        const std::string& n = e.lit;
        if (isAggFn(n)) return evalAggFn(n, e, rel, rows);
        if (n == "AND") {
            for (auto& a : e.args) if (!truthy(evalExprCore(a, rel, rows))) return {"0", false};
            return {"1", false};
        }
        if (n == "OR") {
            for (auto& a : e.args) if (truthy(evalExprCore(a, rel, rows))) return {"1", false};
            return {"0", false};
        }
        if (n == "NOT") return {truthy(evalExprCore(e.args[0], rel, rows)) ? "0" : "1", false};
        if (n == "EQ") {
            Val a = evalExprCore(e.args[0], rel, rows), b = evalExprCore(e.args[1], rel, rows);
            bool r = (a.nul && b.nul) || (!a.nul && !b.nul && cmpCells(a.s, b.s) == 0);
            return {r ? "1" : "0", false};
        }
        if (n == "NE") {
            Val a = evalExprCore(e.args[0], rel, rows), b = evalExprCore(e.args[1], rel, rows);
            bool r = !((a.nul && b.nul) || (!a.nul && !b.nul && cmpCells(a.s, b.s) == 0));
            return {r ? "1" : "0", false};
        }
        if (n == "LT") {
            Val a = evalExprCore(e.args[0], rel, rows), b = evalExprCore(e.args[1], rel, rows);
            return {(!a.nul && !b.nul && cmpCells(a.s, b.s) < 0) ? "1" : "0", false};
        }
        if (n == "GT") {
            Val a = evalExprCore(e.args[0], rel, rows), b = evalExprCore(e.args[1], rel, rows);
            return {(!a.nul && !b.nul && cmpCells(a.s, b.s) > 0) ? "1" : "0", false};
        }
        if (n == "LE") {
            Val a = evalExprCore(e.args[0], rel, rows), b = evalExprCore(e.args[1], rel, rows);
            return {(!a.nul && !b.nul && cmpCells(a.s, b.s) <= 0) ? "1" : "0", false};
        }
        if (n == "GE") {
            Val a = evalExprCore(e.args[0], rel, rows), b = evalExprCore(e.args[1], rel, rows);
            return {(!a.nul && !b.nul && cmpCells(a.s, b.s) >= 0) ? "1" : "0", false};
        }
        if (n == "IN" || n == "IN_LIST" || n == "IN_SUB") {
            Val cell = evalExprCore(e.args[0], rel, rows);
            if (cell.nul) return {"", true};
            for (size_t i = 1; i < e.args.size(); ++i) {
                Val v = evalExprCore(e.args[i], rel, rows);
                if (!v.nul && cmpCells(cell.s, v.s) == 0) return {"1", false};
            }
            return {"0", false};
        }
        if (n == "LIKE") {
            Val a = evalExprCore(e.args[0], rel, rows), b = evalExprCore(e.args[1], rel, rows);
            if (a.nul || b.nul) return {"", true};
            return {likeMatch(a.s, b.s) ? "1" : "0", false};
        }
        if (n == "ISNULL") {
            bool isN = evalExprCore(e.args[0], rel, rows).nul;
            bool want = !e.distinct;
            return {isN == want ? "1" : "0", false};
        }
        if (n == "NOW") return {time_util::nowUtc(), false};
        if (n == "COALESCE") {
            for (auto& a : e.args) { Val v = evalExprCore(a, rel, rows); if (!v.nul) return v; }
            return {"", true};
        }
        if (n == "CONCAT") {
            std::string o;
            for (auto& a : e.args) { Val v = evalExprCore(a, rel, rows); if (!v.nul) o += v.s; }
            return {o, false};
        }
        if (n == "IFNULL") {
            Val v = evalExprCore(e.args[0], rel, rows);
            if (!v.nul) return v;
            return evalExprCore(e.args[1], rel, rows);
        }
        if (!e.args.empty()) return evalExprCore(e.args[0], rel, rows);
        return {"", false};
    }
    return {"", false};
}

Val evalAggFn(const std::string& fn, const Expr& call,
              const Relation& rel, const std::vector<std::vector<std::string>>& rows) {
    if (fn == "COUNT") {
        if (call.star || call.args.empty()) return {numfmt((double)rows.size()), false};
        int col = resolveRelCol(rel, call.args[0].lit);
        long long n = 0;
        std::set<std::string> seen;
        for (auto& row : rows) {
            if (col >= 0 && (size_t)col < row.size() && !row[col].empty()) {
                if (call.distinct) { if (!seen.count(row[col])) { seen.insert(row[col]); ++n; } }
                else ++n;
            }
        }
        return {numfmt((double)n), false};
    }
    if (fn == "MAX" || fn == "MIN") {
        int col = resolveRelCol(rel, call.args[0].lit);
        std::string best; bool first = true;
        for (auto& row : rows) {
            if (col >= 0 && (size_t)col < row.size() && !row[col].empty()) {
                if (first) { best = row[col]; first = false; }
                else { int c = cmpCells(row[col], best);
                    if ((fn == "MAX" && c > 0) || (fn == "MIN" && c < 0)) best = row[col]; }
            }
        }
        return first ? Val{"", true} : Val{best, false};
    }
    if (fn == "AVG" || fn == "SUM") {
        int col = resolveRelCol(rel, call.args[0].lit);
        double s = 0; long long n = 0;
        for (auto& row : rows) {
            if (col >= 0 && (size_t)col < row.size() && !row[col].empty()) { s += toNum(row[col]); ++n; }
        }
        if (fn == "SUM") return {numfmt(s), false};
        return n ? Val{numfmt(s / (double)n), false} : Val{"", true};
    }
    if (fn == "GROUP_CONCAT") {
        int col = -1;
        if (!call.args.empty()) col = resolveRelCol(rel, call.args[0].lit);
        std::vector<std::string> list;
        std::set<std::string> seen;
        for (auto& row : rows) {
            if (col >= 0 && (size_t)col < row.size()) {
                if (call.distinct && seen.count(row[col])) continue;
                if (call.distinct) seen.insert(row[col]);
                list.push_back(row[col]);
            }
        }
        std::string o;
        for (size_t i = 0; i < list.size(); ++i) { if (i) o += ","; o += list[i]; }
        return {o, false};
    }
    return {"", false};
}
}  // namespace

bool truthy(const Val& v) { return !v.nul && v.s != "0" && v.s != ""; }
Val evalExpr(const Expr& e, const Relation& rel,
             const std::vector<std::vector<std::string>>& rows) {
    return evalExprCore(e, rel, rows);
}

// ================= 信息模式（虚拟表） =================
namespace {
Relation buildInfoColumns(Engine& eng) {
    Relation r;
    r.cols = {"TABLE_CATALOG","TABLE_SCHEMA","TABLE_NAME","COLUMN_NAME",
              "ORDINAL_POSITION","COLUMN_TYPE","IS_NULLABLE","COLUMN_DEFAULT"};
    for (auto& tn : eng.tableNames()) {
        Table* t = eng.table(tn);
        if (!t) continue;
        for (size_t i = 0; i < t->cols.size(); ++i) {
            std::vector<std::string> row;
            row.push_back("def");
            row.push_back(eng.schemaName());
            row.push_back(tn);
            row.push_back(t->cols[i].name);
            row.push_back(std::to_string(i + 1));
            row.push_back("varchar");
            row.push_back(t->cols[i].not_null ? "NO" : "YES");
            row.push_back(t->cols[i].has_default ? t->cols[i].default_ : "");
            r.rows.push_back(std::move(row));
        }
    }
    return r;
}
Relation buildInfoTables(Engine& eng) {
    Relation r;
    r.cols = {"TABLE_CATALOG","TABLE_SCHEMA","TABLE_NAME","TABLE_TYPE","ENGINE"};
    for (auto& tn : eng.tableNames()) {
        std::vector<std::string> row;
        row.push_back("def");
        row.push_back(eng.schemaName());
        row.push_back(tn);
        row.push_back("BASE TABLE");
        row.push_back("evwang");
        r.rows.push_back(std::move(row));
    }
    return r;
}
}  // namespace

// ================= 表关系 / SELECT 执行 =================
namespace {
struct PrjItem {
    Expr expr;
    std::string alias;
    std::string colName;
    bool star = false;
};

std::string stripQ(const std::string& s) {
    auto d = s.find('.');
    return (d == std::string::npos) ? s : s.substr(d + 1);
}

std::string exprName(const Expr& e) {
    if (e.kind == ExprKind::Col) return stripQ(e.lit);
    if (e.kind == ExprKind::Call) {
        if (e.star && e.lit == "COUNT") return "COUNT(*)";
        return e.lit;
    }
    return "expr";
}

Relation baseTableRelation(Engine& eng, const std::string& name, const std::string& alias) {
    Relation r;
    std::string tn = name;
    if (!tn.empty() && tn[0] == '`') tn = tn.substr(1, tn.size() - 2);
    if (tn == "information_schema.COLUMNS" || tn == "COLUMNS") return buildInfoColumns(eng);
    if (tn == "information_schema.TABLES" || tn == "TABLES") return buildInfoTables(eng);
    Table* t = eng.table(tn);
    if (!t) return r;
    for (auto& c : t->cols) r.cols.push_back(alias.empty() ? c.name : alias + "." + c.name);
    r.rows = t->rows;
    return r;
}

// 解析可选别名
std::string maybeAlias(Cur& c) {
    if (mt(c, "AS")) return takeIdent(c);
    if (!atEnd(c) && peek(c).kind == Tk::Id) {
        size_t nxt = c.pos + 1;
        bool ok = false;
        if (nxt < c.ts.size()) {
            if (c.ts[nxt].kind == Tk::Kw) ok = true;
            else if (c.ts[nxt].kind == Tk::Sym && c.ts[nxt].text == ",") ok = true;
        } else if (nxt == c.ts.size() || (c.end && nxt >= c.end)) {
            ok = true;
        }
        if (ok) return takeIdent(c);
    }
    return "";
}

// 防失控护栏：某类 SELECT 产物超过阈值即判定为失控循环，记录诊断日志并返回 true（调用方应终止查询）。
// 阈值远超正常业务量（本应用单表仅个位数行），触发即意味着解释器在某处没有收敛。
constexpr size_t kRunawayItems = 1000000;
constexpr size_t kRunawayRows  = 2000000;
bool runaway(const char* loop, size_t count, const Cur& c) {
    char msg[256];
    std::snprintf(msg, sizeof(msg),
                  "SQL runaway loop in [%s]: count=%zu pos=%zu tokens=%zu end=%zu",
                  loop, count, c.pos, c.ts.size(), c.end);
    log::error(msg);
    return true;
}

// 完整执行一棵子 SELECT（[beg,end) 区间），并推进外层游标
Relation runSelectCur(Engine& eng, Cur& c) {
    if (atEnd(c) || !(peek(c).kind == Tk::Kw && upS(peek(c).text) == "SELECT")) {
        return {};
    }
    ++c.pos;

    std::vector<PrjItem> items;
    // 1) select 列
    size_t itemsGuard = 0;
    for (;;) {
        if (++itemsGuard > kRunawayItems && runaway("select-items", itemsGuard, c)) return {};
        if (!atEnd(c) && peek(c).kind == Tk::Sym && peek(c).text == "*") {
            ++c.pos;
            PrjItem it; it.star = true; it.colName = "*";
            items.push_back(std::move(it));
        } else {
            Expr e = parseExpr(eng, c);
            std::string alias = maybeAlias(c);
            PrjItem it;
            it.expr = std::move(e);
            it.alias = alias;
            it.colName = !alias.empty() ? alias : exprName(it.expr);
            items.push_back(std::move(it));
        }
        if (mtSym(c, ",")) continue;
        if (mt(c, "FROM")) break;
        // 无 FROM（如 SELECT 常量 / SELECT 1）
        if (atEnd(c) || (!atEnd(c) && peek(c).kind == Tk::Sym && peek(c).text == ")")) {
            Relation two;
            two.cols.push_back(items[items.size() - 1].colName);
            for (auto& it : items) {
                Val v = evalExpr(it.expr, Relation{}, {});
                std::vector<std::string> row;
                row.push_back(v.nul ? "" : v.s);
                two.rows.push_back(std::move(row));
            }
            return two;
        }
    }

    // 2) FROM 参照：普通表或子查询
    Relation src;
    std::map<std::string, Relation> derived;
    auto parseFromRef = [&](std::string& aliasOut) -> Relation {
        Relation rel; aliasOut.clear();
        if (!atEnd(c) && peek(c).kind == Tk::Sym && peek(c).text == "(") {
            ++c.pos;
            if (!atEnd(c) && peek(c).kind == Tk::Kw && upS(peek(c).text) == "SELECT") {
                size_t selStart = c.pos;
                size_t parenEnd = matchCloseParen(c.ts, selStart);
                rel = runSelectRange(eng, c.ts, selStart, parenEnd);
                c.pos = parenEnd + 1;
                if (mt(c, "AS")) aliasOut = takeIdent(c);
                else if (!atEnd(c) && peek(c).kind == Tk::Id) aliasOut = takeIdent(c);
                if (aliasOut.empty()) aliasOut = "t";
                derived[aliasOut] = rel;
                return rel;
            }
            c.pos = c.pos;  // 非子查询：视为表达式，回退（不处理）
        }
        std::string tname = takeIdent(c);
        rel = baseTableRelation(eng, tname, "");
        if (mt(c, "AS")) aliasOut = takeIdent(c);
        else if (!atEnd(c) && peek(c).kind == Tk::Id) aliasOut = takeIdent(c);
        if (!aliasOut.empty()) {
            for (auto& col : rel.cols) col = aliasOut + "." + col;
            derived[aliasOut] = rel;
        }
        return rel;
    };

    std::string baseAlias;
    src = parseFromRef(baseAlias);
    (void)baseAlias;

    // 3) JOIN / LEFT JOIN
    for (;;) {
        bool isLeft = false;
        if (!atEnd(c) && peek(c).kind == Tk::Kw) {
            std::string u = upS(peek(c).text);
            if (u == "LEFT" || u == "RIGHT" || u == "INNER" || u == "JOIN") {
                if (u == "LEFT") { isLeft = true; ++c.pos; }
                else if (u == "INNER") { ++c.pos; }
                mt(c, "JOIN");
            } else break;
        } else break;

        Relation rrel; std::string ralias;
        if (!atEnd(c) && peek(c).kind == Tk::Sym && peek(c).text == "(") {
            ++c.pos;
            if (!atEnd(c) && peek(c).kind == Tk::Kw && upS(peek(c).text) == "SELECT") {
                size_t selStart = c.pos;
                size_t parenEnd = matchCloseParen(c.ts, selStart);
                rrel = runSelectRange(eng, c.ts, selStart, parenEnd);
                c.pos = parenEnd + 1;
                if (mt(c, "AS")) ralias = takeIdent(c);
                else if (!atEnd(c) && peek(c).kind == Tk::Id) ralias = takeIdent(c);
                if (ralias.empty()) ralias = "t";
                derived[ralias] = rrel;
            }
        } else {
            std::string rname = takeIdent(c);
            if (derived.count(rname)) rrel = derived[rname];
            else rrel = baseTableRelation(eng, rname, "");
            if (mt(c, "AS")) ralias = takeIdent(c);
            else if (!atEnd(c) && peek(c).kind == Tk::Id) ralias = takeIdent(c);
            if (ralias.empty()) ralias = "t";
        }
        for (auto& col : rrel.cols) col = ralias + "." + col;

        mt(c, "ON");
        Expr cond = parseExpr(eng, c);

        Relation next;
        next.cols = src.cols;
        next.cols.insert(next.cols.end(), rrel.cols.begin(), rrel.cols.end());
        size_t leftW = src.cols.size(), rightW = rrel.cols.size();
        for (auto& L : src.rows) {
            bool matched = false;
            for (auto& J : rrel.rows) {
                if (next.rows.size() > kRunawayRows && runaway("join-rows", next.rows.size(), c)) {
                    src = std::move(next);
                    goto join_done;
                }
                std::vector<std::string> cb = L;
                cb.insert(cb.end(), J.begin(), J.end());
                Val v = evalExpr(cond, next, std::vector<std::vector<std::string>>{cb});
                if (truthy(v)) { next.rows.push_back(std::move(cb)); matched = true; }
            }
            if (isLeft && !matched) {
                std::vector<std::string> cb = L;
                cb.resize(leftW + rightW);
                next.rows.push_back(std::move(cb));
            }
        }
        src = std::move(next);
    }
join_done:;

    // 4) WHERE
    if (!atEnd(c) && peek(c).kind == Tk::Kw && upS(peek(c).text) == "WHERE") {
        ++c.pos;
        Expr w = parseExpr(eng, c);
        std::vector<std::vector<std::string>> kept;
        for (auto& row : src.rows) {
            if (truthy(evalExpr(w, src, std::vector<std::vector<std::string>>{row}))) kept.push_back(row);
        }
        src.rows = std::move(kept);
    }

    // 5) star 展开
    {
        std::vector<PrjItem> expanded;
        for (auto& it : items) {
            if (it.star) {
                for (auto& col : src.cols) {
                    PrjItem si; si.expr = mkCol(col); si.colName = stripQ(col);
                    expanded.push_back(std::move(si));
                }
            } else {
                expanded.push_back(std::move(it));
            }
        }
        items = std::move(expanded);
    }

    // 6) GROUP BY 与 HAVING（解析）
    bool groupMode = false;
    std::vector<int> groupIdx;
    Expr having; bool hasHaving = false;
    if (!atEnd(c) && peek(c).kind == Tk::Kw && upS(peek(c).text) == "GROUP") {
        ++c.pos; mt(c, "BY");
        groupMode = true;
        for (;;) {
            Expr g = parseExpr(eng, c);
            int idx = (g.kind == ExprKind::Col) ? resolveRelCol(src, g.lit) : -1;
            groupIdx.push_back(idx);
            if (mtSym(c, ",")) continue;
            break;
        }
        if (!atEnd(c) && peek(c).kind == Tk::Kw && upS(peek(c).text) == "HAVING") {
            ++c.pos; having = parseExpr(eng, c); hasHaving = true;
        }
    }
    for (auto& it : items) if (hasAgg(it.expr)) { groupMode = true; break; }

    // 7) 投影
    Relation out;
    for (auto& it : items) out.cols.push_back(it.colName);
    auto projectRow = [&](const std::vector<std::vector<std::string>>& g) -> std::vector<std::string> {
        std::vector<std::string> row;
        for (auto& it : items) {
            Val v = evalExpr(it.expr, src, g);
            row.push_back(v.nul ? "" : v.s);
        }
        return row;
    };

    if (groupMode) {
        auto keyOf = [&](const std::vector<std::string>& r) {
            if (groupIdx.empty()) return std::string();
            std::string k;
            for (int gi : groupIdx) {
                if (k.size()) k += "\x1f";
                k += (gi >= 0 && (size_t)gi < r.size()) ? r[gi] : "";
            }
            return k;
        };
        if (groupIdx.empty()) {
            // 纯聚合单组
            out.rows.push_back(projectRow(src.rows));
        } else {
            std::vector<std::string> order;
            std::vector<std::vector<std::vector<std::string>>> buckets;
            for (auto& row : src.rows) {
                std::string k = keyOf(row);
                auto it = std::find(order.begin(), order.end(), k);
                if (it == order.end()) { order.push_back(k); buckets.push_back({}); buckets.back().push_back(row); }
                else buckets[std::distance(order.begin(), it)].push_back(row);
            }
            for (auto& bucket : buckets) out.rows.push_back(projectRow(bucket));
        }
    } else {
        for (auto& row : src.rows) {
            if (out.rows.size() > kRunawayRows && runaway("project-rows", out.rows.size(), c)) {
                out.rows.clear();
                return out;
            }
            out.rows.push_back(projectRow(std::vector<std::vector<std::string>>{row}));
        }
    }

    // 8) HAVING（在分组结果上过滤）
    if (hasHaving) {
        std::vector<std::vector<std::string>> kept;
        for (auto& row : out.rows) {
            if (truthy(evalExpr(having, out, std::vector<std::vector<std::string>>{row}))) kept.push_back(row);
        }
        out.rows = std::move(kept);
    }

    // 9) ORDER BY
    if (!atEnd(c) && peek(c).kind == Tk::Kw && upS(peek(c).text) == "ORDER") {
        ++c.pos; mt(c, "BY");
        std::vector<std::pair<int, bool>> ords;
        for (;;) {
            Expr o = parseExpr(eng, c);
            bool desc = false;
            if (mt(c, "DESC")) desc = true;
            else mt(c, "ASC");
            int idx = (o.kind == ExprKind::Col) ? resolveRelCol(out, o.lit) : -1;
            if (idx >= 0) ords.push_back({idx, desc});
            if (mtSym(c, ",")) continue;
            break;
        }
        if (!ords.empty()) {
            std::vector<size_t> order(out.rows.size());
            for (size_t i = 0; i < order.size(); ++i) order[i] = i;
            std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
                for (auto& od : ords) {
                    std::string ca = (size_t)od.first < out.rows[a].size() ? out.rows[a][od.first] : "";
                    std::string cb = (size_t)od.first < out.rows[b].size() ? out.rows[b][od.first] : "";
                    int cc = cmpCells(ca, cb);
                    if (cc != 0) return od.second ? cc > 0 : cc < 0;
                }
                return a < b;
            });
            std::vector<std::vector<std::string>> nr;
            nr.reserve(order.size());
            for (size_t i : order) nr.push_back(std::move(out.rows[i]));
            out.rows = std::move(nr);
        }
    }

    // 10) LIMIT / OFFSET
    if (!atEnd(c) && peek(c).kind == Tk::Kw && upS(peek(c).text) == "LIMIT") {
        ++c.pos;
        long long n1 = -1, n2 = -1;
        if (!atEnd(c) && peek(c).kind == Tk::Num) { n1 = std::stoll(take(c).text); }
        if (!atEnd(c) && peek(c).kind == Tk::Num) { n2 = std::stoll(take(c).text); }
        long long off = 0, lim = n1;
        if (n2 >= 0) { off = n1; lim = n2; }
        if (off > 0) out.rows.erase(out.rows.begin(), out.rows.begin() + std::min<size_t>(off, out.rows.size()));
        if (lim >= 0 && (size_t)lim < out.rows.size()) out.rows.resize((size_t)lim);
    }
    return out;
}

Relation runSelectRange(Engine& eng, const std::vector<Token>& ts, size_t beg, size_t end) {
    Cur c{ts, beg, end};
    return runSelectCur(eng, c);
}

// ---- DML 辅助 ----
Val evalConst(Cur& c, Engine& eng) {
    Expr e = parseExpr(eng, c);
    return evalExpr(e, Relation{}, {});
}

int findDup(Table* t, const std::vector<std::pair<int, std::string>>& rowvals) {
    for (auto& uk : t->uniqueKeys) {
        bool allPresent = true;
        for (auto& cname : uk) {
            auto it = t->colIndex.find(cname);
            if (it == t->colIndex.end()) { allPresent = false; break; }
            int idx = (int)it->second;
            if ((size_t)idx >= rowvals.size() || rowvals[idx].second.empty()) { allPresent = false; break; }
        }
        if (!allPresent) continue;
        for (size_t r = 0; r < t->rows.size(); ++r) {
            bool match = true;
            for (auto& cname : uk) {
                int idx = (int)t->colIndex[cname];
                std::string cell = idx < (int)t->rows[r].size() ? t->rows[r][idx] : "";
                auto itv = std::find_if(rowvals.begin(), rowvals.end(),
                    [&](const std::pair<int, std::string>& p){ return p.first == idx; });
                std::string v = (itv != rowvals.end()) ? itv->second : "";
                if (cell != v || cell.empty()) { match = false; break; }
            }
            if (match) return (int)r;
        }
    }
    return -1;
}

int64_t execSqlMain(Engine& eng, const std::string& sql,
                    std::vector<std::vector<std::string>>& rows,
                    std::vector<std::string>* colsOut = nullptr) {
    rows.clear();
    std::vector<Token> ts = tokenize(sql);
    if (ts.empty() || ts[0].kind == Tk::End) return 0;
    std::string kw = upS(ts[0].text);
    Cur c{ts, 0, 0};

    if (kw == "SELECT") {
        Relation r = runSelectCur(eng, c);
        rows = r.rows;
        if (colsOut) *colsOut = r.cols;
        return (int64_t)r.rows.size();
    }

    if (kw == "INSERT") {
        bool ign = false;
        if (!atEnd(c) && upS(peek(c).text) == "IGNORE") { ign = true; ++c.pos; }
        ++c.pos;
        mt(c, "IGNORE");
        mt(c, "INTO");
        std::string tbl = takeIdent(c);
        if (tbl.empty()) return -1;
        std::vector<std::string> cols;
        if (!atEnd(c) && peek(c).kind == Tk::Sym && peek(c).text == "(") {
            ++c.pos;
            for (;;) {
                std::string cn = takeIdent(c);
                if (!cn.empty()) cols.push_back(stripQ(cn));
                if (mtSym(c, ",")) continue;
                break;
            }
            mtSym(c, ")");
        }
        mt(c, "VALUES");
        Table* t = eng.table(tbl);
        if (!t) return -1;

        std::vector<std::vector<std::vector<std::string>>> allRows;
        for (;;) {
            if (atEnd(c)) break;
            if (peek(c).kind == Tk::Kw && upS(peek(c).text) == "ON") break;
            if (peek(c).kind == Tk::Sym && peek(c).text == "(") {
                ++c.pos;
                std::vector<std::vector<std::string>> vals;
                for (;;) {
                    Val v = evalConst(c, eng);
                    vals.push_back({v.s, v.nul ? "NULL" : "VAL"});
                    if (mtSym(c, ",")) continue;
                    break;
                }
                mtSym(c, ")");
                allRows.push_back(vals);
            }
            if (mtSym(c, ",")) continue;
            else break;
        }
        std::vector<std::pair<std::string, std::string>> updAssigns;
        if (!atEnd(c) && peek(c).kind == Tk::Kw && upS(peek(c).text) == "ON") {
            ++c.pos; mt(c, "DUPLICATE"); mt(c, "KEY"); mt(c, "UPDATE");
            for (;;) {
                std::string cn = takeIdent(c);
                mtSym(c, "=");
                Val v = evalConst(c, eng);
                updAssigns.push_back({stripQ(cn), v.s});
                if (mtSym(c, ",")) continue;
                break;
            }
        }

        int64_t inserted = 0;
        int nc = (int)t->cols.size();
        bool hasAuto = false; int autoIdx = -1;
        for (size_t i = 0; i < t->cols.size(); ++i) if (t->cols[i].auto_incr) { hasAuto = true; autoIdx = (int)i; }
        for (auto& rws : allRows) {
            std::vector<std::string> full(nc, "");
            if (cols.empty()) {
                for (size_t i = 0; i < rws.size() && (int)i < nc; ++i)
                    full[i] = (rws[i][1] == "NULL") ? "" : rws[i][0];
            } else {
                for (size_t i = 0; i < cols.size() && i < rws.size(); ++i) {
                    auto it = t->colIndex.find(stripQ(cols[i]));
                    if (it != t->colIndex.end()) full[(int)it->second] = (rws[i][1] == "NULL") ? "" : rws[i][0];
                }
            }
            for (int i = 0; i < nc; ++i) {
                if (!full[i].empty()) continue;
                if (hasAuto && i == autoIdx) { full[i] = std::to_string(t->next_id); continue; }
                if (t->cols[i].has_default && !t->cols[i].default_.empty()) full[i] = t->cols[i].default_;
            }
            if (hasAuto && !full[autoIdx].empty()) {
                int64_t v = std::stoll(full[autoIdx]);
                if (v >= t->next_id) t->next_id = v + 1;
            }
            std::vector<std::pair<int, std::string>> tv;
            for (int i = 0; i < nc; ++i) tv.push_back({i, full[i]});
            int dup = findDup(t, tv);
            if (dup >= 0) {
                if (ign) continue;
                if (!updAssigns.empty()) {
                    for (auto& a : updAssigns) {
                        auto it = t->colIndex.find(a.first);
                        if (it != t->colIndex.end()) {
                            int idx = (int)it->second;
                            if (idx < (int)t->rows[dup].size()) t->rows[dup][idx] = a.second;
                        }
                    }
                    inserted++;
                }
            } else {
                t->rows.push_back(std::move(full));
                inserted++;
                if (hasAuto) eng.setLastInsertId(t->next_id - 1);
            }
        }
        eng.persist(tbl);
        return inserted;
    }

    if (kw == "UPDATE") {
        ++c.pos;
        std::string tbl = takeIdent(c);
        Table* t = eng.table(tbl);
        if (!t) return -1;
        mt(c, "SET");
        std::vector<std::pair<std::string, Expr>> assigns;
        for (;;) {
            std::string cn = takeIdent(c);
            mtSym(c, "=");
            Expr e = parseExpr(eng, c);
            assigns.push_back({stripQ(cn), std::move(e)});
            if (mtSym(c, ",")) continue;
            break;
        }
        Expr where; bool hasWhere = false;
        if (!atEnd(c) && peek(c).kind == Tk::Kw && upS(peek(c).text) == "WHERE") { ++c.pos; where = parseExpr(eng, c); hasWhere = true; }
        Relation src;
        for (auto& col : t->cols) src.cols.push_back(col.name);
        int64_t n = 0;
        for (size_t r = 0; r < t->rows.size(); ++r) {
            bool ok = !hasWhere;
            if (hasWhere) ok = truthy(evalExpr(where, src, std::vector<std::vector<std::string>>{t->rows[r]}));
            if (!ok) continue;
            auto old = t->rows[r];
            for (auto& a : assigns) {
                auto it = t->colIndex.find(a.first);
                if (it == t->colIndex.end()) continue;
                int idx = (int)it->second;
                Val v = evalExpr(a.second, src, std::vector<std::vector<std::string>>{old});
                t->rows[r][idx] = v.nul ? "" : v.s;
            }
            n++;
        }
        eng.persist(tbl);
        return n;
    }

    if (kw == "DELETE") {
        ++c.pos; mt(c, "FROM");
        std::string tbl = takeIdent(c);
        Table* t = eng.table(tbl);
        if (!t) return -1;
        Expr where; bool hasWhere = false;
        if (!atEnd(c) && peek(c).kind == Tk::Kw && upS(peek(c).text) == "WHERE") { ++c.pos; where = parseExpr(eng, c); hasWhere = true; }
        Relation src;
        for (auto& col : t->cols) src.cols.push_back(col.name);
        int64_t n = 0;
        std::vector<size_t> keep;
        for (size_t r = 0; r < t->rows.size(); ++r) {
            bool del = !hasWhere;
            if (hasWhere) del = truthy(evalExpr(where, src, std::vector<std::vector<std::string>>{t->rows[r]}));
            if (del) n++;
            else keep.push_back(r);
        }
        std::vector<std::vector<std::string>> nr;
        nr.reserve(keep.size());
        for (size_t r : keep) nr.push_back(std::move(t->rows[r]));
        t->rows = std::move(nr);
        eng.persist(tbl);
        return n;
    }

    if (kw == "DROP") {
        ++c.pos; mt(c, "TABLE");
        if (!atEnd(c) && upS(peek(c).text) == "IF") { ++c.pos; mt(c, "EXISTS"); }
        std::string tbl = takeIdent(c);
        if (tbl.empty()) return -1;
        return eng.dropTable(tbl) ? 0 : 0;
    }

    if (kw == "ALTER") {
        ++c.pos; mt(c, "TABLE");
        std::string tbl = takeIdent(c);
        Table* t = eng.table(tbl);
        if (!t) return -1;
        mt(c, "ADD");
        mt(c, "COLUMN");
        std::string cn = takeIdent(c);
        ColumnDef col; col.name = cn;
        for (;;) {
            if (atEnd(c)) break;
            Token tk = peek(c);
            if (tk.kind == Tk::Sym && tk.text == ",") { ++c.pos; break; }
            if (tk.kind == Tk::Kw && upS(tk.text) == "DEFAULT") {
                ++c.pos;
                if (!atEnd(c)) { col.has_default = true; col.default_ = take(c).text; }
                continue;
            }
            ++c.pos;
        }
        eng.addColumn(tbl, col);
        return 0;
    }

    if (kw == "CREATE") {
        ++c.pos; mt(c, "TABLE");
        std::string tbl = takeIdent(c);
        if (tbl.size() >= 2 && tbl.front() == '`') tbl = tbl.substr(1, tbl.size() - 2);
        if (!mtSym(c, "(")) return 0;
        std::vector<ColumnDef> cols;
        std::vector<std::vector<std::string>> uks;
        for (;;) {
            if (atEnd(c)) break;
            if (peek(c).kind == Tk::Sym && peek(c).text == ")") { ++c.pos; break; }
            std::string cn = takeIdent(c);
            std::string cnu = upS(cn);
            if (cnu.empty()) { ++c.pos; continue; }
            if (cnu == "PRIMARY" || cnu == "KEY" || cnu == "UNIQUE" ||
                cnu == "CONSTRAINT" || cnu == "INDEX") {
                // 唯一键：U (c1,c2) / UNIQUE KEY `nk` (c1)
                bool isUnique = (cnu == "UNIQUE" || cnu == "KEY");
                // 可选键名
                if (!atEnd(c) && peek(c).kind == Tk::Id) {
                    size_t nxt = c.pos + 1;
                    if (nxt < c.ts.size() && c.ts[nxt].kind == Tk::Sym && c.ts[nxt].text == "(") {
                        takeIdent(c);  // 键名
                    }
                }
                if (mtSym(c, "(")) {
                    std::vector<std::string> kk;
                    for (;;) {
                        std::string cc = takeIdent(c);
                        if (!cc.empty()) kk.push_back(stripQ(cc));
                        if (mtSym(c, ",")) continue;
                        break;
                    }
                    mtSym(c, ")");
                    if (isUnique && !kk.empty()) uks.push_back(kk);
                }
                continue;
            }
            ColumnDef cd; cd.name = stripQ(cn);
            for (;;) {
                if (atEnd(c)) break;
                Token tk = peek(c);
                if (tk.kind == Tk::Sym && (tk.text == "," || tk.text == ")")) break;
                std::string u = upS(tk.text);
                if (u == "AUTO_INCREMENT") { cd.auto_incr = true; ++c.pos; continue; }
                if (u == "NOT") { ++c.pos; mt(c, "NULL"); cd.not_null = true; continue; }
                if (u == "DEFAULT") {
                    ++c.pos;
                    if (!atEnd(c)) { cd.has_default = true; cd.default_ = take(c).text; }
                    continue;
                }
                ++c.pos;
            }
            if (!cd.name.empty()) cols.push_back(cd);
        }
        if (!eng.hasTable(tbl)) {
            eng.createTable(tbl, cols, uks);
            eng.persist(tbl);
        }
        return 0;
    }

    return -1;
}
}  // namespace

// ---- Engine 入口 ----
bool Engine::query(const std::string& sql, std::vector<std::vector<std::string>>& rows) {
    return execSqlMain(*this, sql, rows) >= 0;
}
int64_t Engine::exec(const std::string& sql) {
    std::vector<std::vector<std::string>> rows;
    return execSqlMain(*this, sql, rows);
}

int64_t execSql(Engine& eng, const std::string& sql,
                std::vector<std::vector<std::string>>& rows) {
    return execSqlMain(eng, sql, rows);
}

int64_t execSqlCols(Engine& eng, const std::string& sql,
                    std::vector<std::string>& cols,
                    std::vector<std::vector<std::string>>& rows) {
    return execSqlMain(eng, sql, rows, &cols);
}

}  // namespace evwang::db
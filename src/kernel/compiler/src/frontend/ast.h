#pragma once
#include <string>
#include <vector>
#include <memory>

namespace wlang {

// ---- 数据类型 ----
enum class TypeKind {
    U8, U16, U32, U64,
    W8, W16, W32, W64,
    F32, F64,
    Str,
    Ptr,
    Obj,
    Void,
};

struct Type {
    TypeKind kind = TypeKind::U32;
    std::string objName;
    bool isUnsigned() const {
        return kind == TypeKind::U8 || kind == TypeKind::U16 ||
               kind == TypeKind::U32 || kind == TypeKind::U64;
    }
    int size() const;
    std::string name() const;
    std::string cname() const;
};

// ---- Token ----
enum class Tok {
    End, Ident, Number, String,

    // 关键字（原）
    KImport, KFn, KIf, KElse, KWhile, KFor, KReturn,
    KBreak, KContinue, KStruct, KObj, KAtExport, KAtExtern, KOut,
    // 新增：异常
    KThrow, KTry, KCatch, KFinally,
    // 新增：并发
    KGo, KChan, KSelect, KMutex, KWg, KAtomic, KYield, KSleep,
    KCase, KDefault,
    // 新增：GC
    KGc, KStack, KNew, KCollect, KPin, KUnpin,
    // 新增：unsafe
    KUnsafe,
    // 新增：channel 箭头
    LArrowChan,    // <- （chan send/recv）

    LParen, RParen, LBrace, RBrace, LBracket, RBracket,
    Comma, Semicolon, Colon, Arrow, Dot, Amp, Star,
    Question,

    Plus, Minus, Star2, Slash, Percent,
    Eq, EqEq, NotEq, Lt, Gt, Le, Ge,
    And, Or, Not, Shl, Shr,
    BitOr, BitXor, BitNot,

    At, Unk
};

struct Token {
    Tok kind = Tok::Unk;
    std::string text;
    unsigned long long ival = 0;
    double dval = 0.0;
    bool isFloat = false;
    int line = 0;
    int col = 0;
};

// ---- AST 节点 ----
struct Expr;
struct Stmt;
struct FnDecl;
struct ImportDecl;

using ExprPtr   = std::unique_ptr<Expr>;
using StmtPtr   = std::unique_ptr<Stmt>;

enum class ExprKind {
    IntLit, StrLit, Var,
    Bin, Unary, Call, Assign,
    Cast, Index, Member,
    MethodCall,
    Star,
    Ternary,
    // 新增
    GcNew,          // gc new T / gc new T(args...)
    StackNew,       // stack new T
    ChanMake,       // chan(elemSize, cap)
    ChanRecv,       // <- ch  (recv from channel)
    GoCall,         // go fn(args...)
    ArrayInit,      // {elem1, elem2, ...} 数组初始化列表
};

struct Expr {
    ExprKind kind;
    Type type;
    int line = 0;

    unsigned long long  ival = 0;
    double dval = 0.0;
    bool isFloatLit = false;
    std::string str;
    std::string name;
    Tok op = Tok::Unk;
    ExprPtr lhs, rhs;
    Tok unop = Tok::Unk;
    ExprPtr operand;
    std::string callee;
    std::vector<ExprPtr> args;
    bool isExtern = false;
    ExprPtr target;
    Type castType;
    ExprPtr castSrc;
    ExprPtr base, index;
    ExprPtr object;
    std::string member;

    // Ternary: cond ? lhs : rhs
    ExprPtr ternCond;
    ExprPtr ternThen, ternElse;

    // GcNew / StackNew
    Type allocType;         // 要分配的类型（Obj / U32 等）
    std::vector<ExprPtr> allocArgs;  // 构造参数（可选）

    // ChanMake
    std::string chanElemType;
    ExprPtr chanCap;

    // ChanRecv
    ExprPtr recvChan;

    // GoCall
    std::string goCallee;
    std::vector<ExprPtr> goArgs;
};

enum class StmtKind {
    ExprStmt, LetStmt, ReturnStmt,
    IfStmt, WhileStmt, ForStmt, Block,
    BreakStmt, ContinueStmt, PrintStmt,
    // 新增
    ThrowStmt,
    TryStmt,
    UnsafeStmt,
    ChanSendStmt,
    GoStmt,
    GcStmt,        // gc collect; / gc pin x; / gc unpin x;
    MutexStmt,     // m.lock(); / m.unlock(); —— 也可走 MethodCall
    WgStmt,        // wg.add(delta); / wg.done(); / wg.wait(); —— 也可走 MethodCall
    SelectStmt,    // select { case ch<-v: ... case <-ch: ... default: ... }
    AtomicStmt,    // atomic.fetch_add(ptr, delta); / atomic.load(ptr); / atomic.store(ptr, val);
    YieldStmt,     // yield;
    SleepStmt,     // sleep(ms);
};

struct Stmt {
    StmtKind kind;
    int line = 0;

    ExprPtr expr;
    Type letType;
    bool hasType = false;
    std::string letName;
    ExprPtr init;
    int arraySize = 0;
    std::vector<int> arraySizes;  // 多维数组各维大小
    std::vector<std::string> arraySizeNames; // 标识符形式的数组大小（如 BP_MAX）
    std::vector<ExprPtr> printItems;
    ExprPtr retExpr;
    ExprPtr cond;
    StmtPtr thenBranch, elseBranch;
    ExprPtr loopCond;
    StmtPtr loopBody;
    StmtPtr forInit; ExprPtr forUpdate;
    std::vector<StmtPtr> body;
    bool isForInitExpr = false;

    // ThrowStmt
    ExprPtr throwCode;        // 错误码（必填）
    ExprPtr throwValue;       // 附加值（可选）

    // TryStmt
    StmtPtr tryBody;                          // try { ... }
    std::vector<std::string> catchVarNames;   // catch 块的异常变量名（可为 "" 表示不绑定）
    std::vector<ExprPtr>     catchCodeFilter; // 对应 catch 块匹配的错误码（可为空=catch-all）
    std::vector<StmtPtr>     catchBodies;     // 各 catch 块体
    StmtPtr finallyBody;                      // finally { ... }（可为空）

    // UnsafeStmt
    StmtPtr unsafeBody;

    // ChanSendStmt：ch <- expr;
    ExprPtr sendChan;
    ExprPtr sendValue;

    // GoStmt：go fn(args...);
    std::string goCallee;
    std::vector<ExprPtr> goArgs;

    // GcStmt
    enum GcSub { Collect, Pin, Unpin } gcSub = Collect;
    ExprPtr gcExpr;   // pin/unpin 目标变量

    // MutexStmt / WgStmt —— 统一用 MethodCall 或走这里的专用字段

    // SelectStmt
    std::vector<ExprPtr> selectSendChans;    // 每个 case 的发送通道（recv case 为空）
    std::vector<ExprPtr> selectSendValues;    // 每个 case 的发送值（recv case 为空）
    std::vector<ExprPtr> selectRecvChans;     // 每个 case 的接收通道（send case 为空）
    std::vector<StmtPtr> selectBodies;        // 每个 case 的体
    StmtPtr selectDefault;                    // default 块（可为空）

    // AtomicStmt：atomic.fetch_add(ptr, delta); / atomic.load(ptr); / atomic.store(ptr, val);
    enum AtomicSub { FetchAdd, Load, Store } atomicSub = FetchAdd;
    ExprPtr atomicPtr;     // 目标指针
    ExprPtr atomicDelta;   // fetch_add 的增量 / store 的值

    // SleepStmt：sleep(ms);
    ExprPtr sleepMs;
};

struct Param {
    Type type;
    std::string name;
    bool isArray = false;
};

struct FnDecl {
    std::string name;
    bool isExtern = false;
    bool isExport = false;
    bool variadic = false;
    Type retType;
    bool retDeclared = false;
    std::vector<Param> params;
    std::vector<std::string> typeParams;  // 泛型形参（如 T, U）；为空表示非泛型
    StmtPtr body;
    int line = 0;
};

struct ImportDecl {
    std::string module;
};

struct FnSig {
    std::string name;
    bool isExtern = false;
    bool isExport = false;
    bool variadic = false;
    Type retType;
    std::vector<Param> params;
    int line = 0;
};

struct ObjField {
    Type type;
    std::string name;
};
struct ObjDecl {
    std::string name;
    std::vector<ObjField> fields;
    std::vector<FnDecl> methods;
    int line = 0;
};

struct Module {
    std::vector<ImportDecl> imports;
    std::vector<FnSig> exports;
    std::vector<FnDecl> funcs;
    std::vector<ObjDecl> objs;
    std::vector<StmtPtr> globalInit;
};


struct LocalInfo {
    int offset = 0;
    bool isParam = false;
    bool isArray = false;
    int elemCount = 0;
    Type type;
    int reg = -1;  // 持久寄存器分配（-1 = 未分配，用栈）
    std::vector<int> arrayDims;  // 多维数组各维大小（仅数组变量使用）
};

} // namespace wlang
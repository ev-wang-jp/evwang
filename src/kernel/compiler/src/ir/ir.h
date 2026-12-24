#pragma once
#include "../frontend/ast.h"
#include <string>
#include <vector>
#include <memory>
#include <unordered_map>

namespace wlang {

// ============================================================
// wlang SSA IR —— 工业级编译器的核心中间表示
//
// 设计理念（参考 LLVM IR）：
//   1. 每条指令产生一个新的虚拟寄存器（%0, %1, ...），即 SSA 形式
//   2. 基本块（BasicBlock）是线性指令列表 + 结尾 terminator
//   3. Φ 节点合并控制流（phi node）
//   4. CFG（控制流图）由基本块之间的前驱/后继关系构成
//   5. 所有优化 pass 基于此 IR 操作，而非 AST
// ============================================================

// ---- 指令操作码 ----
enum class Op {
    // 二元算术
    Add, Sub, Mul, Div, Mod, Shl, Shr,
    // 比较
    Eq, Ne, Lt, Gt, Le, Ge,
    // 位运算
    BitAnd, BitOr, BitXor, BitNot,
    // 一元
    Neg,
    // 类型转换
    Cast,
    // 内存
    Alloca,     // 分配栈上空间
    Load,       // 从地址加载
    Store,      // 存值到地址
    GEP,        // Get Element Pointer（数组/结构索引）
    // 控制流
    Br,         // 无条件跳转
    BrCond,     // 条件跳转（br %cond, %then, %else）
    Ret,        // 返回
    // 函数调用
    Call,       // 普通调用
    // SSA 合并
    Phi,        // Φ 节点（phi [val, %block], ...）
    // 字面量
    ConstInt,
    ConstFloat,
    ConstStr,
};

// ---- 操作数（SSA 值引用）----
struct Value {
    enum Kind { VReg, Const, BlockRef } kind = VReg;
    int vreg = -1;              // VReg: 虚拟寄存器编号
    unsigned long long ival = 0; // ConstInt
    double fval = 0.0;          // ConstFloat
    std::string str;            // ConstStr
    Type type;                  // 值类型
};

// ---- 指令 ----
struct Instruction {
    Op op = Op::ConstInt;
    Type type;                  // 结果类型
    int vreg = -1;              // 产生的虚拟寄存器（-1 = 无结果）
    std::vector<Value> operands; // 操作数

    // 控制流专用
    int thenBlockIdx = -1;      // BrCond: then 目标块索引
    int elseBlockIdx = -1;      // BrCond: else 目标块索引
    int targetBlockIdx = -1;    // Br: 目标块索引
    int retVreg = -1;           // Ret: 返回值 vreg（-1 = void）

    // Call 专用
    std::string callee;
    bool isExtern = false;

    // Phi 专用
    struct PhiIncoming {
        int blockIdx;           // 来源基本块索引
        Value value;             // 从该块来的值
    };
    std::vector<PhiIncoming> phiIncoming;
};

// ---- 基本块 ----
struct BasicBlock {
    std::string name;
    std::vector<Instruction> insts;
    // CFG
    std::vector<int> predecessors;  // 前驱块索引
    std::vector<int> successors;   // 后继块索引
};

// ---- 函数 ----
struct Function {
    std::string name;
    bool isExtern = false;
    Type retType;
    std::vector<Type> paramTypes;
    std::vector<std::string> paramNames;
    std::vector<BasicBlock> blocks;
    int nextVreg = 0;

    // 调试信息
    int defLine = 0;
};

// ---- 模块 ----
struct IRModule {
    std::vector<Function> funcs;
    // 全局字符串常量
    std::vector<std::pair<std::string, std::string>> stringLiterals;
};

// ---- IR 构建器 ----
class IRBuilder {
public:
    explicit IRBuilder(IRModule& mod) : mod_(mod) {}

    // 在当前函数的当前基本块追加指令
    int makeVReg(Type t);
    int buildOp(Op op, Type t, std::vector<Value> ops);
    int buildConstInt(unsigned long long val, Type t);
    int buildConstFloat(double val, Type t);
    int buildConstStr(const std::string& s);
    int buildAlloca(Type t);
    int buildLoad(int addrVreg, Type t);
    void buildStore(int valVreg, int addrVreg);
    int buildGEP(int baseVreg, int indexVreg, Type elemType);
    int buildCall(const std::string& callee, Type retType, std::vector<Value> args, bool isExtern);

    // 控制流
    void buildBr(int targetBlockIdx);
    void buildBrCond(int condVreg, int thenIdx, int elseIdx);
    void buildRet(int vreg = -1);

    // Phi 节点
    int buildPhi(Type t, std::vector<std::pair<int, Value>> incoming);

    // 基本块管理
    int createBlock(const std::string& name);
    void setCurrentBlock(int idx) { curBlockIdx_ = idx; }
    BasicBlock* currentBlock();

    // 函数管理
    Function* startFunction(const std::string& name, Type retType,
                            std::vector<Type> paramTypes,
                            std::vector<std::string> paramNames);
    void endFunction();

    // 值引用
    Value vregValue(int vreg, Type t);
    Value constIntValue(unsigned long long val, Type t);

private:
    IRModule& mod_;
    Function* curFn_ = nullptr;
    int curBlockIdx_ = -1;
};

// ---- AST → SSA IR lowering ----
class Lowerer {
public:
    explicit Lowerer(IRModule& mod) : builder_(mod), mod_(mod) {}

    bool lower(Module& ast, std::string& err);

private:
    IRBuilder builder_;
    IRModule& mod_;
    std::string err_;

    // 局部变量 → 栈地址 vreg 的映射
    std::unordered_map<std::string, int> varAddr_;

    // 循环栈：用于 break/continue 跳转目标
    struct LoopContext {
        int condBlockIdx;    // 循环条件块（continue 目标）
        int exitBlockIdx;    // 循环出口块（break 目标）
    };
    std::vector<LoopContext> loopStack_;

    void lowerFunction(FnDecl& fn);
    void lowerStmt(Stmt* s);
    Value lowerExpr(Expr* e);

    // 控制流 lowering
    void lowerIf(Stmt* s);
    void lowerWhile(Stmt* s);
    void lowerFor(Stmt* s);

    int getVarAddr(const std::string& name);
    void storeVar(const std::string& name, Value val);
    Value loadVar(const std::string& name);
};

// ---- IR 打印（调试用）----
std::string dumpIR(const IRModule& mod);

} // namespace wlang
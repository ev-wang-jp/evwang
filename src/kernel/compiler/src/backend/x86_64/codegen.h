#pragma once
#include "../../frontend/ast.h"
#include "machine_code.h"
#include <sstream>
#include <unordered_map>
#include <vector>
#include <string>

namespace wlang {

struct FnInfo {
    Type ret;
    bool isExtern = false;
    bool isVariadic = false;
    int paramCount = 0;
};

class Codegen {
public:
    bool generateNative(Module& m, McEmitter& emitter, std::string& err);
    bool setWin64(bool v) { win64_ = v; return true; }
    bool getWin64() const { return win64_; }

    bool safeMode_ = false;
    bool threadMode_ = false;
    bool exceptMode_ = false;

    // -g 调试元数据：函数符号表 + 行号映射（wdb 消费）
    bool debugInfo_ = false;
    struct FnSym { std::string name; std::string label; int defLine; };
    struct LineRec { std::string fnLabel; int srcLine; uint32_t textOff; };
    const std::vector<FnSym>& fnSyms() const { return fnSyms_; }
    const std::vector<LineRec>& lineRecs() const { return lineRecs_; }

private:
    bool win64_ = true;
    std::string err_;
    int scratch_ = 0;
    int rdata_ = 0;

    std::vector<std::unordered_map<std::string, LocalInfo>> scopes_;
    std::unordered_map<std::string, FnInfo> funcs_;
    std::string curFn_;
    int frameSize_ = 0;
    int nextLocalOff_ = 0;
    bool curFnUnsigned_ = false;
    std::vector<std::pair<std::string,std::string>> loopLabels_;
    std::vector<FnSym> fnSyms_;
    std::vector<LineRec> lineRecs_;
    int lastLineRec_ = -1;

    std::vector<std::pair<std::string, std::string>> stringLits_;
    std::string intFmt_;

    struct GlobalInfo {
        std::string label;
        bool isArray = false;
        Type type;
    };
    std::unordered_map<std::string, GlobalInfo> globals_;

    struct FieldInfo {
        std::string name;
        int offset;
        Type type;
    };
    struct ObjInfo {
        std::vector<FieldInfo> fields;
        int totalSize;
    };
    std::unordered_map<std::string, ObjInfo> objs_;

    McEmitter* em = nullptr;
    int callDepth_ = 0;
    static const int CALL_BUF_SIZE = 256;
    static const int MAX_CALL_DEPTH = 16;

    static const int RAX = 0, RCX = 1, RDX = 2, RBX = 3, RSP = 4, RBP = 5, RSI = 6, RDI = 7;
    static const int R8 = 8, R9 = 9, R10 = 10, R11 = 11, R12 = 12, R13 = 13, R14 = 14, R15 = 15;

    // 持久寄存器分配池（跨调用保存的寄存器）
    std::vector<int> calleeSavedRegs_ = {R12, R13, R14, R15};
    std::vector<int> usedCalleeSaved_;  // 本函数已使用的持久寄存器
    int nextRegIdx_ = 0;  // 下一个可用的持久寄存器索引

    std::string freshLabel(const std::string& prefix);
    void openScope(); void closeScope();
    int allocLocal();
    LocalInfo* findVar(const std::string& name);
    int lookupLocal(const std::string& name);
    void collectFuncSignatures(Module& m);
    std::string labelOf(const std::string& fn);

    void genStmt(Stmt* s);
    void genExpr(Expr* e);
    void loadVar(const std::string& name);
    void storeToVar(const std::string& name);
    Type elemTypeOf(Expr* base);
    int elemSizeOf(const Type& t);
    void genPrint(Stmt* s);
    void genArrayDecl(std::vector<int>& sizes);
    void genFn(FnDecl& fn);
    void probeRetType(FnDecl& fn);
};

} // namespace wlang
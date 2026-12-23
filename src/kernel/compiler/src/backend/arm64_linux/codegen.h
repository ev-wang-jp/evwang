#pragma once
#include "../../frontend/ast.h"
#include "emitter.h"
#include <string>
#include <unordered_map>
#include <vector>

namespace wlang {

struct A64FnInfo {
    Type ret;
    int paramCount = 0;
    bool isExtern = false;
};

class A64Codegen {
public:
    bool generateNative(Module& m, A64Emitter& emitter, std::string& err);
private:
    A64Emitter* em = nullptr;
    std::string err_;
    std::unordered_map<std::string, A64FnInfo> funcs_;
    std::vector<std::unordered_map<std::string, LocalInfo>> scopes_;
    std::vector<std::pair<std::string,std::string>> loopLabels_;
    std::string curFn_;
    int nextLocalOff_ = 0;
    int frameSize_ = 0;

    struct FieldInfo { std::string name; int offset; Type type; };
    struct ObjInfo { std::vector<FieldInfo> fields; int totalSize; };
    std::unordered_map<std::string, ObjInfo> objs_;

    std::vector<std::pair<std::string, std::string>> strLits_;

    std::string labelOf(const std::string& fn);
    std::string freshLabel(const std::string& prefix);
    void openScope(); void closeScope();
    int allocLocal();
    LocalInfo* findVar(const std::string& name);
    void collectFuncSignatures(Module& m);
    void collectObjDecls(Module& m);

    void genStmt(Stmt* s);
    void genExpr(Expr* e);
    void loadVar(const std::string& name);
    void storeToVar(const std::string& name);
    void genArrayDecl(std::vector<int>& sizes);
    void genPrint(Stmt* s);
    int elemSizeOf(const Type& t);
    Type elemTypeOf(Expr* base);
    void genFn(FnDecl& fn);
};

} // namespace wlang
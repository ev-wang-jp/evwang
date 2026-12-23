#pragma once
#include "../../frontend/ast.h"
#include "emitter.h"
#include <sstream>
#include <unordered_map>
#include <vector>
#include <string>

namespace wlang {

struct A64FnInfo {
    Type ret;
    bool isExtern = false;
    bool isVariadic = false;
    int paramCount = 0;
};

class A64Codegen {
public:
    bool generateNative(Module& m, A64Emitter& em, std::string& err);

private:
    std::string err_;
    A64Emitter* em = nullptr;
    int scratch_ = 0;

    std::vector<std::unordered_map<std::string, LocalInfo>> scopes_;
    std::unordered_map<std::string, A64FnInfo> funcs_;
    std::string curFn_;
    int frameSize_ = 0;
    int nextLocalOff_ = 0;
    std::vector<std::pair<std::string, std::string>> loopLabels_;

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
    void genFn(FnDecl& fn);
};

} // namespace wlang
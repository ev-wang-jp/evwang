#pragma once
#include "ast.h"
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>

namespace wlang {

class TypeChecker {
public:
    bool check(Module& m, std::string& err);
private:
    std::string err_;
    bool hasError_ = false;
    std::vector<std::unordered_map<std::string, Type>> scopes_;
    std::unordered_map<std::string, FnSig> funcSig_;
    std::unordered_set<std::string> genericFnNames_;  // 泛型函数名（调用点放宽参数检查）
    std::unordered_set<std::string> genericTypeParams_; // 泛型类型形参名（抽象类型，兼容检查放宽）
    Type curFnRetType_;
    std::string curFnName_;

    void openScope();
    void closeScope();
    void declareVar(const std::string& name, Type t);
    Type* lookupVar(const std::string& name);

    Type checkExpr(Expr* e);
    void checkStmt(Stmt* s);
    void checkFn(FnDecl& fn);

    bool isIntKind(TypeKind k);
    bool isNumeric(const Type& t);
    bool isCompatible(const Type& expected, const Type& actual);
    const char* kindName(TypeKind k);
    void report(Expr* e, const std::string& msg);
    void report(Stmt* s, const std::string& msg);
};

} // namespace wlang
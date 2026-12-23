#pragma once
#include "ast.h"
#include <string>

namespace wlang {

// 从一个标识符文本解析 w 类型；失败返回 false
bool parseTypeName(const std::string& text, Type& out);

class Lexer {
public:
    explicit Lexer(const std::string& src);
    // 返回 token 流（含 End 结尾）
    std::vector<Token> tokenize();
    const std::string& source() const { return src_; }
    std::string error() const { return err_; }
    bool ok() const { return err_.empty(); }

private:
    const std::string& src_;
    std::string err_;
    size_t pos_ = 0;
    int line_ = 1, col_ = 1;

    char peek(int off = 0) const;
    char advance();
    bool eof() const { return pos_ >= src_.size(); }
    void skipWhitespaceAndComments();
    Token makeTok(Tok k, int line, int col);
    Token lexNumber();
    Token lexIdent();
    Token lexString();
};

} // namespace wlang
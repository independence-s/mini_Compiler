#ifndef MINIC_SYMBOL_TABLE_HPP
#define MINIC_SYMBOL_TABLE_HPP

#include "ast.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace minic {

//符号信息
struct Symbol{
    DataType type;
    SourceLocation declarationLocation;
};

class SymbolTable{
public:

    //进入一个新的作用域
    void enterScope();

    //退出当前作用域
    void exitScope();

    //声明变量
    bool declare(
        const std::string& name,
        DataType type,
        SourceLocation location
    );

    //查找变量
    std::optional<Symbol> lookup(const std::string& name) const;

    //当前作用域数量
    std::size_t scopeDepth() const noexcept;

private:
    //作用域栈
    std::vector<std::unordered_map<std::string,Symbol>> scopes_;
};

}
#endif
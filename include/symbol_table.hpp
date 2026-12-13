#ifndef MINIC_SYMBOL_TABLE_HPP
#define MINIC_SYMBOL_TABLE_HPP

#include "ast.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace minic {

// 符号信息。数组的 dataType 是元素类型，arraySize 是元素个数；
// 非数组对象的 arraySize 为 0。
struct Symbol {
    Type dataType;
    std::size_t arraySize = 0;
    SourceLocation declarationLocation;
};

class SymbolTable {
public:

    //进入一个新的作用域
    void enterScope();

    //退出当前作用域
    void exitScope();

    //声明变量（对象或数组）
    bool declare(
        const std::string& name,
        Type dataType,
        std::size_t arraySize,
        SourceLocation location
    );

    //查找变量
    std::optional<Symbol> lookup(const std::string& name) const;

    //当前作用域数量
    std::size_t scopeDepth() const noexcept;

private:
    //作用域栈
    std::vector<std::unordered_map<std::string, Symbol>> scopes_;
};

} // namespace minic

#endif

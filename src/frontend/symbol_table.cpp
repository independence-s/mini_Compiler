#include "symbol_table.hpp"

#include <stdexcept>

namespace minic {


// 进入新作用域
void SymbolTable::enterScope() {

    scopes_.emplace_back();
}

// 退出当前作用域
void SymbolTable::exitScope() {

    if (scopes_.empty()) {
        throw std::logic_error("Cannot exit: no active scope");
    }

    scopes_.pop_back();
}


// 声明变量
bool SymbolTable::declare(
    const std::string& name,
    Type dataType,
    std::size_t arraySize,
    SourceLocation location
) {

    if (scopes_.empty()) {
        throw std::logic_error("Cannot declare variable: no active scope");
    }

    auto& currentScope = scopes_.back();

    // 当前作用域是否已经存在该变量
    if (currentScope.find(name) != currentScope.end()) {
        return false;
    }

    // 插入符号
    currentScope.emplace(
        name,
        Symbol{dataType, arraySize, location}
    );

    return true;
}


// 查找变量
std::optional<Symbol> SymbolTable::lookup(const std::string& name) const {

    // 从当前作用域向外层查找
    for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {

        auto symbol = it->find(name);

        if (symbol != it->end()) {
            return symbol->second;
        }
    }

    return std::nullopt;
}


// 获取作用域深度
std::size_t SymbolTable::scopeDepth() const noexcept {

    return scopes_.size();
}

} // namespace minic


#ifndef MINIC_TOKEN_HPP
#define MINIC_TOKEN_HPP

#include <string>

namespace minic {

enum class TokenKind : int {

    End = 0,
    Invalid = -1,

    // 关键字
    KwChar  = 101,
    KwInt   = 102,
    KwFloat = 103,
    KwDo    = 109,
    KwWhile = 110,
    KwIf    = 111,
    KwElse  = 112,
    KwFor   = 113,
    KwReturn = 114,
    KwVoid = 115,
    KwConst = 116,
    KwExtern = 117,

    // 括号
    LParen = 201,
    RParen = 202,

    // 运算符
    Not         = 205,
    Star        = 206,
    Slash       = 207,
    Percent     = 208,
    Plus        = 209,
    Minus       = 210,
    Less        = 211,
    LessEqual   = 212,
    Greater     = 213,
    GreaterEqual= 214,
    EqualEqual  = 215,
    NotEqual    = 216,
    AndAnd      = 217,
    OrOr        = 218,
    Assign      = 219,
    Ampersand   = 220,

    // 界符
    LBrace    = 301,
    RBrace    = 302,
    Semicolon = 303,
    Comma     = 304,
    LBracket  = 305,
    RBracket  = 306,

    // 常量与标识符
    IntegerLiteral   = 400,
    CharacterLiteral = 500,
    StringLiteral    = 600,
    Identifier       = 700,
    RealLiteral      = 800
};


// Token 数据结构
struct Token {
    TokenKind kind;
    std::string lexeme;

    int line;
    int column;

    int code() const {
        return static_cast<int>(kind);
    }
};

}

#endif

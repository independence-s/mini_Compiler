#include "lexer.hpp"
#include <cctype>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

namespace minic {
   
namespace {

//关键字表
const std::unordered_map<std::string,TokenKind> keywords = {
    {"char",  TokenKind::KwChar},
    {"int",   TokenKind::KwInt},
    {"float", TokenKind::KwFloat},
    {"do",    TokenKind::KwDo},
    {"while", TokenKind::KwWhile},
    {"if",    TokenKind::KwIf},
    {"else",  TokenKind::KwElse},
    {"for",   TokenKind::KwFor},
    {"return", TokenKind::KwReturn},
    {"void",  TokenKind::KwVoid},
    {"const", TokenKind::KwConst},
    {"extern", TokenKind::KwExtern}
};

bool isLetter(char c){
    return std::isalpha(static_cast<unsigned char>(c)) != 0;
}

bool isDigit(char c){
    return std::isdigit(static_cast<unsigned char>(c)) != 0;
}

}

Lexer::Lexer(std::string_view source): source_(source) {}

//超前查看指定偏移处的字符
char Lexer::peek(std::size_t offset) const {
    if(pos_ + offset >= source_.size()) {
        return '\0';
    }

    return source_[pos_ + offset];
}

//读取并且消耗当前字符，并且推进扫描位置
char Lexer::advance() {
    if(pos_ >= source_.size()) {
        return '\0';
    }

    char c = source_[pos_++];

    if (c == '\r') {

        if (peek() == '\n') {
            ++pos_;
        }

        ++line_;
        column_ = 1;

        return '\n';
    }

    if (c == '\n') {
        ++line_;
        column_ = 1;
    } else {
        ++column_;
    }

    return c;

}

bool Lexer::match(char expected) {
    if(peek() != expected) {
        return false;
    }

    advance();

    return true;
}

Token Lexer::makeToken(TokenKind kind,std::size_t start,int line,int column) const {
    return {
        kind,
        std::string(source_.substr(start,pos_ - start)),
        line,
        column
    };
}

[[noreturn]] void Lexer::error(int line, int column, const std::string& message) const {
    
    std::ostringstream out;
    out << "语法错误：第"
        << line << "行，第"
        << column << "列："
        << message;

    throw std::runtime_error(out.str());
}

//跳过空白符和注释
void Lexer::skipTrivia() {

    while(true) {
        //空白
        if(std::isspace(static_cast<unsigned char>(peek()))) {
            advance();
            continue;
        }
    

        //单行注释
        if(peek() == '/' && peek(1) == '/') {
            advance();
            advance();

            while (peek() != '\0' && peek() != '\n' && peek() != '\r'){
                advance();
            }

            continue;
        }

        //多行注释
        if(peek() == '/' && peek(1) == '*') {
            int startLine = line_;
            int startColumn = column_;

            advance();
            advance();

            bool closed = false;
            while (peek() != '\0') {
                if(peek() == '*' && peek(1) == '/') {
                    advance(); //消费 '*'
                    advance(); //消费 '/'
                    closed = true;
                    break;
                }

                advance(); //没有遇到 "*/" 时，消费当前注释字符并前进一格
            }

            if(!closed){
                error(startLine,startColumn,"多行注释未闭合");
            }

            continue;
        }

        break;
    }
}

//识别一个Token
Token Lexer::scanToken() {
    std::size_t start = pos_;
    int startLine = line_;
    int startColumn = column_;

    char c = advance();

    //标识符和关键字
    if(isLetter(c) || c == '_'){

        //最长匹配
        while(isLetter(peek()) || isDigit(peek()) ||peek() == '_'){

            advance();
        }

        //找到完整的单词
        std::string text(source_.substr(start,pos_ - start));

        auto it = keywords.find(text);

        if(it != keywords.end()){
            return makeToken(
                it->second, //数值
                start,
                startLine,
                startColumn
            );
        }

        return makeToken(
            TokenKind::Identifier,
            start,
            startLine,
            startColumn
        );

    }

    //数字常量
    if(isDigit(c) || (c == '.' && isDigit(peek()))) {
        while(isDigit(peek())) {
            advance();
        }

        bool isReal  = (c == '.');

        if(peek() == '.' && isDigit(peek(1))) {
            isReal = true;

            advance();
            
            //判断整型还是浮点型
            while(isDigit(peek())) {
                advance();
            }
        }

        return makeToken(
            isReal ? TokenKind::RealLiteral : TokenKind::IntegerLiteral,
            start,
            startLine,
            startColumn
        );
    }

    //字符串和字符常量
    if (c == '"' || c == '\'') {

        char quote = c;

        while (peek() != '\0' &&
               peek() != quote &&
               peek() != '\n' &&
               peek() != '\r') {

            if (peek() == '\\') {

                advance();

                if (peek() == '\0') {
                    break;
                }
            }

            advance();
        }

        if (peek() != quote) {

            error(
                startLine,
                startColumn,
                "字符串或字符常量未闭合"
            );
        }

        advance();

        return makeToken(
            quote == '"'
                ? TokenKind::StringLiteral
                : TokenKind::CharacterLiteral,
            start,
            startLine,
            startColumn
        );
    }

    // 4. 运算符和界符

    TokenKind kind;

    switch (c) {

        case '(': kind = TokenKind::LParen; break;
        case ')': kind = TokenKind::RParen; break;

        case '{': kind = TokenKind::LBrace; break;
        case '}': kind = TokenKind::RBrace; break;
        case '[': kind = TokenKind::LBracket; break;
        case ']': kind = TokenKind::RBracket; break;

        case ';': kind = TokenKind::Semicolon; break;
        case ',': kind = TokenKind::Comma; break;

        case '+': kind = TokenKind::Plus; break;
        case '-': kind = TokenKind::Minus; break;
        case '*': kind = TokenKind::Star; break;
        case '/': kind = TokenKind::Slash; break;
        case '%': kind = TokenKind::Percent; break;

        case '!':
            kind = match('=')
                ? TokenKind::NotEqual
                : TokenKind::Not;
            break;

        case '=':
            kind = match('=')
                ? TokenKind::EqualEqual
                : TokenKind::Assign;
            break;

        case '<':
            kind = match('=')
                ? TokenKind::LessEqual
                : TokenKind::Less;
            break;

        case '>':
            kind = match('=')
                ? TokenKind::GreaterEqual
                : TokenKind::Greater;
            break;

        case '&':
            kind = match('&') ? TokenKind::AndAnd : TokenKind::Ampersand;
            break;

        case '|':

            if (!match('|')) {
                error(
                    startLine,
                    startColumn,
                    "不支持单独的 |"
                );
            }

            kind = TokenKind::OrOr;
            break;

        default:

            error(
                startLine,
                startColumn,
                std::string("无法识别字符 '") + c + "'"
            );
    }

    return makeToken(
        kind,
        start,
        startLine,
        startColumn
    );
}

std::vector<Token> Lexer::tokenize() {

    std::vector<Token> tokens;

    while (true) {

        skipTrivia();

        if (peek() == '\0') {
            break;
        }

        tokens.push_back(scanToken());
    }

    // 添加 EOF Token
    tokens.push_back({
        TokenKind::End,
        "",
        line_,
        column_
    });

    return tokens;
}

}
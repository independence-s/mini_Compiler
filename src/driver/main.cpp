#include "lexer.hpp"
#include "parser.hpp"
#include "ast.hpp"
#include "semantic.hpp"
#include "llvm_generator.hpp"
#include "rv64_driver.hpp"

#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

enum class Mode {
    Frontend,
    EmitLLVM,
    Assembly,
    Object,
    Link,
};

struct Options {
    Mode mode = Mode::Link;
    std::string programPath;
    std::string outputPath;
    std::vector<std::string> inputs;
    std::vector<std::string> includeDirs;
    std::vector<std::string> defines;
    int optimizationLevel = 2;
};

struct Job {
    std::string input;
    std::string output;
};

void printUsage(std::ostream& output) {
    output << "Usage: minic <source-file>\n"
              "       minic <source-file> -o <riscv64-executable>\n"
              "       minic -S <source-file> [-o <assembly>]\n"
              "       minic -c <source-file> [-o <object>]\n"
              "       minic <source-file>... <object-file>... -o <executable>\n"
              "       minic --emit-llvm <source-file> -o <output.ll>\n"
              "\n"
              "Options:\n"
              "  -o <file>     write the result to <file>\n"
              "  -S            compile to RV64 assembly\n"
              "  -c            compile to an RV64 object file\n"
              "  --emit-llvm   write LLVM IR\n"
              "  -O0..-O3      optimization level (default: -O2)\n"
              "  -I <dir>      add a preprocessor include directory\n"
              "  -D <macro>    define a preprocessor macro\n";
}

void printTokens(const std::vector<minic::Token>& tokens) {
    std::cout << "\n========== Token 表 ==========\n"
              << std::left
              << std::setw(10) << "Code"
              << std::setw(22) << "Lexeme"
              << std::setw(10) << "Line"
              << std::setw(10) << "Column" << '\n';
    for (const auto& token : tokens) {
        std::cout << std::left
                  << std::setw(10) << token.code()
                  << std::setw(22) << (token.kind == minic::TokenKind::End ? "<EOF>" : token.lexeme)
                  << std::setw(10) << token.line
                  << std::setw(10) << token.column << '\n';
    }
}

bool endsWith(std::string_view value, std::string_view suffix) {
    return value.size() >= suffix.size() &&
           value.substr(value.size() - suffix.size()) == suffix;
}

bool isObjectFile(const std::string& path) {
    return endsWith(path, ".o");
}

std::string defaultOutputName(const std::string& input, const char* extension) {
    const auto stem = std::filesystem::path(input).stem().string();
    return (stem.empty() ? std::string("a") : stem) + extension;
}

bool parseArguments(int argc, char* argv[], Options& options, std::string& error) {
    bool emitLLVM = false;
    bool compileAssembly = false;
    bool compileObject = false;
    bool sawOutput = false;

    options.programPath = argc > 0 && argv[0] != nullptr ? argv[0] : "minic";

    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];

        if (argument == "--") {
            for (++index; index < argc; ++index) {
                options.inputs.emplace_back(argv[index]);
            }
            break;
        }
        if (argument == "-S") {
            compileAssembly = true;
            continue;
        }
        if (argument == "-c") {
            compileObject = true;
            continue;
        }
        if (argument == "--emit-llvm") {
            emitLLVM = true;
            continue;
        }
        if (argument == "-o" || argument.rfind("-o", 0) == 0) {
            std::string value;
            if (argument == "-o") {
                if (++index >= argc) {
                    error = "option -o requires an argument";
                    return false;
                }
                value = argv[index];
            } else {
                value = argument.substr(2);
            }
            if (sawOutput) {
                error = "multiple -o options";
                return false;
            }
            if (value.empty()) {
                error = "option -o requires a non-empty file name";
                return false;
            }
            options.outputPath = value;
            sawOutput = true;
            continue;
        }
        if (argument == "-O") {
            options.optimizationLevel = 1;
            continue;
        }
        if (argument.size() == 3 && argument[0] == '-' && argument[1] == 'O' &&
            argument[2] >= '0' && argument[2] <= '3') {
            options.optimizationLevel = argument[2] - '0';
            continue;
        }
        if (argument == "-I" || argument.rfind("-I", 0) == 0) {
            if (argument == "-I") {
                if (++index >= argc) {
                    error = "option -I requires an argument";
                    return false;
                }
                options.includeDirs.emplace_back(argv[index]);
            } else {
                options.includeDirs.push_back(argument.substr(2));
            }
            continue;
        }
        if (argument == "-D" || argument.rfind("-D", 0) == 0) {
            if (argument == "-D") {
                if (++index >= argc) {
                    error = "option -D requires an argument";
                    return false;
                }
                options.defines.emplace_back(argv[index]);
            } else {
                options.defines.push_back(argument.substr(2));
            }
            continue;
        }
        if (argument.size() > 1 && argument[0] == '-') {
            error = "unknown option: " + argument;
            return false;
        }
        options.inputs.push_back(argument);
    }

    const int modeCount = static_cast<int>(emitLLVM) +
                          static_cast<int>(compileAssembly) +
                          static_cast<int>(compileObject);
    if (modeCount > 1) {
        error = "-S, -c and --emit-llvm are mutually exclusive";
        return false;
    }
    if (emitLLVM) {
        options.mode = Mode::EmitLLVM;
    } else if (compileAssembly) {
        options.mode = Mode::Assembly;
    } else if (compileObject) {
        options.mode = Mode::Object;
    } else {
        options.mode = Mode::Link;
    }

    if (options.inputs.empty()) {
        error = "no input files";
        return false;
    }
    if (options.mode == Mode::EmitLLVM) {
        if (options.outputPath.empty()) {
            error = "--emit-llvm requires -o";
            return false;
        }
        if (options.inputs.size() != 1) {
            error = "--emit-llvm accepts exactly one source file";
            return false;
        }
        if (isObjectFile(options.inputs.front())) {
            error = "--emit-llvm requires a MiniC source file";
            return false;
        }
    }
    if (options.mode == Mode::Assembly || options.mode == Mode::Object) {
        if (options.inputs.size() > 1 && sawOutput) {
            error = "cannot specify -o with -S or -c and multiple input files";
            return false;
        }
        for (const auto& input : options.inputs) {
            if (isObjectFile(input)) {
                error = "-S and -c require MiniC source files";
                return false;
            }
        }
    }

    // A bare single source keeps the original frontend diagnostics.
    if (options.mode == Mode::Link && options.outputPath.empty() &&
        options.inputs.size() == 1 && !isObjectFile(options.inputs.front())) {
        options.mode = Mode::Frontend;
    }
    return true;
}

std::string sourceWithPreprocessing(const std::string& path, const Options& options) {
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        throw std::runtime_error("无法打开文件：" + path);
    }
    std::ostringstream buffer;
    buffer << file.rdbuf();
    std::string source = buffer.str();

    // Sources without directives and without user -I/-D are passed to the
    // MiniC frontend byte for byte, preserving its line/column diagnostics.
    if (minic::sourceNeedsPreprocessing(source, options.includeDirs, options.defines)) {
        source = minic::preprocessSource(path, options.programPath,
                                         options.includeDirs, options.defines);
    }
    return source;
}

bool runFrontend(const std::string& source, bool verbose, bool needIR,
                 std::string& ir) {
    // 词法分析
    minic::Lexer lexer(source);
    auto tokens = lexer.tokenize();
    if (verbose) {
        printTokens(tokens);
    }

    // 语法分析
    minic::Parser parser(tokens);
    auto program = parser.parseProgram();
    if (verbose) {
        std::cout << "\n========== AST ==========\n";
        minic::astPrint(*program);
        std::cout << "========================\n\n编译前端分析成功！\n";
    }

    // 语义分析
    minic::SemanticAnalyzer analyzer;
    analyzer.analyze(*program);
    if (analyzer.hasErrors()) {
        std::cerr << "\n========== Semantic Errors ==========\n";
        for (const auto& error : analyzer.errors()) {
            std::cerr << error << '\n';
        }
        return false;
    }

    if (verbose) {
        std::cout << "\nSemantic analysis passed!\n";
    }
    if (needIR) {
        ir = minic::LLVMGenerator{}.generate(*program);
    }
    return true;
}

bool runSourceFile(const std::string& path, const Options& options, bool verbose,
                   bool needIR, std::string& ir) {
    return runFrontend(sourceWithPreprocessing(path, options), verbose, needIR, ir);
}

bool outputCollidesWithInput(const std::string& output,
                             const std::vector<std::string>& inputs) {
    for (const auto& input : inputs) {
        if (minic::pathsReferToSameFile(output, input)) {
            return true;
        }
    }
    return false;
}

std::string parentDirectory(const std::string& path) {
    const auto parent = std::filesystem::path(path).parent_path().string();
    return parent.empty() ? std::string(".") : parent;
}

} // namespace

int main(int argc, char* argv[]) {
    Options options;
    std::string argumentError;
    if (!parseArguments(argc, argv, options, argumentError)) {
        std::cerr << "minic: " << argumentError << "\n\n";
        printUsage(std::cerr);
        return 1;
    }

    if (options.mode == Mode::Frontend) {
        try {
            std::string unused;
            if (!runSourceFile(options.inputs.front(), options, true, false, unused)) {
                return 1;
            }
        } catch (const std::exception& e) {
            std::cerr << e.what() << '\n';
            return 1;
        }
        return 0;
    }

    std::vector<Job> jobs;
    if (options.mode == Mode::EmitLLVM) {
        jobs.push_back({options.inputs.front(), options.outputPath});
    } else if (options.mode == Mode::Assembly || options.mode == Mode::Object) {
        const char* extension = options.mode == Mode::Assembly ? ".s" : ".o";
        for (const auto& input : options.inputs) {
            const auto output = options.outputPath.empty()
                                    ? defaultOutputName(input, extension)
                                    : options.outputPath;
            jobs.push_back({input, output});
        }
    }

    if (!jobs.empty()) {
        for (const auto& job : jobs) {
            if (outputCollidesWithInput(job.output, options.inputs)) {
                std::cerr << "Output would overwrite an input file: " << job.output << '\n';
                return 1;
            }
        }
    }

    try {
        if (options.mode == Mode::EmitLLVM) {
            std::string ir;
            if (!runSourceFile(jobs.front().input, options, false, true, ir)) {
                return 1;
            }
            minic::writeTextFileAtomically(jobs.front().output, ir);
            return 0;
        }

        if (options.mode == Mode::Assembly || options.mode == Mode::Object) {
            for (const auto& job : jobs) {
                std::string ir;
                if (!runSourceFile(job.input, options, false, true, ir)) {
                    return 1;
                }
                if (options.mode == Mode::Assembly) {
                    minic::writeRV64Assembly(ir, job.output, options.optimizationLevel);
                } else {
                    minic::writeRV64Object(ir, job.output, options.optimizationLevel);
                }
            }
            return 0;
        }

        // Link mode.  A single source without -o was handled above as the
        // original frontend-only invocation.
        const std::string output =
            options.outputPath.empty() ? std::string("a.out") : options.outputPath;
        if (outputCollidesWithInput(output, options.inputs)) {
            std::cerr << "Output would overwrite an input file: " << output << '\n';
            return 1;
        }

        minic::TemporaryDirectory work(parentDirectory(output));
        std::vector<std::string> objects;
        std::size_t sourceIndex = 0;
        for (const auto& input : options.inputs) {
            if (isObjectFile(input)) {
                objects.push_back(input);
                continue;
            }
            std::string ir;
            if (!runSourceFile(input, options, false, true, ir)) {
                return 1;
            }
            const auto object = work.file("source" + std::to_string(sourceIndex++) + ".o");
            minic::writeRV64Object(ir, object, options.optimizationLevel);
            objects.push_back(object);
        }
        minic::linkRV64Executable(objects, output);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }

    return 0;
}

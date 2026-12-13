#include "rv64_driver.hpp"

#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/Optional.h>
#include <llvm/ADT/SmallString.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/ADT/Twine.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/Path.h>
#include <llvm/Support/Program.h>

#include <array>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace minic {
namespace {

std::string parentDirectory(const std::string& path) {
    const auto parent = llvm::sys::path::parent_path(path);
    return parent.empty() ? std::string(".") : parent.str();
}

std::string absolutePath(const std::string& path) {
    llvm::SmallString<256> absolute(path);
    if (!llvm::sys::path::is_absolute(absolute)) {
        if (const auto error = llvm::sys::fs::make_absolute(absolute)) {
            throw std::runtime_error("Cannot resolve path " + path + ": " + error.message());
        }
    }
    // Lexical cleanup only: never resolve symlinks, so the /host-rootfs view
    // used by the PRoot guest is preserved.
    llvm::sys::path::remove_dots(absolute, true);
    return absolute.str().str();
}

std::string createUniqueDirectoryIn(const std::string& parent) {
    const std::string directory = parent.empty() ? std::string(".") : parent;
    llvm::SmallString<256> model(directory);
    llvm::sys::path::append(model, ".minic");
    llvm::SmallString<256> result;
    if (const auto error = llvm::sys::fs::createUniqueDirectory(model, result)) {
        throw std::runtime_error("Cannot create a temporary directory in " + directory +
                                 ": " + error.message());
    }
    return result.str().str();
}

std::string createPendingFile(const std::string& destination) {
    llvm::SmallString<256> model(parentDirectory(destination));
    llvm::sys::path::append(model, ".minic-%%%%%%");
    llvm::SmallString<256> result;
    if (const auto error = llvm::sys::fs::createUniqueFile(
            model, result, llvm::sys::fs::all_read | llvm::sys::fs::owner_write)) {
        throw std::runtime_error("Cannot create a temporary file next to " + destination +
                                 ": " + error.message());
    }
    return result.str().str();
}

// Replace destination with source.  POSIX rename is atomic, and the
// destination is only touched after the producer has finished successfully.
void publish(const std::string& source, const std::string& destination) {
    if (const auto error = llvm::sys::fs::rename(source, destination)) {
        throw std::runtime_error("Cannot write " + destination + ": " + error.message());
    }
}

void writeFileContents(const std::string& path, const std::string& contents) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    output.close();
    if (!output) {
        throw std::runtime_error("Cannot write file: " + path);
    }
}

std::string readFileContents(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("Cannot read file: " + path);
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    if (!input && !input.eof()) {
        throw std::runtime_error("Cannot read file: " + path);
    }
    return buffer.str();
}

std::string trimTrailingNewlines(std::string text) {
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
        text.pop_back();
    }
    return text;
}

// Run a tool without a shell.  Returns its exit code, or -1 when the process
// could not be started; error is non-empty only for launch problems.
int executeTool(const std::string& tool,
                const std::vector<std::string>& options,
                llvm::ArrayRef<llvm::Optional<llvm::StringRef>> redirects,
                std::string& error) {
    const auto program = llvm::sys::findProgramByName(tool);
    if (!program) {
        error = "Required tool not found on PATH: " + tool;
        return -1;
    }

    std::vector<llvm::StringRef> arguments;
    arguments.reserve(options.size() + 1);
    arguments.push_back(*program);
    for (const auto& option : options) {
        arguments.push_back(option);
    }

    bool executionFailed = false;
    std::string message;
    const int exitCode = llvm::sys::ExecuteAndWait(
        *program, arguments, llvm::None, redirects, 0, 0, &message, &executionFailed);
    if (executionFailed || exitCode < 0) {
        error = message.empty() ? "Cannot execute " + tool : message;
        return -1;
    }
    return exitCode;
}

void runTool(const std::string& tool, const std::vector<std::string>& options) {
    std::string error;
    const int exitCode = executeTool(tool, options, {}, error);
    if (!error.empty()) {
        throw std::runtime_error(error);
    }
    if (exitCode != 0) {
        throw std::runtime_error(tool + " failed (exit " + std::to_string(exitCode) + ")");
    }
}

std::string optimizationPipeline(int level) {
    if (level < 0 || level > 3) {
        throw std::runtime_error("Invalid optimization level: " + std::to_string(level));
    }
    return "verify,default<O" + std::to_string(level) + ">,verify";
}

std::string optimizationFlag(int level) {
    if (level < 0 || level > 3) {
        throw std::runtime_error("Invalid optimization level: " + std::to_string(level));
    }
    return "-O" + std::to_string(level);
}

class TemporaryPath {
public:
    TemporaryPath(llvm::StringRef prefix, llvm::StringRef suffix) {
        llvm::SmallString<256> result;
        if (const auto error =
                llvm::sys::fs::createTemporaryFile(prefix, suffix, result)) {
            throw std::runtime_error("Cannot create a temporary file: " + error.message());
        }
        path_ = result.str().str();
    }

    ~TemporaryPath() {
        if (!path_.empty()) {
            llvm::sys::fs::remove(path_);
        }
    }

    TemporaryPath(const TemporaryPath&) = delete;
    TemporaryPath& operator=(const TemporaryPath&) = delete;

    const std::string& path() const { return path_; }

private:
    std::string path_;
};

bool lineStartsWithDirective(llvm::StringRef line) {
    // Leading horizontal whitespace is allowed before '#' in C.
    std::size_t index = 0;
    while (index < line.size() &&
           (line[index] == ' ' || line[index] == '\t' || line[index] == '\r')) {
        ++index;
    }
    return index < line.size() && line[index] == '#';
}

} // namespace

TemporaryDirectory::TemporaryDirectory(const std::string& parent)
    : path_(createUniqueDirectoryIn(parent)) {}

TemporaryDirectory::~TemporaryDirectory() {
    if (!path_.empty()) {
        llvm::sys::fs::remove_directories(path_);
    }
}

std::string TemporaryDirectory::file(const std::string& name) const {
    llvm::SmallString<256> path(path_);
    llvm::sys::path::append(path, name);
    return path.str().str();
}

std::string findCompatIncludeDirectory(const std::string& programPath) {
    llvm::SmallString<256> executable(programPath);
    if (llvm::sys::path::parent_path(executable).empty()) {
        // Invoked through PATH without a directory component.
        const auto found = llvm::sys::findProgramByName(programPath);
        if (!found) {
            throw std::runtime_error("Cannot find the minic executable '" + programPath +
                                     "' to locate its compatibility headers");
        }
        executable.assign(found->begin(), found->end());
    }
    if (!llvm::sys::path::is_absolute(executable)) {
        if (const auto error = llvm::sys::fs::make_absolute(executable)) {
            throw std::runtime_error("Cannot resolve the minic executable path: " +
                                     error.message());
        }
    }
    llvm::sys::path::remove_filename(executable);
    llvm::sys::path::remove_dots(executable, true);
    llvm::sys::path::append(executable, "compat");
    return executable.str().str();
}

bool sourceNeedsPreprocessing(const std::string& source,
                              const std::vector<std::string>& includeDirs,
                              const std::vector<std::string>& defines) {
    if (!includeDirs.empty() || !defines.empty()) {
        return true;
    }

    llvm::StringRef remaining(source);
    while (!remaining.empty()) {
        const auto split = remaining.split('\n');
        if (lineStartsWithDirective(split.first)) {
            return true;
        }
        remaining = split.second;
    }
    return false;
}

std::string preprocessSource(const std::string& sourcePath,
                             const std::string& programPath,
                             const std::vector<std::string>& includeDirs,
                             const std::vector<std::string>& defines) {
    const std::string compat = findCompatIncludeDirectory(programPath);
    llvm::SmallString<256> standardIo(compat);
    llvm::sys::path::append(standardIo, "stdio.h");
    if (!llvm::sys::fs::exists(standardIo)) {
        throw std::runtime_error("Bundled compatibility headers not found: " +
                                 standardIo.str().str());
    }

    TemporaryPath output("minic-preprocess", ".i");
    TemporaryPath diagnostics("minic-preprocess", ".log");

    std::vector<std::string> options{
        "-E",
        "-P",
        "-nostdinc",
        "--target=riscv64-linux-gnu",
        "-isystem",
        compat,
    };
    for (const auto& directory : includeDirs) {
        options.push_back("-I" + directory);
    }
    for (const auto& define : defines) {
        options.push_back("-D" + define);
    }
    options.push_back("-x");
    options.push_back("c");
    options.push_back("-o");
    options.push_back(output.path());
    options.push_back(absolutePath(sourcePath));

    const std::array<llvm::Optional<llvm::StringRef>, 3> redirects = {
        llvm::None,
        llvm::None,
        llvm::StringRef(diagnostics.path()),
    };

    std::string error;
    const int exitCode = executeTool("clang-14", options, redirects, error);
    if (!error.empty()) {
        throw std::runtime_error(error);
    }
    if (exitCode != 0) {
        std::string text = trimTrailingNewlines(readFileContents(diagnostics.path()));
        if (text.empty()) {
            text = "Preprocessing failed for " + sourcePath + " (clang-14 exit " +
                   std::to_string(exitCode) + ")";
        }
        throw std::runtime_error(text);
    }
    return readFileContents(output.path());
}

void writeTextFileAtomically(const std::string& path, const std::string& contents) {
    const std::string temporary = createPendingFile(path);
    try {
        writeFileContents(temporary, contents);
        publish(temporary, path);
    } catch (...) {
        llvm::sys::fs::remove(temporary);
        throw;
    }
}

namespace {

std::string buildAssembly(const TemporaryDirectory& work, const std::string& ir,
                          int optimizationLevel) {
    const auto input = work.file("program.ll");
    const auto bitcode = work.file("program.bc");
    const auto assembly = work.file("program.s");
    writeFileContents(input, ir);
    runTool("opt-14", {"-passes=" + optimizationPipeline(optimizationLevel), input,
                       "-o", bitcode});
    runTool("llc-14", {"-mtriple=riscv64-linux-gnu", "-mattr=+m,+a,+f,+d,+c",
                       "-target-abi=lp64d", optimizationFlag(optimizationLevel),
                       bitcode, "-o", assembly});
    return assembly;
}

} // namespace

void writeRV64Assembly(const std::string& ir, const std::string& outputPath,
                       int optimizationLevel) {
    const TemporaryDirectory work(parentDirectory(outputPath));
    publish(buildAssembly(work, ir, optimizationLevel), outputPath);
}

void writeRV64Object(const std::string& ir, const std::string& outputPath,
                     int optimizationLevel) {
    const TemporaryDirectory work(parentDirectory(outputPath));
    const auto assembly = buildAssembly(work, ir, optimizationLevel);
    const auto object = work.file("program.o");
    runTool("riscv64-linux-gnu-as", {"-march=rv64gc", "-mabi=lp64d", assembly,
                                     "-o", object});
    publish(object, outputPath);
}

void linkRV64Executable(const std::vector<std::string>& objects,
                        const std::string& outputPath) {
    if (objects.empty()) {
        throw std::runtime_error("No object files to link");
    }

    const TemporaryDirectory work(parentDirectory(outputPath));
    const auto executable = work.file("program.elf");

    std::vector<std::string> options{"-static", "-march=rv64gc", "-mabi=lp64d"};
    for (const auto& object : objects) {
        options.push_back(absolutePath(object));
    }
    options.push_back("-o");
    options.push_back(executable);
    runTool("riscv64-linux-gnu-gcc", options);
    publish(executable, outputPath);
}

bool pathsReferToSameFile(const std::string& left, const std::string& right) {
    if (llvm::sys::fs::exists(left) && llvm::sys::fs::exists(right)) {
        bool equivalent = false;
        if (!llvm::sys::fs::equivalent(left, right, equivalent) && equivalent) {
            return true;
        }
    }

    // The output usually does not exist yet, so compare lexical absolute paths
    // as well.  Do not canonicalize: the PRoot guest sees /host-rootfs paths.
    try {
        const auto leftAbsolute = absolutePath(left);
        const auto rightAbsolute = absolutePath(right);
        return leftAbsolute == rightAbsolute;
    } catch (const std::exception&) {
        return false;
    }
}

} // namespace minic

#ifndef MINIC_RV64_DRIVER_HPP
#define MINIC_RV64_DRIVER_HPP

#include <string>
#include <vector>

namespace minic {

// A temporary directory that is removed when it goes out of scope.
class TemporaryDirectory {
public:
    // The directory is created inside parent, which must already exist.
    explicit TemporaryDirectory(const std::string& parent);
    ~TemporaryDirectory();

    TemporaryDirectory(const TemporaryDirectory&) = delete;
    TemporaryDirectory& operator=(const TemporaryDirectory&) = delete;

    std::string file(const std::string& name) const;

private:
    std::string path_;
};

// Locate the compatibility headers copied next to the minic binary.  The path
// comes from argv[0] (or PATH when argv[0] has no directory) and is never
// canonicalized, so the /host-rootfs view used by the PRoot guest survives.
std::string findCompatIncludeDirectory(const std::string& programPath);

// True when a source must go through the Clang preprocessor: it contains a
// directive at the beginning of a line, or the user passed -I/-D.
bool sourceNeedsPreprocessing(const std::string& source,
                              const std::vector<std::string>& includeDirs,
                              const std::vector<std::string>& defines);

// Run: clang-14 -E -P -nostdinc --target=riscv64-linux-gnu -isystem <compat>
// followed by the user's -I/-D options.  Returns the preprocessed text and
// throws with Clang's diagnostics when preprocessing fails.
std::string preprocessSource(const std::string& sourcePath,
                             const std::string& programPath,
                             const std::vector<std::string>& includeDirs,
                             const std::vector<std::string>& defines);

// Publish text only after it has been written completely.
void writeTextFileAtomically(const std::string& path, const std::string& contents);

// Compile LLVM IR to RV64 assembly or an RV64 relocatable object. The
// requested output is replaced only after every tool has succeeded.
void writeRV64Assembly(const std::string& ir, const std::string& outputPath,
                       int optimizationLevel = 2);
void writeRV64Object(const std::string& ir, const std::string& outputPath,
                     int optimizationLevel = 2);

// Link RV64 relocatable objects into a static Linux executable.
void linkRV64Executable(const std::vector<std::string>& objects,
                        const std::string& outputPath);

// Compare two paths without resolving symlinks unnecessarily.  Used to reject
// an output that would overwrite one of the inputs.
bool pathsReferToSameFile(const std::string& left, const std::string& right);

} // namespace minic

#endif

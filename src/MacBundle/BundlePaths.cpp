#include "MacBundle/BundlePaths.hpp"

#include <mach-o/dyld.h>

#include <cstdint>
#include <string>
#include <system_error>

namespace fs = std::filesystem;

namespace MacBundle {

fs::path ExecutableDir() {
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::string buffer(size, '\0');
    if (_NSGetExecutablePath(buffer.data(), &size) != 0) {
        return {};
    }
    // The path can hold symlinks and ".."
    const fs::path exe = buffer.c_str();
    std::error_code error;
    const fs::path resolved = fs::weakly_canonical(exe, error);
    return (error ? exe : resolved).parent_path();
}

fs::path ResourcesDir() {
    const fs::path dir = ExecutableDir();
    return dir.empty() ? fs::path() : dir.parent_path() / "Resources";
}

} // namespace MacBundle

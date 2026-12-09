#pragma once

#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#if !defined(_WIN32)
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace pyrun {

namespace fs = std::filesystem;

// The project folder (the one that holds src/ml/pipeline.py). Looked for
// upward from the working directory and, on Linux, from the program's own
// folder, so the app works no matter where it is launched from
inline fs::path Root() {

    static const fs::path root = [] {
        std::error_code ec;
        std::vector<fs::path> starts;
        starts.push_back(fs::current_path(ec));

#if defined(__linux__)
        ec.clear();
        fs::path exe = fs::read_symlink("/proc/self/exe", ec);

        if (!ec) {

            starts.push_back(exe.parent_path());
        }
#endif

        for (fs::path p : starts) {

            while (!p.empty()) {

                ec.clear();

                if (fs::exists(p / "src" / "ml" / "pipeline.py", ec)) {

                    return p;
                }

                if (p == p.parent_path()) {

                    break;
                }

                p = p.parent_path();
            }
        }

        ec.clear();
        return fs::current_path(ec);
    }();

    return root;
}

inline fs::path Resolve(const fs::path& p) {

    return p.is_relative() ? Root() / p : p;
}

inline std::string Interpreter() {

    std::error_code ec;

#if defined(_WIN32)
    const fs::path rel = fs::path("Scripts") / "python.exe";
#else
    const fs::path rel = fs::path("bin") / "python";
#endif

    for (const char* venv : {".venv", "venv"}) {

        fs::path candidate = Root() / venv / rel;

        if (fs::exists(candidate, ec)) {

            return candidate.make_preferred().string();
        }
    }

#if defined(_WIN32)
    return "python";
#else
    return "python3";
#endif
}

// Wraps a path or word so the shell reads it as one argument
inline std::string Quote(const std::string& s) {

#if defined(_WIN32)

    return "\"" + s + "\"";

#else

    std::string out = "'";

    for (char c : s) {

        if (c == '\'') {

            out += "'\\''";

        } else {

            out += c;
        }
    }

    return out + "'";

#endif
}

inline std::string Quoted(const fs::path& path) {

    fs::path p = path;
    return Quote(p.make_preferred().string());
}

// Runs a Python script and returns its exit code (-1 if it could not start or
// was killed). A relative script path is looked for in the project folder.
// Each argument must already be quoted if it needs to be
inline int Run(const fs::path& script, const std::vector<std::string>& args,
               const fs::path& stdoutFile = {},
               const fs::path& stderrFile = {}) {

    std::string command = Quote(Interpreter());
    command += " " + Quoted(Resolve(script));

    for (const std::string& a : args) {

        command += " " + a;
    }

    if (!stdoutFile.empty()) {

        command += " > " + Quoted(stdoutFile);
    }

    if (!stderrFile.empty()) {

        command += " 2> " + Quoted(stderrFile);
    }

#if defined(_WIN32)
    command = "\"" + command + "\"";
#endif

    int status = std::system(command.c_str());

#if defined(_WIN32)

    return status;

#else

    if (status == -1 || !WIFEXITED(status)) {

        return -1;
    }

    return WEXITSTATUS(status);

#endif
}

} // namespace pyrun

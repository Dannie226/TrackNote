#pragma once

#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace pyrun {

    namespace fs = std::filesystem;

    inline std::string Interpreter() {

        std::error_code ec;

        #if defined(_WIN32)
            fs::path venv = fs::path(".venv") / "Scripts" / "python.exe";
        #else
            fs::path venv = fs::path(".venv") / "bin" / "python";
        #endif

        if (fs::exists(venv, ec)) {

            return venv.make_preferred().string();

        }

        #if defined(_WIN32)
            return "python";
        #else
            return "python3";
        #endif

    }

    inline std::string Quoted(const fs::path& path) {

        fs::path p = path;
        return "\"" + p.make_preferred().string() + "\"";

    }

    inline int Run(const fs::path& script, const std::vector<std::string>& args, const fs::path& stdoutFile = {}, const fs::path& stderrFile = {}) {

        std::string command = Interpreter().find(' ') == std::string ::npos ? Interpreter() : "\"" + Interpreter() + "\"";
        command += " " + Quoted(script);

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

        return std::system(command.c_str());

    }

}
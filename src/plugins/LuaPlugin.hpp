#pragma once

#include "plugins/PluginHost.hpp"
#include "plugins/PluginManifest.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

struct lua_State;
struct lua_Debug;

/*
 * A Lua value copied out of one plugin so another can be given it.
 * Each plugin has its own Lua state, and states can't share values
 */
struct PluginValue {
    enum class Type : uint8_t {
        Nil,
        Boolean,
        Integer,
        Number,
        String,
        Table,
        Function
    };

    Type type = Type::Nil;
    bool boolean = false;
    long long integer = 0;
    double number = 0;
    std::string string;
    std::vector<std::pair<PluginValue, PluginValue>> table;
    int function = 0; // registry ref in the plugin the value came from
};

struct PluginLimits {
    size_t memoryBytes = 32 * 1024 * 1024;
    int loadMilliseconds = 1000; // running the main file
    int callMilliseconds = 250;  // running one command
};

/*
 * One loaded plugin, with its own sandboxed Lua state. The sandbox has
 * no files, programs, C modules or bytecode, and the plugin is stopped
 * when it runs too long or uses too much memory. PluginApi.md lists
 * what plugins can call
 */
class LuaPlugin {
public:
    /*
     * folder is the plugin's own folder, which require and main are
     * kept inside
     */
    LuaPlugin(const PluginManifest& manifest, const std::string& folder,
              PluginHost& host, const PluginLimits& limits);
    ~LuaPlugin();

    LuaPlugin(const LuaPlugin&) = delete;
    LuaPlugin& operator=(const LuaPlugin&) = delete;

    /*
     * Sets up the sandbox and runs the main file. dependencies are the
     * loaded plugins it lists, by id, for tracknote.plugin. False when it
     * fails, with the reason in Problem(), and the plugin is turned off
     */
    bool Load(const std::map<std::string, LuaPlugin*>& dependencies);

    /*
     * Runs a command the plugin registered while loading. An error is
     * logged to the host as an error. Running too long or out of memory
     * also turns the plugin off, since it may be left half done
     */
    bool RunCommand(const std::string& name);

    const PluginManifest& Manifest() const { return manifest; }
    const std::vector<std::string>& Commands() const { return commands; }
    // Failed to load, ran too long or ran out of memory
    bool IsDisabled() const { return disabled; }
    const std::string& Problem() const { return problem; }

private:
    friend struct PluginApi; // the tracknote functions, in PluginApi.cpp

    using Clock = std::chrono::steady_clock;

    static LuaPlugin& From(lua_State* L);
    static void* Allocate(void* self, void* block, size_t oldSize,
                          size_t newSize);
    static void Hook(lua_State* L, lua_Debug* debug);

    /*
     * Runs body(L) inside lua_pcall, with data as its only argument and
     * a time limit of until. False with the message in error when it
     * fails. Running too long or out of memory turns the plugin off
     */
    bool RunProtected(int (*body)(lua_State*), void* data,
                      Clock::time_point until, int milliseconds,
                      std::string& error);
    void Disable(const std::string& reason);

    /*
     * Pushes the chunk in the file at relative, a path inside the
     * plugin's folder. Raises a Lua error if it can't
     */
    void PushFile(lua_State* L, const std::string& relative);

    /*
     * Calls an exported function on behalf of another plugin, whose
     * time limit it shares. Values are copied in and out
     */
    bool CallExport(int function, const std::vector<PluginValue>& args,
                    std::vector<PluginValue>& results, std::string& error,
                    Clock::time_point until, int milliseconds);

    /*
     * Copies the value at index without raising Lua errors, unless
     * functions is set, where registering them may. budget is the bytes
     * the copy may still use, so a small Lua value can't become a huge
     * copy (one long string in a table many times). False with the reason
     * in error for values that can't be copied
     */
    static bool ReadValue(lua_State* L, int index, PluginValue& out,
                          bool functions, int depth, size_t& budget,
                          std::string& error);
    /*
     * Pushes a copy of value. Functions call back into owner
     */
    static void PushValue(lua_State* L, const PluginValue& value,
                          LuaPlugin* owner);

    static int SetUp(lua_State* L);
    static int RunMain(lua_State* L);
    static int RunCommandBody(lua_State* L);
    static int RunExportBody(lua_State* L);
    static int Require(lua_State* L);
    static int SafeLoad(lua_State* L);
    static int CallProxy(lua_State* L);

    PluginManifest manifest;
    std::string folder;
    PluginHost& host;
    PluginLimits limits;

    lua_State* L = nullptr;
    size_t memoryUsed = 0;
    bool outOfMemory = false; // an allocation was refused this run

    Clock::time_point deadline;
    int deadlineMilliseconds = 0; // for the message when it's passed
    bool timedOut = false;
    bool loading = false;
    bool disabled = false;
    std::string problem;

    std::vector<std::string> commands;
    std::map<std::string, LuaPlugin*> dependencies;
    PluginValue exports; // what the main file returned
};

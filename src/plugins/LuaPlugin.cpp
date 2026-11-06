#include "plugins/LuaPlugin.hpp"
#include "plugins/PluginApi.hpp"

#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;

namespace {

// How often, in Lua instructions, the time limit is checked
constexpr int kHookInstructions = 1000;
constexpr uintmax_t kMaxFileBytes = 1024 * 1024;
constexpr int kMaxValueDepth = 32;
// Bytes one copy between plugins may use, and what each table entry costs
constexpr size_t kMaxCopyBytes = 16 * 1024 * 1024;
constexpr size_t kEntryCost = 64;

const char* const kModulesKey = "tracknote.modules";

// Its address marks a module that is still loading, to catch require loops
int loadingMarker;

/*
 * True when path is root or inside it. Both should be canonical
 */
bool IsInside(const fs::path& path, const fs::path& root) {
    auto part = path.begin();
    for (const fs::path& rootPart : root) {
        if (part == path.end() || *part != rootPart) {
            return false;
        }
        ++part;
    }
    return true;
}

/*
 * Turns a module name like "lib.util" into the file "lib/util.lua".
 * False for names that aren't letters, digits, _ and - with . between
 */
bool ModulePath(const std::string& name, std::string& path) {
    if (name.empty() || name.size() > 200) {
        return false;
    }
    path.clear();
    size_t start = 0;
    while (true) {
        size_t end = name.find('.', start);
        std::string part = name.substr(start, end == std::string::npos
                                                  ? std::string::npos
                                                  : end - start);
        if (part.empty()) {
            return false;
        }
        for (char c : part) {
            if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' &&
                c != '-') {
                return false;
            }
        }
        path += part;
        if (end == std::string::npos) {
            break;
        }
        path += '/';
        start = end + 1;
    }
    path += ".lua";
    return true;
}

/*
 * Makes sure the error is a string, so the host always gets a message
 */
int MessageHandler(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_tolstring(L, 1, nullptr);
    }
    return 1;
}

struct ExportCall {
    int function;
    const std::vector<PluginValue>* args;
    std::vector<PluginValue>* results;
};

} // namespace

LuaPlugin::LuaPlugin(const PluginManifest& manifest, const std::string& folder,
                     PluginHost& host, const PluginLimits& limits)
    : manifest(manifest), host(host), limits(limits) {
    std::error_code error;
    fs::path real = fs::canonical(fs::u8path(folder), error);
    this->folder = error ? folder : real.u8string();

    L = lua_newstate(Allocate, this);
    if (!L) {
        Disable("Not enough memory to start");
        return;
    }
    *static_cast<LuaPlugin**>(lua_getextraspace(L)) = this;
    lua_sethook(L, Hook, LUA_MASKCOUNT, kHookInstructions);
}

LuaPlugin::~LuaPlugin() {
    if (!L) {
        return;
    }
    // Closing runs __gc metamethods, which get a time limit too
    deadline =
        Clock::now() + std::chrono::milliseconds(limits.callMilliseconds);
    deadlineMilliseconds = limits.callMilliseconds;
    lua_close(L);
}

LuaPlugin& LuaPlugin::From(lua_State* L) {
    return **static_cast<LuaPlugin**>(lua_getextraspace(L));
}

void* LuaPlugin::Allocate(void* self, void* block, size_t oldSize,
                          size_t newSize) {
    LuaPlugin& plugin = *static_cast<LuaPlugin*>(self);
    // With no block, oldSize says what kind of object it's for, not a size
    size_t old = block ? oldSize : 0;
    if (newSize == 0) {
        std::free(block);
        plugin.memoryUsed -= old;
        return nullptr;
    }
    // Only growing can fail. Lua counts on shrinking always working
    if (newSize > old &&
        plugin.memoryUsed - old + newSize > plugin.limits.memoryBytes) {
        plugin.outOfMemory = true;
        return nullptr;
    }
    void* moved = std::realloc(block, newSize);
    if (moved) {
        plugin.memoryUsed = plugin.memoryUsed - old + newSize;
    }
    return moved;
}

void LuaPlugin::Hook(lua_State* L, lua_Debug*) {
    LuaPlugin& self = From(L);
    if (Clock::now() < self.deadline) {
        return;
    }
    // From now on check every instruction, not every 1000. Otherwise the
    // check almost always lands inside a pcall-wrapped loop, which catches
    // the error, and the loop around the pcall keeps going. Checking every
    // instruction stops it right after the pcall returns
    self.timedOut = true;
    lua_sethook(L, Hook, LUA_MASKCOUNT, 1);
    luaL_error(L, "ran longer than %d ms, so it was stopped",
               self.deadlineMilliseconds);
}

void LuaPlugin::Disable(const std::string& reason) {
    disabled = true;
    problem = reason;
}

bool LuaPlugin::RunProtected(int (*body)(lua_State*), void* data,
                             Clock::time_point until, int milliseconds,
                             std::string& error) {
    if (disabled) {
        error = problem;
        return false;
    }
    deadline = until;
    deadlineMilliseconds = milliseconds;
    timedOut = false;
    outOfMemory = false;
    lua_sethook(L, Hook, LUA_MASKCOUNT, kHookInstructions);

    // A new state always has room for these, so they can't fail
    int base = lua_gettop(L);
    lua_pushcfunction(L, MessageHandler);
    lua_pushcfunction(L, body);
    lua_pushlightuserdata(L, data);
    int status = lua_pcall(L, 1, 0, base + 1);

    if (status != LUA_OK) {
        const char* message = lua_tostring(L, -1);
        error = message ? message : "Unknown error";
        if (timedOut) {
            Disable(error);
        } else if (status == LUA_ERRMEM || outOfMemory) {
            size_t megabytes = limits.memoryBytes / (1024 * 1024);
            Disable("Used more than " + std::to_string(megabytes) +
                    " MB of memory, so it was stopped");
            error = problem;
        }
    }
    lua_settop(L, base);
    return status == LUA_OK;
}

bool LuaPlugin::Load(const std::map<std::string, LuaPlugin*>& dependencies) {
    this->dependencies = dependencies;
    auto until =
        Clock::now() + std::chrono::milliseconds(limits.loadMilliseconds);
    std::string error;
    loading = true;
    bool ok = RunProtected(SetUp, this, until, limits.loadMilliseconds,
                           error) &&
              RunProtected(RunMain, this, until, limits.loadMilliseconds,
                           error);
    loading = false;
    if (!ok && !disabled) {
        Disable(error);
    }
    return ok;
}

bool LuaPlugin::RunCommand(const std::string& name) {
    if (std::find(commands.begin(), commands.end(), name) == commands.end()) {
        host.Log(manifest.id, PluginLogLevel::Error,
                 "No command named \"" + name + "\"");
        return false;
    }
    auto until =
        Clock::now() + std::chrono::milliseconds(limits.callMilliseconds);
    std::string error;
    if (RunProtected(RunCommandBody, const_cast<std::string*>(&name), until,
                     limits.callMilliseconds, error)) {
        return true;
    }
    host.Log(manifest.id, PluginLogLevel::Error,
             "\"" + name + "\" failed: " + error);
    return false;
}

int LuaPlugin::SetUp(lua_State* L) {
    // No io, os, package or debug: those reach files, programs and C code
    static const luaL_Reg libraries[] = {
        {LUA_GNAME, luaopen_base},       {LUA_COLIBNAME, luaopen_coroutine},
        {LUA_TABLIBNAME, luaopen_table}, {LUA_STRLIBNAME, luaopen_string},
        {LUA_MATHLIBNAME, luaopen_math}, {LUA_UTF8LIBNAME, luaopen_utf8},
    };
    for (const luaL_Reg& library : libraries) {
        luaL_requiref(L, library.name, library.func, 1);
        lua_pop(L, 1);
    }

    // Only the clock and date parts of os
    luaL_requiref(L, LUA_OSLIBNAME, luaopen_os, 0);
    lua_createtable(L, 0, 4);
    for (const char* name : {"clock", "date", "difftime", "time"}) {
        lua_getfield(L, -2, name);
        lua_setfield(L, -2, name);
    }
    lua_setglobal(L, LUA_OSLIBNAME);
    lua_pop(L, 1);

    // dofile and loadfile read files. collectgarbage can stop the
    // collector. string.dump makes bytecode, which can't be loaded anyway
    for (const char* name : {"dofile", "loadfile", "collectgarbage"}) {
        lua_pushnil(L);
        lua_setglobal(L, name);
    }
    lua_getglobal(L, LUA_STRLIBNAME);
    lua_pushnil(L);
    lua_setfield(L, -2, "dump");
    lua_pop(L, 1);

    lua_register(L, "load", SafeLoad);
    lua_register(L, "require", Require);
    lua_newtable(L);
    lua_setfield(L, LUA_REGISTRYINDEX, kModulesKey);
    lua_newtable(L);
    lua_setfield(L, LUA_REGISTRYINDEX, kPluginCommandsKey);

    PluginApi::Install(L);
    return 0;
}

int LuaPlugin::RunMain(lua_State* L) {
    LuaPlugin& self = From(L);
    self.PushFile(L, self.manifest.main);
    lua_call(L, 0, 1);
    if (lua_isnil(L, -1)) {
        return 0;
    }
    if (!lua_istable(L, -1)) {
        return luaL_error(L, "%s must return a table or nothing, not a %s",
                          self.manifest.main.c_str(), luaL_typename(L, -1));
    }
    size_t budget = kMaxCopyBytes;
    std::string error;
    if (!ReadValue(L, -1, self.exports, true, 0, budget, error)) {
        return luaL_error(L, "can't share what %s returns: %s",
                          self.manifest.main.c_str(), error.c_str());
    }
    return 0;
}

int LuaPlugin::RunCommandBody(lua_State* L) {
    auto* name = static_cast<const std::string*>(lua_touserdata(L, 1));
    lua_getfield(L, LUA_REGISTRYINDEX, kPluginCommandsKey);
    lua_getfield(L, -1, name->c_str());
    lua_call(L, 0, 0);
    return 0;
}

void LuaPlugin::PushFile(lua_State* L, const std::string& relative) {
    const fs::path root = fs::u8path(folder);
    std::error_code error;
    // canonical follows links, so a link can't lead outside the folder
    fs::path real = fs::canonical(root / fs::u8path(relative), error);
    if (error) {
        luaL_error(L, "can't find %s in the plugin's folder",
                   relative.c_str());
    }
    if (!IsInside(real, root)) {
        luaL_error(L, "%s is outside the plugin's folder", relative.c_str());
    }
    if (!fs::is_regular_file(real, error)) {
        luaL_error(L, "%s isn't a file", relative.c_str());
    }
    uintmax_t size = fs::file_size(real, error);
    if (error || size > kMaxFileBytes) {
        luaL_error(L, "%s is over 1 MB", relative.c_str());
    }

    std::ifstream in(real, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
    if (!in && !in.eof()) {
        luaL_error(L, "can't read %s", relative.c_str());
    }
    // "@" makes errors say "stars.lua:3:". "t" refuses bytecode, which
    // can crash Lua when it's made by hand
    std::string chunkName = "@" + relative;
    if (luaL_loadbufferx(L, text.data(), text.size(), chunkName.c_str(),
                         "t") != LUA_OK) {
        lua_error(L);
    }
}

int LuaPlugin::Require(lua_State* L) {
    std::string name = luaL_checkstring(L, 1);
    std::string path;
    if (!ModulePath(name, path)) {
        return luaL_error(L,
                          "require(\"%s\"): module names are letters, digits, "
                          "_ and -, with . between folders",
                          name.c_str());
    }
    lua_settop(L, 1);
    lua_getfield(L, LUA_REGISTRYINDEX, kModulesKey); // 2
    lua_getfield(L, 2, name.c_str());                // 3
    if (lua_touserdata(L, 3) == &loadingMarker) {
        return luaL_error(L,
                          "require(\"%s\") is part of a loop: the module is "
                          "still loading",
                          name.c_str());
    }
    if (!lua_isnil(L, 3)) {
        return 1;
    }
    lua_pop(L, 1);
    lua_pushlightuserdata(L, &loadingMarker);
    lua_setfield(L, 2, name.c_str());

    // Run in a protected call, so a module that fails can be tried again
    lua_pushcfunction(L, [](lua_State* L) -> int {
        From(L).PushFile(L, lua_tostring(L, 1));
        lua_call(L, 0, 1);
        return 1;
    });
    lua_pushstring(L, path.c_str());
    if (lua_pcall(L, 1, 1, 0) != LUA_OK) {
        lua_pushnil(L);
        lua_setfield(L, 2, name.c_str());
        return lua_error(L);
    }
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_pushboolean(L, 1);
    }
    lua_pushvalue(L, -1);
    lua_setfield(L, 2, name.c_str());
    return 1;
}

int LuaPlugin::SafeLoad(lua_State* L) {
    // Text only. Reader functions and bytecode aren't allowed
    size_t length = 0;
    const char* chunk = luaL_checklstring(L, 1, &length);
    const char* name = luaL_optstring(L, 2, "=(load)");
    bool hasEnv = !lua_isnone(L, 4);
    if (luaL_loadbufferx(L, chunk, length, name, "t") != LUA_OK) {
        lua_pushnil(L);
        lua_insert(L, -2);
        return 2;
    }
    if (hasEnv) {
        lua_pushvalue(L, 4);
        if (!lua_setupvalue(L, -2, 1)) {
            lua_pop(L, 1);
        }
    }
    return 1;
}

bool LuaPlugin::CallExport(int function, const std::vector<PluginValue>& args,
                           std::vector<PluginValue>& results,
                           std::string& error, Clock::time_point until,
                           int milliseconds) {
    ExportCall call{function, &args, &results};
    return RunProtected(RunExportBody, &call, until, milliseconds, error);
}

int LuaPlugin::RunExportBody(lua_State* L) {
    auto* call = static_cast<ExportCall*>(lua_touserdata(L, 1));
    LuaPlugin& self = From(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, call->function);
    luaL_checkstack(L, static_cast<int>(call->args->size()) + 1,
                    "too many arguments");
    for (const PluginValue& arg : *call->args) {
        PushValue(L, arg, &self);
    }
    lua_call(L, static_cast<int>(call->args->size()), LUA_MULTRET);

    size_t budget = kMaxCopyBytes;
    std::string error;
    for (int i = 2; i <= lua_gettop(L); i++) {
        PluginValue result;
        if (!ReadValue(L, i, result, false, 0, budget, error)) {
            return luaL_error(L, "can't return a value: %s", error.c_str());
        }
        call->results->push_back(std::move(result));
    }
    return 0;
}

int LuaPlugin::CallProxy(lua_State* L) {
    LuaPlugin& self = From(L);
    auto* owner = static_cast<LuaPlugin*>(lua_touserdata(L, lua_upvalueindex(1)));
    int function = static_cast<int>(lua_tointeger(L, lua_upvalueindex(2)));
    const char* ownerId = owner->manifest.id.c_str();

    std::vector<PluginValue> args(lua_gettop(L));
    size_t budget = kMaxCopyBytes;
    std::string error;
    for (size_t i = 0; i < args.size(); i++) {
        if (!ReadValue(L, static_cast<int>(i) + 1, args[i], false, 0, budget,
                       error)) {
            return luaL_error(L, "argument %d to %s: %s",
                              static_cast<int>(i) + 1, ownerId,
                              error.c_str());
        }
    }

    // The other plugin shares this one's time limit, so calling it can't
    // be used to run longer
    std::vector<PluginValue> results;
    if (!owner->CallExport(function, args, results, error, self.deadline,
                           self.deadlineMilliseconds)) {
        return luaL_error(L, "%s: %s", ownerId, error.c_str());
    }
    luaL_checkstack(L, static_cast<int>(results.size()), "too many results");
    for (const PluginValue& result : results) {
        PushValue(L, result, owner);
    }
    return static_cast<int>(results.size());
}

bool LuaPlugin::ReadValue(lua_State* L, int index, PluginValue& out,
                          bool functions, int depth, size_t& budget,
                          std::string& error) {
    index = lua_absindex(L, index);
    int type = lua_type(L, index);
    switch (type) {
    case LUA_TNIL:
        out.type = PluginValue::Type::Nil;
        return true;
    case LUA_TBOOLEAN:
        out.type = PluginValue::Type::Boolean;
        out.boolean = lua_toboolean(L, index);
        return true;
    case LUA_TNUMBER:
        if (lua_isinteger(L, index)) {
            out.type = PluginValue::Type::Integer;
            out.integer = lua_tointeger(L, index);
        } else {
            out.type = PluginValue::Type::Number;
            out.number = lua_tonumber(L, index);
        }
        return true;
    case LUA_TSTRING: {
        size_t length = 0;
        const char* text = lua_tolstring(L, index, &length);
        if (length > budget) {
            error = "the values are too big to pass between plugins";
            return false;
        }
        budget -= length;
        out.type = PluginValue::Type::String;
        out.string.assign(text, length);
        return true;
    }
    case LUA_TFUNCTION:
        if (!functions) {
            error = "functions can't be passed between plugins";
            return false;
        }
        lua_pushvalue(L, index);
        out.type = PluginValue::Type::Function;
        out.function = luaL_ref(L, LUA_REGISTRYINDEX);
        return true;
    case LUA_TTABLE:
        if (depth >= kMaxValueDepth) {
            error = "tables nest more than " + std::to_string(kMaxValueDepth) +
                    " deep, or contain themselves";
            return false;
        }
        if (!lua_checkstack(L, 3)) {
            error = "tables nest too deep";
            return false;
        }
        out.type = PluginValue::Type::Table;
        lua_pushnil(L);
        while (lua_next(L, index)) {
            int keyType = lua_type(L, -2);
            if (keyType != LUA_TSTRING && keyType != LUA_TNUMBER &&
                keyType != LUA_TBOOLEAN) {
                error = "table keys must be strings, numbers or booleans";
                lua_pop(L, 2);
                return false;
            }
            if (budget < kEntryCost) {
                error = "the values are too big to pass between plugins";
                lua_pop(L, 2);
                return false;
            }
            budget -= kEntryCost;
            PluginValue key;
            PluginValue value;
            if (!ReadValue(L, -2, key, false, depth + 1, budget, error) ||
                !ReadValue(L, -1, value, functions, depth + 1, budget,
                           error)) {
                lua_pop(L, 2);
                return false;
            }
            out.table.emplace_back(std::move(key), std::move(value));
            lua_pop(L, 1);
        }
        return true;
    default:
        error = std::string(lua_typename(L, type)) +
                " values can't be passed between plugins";
        return false;
    }
}

void LuaPlugin::PushValue(lua_State* L, const PluginValue& value,
                          LuaPlugin* owner) {
    luaL_checkstack(L, 3, "values nest too deep");
    switch (value.type) {
    case PluginValue::Type::Nil:
        lua_pushnil(L);
        break;
    case PluginValue::Type::Boolean:
        lua_pushboolean(L, value.boolean);
        break;
    case PluginValue::Type::Integer:
        lua_pushinteger(L, value.integer);
        break;
    case PluginValue::Type::Number:
        lua_pushnumber(L, value.number);
        break;
    case PluginValue::Type::String:
        lua_pushlstring(L, value.string.data(), value.string.size());
        break;
    case PluginValue::Type::Table:
        lua_createtable(L, 0, static_cast<int>(value.table.size()));
        for (const auto& [key, item] : value.table) {
            PushValue(L, key, owner);
            PushValue(L, item, owner);
            lua_rawset(L, -3);
        }
        break;
    case PluginValue::Type::Function:
        lua_pushlightuserdata(L, owner);
        lua_pushinteger(L, value.function);
        lua_pushcclosure(L, CallProxy, 2);
        break;
    }
}

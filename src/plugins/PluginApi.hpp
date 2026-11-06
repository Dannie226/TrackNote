#pragma once

struct lua_State;

// Registry table of each plugin's commands, by name
constexpr const char* kPluginCommandsKey = "tracknote.commands";

/*
 * The tracknote table and print in each plugin's sandbox.
 * PluginApi.md documents them for plugin authors
 */
struct PluginApi {
    // Called while the sandbox is set up, inside a protected call
    static void Install(lua_State* L);

private:
    static int Log(lua_State* L);
    static int RegisterCommand(lua_State* L);
    static int AddStroke(lua_State* L);
    static int AddShape(lua_State* L);
    static int SelectionBounds(lua_State* L);
    static int ViewCenter(lua_State* L);
    static int Plugin(lua_State* L);
};

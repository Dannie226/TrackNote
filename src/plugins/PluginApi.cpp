#include "plugins/PluginApi.hpp"
#include "plugins/LuaPlugin.hpp"

#include <lauxlib.h>
#include <lua.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>

namespace {

constexpr size_t kMaxCommands = 50;
constexpr size_t kMaxCommandName = 64;
constexpr size_t kMaxPoints = 10000;
constexpr double kMaxCoordinate = 1e7;
constexpr size_t kMaxLogLength = 2000;

/*
 * Raises an error when the table at index has a field not in allowed,
 * so a typo like "widht" isn't silently ignored
 */
void CheckFields(lua_State* L, int index, const char* function,
                 std::initializer_list<const char*> allowed) {
    lua_pushnil(L);
    while (lua_next(L, index)) {
        lua_pop(L, 1);
        bool known = false;
        if (lua_type(L, -1) == LUA_TSTRING) {
            const char* key = lua_tostring(L, -1);
            for (const char* name : allowed) {
                known = known || std::strcmp(key, name) == 0;
            }
        }
        if (!known) {
            luaL_error(L, "%s: unknown field %s", function,
                       luaL_tolstring(L, -1, nullptr));
        }
    }
}

double NumberField(lua_State* L, int index, const char* function,
                   const char* key, double fallback, double min, double max,
                   bool required = false) {
    lua_getfield(L, index, key);
    int type = lua_type(L, -1);
    double value = lua_tonumber(L, -1);
    lua_pop(L, 1);
    if (type == LUA_TNIL) {
        if (required) {
            luaL_error(L, "%s: missing \"%s\"", function, key);
        }
        return fallback;
    }
    if (type != LUA_TNUMBER || !std::isfinite(value) || value < min ||
        value > max) {
        // Lua's %f prints like %.14g, so 0.1 and 500 come out short
        luaL_error(L, "%s: \"%s\" must be a number from %f to %f", function,
                   key, static_cast<lua_Number>(min),
                   static_cast<lua_Number>(max));
    }
    return value;
}

bool BoolField(lua_State* L, int index, const char* function,
               const char* key, bool fallback) {
    lua_getfield(L, index, key);
    int type = lua_type(L, -1);
    bool value = lua_toboolean(L, -1);
    lua_pop(L, 1);
    if (type == LUA_TNIL) {
        return fallback;
    }
    if (type != LUA_TBOOLEAN) {
        luaL_error(L, "%s: \"%s\" must be true or false", function, key);
    }
    return value;
}

/*
 * Which of options the field names, as an index. fallback when absent
 */
int ChoiceField(lua_State* L, int index, const char* function,
                const char* key, int fallback,
                std::initializer_list<const char*> options) {
    lua_getfield(L, index, key);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return fallback;
    }
    const char* text =
        lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "";
    int found = -1;
    int i = 0;
    std::string list;
    for (const char* option : options) {
        if (std::strcmp(text, option) == 0) {
            found = i;
        }
        list += (list.empty() ? "\"" : ", \"") + std::string(option) + "\"";
        i++;
    }
    lua_pop(L, 1);
    if (found < 0) {
        luaL_error(L, "%s: \"%s\" must be one of %s", function, key,
                   list.c_str());
    }
    return found;
}

/*
 * A color as 0xRRGGBB or "#RRGGBB"
 */
Color ColorField(lua_State* L, int index, const char* function,
                 const char* key, uint32_t fallback, double opacity = 1) {
    uint8_t alpha = static_cast<uint8_t>(std::lround(opacity * 255));
    lua_getfield(L, index, key);
    int type = lua_type(L, -1);
    long long hex = -1;
    if (type == LUA_TNIL) {
        hex = fallback;
    } else if (type == LUA_TNUMBER && lua_isinteger(L, -1)) {
        hex = lua_tointeger(L, -1);
    } else if (type == LUA_TSTRING) {
        const char* text = lua_tostring(L, -1);
        bool ok = std::strlen(text) == 7 && text[0] == '#';
        for (int i = 1; ok && i < 7; i++) {
            ok = std::isxdigit(static_cast<unsigned char>(text[i])) != 0;
        }
        if (ok) {
            hex = std::strtol(text + 1, nullptr, 16);
        }
    }
    lua_pop(L, 1);
    if (hex < 0 || hex > 0xFFFFFF) {
        luaL_error(L,
                   "%s: \"%s\" must be a color like 0xFF8800 or \"#FF8800\"",
                   function, key);
    }
    return Color(static_cast<uint32_t>(hex), alpha);
}

/*
 * One coordinate of a point, from point[slot] or point.name
 */
float Coordinate(lua_State* L, const char* function, int point, int slot,
                 const char* name) {
    lua_rawgeti(L, -1, slot);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_getfield(L, -1, name);
    }
    int type = lua_type(L, -1);
    double value = lua_tonumber(L, -1);
    lua_pop(L, 1);
    if (type != LUA_TNUMBER) {
        luaL_error(L, "%s: point %d needs numbers for x and y, like {10, 20}",
                   function, point);
    }
    if (!std::isfinite(value) || std::abs(value) > kMaxCoordinate) {
        luaL_error(L, "%s: point %d is too far away", function, point);
    }
    return static_cast<float>(value);
}

std::vector<InputPoint> PointsField(lua_State* L, int index,
                                    const char* function) {
    luaL_checkstack(L, 4, nullptr);
    lua_getfield(L, index, "points");
    if (!lua_istable(L, -1)) {
        luaL_error(L,
                   "%s: \"points\" must be a list of points like "
                   "{{0, 0}, {10, 5}}",
                   function);
    }
    lua_Unsigned count = lua_rawlen(L, -1);
    if (count == 0 || count > kMaxPoints) {
        luaL_error(L, "%s: needs 1 to %d points", function,
                   static_cast<int>(kMaxPoints));
    }
    std::vector<InputPoint> points;
    points.reserve(count);
    for (lua_Unsigned i = 1; i <= count; i++) {
        int point = static_cast<int>(i);
        lua_rawgeti(L, -1, point);
        if (!lua_istable(L, -1)) {
            luaL_error(L, "%s: point %d must be a table like {10, 20}",
                       function, point);
        }
        float x = Coordinate(L, function, point, 1, "x");
        float y = Coordinate(L, function, point, 2, "y");
        points.push_back({x, y});
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return points;
}

void SetFunction(lua_State* L, const char* name, lua_CFunction function) {
    lua_pushcfunction(L, function);
    lua_setfield(L, -2, name);
}

} // namespace

void PluginApi::Install(lua_State* L) {
    LuaPlugin& self = LuaPlugin::From(L);

    lua_createtable(L, 0, 8);
    lua_pushinteger(L, kPluginApiVersion);
    lua_setfield(L, -2, "apiVersion");
    lua_pushstring(L, self.manifest.id.c_str());
    lua_setfield(L, -2, "id");
    lua_pushstring(L, self.manifest.version.c_str());
    lua_setfield(L, -2, "version");
    SetFunction(L, "log", Log);
    SetFunction(L, "plugin", Plugin);

    lua_createtable(L, 0, 1);
    SetFunction(L, "register", RegisterCommand);
    lua_setfield(L, -2, "commands");

    lua_createtable(L, 0, 4);
    SetFunction(L, "addStroke", AddStroke);
    SetFunction(L, "addShape", AddShape);
    SetFunction(L, "selectionBounds", SelectionBounds);
    SetFunction(L, "viewCenter", ViewCenter);
    lua_setfield(L, -2, "canvas");

    lua_setglobal(L, "tracknote");

    // print goes to the same log, since there's no console to print to
    lua_register(L, "print", Log);
}

int PluginApi::Log(lua_State* L) {
    std::string message;
    int count = lua_gettop(L);
    for (int i = 1; i <= count && message.size() < kMaxLogLength; i++) {
        size_t length = 0;
        const char* text = luaL_tolstring(L, i, &length);
        if (i > 1) {
            message += ' ';
        }
        message.append(text, length);
        lua_pop(L, 1);
    }
    if (message.size() > kMaxLogLength) {
        message.resize(kMaxLogLength);
        message += "...";
    }
    LuaPlugin& self = LuaPlugin::From(L);
    self.host.Log(self.manifest.id, PluginLogLevel::Info, message);
    return 0;
}

int PluginApi::RegisterCommand(lua_State* L) {
    const char* function = "tracknote.commands.register";
    LuaPlugin& self = LuaPlugin::From(L);
    size_t length = 0;
    const char* name = luaL_checklstring(L, 1, &length);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    if (!self.loading) {
        return luaL_error(L,
                          "%s: commands can only be registered while the "
                          "plugin loads",
                          function);
    }
    if (length == 0 || length > kMaxCommandName ||
        std::strlen(name) != length) {
        return luaL_error(L, "%s: a command's name must be 1 to %d characters",
                          function, static_cast<int>(kMaxCommandName));
    }
    if (std::find(self.commands.begin(), self.commands.end(), name) !=
        self.commands.end()) {
        return luaL_error(L, "%s: there's already a command named \"%s\"",
                          function, name);
    }
    if (self.commands.size() >= kMaxCommands) {
        return luaL_error(L, "%s: a plugin can have at most %d commands",
                          function, static_cast<int>(kMaxCommands));
    }
    lua_getfield(L, LUA_REGISTRYINDEX, kPluginCommandsKey);
    lua_pushvalue(L, 2);
    lua_setfield(L, -2, name);
    self.commands.emplace_back(name, length);
    return 0;
}

int PluginApi::AddStroke(lua_State* L) {
    const char* function = "tracknote.canvas.addStroke";
    luaL_checktype(L, 1, LUA_TTABLE);
    CheckFields(L, 1, function, {"points", "tool", "color", "width", "opacity"});
    std::vector<InputPoint> points = PointsField(L, 1, function);
    // In the order of the Tool enum
    int tool = ChoiceField(L, 1, function, "tool", 0,
                           {"pen", "pencil", "brush", "highlighter"});
    double width = NumberField(L, 1, function, "width", 2, 0.1, 500);
    double opacity = NumberField(L, 1, function, "opacity", 1, 0, 1);
    Color color = ColorField(L, 1, function, "color", 0x000000, opacity);

    LuaPlugin& self = LuaPlugin::From(L);
    if (!self.host.AddStroke(static_cast<Tool>(tool), color,
                             static_cast<float>(width), points)) {
        return luaL_error(L, "%s: no note is open, or its layer is hidden",
                          function);
    }
    return 0;
}

int PluginApi::AddShape(lua_State* L) {
    const char* function = "tracknote.canvas.addShape";
    luaL_checktype(L, 1, LUA_TTABLE);
    CheckFields(L, 1, function,
                {"kind", "x", "y", "width", "height", "rotation", "points",
                 "innerRatio", "direction", "borderColor", "borderWidth",
                 "filled", "fillColor"});

    lua_getfield(L, 1, "kind");
    bool hasKind = !lua_isnil(L, -1);
    lua_pop(L, 1);
    if (!hasKind) {
        return luaL_error(L, "%s: missing \"kind\"", function);
    }

    ShapeParams shape;
    // In the order of the ShapeKind and ArrowDirection enums
    shape.kind = static_cast<ShapeKind>(
        ChoiceField(L, 1, function, "kind", 0,
                    {"rectangle", "square", "ellipse", "circle", "triangle",
                     "polygon", "star", "arrow"}));
    shape.x = static_cast<float>(NumberField(L, 1, function, "x", 0,
                                             -kMaxCoordinate, kMaxCoordinate,
                                             true));
    shape.y = static_cast<float>(NumberField(L, 1, function, "y", 0,
                                             -kMaxCoordinate, kMaxCoordinate,
                                             true));
    shape.width = static_cast<float>(
        NumberField(L, 1, function, "width", 100, 0.1, 1e6));
    shape.height = static_cast<float>(
        NumberField(L, 1, function, "height", 100, 0.1, 1e6));
    if (LocksAspect(shape.kind)) {
        shape.height = shape.width;
    }
    shape.rotation = static_cast<float>(
        NumberField(L, 1, function, "rotation", 0, -3600, 3600));
    double points = NumberField(L, 1, function, "points", 5, 3, 64);
    if (points != std::floor(points)) {
        return luaL_error(L, "%s: \"points\" must be a whole number",
                          function);
    }
    shape.points = static_cast<int>(points);
    shape.innerRatio = static_cast<float>(
        NumberField(L, 1, function, "innerRatio", 0.5, 0.05, 0.95));
    shape.direction = static_cast<ArrowDirection>(
        ChoiceField(L, 1, function, "direction", 3,
                    {"up", "down", "left", "right"}));
    shape.borderColor = ColorField(L, 1, function, "borderColor", 0x000000);
    shape.borderWidth = static_cast<float>(
        NumberField(L, 1, function, "borderWidth", 2, 0, 100));
    shape.filled = BoolField(L, 1, function, "filled", false);
    shape.fillColor = ColorField(L, 1, function, "fillColor", 0xBFDBFE);

    if (!LuaPlugin::From(L).host.AddShape(shape)) {
        return luaL_error(L, "%s: no note is open, or its layer is hidden",
                          function);
    }
    return 0;
}

int PluginApi::SelectionBounds(lua_State* L) {
    std::optional<PluginRect> bounds =
        LuaPlugin::From(L).host.SelectionBounds();
    if (!bounds) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 4);
    lua_pushnumber(L, bounds->x0);
    lua_setfield(L, -2, "x0");
    lua_pushnumber(L, bounds->y0);
    lua_setfield(L, -2, "y0");
    lua_pushnumber(L, bounds->x1);
    lua_setfield(L, -2, "x1");
    lua_pushnumber(L, bounds->y1);
    lua_setfield(L, -2, "y1");
    return 1;
}

int PluginApi::ViewCenter(lua_State* L) {
    std::optional<InputPoint> center = LuaPlugin::From(L).host.ViewCenter();
    if (!center) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, center->x);
    lua_pushnumber(L, center->y);
    return 2;
}

int PluginApi::Plugin(lua_State* L) {
    LuaPlugin& self = LuaPlugin::From(L);
    std::string id = luaL_checkstring(L, 1);
    if (!self.manifest.dependencies.count(id)) {
        return luaL_error(L,
                          "tracknote.plugin(\"%s\"): add \"%s\" to "
                          "\"dependencies\" in plugin.json to use it",
                          id.c_str(), id.c_str());
    }
    auto found = self.dependencies.find(id);
    if (found == self.dependencies.end()) {
        return luaL_error(L, "tracknote.plugin(\"%s\"): it isn't loaded",
                          id.c_str());
    }
    LuaPlugin::PushValue(L, found->second->exports, found->second);
    return 1;
}

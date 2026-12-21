#include "game.h"

#include <lua.hpp>

#include "tetris_lua.h"  // генерируется CMake из logic/tetris.lua

namespace tetris {

Game::Game() {
    L_ = luaL_newstate();
    // Подключаем только безопасные библиотеки: ни файлов, ни ОС скрипту не нужно.
    luaL_requiref(L_, "_G", luaopen_base, 1);
    lua_pop(L_, 1);
    luaL_requiref(L_, "table", luaopen_table, 1);
    lua_pop(L_, 1);
    luaL_requiref(L_, "string", luaopen_string, 1);
    lua_pop(L_, 1);
    luaL_requiref(L_, "math", luaopen_math, 1);
    lua_pop(L_, 1);

    // Таблица host с функциями ядра для скрипта.
    lua_newtable(L_);
    lua_pushlightuserdata(L_, this);
    lua_pushcclosure(L_, &Game::luaFill, 1);
    lua_setfield(L_, -2, "fill");
    lua_setglobal(L_, "host");
}

Game::~Game() {
    if (L_) lua_close(L_);
}

int Game::luaFill(lua_State* L) {
    auto* self = static_cast<Game*>(lua_touserdata(L, lua_upvalueindex(1)));
    int x = static_cast<int>(luaL_checkinteger(L, 1));
    int y = static_cast<int>(luaL_checkinteger(L, 2));
    int color = static_cast<int>(luaL_checkinteger(L, 3));
    if (self->fill_) self->fill_(x, y, color);
    return 0;
}

bool Game::loadScript(const char* code, std::size_t length) {
    if (luaL_loadbuffer(L_, code, length, "tetris.lua") != LUA_OK ||
        lua_pcall(L_, 0, 0, 0) != LUA_OK) {
        error_ = lua_tostring(L_, -1);
        lua_pop(L_, 1);
        return false;
    }
    return true;
}

bool Game::loadDefault() {
    return loadScript(reinterpret_cast<const char*>(kTetrisLua), sizeof(kTetrisLua) - 1);
}

// Кладёт на стек функцию Lua; после этого нужно положить аргументы и вызвать run().
bool Game::begin(const char* function) {
    lua_getglobal(L_, function);
    if (!lua_isfunction(L_, -1)) {
        lua_pop(L_, 1);
        error_ = std::string("Lua function not found: ") + function;
        return false;
    }
    return true;
}

bool Game::run(int args, int results) {
    if (lua_pcall(L_, args, results, 0) != LUA_OK) {
        error_ = lua_tostring(L_, -1);
        lua_pop(L_, 1);
        return false;
    }
    return true;
}

bool Game::init(unsigned seed) {
    if (!begin("init")) return false;
    lua_pushinteger(L_, static_cast<lua_Integer>(seed));
    return run(1, 0);
}

bool Game::input(Action action) {
    if (!begin("input")) return false;
    lua_pushinteger(L_, action);
    return run(1, 0);
}

bool Game::update() {
    return begin("update") && run(0, 0);
}

bool Game::draw(const FillFn& fill) {
    fill_ = fill;
    bool ok = begin("draw") && run(0, 0);
    fill_ = nullptr;
    return ok;
}

Game::Info Game::info() {
    Info result;
    if (!begin("get_info") || !run(0, 7)) return result;
    result.w = static_cast<int>(lua_tointeger(L_, -7));
    result.h = static_cast<int>(lua_tointeger(L_, -6));
    result.score = static_cast<int>(lua_tointeger(L_, -5));
    result.lines = static_cast<int>(lua_tointeger(L_, -4));
    result.state = static_cast<State>(lua_tointeger(L_, -3));
    result.level = static_cast<int>(lua_tointeger(L_, -2));
    result.pieces = static_cast<int>(lua_tointeger(L_, -1));
    lua_pop(L_, 7);
    return result;
}

int Game::width() { return info().w; }
int Game::height() { return info().h; }
int Game::score() { return info().score; }
int Game::lines() { return info().lines; }
int Game::level() { return info().level; }
int Game::pieces() { return info().pieces; }
State Game::state() { return info().state; }

int Game::delayMs() {
    if (!begin("get_delay") || !run(0, 1)) return 500;
    int ms = static_cast<int>(lua_tointeger(L_, -1));
    lua_pop(L_, 1);
    return ms;
}

bool Game::piece(Piece& out) {
    if (!begin("get_piece") || !run(0, 11)) return false;
    out.kind = static_cast<int>(lua_tointeger(L_, -11));
    out.x = static_cast<int>(lua_tointeger(L_, -10));
    out.y = static_cast<int>(lua_tointeger(L_, -9));
    for (int i = 0; i < 4; ++i) {
        out.cells[i].x = static_cast<int>(lua_tointeger(L_, -8 + 2 * i));
        out.cells[i].y = static_cast<int>(lua_tointeger(L_, -7 + 2 * i));
    }
    lua_pop(L_, 11);
    return true;
}

std::vector<int> Game::board() {
    std::vector<int> cells;
    if (!begin("get_board") || !run(0, 1)) return cells;
    const lua_Unsigned n = lua_rawlen(L_, -1);
    cells.reserve(static_cast<std::size_t>(n));
    for (lua_Unsigned i = 1; i <= n; ++i) {
        lua_rawgeti(L_, -1, static_cast<lua_Integer>(i));
        cells.push_back(static_cast<int>(lua_tointeger(L_, -1)));
        lua_pop(L_, 1);
    }
    lua_pop(L_, 1);
    return cells;
}

bool Game::debugSetPiece(int kind, int x, int y) {
    if (!begin("debug_set_piece")) return false;
    lua_pushinteger(L_, kind);
    lua_pushinteger(L_, x);
    lua_pushinteger(L_, y);
    return run(3, 0);
}

bool Game::debugFillRow(int y, int gapColumn) {
    if (!begin("debug_fill_row")) return false;
    lua_pushinteger(L_, y);
    lua_pushinteger(L_, gapColumn);
    return run(2, 0);
}

}  // namespace tetris

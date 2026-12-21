// Обёртка над Lua-логикой игры. Не зависит от SDL и терминала, поэтому её
// можно тестировать отдельно от графики.
#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

struct lua_State;

namespace tetris {

enum Action { MoveLeft = 0, MoveRight = 1, Rotate = 2, SoftDrop = 3, HardDrop = 4 };
enum State { Playing = 1, Over = 2 };

struct Cell {
    int x;
    int y;
};

// Текущая падающая фигура: вид (1..7), позиция точки вращения и 4 клетки
// относительно неё.
struct Piece {
    int kind = 0;
    int x = 0, y = 0;
    Cell cells[4] = {{0, 0}, {0, 0}, {0, 0}, {0, 0}};
};

class Game {
public:
    // Lua передаёт в host.fill цвет 1..7 (по виду фигуры).
    using FillFn = std::function<void(int x, int y, int color)>;

    Game();
    ~Game();
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    // Загрузка скрипта. Возвращают false при ошибке (текст: error()).
    bool loadScript(const char* code, std::size_t length);
    bool loadDefault();  // скрипт logic/tetris.lua, встроенный в программу

    // Команды игры (вызывают функции Lua).
    bool init(unsigned seed);
    bool input(Action action);
    bool update();  // один шаг гравитации
    bool draw(const FillFn& fill);

    // Состояние игры.
    int width();
    int height();
    int score();
    int lines();
    int level();
    int pieces();   // сколько фигур уже зафиксировано
    int delayMs();  // пауза между шагами гравитации
    State state();
    bool piece(Piece& out);
    std::vector<int> board();  // W*H значений 0..7, ряд за рядом сверху вниз

    // Только для тестов.
    bool debugSetPiece(int kind, int x, int y);
    bool debugFillRow(int y, int gapColumn);

    const std::string& error() const { return error_; }

private:
    struct Info {
        int w = 0, h = 0, score = 0, lines = 0, level = 0, pieces = 0;
        State state = Over;
    };

    bool begin(const char* function);
    bool run(int args, int results);
    Info info();
    static int luaFill(lua_State* L);

    lua_State* L_ = nullptr;
    FillFn fill_;
    std::string error_;
};

}  // namespace tetris

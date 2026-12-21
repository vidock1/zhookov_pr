// Модульные тесты: проверяют отдельные правила игры.
#include <algorithm>
#include <set>
#include <utility>

#include "check.h"
#include "game.h"

using tetris::Game;
using tetris::Piece;

// Виды фигур в Lua: 1 I, 2 O, 3 T, 4 S, 5 Z, 6 J, 7 L.
static Game* newGame(unsigned seed = 1) {
    Game* g = new Game();
    CHECK(g->loadDefault());
    CHECK(g->init(seed));
    return g;
}

static int filledCells(Game& g) {
    int n = 0;
    for (int v : g.board()) n += (v != 0);
    return n;
}

static int minX(const Piece& p) {
    int m = 100;
    for (const auto& c : p.cells) m = std::min(m, p.x + c.x);
    return m;
}

static int maxX(const Piece& p) {
    int m = -100;
    for (const auto& c : p.cells) m = std::max(m, p.x + c.x);
    return m;
}

static std::set<std::pair<int, int>> shape(const Piece& p) {
    std::set<std::pair<int, int>> s;
    for (const auto& c : p.cells) s.insert({c.x, c.y});
    return s;
}

static void testInitialState() {
    Game* g = newGame();
    CHECK(g->width() == 10);
    CHECK(g->height() == 18);
    CHECK(g->state() == tetris::Playing);
    CHECK(g->score() == 0 && g->lines() == 0 && g->level() == 0 && g->pieces() == 0);
    CHECK(g->delayMs() == 500);
    CHECK(g->board().size() == 180);
    CHECK(filledCells(*g) == 0);

    Piece p;
    CHECK(g->piece(p));
    CHECK(p.kind >= 1 && p.kind <= 7);
    CHECK(p.y == 0);
    CHECK(minX(p) >= 0 && maxX(p) < 10);
    delete g;
}

static void testMoveStopsAtWalls() {
    Game* g = newGame();
    g->debugSetPiece(1, 5, 5);  // горизонтальная палка
    Piece p;
    for (int i = 0; i < 20; ++i) g->input(tetris::MoveLeft);
    g->piece(p);
    CHECK(minX(p) == 0);
    for (int i = 0; i < 20; ++i) g->input(tetris::MoveRight);
    g->piece(p);
    CHECK(maxX(p) == 9);
    delete g;
}

static void testRotation() {
    Game* g = newGame();
    Piece p0, p;

    g->debugSetPiece(3, 5, 5);  // T: четыре поворота возвращают исходную форму
    g->piece(p0);
    for (int i = 0; i < 4; ++i) g->input(tetris::Rotate);
    g->piece(p);
    CHECK(shape(p) == shape(p0));
    g->input(tetris::Rotate);
    g->piece(p);
    CHECK(shape(p) != shape(p0));

    g->debugSetPiece(2, 5, 5);  // квадрат не вращается
    g->piece(p0);
    g->input(tetris::Rotate);
    g->piece(p);
    CHECK(shape(p) == shape(p0));
    delete g;
}

static void testRotationKicksFromWall() {
    Game* g = newGame();
    g->debugSetPiece(1, 5, 5);
    g->input(tetris::Rotate);  // палка стала вертикальной
    for (int i = 0; i < 4; ++i) g->input(tetris::MoveRight);
    Piece p;
    g->piece(p);
    CHECK(p.x == 9 && minX(p) == 9 && maxX(p) == 9);

    g->input(tetris::Rotate);  // у стены повернуть можно только со сдвигом влево
    g->piece(p);
    CHECK(p.x == 8);
    CHECK(minX(p) == 6 && maxX(p) == 9);
    delete g;
}

static void testGravityAndSoftDrop() {
    Game* g = newGame();
    Piece p;
    g->piece(p);
    int y0 = p.y;
    g->update();
    g->piece(p);
    CHECK(p.y == y0 + 1);
    g->input(tetris::SoftDrop);
    g->piece(p);
    CHECK(p.y == y0 + 2);
    delete g;
}

static void testHardDropLocksPiece() {
    Game* g = newGame();
    g->debugSetPiece(1, 4, 0);
    g->input(tetris::HardDrop);
    auto b = g->board();
    int bottom = 0;
    for (int x = 0; x < 10; ++x) bottom += (b[static_cast<std::size_t>(17 * 10 + x)] == 1);
    CHECK(bottom == 4);  // палка легла на дно
    CHECK(g->pieces() == 1);
    CHECK(filledCells(*g) == 4);
    CHECK(g->state() == tetris::Playing);  // появилась новая фигура
    delete g;
}

static void testLineClear() {
    Game* g = newGame();
    g->debugFillRow(17, 3);         // нижний ряд заполнен, кроме колонки 3
    g->debugSetPiece(1, 3, 5);
    g->input(tetris::Rotate);       // вертикальная палка в колонке 3
    g->input(tetris::HardDrop);
    CHECK(g->lines() == 1);
    CHECK(g->score() == 100);
    auto b = g->board();
    CHECK(b[static_cast<std::size_t>(17 * 10 + 3)] != 0);  // остаток палки опустился на дно
    CHECK(b[static_cast<std::size_t>(14 * 10 + 3)] == 0);
    CHECK(filledCells(*g) == 3);
    delete g;
}

static void testFourLinesAtOnce() {
    Game* g = newGame();
    for (int y = 14; y <= 17; ++y) g->debugFillRow(y, 3);
    g->debugSetPiece(1, 3, 5);
    g->input(tetris::Rotate);
    g->input(tetris::HardDrop);
    CHECK(g->lines() == 4);
    CHECK(g->score() == 800);
    CHECK(filledCells(*g) == 0);
    delete g;
}

static void testGameOver() {
    Game* g = newGame();
    for (int y = 2; y < 18; ++y) g->debugFillRow(y, 9);  // стакан забит до верха
    g->debugSetPiece(2, 4, 0);
    g->update();  // квадрат упирается и фиксируется в верхних рядах, новой фигуре нет места
    CHECK(g->state() == tetris::Over);

    int before = g->pieces();  // после проигрыша игра "заморожена"
    g->input(tetris::MoveLeft);
    g->input(tetris::HardDrop);
    g->update();
    CHECK(g->state() == tetris::Over);
    CHECK(g->pieces() == before);
    delete g;
}

static void testDrawReportsAllCells() {
    Game* g = newGame();
    g->debugFillRow(17, 0);  // 9 клеток на дне
    std::set<std::pair<int, int>> seen;
    int count = 0;
    CHECK(g->draw([&](int x, int y, int color) {
        ++count;
        seen.insert({x, y});
        CHECK(x >= 0 && x < 10 && y >= 0 && y < 18);
        CHECK(color >= 1 && color <= 7);
    }));
    CHECK(count == 9 + 4);  // клетки стакана + падающая фигура
    CHECK(seen.size() == 13);
    delete g;
}

static void testSameSeedSameFirstPiece() {
    for (unsigned seed = 1; seed <= 5; ++seed) {
        Game* a = newGame(seed);
        Game* b = newGame(seed);
        Piece pa, pb;
        a->piece(pa);
        b->piece(pb);
        CHECK(pa.kind == pb.kind);
        delete a;
        delete b;
    }
}

static void testBrokenScript() {
    Game g;
    CHECK(!g.update());  // скрипт ещё не загружен
    CHECK(!g.error().empty());

    const char bad[] = "this is not lua";
    CHECK(!g.loadScript(bad, sizeof(bad) - 1));
    CHECK(!g.error().empty());
}

int main() {
    testInitialState();
    testMoveStopsAtWalls();
    testRotation();
    testRotationKicksFromWall();
    testGravityAndSoftDrop();
    testHardDropLocksPiece();
    testLineClear();
    testFourLinesAtOnce();
    testGameOver();
    testDrawReportsAllCells();
    testSameSeedSameFirstPiece();
    testBrokenScript();
    return finish("unit_tests");
}

// Тестирование свойств (property-based testing).
// Много случайных партий; после каждого хода проверяются инварианты,
// которые должны выполняться ВСЕГДА, какие бы команды ни подавал игрок.
//
// Два вида игроков: "бот" (раскладывает фигуры так, чтобы убирать линии, и иногда
// ошибается случайной командой) и "хаос" (только случайные команды).
#include <algorithm>
#include <cstdint>
#include <random>
#include <vector>

#include "check.h"
#include "game.h"

using tetris::Action;
using tetris::Cell;
using tetris::Game;
using tetris::Piece;

namespace {

constexpr int kSeeds = 40;    // сколько разных партий проверяем
constexpr int kSteps = 2000;  // максимум ходов в партии
constexpr int kW = 10, kH = 18;

struct Stats {
    int totalLines = 0;
    int maxPieces = 0;
    int gamesOver = 0;
};

// ------------------------------------------------------------------ Бот
using Cells = std::vector<Cell>;

Cells rotated(const Cells& cs) {
    Cells r;
    for (const Cell& c : cs) r.push_back({-c.y, c.x});
    return r;
}

bool fitsOn(const std::vector<int>& b, const Cells& cs, int x, int y) {
    for (const Cell& c : cs) {
        int cx = x + c.x, cy = y + c.y;
        if (cx < 0 || cx >= kW || cy >= kH) return false;
        if (cy >= 0 && b[static_cast<std::size_t>(cy * kW + cx)] != 0) return false;
    }
    return true;
}

// Оценка хода: фигура падает в колонку x. Больше - лучше; false - ход невозможен.
bool evaluate(const std::vector<int>& board, const Cells& cs, int x, int y0, double& score) {
    if (!fitsOn(board, cs, x, y0)) return false;
    int y = y0;
    while (fitsOn(board, cs, x, y + 1)) ++y;
    std::vector<int> b = board;
    for (const Cell& c : cs) {
        if (y + c.y < 0) return false;
        b[static_cast<std::size_t>((y + c.y) * kW + x + c.x)] = 1;
    }
    // Убираем заполненные ряды.
    std::vector<int> kept;
    int cleared = 0;
    for (int r = 0; r < kH; ++r) {
        bool full = std::all_of(b.begin() + r * kW, b.begin() + (r + 1) * kW, [](int v) { return v != 0; });
        if (full) ++cleared;
        else kept.insert(kept.end(), b.begin() + r * kW, b.begin() + (r + 1) * kW);
    }
    std::vector<int> nb(static_cast<std::size_t>(cleared * kW), 0);
    nb.insert(nb.end(), kept.begin(), kept.end());
    // Суммарная высота и "дыры".
    int aggregate = 0, holes = 0;
    for (int c = 0; c < kW; ++c) {
        bool seen = false;
        for (int r = 0; r < kH; ++r) {
            if (nb[static_cast<std::size_t>(r * kW + c)]) {
                if (!seen) aggregate += kH - r;
                seen = true;
            } else if (seen) {
                ++holes;
            }
        }
    }
    score = cleared * 5.0 - aggregate * 0.5 - holes * 3.0;
    return true;
}

void botTurn(Game& g, std::mt19937& rng) {
    if (rng() % 4 == 0) {  // 25% - случайная команда ("ошибка игрока")
        g.input(static_cast<Action>(rng() % 5));
        return;
    }
    Piece p;
    g.piece(p);
    auto board = g.board();
    Cells cs(p.cells, p.cells + 4);

    bool found = false;
    double bestScore = 0;
    int bestRotations = 0, bestX = 0;
    int maxRotations = (p.kind == 2) ? 1 : 4;
    for (int k = 0; k < maxRotations; ++k) {
        for (int x = -2; x < kW + 2; ++x) {
            double s = 0;
            if (evaluate(board, cs, x, p.y, s) && (!found || s > bestScore)) {
                found = true;
                bestScore = s;
                bestRotations = k;
                bestX = x;
            }
        }
        cs = rotated(cs);
    }
    if (!found) {
        g.input(tetris::HardDrop);
        return;
    }
    for (int i = 0; i < bestRotations; ++i) g.input(tetris::Rotate);
    for (int i = 0; i < 20; ++i) {
        g.piece(p);
        if (p.x < bestX) g.input(tetris::MoveRight);
        else if (p.x > bestX) g.input(tetris::MoveLeft);
        else break;
    }
    g.input(tetris::HardDrop);
}

// ------------------------------------------------------------ Инварианты
struct Prev {
    int score = 0, lines = 0, pieces = 0, delay = 500;
};

// Возвращает false и печатает причину при нарушении.
bool invariantsHold(Game& g, const Prev& prev, unsigned seed, int step) {
    auto fail = [&](const char* what) {
        std::printf("  invariant broken: %s (seed=%u, step=%d)\n", what, seed, step);
        return false;
    };
    auto board = g.board();
    if (board.size() != static_cast<std::size_t>(kW * kH)) return fail("wrong board size");
    for (int v : board)
        if (v < 0 || v > 7) return fail("bad color value on the board");

    Piece p;
    if (!g.piece(p)) return fail("cannot read piece");
    for (const Cell& c : p.cells) {
        int cx = p.x + c.x, cy = p.y + c.y;
        if (cx < 0 || cx >= kW || cy >= kH || cy < -2) return fail("piece out of bounds");
        if (g.state() == tetris::Playing && cy >= 0 && board[static_cast<std::size_t>(cy * kW + cx)] != 0)
            return fail("piece overlaps the stack");
    }

    if (g.state() == tetris::Playing) {
        for (int r = 0; r < kH; ++r) {
            bool full = std::all_of(board.begin() + r * kW, board.begin() + (r + 1) * kW, [](int v) { return v != 0; });
            if (full) return fail("a full row was not cleared");
        }
        // Закон сохранения клеток: каждая фигура даёт 4 клетки, каждая линия убирает 10.
        int filled = static_cast<int>(std::count_if(board.begin(), board.end(), [](int v) { return v != 0; }));
        if (filled != 4 * g.pieces() - kW * g.lines()) return fail("cell count mismatch");
    }

    if (g.score() < prev.score || g.lines() < prev.lines || g.pieces() < prev.pieces) return fail("counter decreased");
    if (g.score() < 100 * g.lines() || g.score() > 200 * g.lines()) return fail("score inconsistent with lines");
    if (g.level() != g.lines() / 10) return fail("level != lines / 10");
    if (g.delayMs() < 100 || g.delayMs() > 500 || g.delayMs() > prev.delay) return fail("bad or growing delay");
    return true;
}

std::uint64_t hashState(Game& g, std::uint64_t h) {
    auto mix = [&](std::uint64_t v) { h = (h ^ v) * 1099511628211ULL; };  // FNV-1a
    for (int v : g.board()) mix(static_cast<std::uint64_t>(v));
    Piece p;
    g.piece(p);
    mix(static_cast<std::uint64_t>(p.kind));
    mix(static_cast<std::uint64_t>(p.x + 100));
    mix(static_cast<std::uint64_t>(p.y + 100));
    mix(static_cast<std::uint64_t>(g.score()));
    mix(static_cast<std::uint64_t>(g.state()));
    return h;
}

// Одна случайная партия. Возвращает хеш всей траектории (для проверки детерминизма).
std::uint64_t playGame(unsigned seed, bool check, Stats* stats) {
    Game g;
    CHECK(g.loadDefault());
    CHECK(g.init(seed));
    std::mt19937 rng(seed);
    const bool bot = (seed % 2 == 1);
    std::uint64_t hash = 1469598103934665603ULL;
    Prev prev;

    for (int step = 0; step < kSteps; ++step) {
        if (bot) {
            botTurn(g, rng);
        } else {
            for (unsigned n = rng() % 3; n > 0; --n) g.input(static_cast<Action>(rng() % 5));
        }
        g.update();
        if (check) CHECK(invariantsHold(g, prev, seed, step));
        prev = {g.score(), g.lines(), g.pieces(), g.delayMs()};
        hash = hashState(g, hash);

        if (g.state() == tetris::Over) {
            // Свойство: после проигрыша состояние "заморожено".
            if (check) {
                const std::uint64_t before = hashState(g, 0);
                g.update();
                g.input(tetris::MoveLeft);
                g.input(tetris::Rotate);
                g.input(tetris::HardDrop);
                CHECK(hashState(g, 0) == before);
                if (stats) ++stats->gamesOver;
            }
            break;
        }
    }
    if (check && stats) {
        stats->totalLines += g.lines();
        stats->maxPieces = std::max(stats->maxPieces, g.pieces());
    }
    return hash;
}

}  // namespace

int main() {
    Stats stats;
    for (unsigned seed = 1; seed <= kSeeds; ++seed) {
        playGame(seed, /*check=*/true, &stats);
        if (failureCount() > 0) break;  // первая найденная ошибка - с номером seed в сообщении
    }

    // Детерминизм: одинаковый seed и ввод дают в точности одну и ту же партию.
    for (unsigned seed = 1; seed <= 10; ++seed) {
        CHECK(playGame(seed, false, nullptr) == playGame(seed, false, nullptr));
    }

    // Проверка самого теста: он действительно убирал линии, ставил много фигур и проигрывал.
    std::printf("lines cleared: %d, max pieces in a game: %d, finished games: %d\n", stats.totalLines,
                stats.maxPieces, stats.gamesOver);
    CHECK(stats.totalLines > 10);
    CHECK(stats.maxPieces > 20);
    CHECK(stats.gamesOver > 0);
    return finish("property_tests");
}

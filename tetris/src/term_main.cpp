// Терминальная версия игры: без внешних библиотек, работает в любом терминале
// (VS Code, Windows Terminal, xterm, ...). Правила игры живут в logic/tetris.lua.
#include <chrono>
#include <csignal>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <conio.h>
#include <windows.h>
#else
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>
#endif

#include "game.h"

namespace {

enum class Key { None, Left, Right, Rotate, Down, Drop, Quit };

volatile std::sig_atomic_t g_stop = 0;
void onSignal(int) { g_stop = 1; }

Key keyFromChar(int c) {
    switch (c) {
        case 'a': case 'A': return Key::Left;
        case 'd': case 'D': return Key::Right;
        case 'w': case 'W': return Key::Rotate;
        case 's': case 'S': return Key::Down;
        case ' ': case '\r': case '\n': return Key::Drop;
        case 'q': case 'Q': case 3: return Key::Quit;  // 3 = Ctrl+C
        default: return Key::None;
    }
}

// --------------------------------------------- Терминал (зависит от ОС)
#ifdef _WIN32

class Terminal {
public:
    Terminal() {
        // Включаем обработку ANSI-последовательностей (цвета, позиция курсора).
        HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD mode = 0;
        if (GetConsoleMode(out, &mode)) SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }

    Key readKey() {
        if (!_kbhit()) return Key::None;
        int c = _getch();
        if (c == 0 || c == 224) {  // стрелки приходят двумя байтами
            switch (_getch()) {
                case 72: return Key::Rotate;  // стрелка вверх
                case 80: return Key::Down;
                case 75: return Key::Left;
                case 77: return Key::Right;
                default: return Key::None;
            }
        }
        return keyFromChar(c);
    }
};

bool inputIsTerminal() { return true; }

#else

class Terminal {
public:
    Terminal() {
        tcgetattr(STDIN_FILENO, &old_);
        termios raw = old_;
        raw.c_lflag &= ~(ICANON | ECHO);  // без ожидания Enter и без эха
        tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    }
    ~Terminal() { tcsetattr(STDIN_FILENO, TCSANOW, &old_); }
    Terminal(const Terminal&) = delete;
    Terminal& operator=(const Terminal&) = delete;

    Key readKey() {
        int c = readByte();
        if (c < 0) return Key::None;
        if (c == 27) {  // стрелки: ESC [ A/B/C/D
            if (readByte() == '[') {
                switch (readByte()) {
                    case 'A': return Key::Rotate;  // стрелка вверх
                    case 'B': return Key::Down;
                    case 'C': return Key::Right;
                    case 'D': return Key::Left;
                    default: break;
                }
            }
            return Key::None;
        }
        return keyFromChar(c);
    }

private:
    static int readByte() {
        fd_set set;
        FD_ZERO(&set);
        FD_SET(STDIN_FILENO, &set);
        timeval timeout{0, 0};
        if (select(STDIN_FILENO + 1, &set, nullptr, nullptr, &timeout) <= 0) return -1;
        unsigned char c = 0;
        return read(STDIN_FILENO, &c, 1) == 1 ? c : -1;
    }
    termios old_{};
};

bool inputIsTerminal() { return isatty(STDIN_FILENO) != 0; }

#endif

// ------------------------------------------------------------ Отрисовка
// Каждая клетка - два символа с цветным фоном (так клетки выглядят квадратными).
const char* cellStyle(int color) {
    switch (color) {
        case 1: return "\033[46m  ";   // I - бирюзовый
        case 2: return "\033[43m  ";   // O - жёлтый
        case 3: return "\033[45m  ";   // T - пурпурный
        case 4: return "\033[42m  ";   // S - зелёный
        case 5: return "\033[41m  ";   // Z - красный
        case 6: return "\033[44m  ";   // J - синий
        case 7: return "\033[47m  ";   // L - белый
        default: return "\033[40m  ";  // пустая клетка
    }
}

std::string renderFrame(tetris::Game& game) {
    const int w = game.width(), h = game.height();
    std::vector<int> grid(static_cast<std::size_t>(w * h), 0);
    game.draw([&](int x, int y, int color) {
        if (x >= 0 && x < w && y >= 0 && y < h) grid[static_cast<std::size_t>(y * w + x)] = color;
    });

    const std::string border = "\033[100m" + std::string(static_cast<std::size_t>(2 * w + 4), ' ') + "\033[0m\n";
    std::string out = "\033[H" + border;  // курсор в начало и верхняя рамка
    for (int y = 0; y < h; ++y) {
        out += "\033[100m  ";
        for (int x = 0; x < w; ++x) out += cellStyle(grid[static_cast<std::size_t>(y * w + x)]);
        out += "\033[100m  \033[0m\n";
    }
    out += border;
    out += "Score: " + std::to_string(game.score()) + "  Lines: " + std::to_string(game.lines()) +
           "  Level: " + std::to_string(game.level()) + "\033[K\n";
    out += game.state() == tetris::Over ? "GAME OVER - Space = restart, Q = quit"
                                        : "A D move, W rotate, S down, Space drop, Q quit";
    out += "\033[K\n";
    return out;
}

unsigned makeSeed() {
    return static_cast<unsigned>(std::chrono::steady_clock::now().time_since_epoch().count());
}

}  // namespace

int main() {
    if (!inputIsTerminal()) {
        std::fprintf(stderr, "Run the game in a terminal (keyboard input is required).\n");
        return 1;
    }

    tetris::Game game;
    if (!game.loadDefault()) {
        std::fprintf(stderr, "Lua error: %s\n", game.error().c_str());
        return 1;
    }
    game.init(makeSeed());
    std::signal(SIGINT, onSignal);

    {
        Terminal terminal;
        std::fputs("\033[2J\033[?25l", stdout);  // очистить экран, спрятать курсор
        std::fputs(renderFrame(game).c_str(), stdout);
        std::fflush(stdout);

        using clock = std::chrono::steady_clock;
        auto lastStep = clock::now();
        while (!g_stop) {
            bool redraw = false;
            for (Key key = terminal.readKey(); key != Key::None; key = terminal.readKey()) {
                if (key == Key::Quit) {
                    g_stop = 1;
                } else if (game.state() == tetris::Over) {
                    if (key == Key::Drop) game.init(makeSeed());  // перезапуск после проигрыша
                } else {
                    switch (key) {
                        case Key::Left: game.input(tetris::MoveLeft); break;
                        case Key::Right: game.input(tetris::MoveRight); break;
                        case Key::Rotate: game.input(tetris::Rotate); break;
                        case Key::Down: game.input(tetris::SoftDrop); break;
                        case Key::Drop: game.input(tetris::HardDrop); break;
                        default: break;
                    }
                }
                redraw = true;
            }
            if (clock::now() - lastStep >= std::chrono::milliseconds(game.delayMs())) {
                lastStep = clock::now();
                game.update();
                redraw = true;
            }
            if (redraw) {
                std::fputs(renderFrame(game).c_str(), stdout);
                std::fflush(stdout);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        std::fputs("\033[0m\033[?25h\n", stdout);  // вернуть курсор и цвета
    }
    return 0;
}

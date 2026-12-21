// Ядро игры: окно, ввод, отрисовка. Правила игры живут в logic/tetris.lua.
#include <SDL.h>

#include <ctime>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include "game.h"

namespace {

constexpr int kCellSize = 28;    // размер клетки в пикселях

struct App {
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    tetris::Game game;
    Uint32 lastStep = 0;
    int lastScore = -1;
    int lastLines = -1;
    bool running = true;
};

void restart(App& app) {
    app.game.init(static_cast<unsigned>(std::time(nullptr)) ^ SDL_GetTicks());
    app.lastStep = SDL_GetTicks();
    app.lastScore = -1;
    app.lastLines = -1;
}

void handleKey(App& app, SDL_Keycode key) {
    if (key == SDLK_ESCAPE) {
        app.running = false;
        return;
    }
    if (app.game.state() == tetris::Over) {
        if (key == SDLK_SPACE || key == SDLK_RETURN) restart(app);
        return;
    }
    switch (key) {
        case SDLK_LEFT: case SDLK_a: app.game.input(tetris::MoveLeft); break;
        case SDLK_RIGHT: case SDLK_d: app.game.input(tetris::MoveRight); break;
        case SDLK_UP: case SDLK_w: app.game.input(tetris::Rotate); break;
        case SDLK_DOWN: case SDLK_s: app.game.input(tetris::SoftDrop); break;
        case SDLK_SPACE: app.game.input(tetris::HardDrop); break;
        default: break;
    }
}

void setColor(SDL_Renderer* r, int color) {
    static const Uint8 palette[8][3] = {{255, 0, 255}, {0, 200, 210}, {230, 200, 30}, {170, 60, 190},
                                        {60, 190, 70},  {220, 50, 50},  {50, 90, 220},  {235, 235, 235}};
    const Uint8* c = palette[(color >= 1 && color <= 7) ? color : 0];
    SDL_SetRenderDrawColor(r, c[0], c[1], c[2], 255);
}

void frame(void* arg) {
    App& app = *static_cast<App*>(arg);

    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) app.running = false;
        if (e.type == SDL_KEYDOWN) handleKey(app, e.key.keysym.sym);
    }

    Uint32 now = SDL_GetTicks();
    if (now - app.lastStep >= static_cast<Uint32>(app.game.delayMs())) {
        app.lastStep = now;
        app.game.update();
    }

    // Счёт и состояние показываем в заголовке окна.
    int score = app.game.score();
    int lines = app.game.lines();
    if (score != app.lastScore || lines != app.lastLines) {
        app.lastScore = score;
        app.lastLines = lines;
        char title[96];
        SDL_snprintf(title, sizeof title, "Tetris - score: %d, lines: %d  (A D move, W rotate, Space drop)", score, lines);
        SDL_SetWindowTitle(app.window, title);
    }

    // Фон краснеет, когда игра окончена.
    if (app.game.state() == tetris::Over) SDL_SetRenderDrawColor(app.renderer, 70, 15, 15, 255);
    else SDL_SetRenderDrawColor(app.renderer, 20, 20, 30, 255);
    SDL_RenderClear(app.renderer);

    SDL_Renderer* r = app.renderer;
    app.game.draw([r](int x, int y, int color) {
        setColor(r, color);
        SDL_Rect rect = {x * kCellSize + 1, y * kCellSize + 1, kCellSize - 2, kCellSize - 2};
        SDL_RenderFillRect(r, &rect);
    });
    SDL_RenderPresent(r);
}

}  // namespace

int main(int, char**) {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }

    App app;
    if (!app.game.loadDefault()) {
        SDL_Log("Lua error: %s", app.game.error().c_str());
        return 1;
    }
    restart(app);

    int w = app.game.width() * kCellSize;
    int h = app.game.height() * kCellSize;
    app.window = SDL_CreateWindow("Tetris", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, 0);
    if (!app.window) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        return 1;
    }
    app.renderer = SDL_CreateRenderer(app.window, -1, SDL_RENDERER_PRESENTVSYNC);
    if (!app.renderer) app.renderer = SDL_CreateRenderer(app.window, -1, SDL_RENDERER_SOFTWARE);
    if (!app.renderer) {
        SDL_Log("SDL_CreateRenderer failed: %s", SDL_GetError());
        return 1;
    }

#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop_arg(frame, &app, 0, 1);
#else
    while (app.running) {
        frame(&app);
        SDL_Delay(5);
    }
#endif

    SDL_DestroyRenderer(app.renderer);
    SDL_DestroyWindow(app.window);
    SDL_Quit();
    return 0;
}

// snake.cpp
// Build (Windows, MSVC): cl /std:c++17 /O2 snake.cpp
// Build (Linux/macOS):  g++ -std=c++17 -O2 snake.cpp -o snake
#include <iostream>
#include <deque>
#include <vector>
#include <algorithm>
#include <random>
#include <chrono>
#include <cctype>

using namespace std;

#ifdef _WIN32
#include <conio.h>
#include <windows.h>
bool kbhit_nonblock() { return _kbhit(); }
int getch_nonblock() { return _getch(); }
void sleep_ms(int ms) { Sleep(ms); }
struct RawMode {
    RawMode() {}
    ~RawMode() {}
};
#else
#include <unistd.h>
#include <termios.h>
#include <sys/select.h>
bool kbhit_nonblock() {
    timeval tv{ 0,0 };
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(STDIN_FILENO, &fds);
    return select(STDIN_FILENO + 1, &fds, nullptr, nullptr, &tv) > 0;
}
int getch_nonblock() {
    unsigned char c;
    if (read(STDIN_FILENO, &c, 1) == 1) return c;
    return -1;
}
void sleep_ms(int ms) { usleep(ms * 1000); }
struct RawMode {
    termios oldt{};
    bool enabled = false;
    RawMode() {
        if (!isatty(STDIN_FILENO)) return;
        termios t{};
        tcgetattr(STDIN_FILENO, &oldt);
        t = oldt;
        t.c_lflag &= ~(ICANON | ECHO);
        t.c_cc[VMIN] = 0;
        t.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &t);
        enabled = true;
    }
    ~RawMode() {
        if (enabled) tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
    }
};
#endif

// ANSI helpers
void cls() { cout << "\x1b[2J\x1b[H"; }            // clear + home
void hide_cursor() { cout << "\x1b[?25l"; }
void show_cursor() { cout << "\x1b[?25h"; }
void move_cursor(int r, int c) { cout << "\x1b[" << r << ';' << c << 'H'; }
void flushout() { cout.flush(); }

struct Point { int x, y; bool operator==(const Point& o) const { return x == o.x && y == o.y; } };

struct GameConfig {
    int W = 40;
    int H = 20;
    int TICK_MS = 110;
    char WALL = '#', FOOD = '*', BODY = 'O', HEAD = '@', EMPTY = ' ';
};

enum Dir { UP, DOWN, LEFT, RIGHT };

bool play_once(const GameConfig& cfg, mt19937& rng) {
    RawMode raw; // POSIX enables raw mode; Windows no-op
    hide_cursor();

    auto rnd = [&](int a, int b) { uniform_int_distribution<int> d(a, b); return d(rng); };

    deque<Point> snake;
    snake.push_front({ cfg.W / 2, cfg.H / 2 });
    snake.push_back({ cfg.W / 2 - 1, cfg.H / 2 });
    snake.push_back({ cfg.W / 2 - 2, cfg.H / 2 });
    Dir dir = RIGHT;
    bool alive = true;
    int score = 0;

    auto spawn_food = [&](const deque<Point>& s) {
        while (true) {
            Point p{ rnd(0,cfg.W - 1), rnd(0,cfg.H - 1) };
            if (find(s.begin(), s.end(), p) == s.end()) return p;
        }
        };
    Point food = spawn_food(snake);

    auto draw_border = [&]() {
        move_cursor(1, 1);
        for (int x = 0; x < cfg.W + 2; ++x) cout << cfg.WALL;
        for (int y = 0; y < cfg.H; ++y) {
            move_cursor(2 + y, 1);
            cout << cfg.WALL;
            for (int x = 0; x < cfg.W; ++x) cout << cfg.EMPTY;
            cout << cfg.WALL;
        }
        move_cursor(cfg.H + 2, 1);
        for (int x = 0; x < cfg.W + 2; ++x) cout << cfg.WALL;
        };

    auto draw_cell = [&](int x, int y, char ch) {
        move_cursor(2 + y, 2 + x); // inside border offset
        cout << ch;
        };

    auto read_input = [&]() {
        // Handle arrow keys and WASD
        while (kbhit_nonblock()) {
            int c = getch_nonblock();
            if (c == -1) break;
            if (c == 3 || c == 4) { alive = false; return; } // Ctrl-C/D
            if (c == '\x1b') { // possible ANSI arrow
                int c1 = getch_nonblock();
                int c2 = getch_nonblock();
                if (c1 == '[') {
                    if (c2 == 'A' && dir != DOWN) dir = UP;
                    else if (c2 == 'B' && dir != UP) dir = DOWN;
                    else if (c2 == 'C' && dir != LEFT) dir = RIGHT;
                    else if (c2 == 'D' && dir != RIGHT) dir = LEFT;
                }
            }
#ifdef _WIN32
            else if (c == 0 || c == 224) { // conio arrows
                int k = getch_nonblock();
                if (k == 72 && dir != DOWN) dir = UP;
                else if (k == 80 && dir != UP) dir = DOWN;
                else if (k == 77 && dir != LEFT) dir = RIGHT;
                else if (k == 75 && dir != RIGHT) dir = LEFT;
            }
#endif
            else {
                c = tolower(c);
                if ((c == 'w' || c == 'k') && dir != DOWN) dir = UP;
                else if ((c == 's' || c == 'j') && dir != UP) dir = DOWN;
                else if ((c == 'd' || c == 'l') && dir != LEFT) dir = RIGHT;
                else if ((c == 'a' || c == 'h') && dir != RIGHT) dir = LEFT;
                else if (c == 'q') { alive = false; return; } // allow quit during play
            }
        }
        };

    // Draw initial screen
    cls();
    draw_border();
    move_cursor(cfg.H + 4, 1);
    cout << "Arrow keys / WASD to move. Q to quit.";
    flushout();

    for (size_t i = 0; i < snake.size(); ++i)
        draw_cell(snake[i].x, snake[i].y, i == 0 ? cfg.HEAD : cfg.BODY);
    draw_cell(food.x, food.y, cfg.FOOD);
    move_cursor(cfg.H + 3, 1); cout << "Score: " << score; flushout();

    // Main tick loop
    while (alive) {
        auto head = snake.front();
        read_input();

        switch (dir) {
        case UP:    head.y--; break;
        case DOWN:  head.y++; break;
        case LEFT:  head.x--; break;
        case RIGHT: head.x++; break;
        }

        // Collisions
        if (head.x < 0 || head.x >= cfg.W || head.y < 0 || head.y >= cfg.H) { alive = false; break; }
        if (find(snake.begin(), snake.end(), head) != snake.end()) { alive = false; break; }

        // Move
        snake.push_front(head);
        draw_cell(head.x, head.y, cfg.HEAD);
        if (snake.size() > 1) {
            auto oldHead = snake[1];
            draw_cell(oldHead.x, oldHead.y, cfg.BODY);
        }

        if (head == food) {
            score += 10;
            food = spawn_food(snake);
            draw_cell(food.x, food.y, cfg.FOOD);
            move_cursor(cfg.H + 3, 1); cout << "Score: " << score << "   ";
        }
        else {
            auto tail = snake.back();
            snake.pop_back();
            draw_cell(tail.x, tail.y, cfg.EMPTY);
        }

        flushout();
        sleep_ms(cfg.TICK_MS);
    }

    // Game over screen with restart prompt
    move_cursor(cfg.H + 6, 1);
    cout << "\nGame Over! Final score: " << score << "\n";
    cout << "Press R to restart or Q to quit.\n";
    flushout();

    // Wait for R or Q
    while (true) {
        if (kbhit_nonblock()) {
            int c = getch_nonblock();
            if (c == -1) continue;
            c = tolower(c);
            if (c == 'r') return true;   // restart
            if (c == 'q' || c == 3 || c == 4) return false; // quit
        }
        sleep_ms(10);
    }
}

int main() {
    ios::sync_with_stdio(false);
    cin.tie(nullptr);

    // Seed RNG once across runs so restarts behave nicely
    mt19937 rng((uint32_t)chrono::high_resolution_clock::now().time_since_epoch().count());
    GameConfig cfg;

    // Keep cursor hidden during runs; ensure it shows on final exit
    atexit([]() { show_cursor(); cout << flush; });

    bool again = true;
    while (again) {
        again = play_once(cfg, rng); // returns true if user pressed R at game over
    }
    show_cursor();
    return 0;
}

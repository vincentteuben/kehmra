#include "match3.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "gems.h"

namespace match3 {
namespace {

constexpr int side = 8;
constexpr int cell = canvas_side / side;
constexpr int board_y = (height - canvas_side) / 2;
constexpr float animation_scale = cell / 72.0f;
static_assert(canvas_side % side == 0, "Board cells must divide the screen width");
constexpr uint64_t all_cells = UINT64_MAX;

enum class Phase { idle, swap, undo, burst, fall };

struct Game {
    uint8_t stones[side * side];
    uint8_t drop[side * side];
    uint32_t rng = 0x7d35ed11u;
    Phase phase = Phase::idle;
    uint64_t since = 0;
    uint64_t lit = 0;
    int from = -1, to = -1;
    int selected = -1, pressed = -1, press_x = 0, press_y = 0;
    uint8_t finger = 0;
    bool rebuild = false;
    bool dirty = true;
};

Game game;
const Output* output;
uint16_t* board_base;
uint32_t* gems_pixels;
constexpr uint64_t bit(int at) { return uint64_t{1} << at; }

int random_gem()
{
    uint32_t x = game.rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    game.rng = x;
    return x % gem_count;
}

uint64_t matches()
{
    uint64_t result = 0;
    for (int step : {1, side}) {
        for (int line = 0; line < side; ++line) {
            const int origin = step == 1 ? line * side : line;
            for (int a = 0; a < side;) {
                int b = a + 1;
                while (b < side && game.stones[origin + b * step] == game.stones[origin + a * step]) ++b;
                if (b - a >= 3) {
                    for (int i = a; i < b; ++i) result |= bit(origin + i * step);
                }
                a = b;
            }
        }
    }
    return result;
}

bool playable()
{
    for (int at = 0; at < side * side; ++at) {
        for (int step : {1, side}) {
            if ((step == 1 ? at % side : at / side) == side - 1) continue;
            if (game.stones[at] == game.stones[at + step]) continue;
            std::swap(game.stones[at], game.stones[at + step]);
            const bool valid = matches() != 0;
            std::swap(game.stones[at], game.stones[at + step]);
            if (valid) return true;
        }
    }
    return false;
}

void new_board()
{
    do {
        for (int at = 0; at < side * side; ++at) {
            int gem;
            do {
                gem = random_gem();
            } while ((at % side >= 2 && game.stones[at - 1] == gem && game.stones[at - 2] == gem)
                  || (at / side >= 2 && game.stones[at - side] == gem && game.stones[at - 2 * side] == gem));
            game.stones[at] = gem;
            game.drop[at] = side;
        }
    } while (!playable());
}

void gravity()
{
    for (int col = 0; col < side; ++col) {
        int dest = side - 1;
        for (int row = side - 1; row >= 0; --row) {
            const int at = row * side + col;
            if (game.lit & bit(at)) continue;
            const int target = dest * side + col;
            game.stones[target] = game.stones[at];
            game.drop[target] = dest - row;
            --dest;
        }
        for (int row = dest; row >= 0; --row) {
            const int at = row * side + col;
            game.stones[at] = random_gem();
            game.drop[at] = dest + 1;
        }
    }
}

void stage(Phase phase, uint64_t now)
{
    game.phase = phase;
    game.since = now;
    game.dirty = true;
}

void settle(uint64_t now)
{
    game.lit = matches();
    game.rebuild = !game.lit && !playable();
    if (game.rebuild) game.lit = all_cells;
    stage(game.lit ? Phase::burst : Phase::idle, now);
}

uint64_t duration()
{
    switch (game.phase) {
    case Phase::swap: return 230000;
    case Phase::undo: return 210000;
    case Phase::burst: return 360000;
    case Phase::fall: return 560000;
    default: return 1;
    }
}

void advance(uint64_t now)
{
    if (game.phase == Phase::idle || now - game.since < duration()) return;
    switch (game.phase) {
    case Phase::swap:
        std::swap(game.stones[game.from], game.stones[game.to]);
        game.lit = matches();
        stage(game.lit ? Phase::burst : Phase::undo, now);
        break;
    case Phase::undo:
        std::swap(game.stones[game.from], game.stones[game.to]);
        stage(Phase::idle, now);
        break;
    case Phase::burst:
        if (game.rebuild) {
            new_board();
            game.rebuild = false;
        } else {
            gravity();
        }
        stage(Phase::fall, now);
        break;
    case Phase::fall:
        settle(now);
        break;
    default: break;
    }
}

int cell_at(int x, int y)
{
    y -= board_y;
    if (x < 0 || y < 0 || x >= canvas_side || y >= canvas_side) return -1;
    return (y / cell) * side + x / cell;
}

void try_swap(int from, int to, uint64_t now)
{
    game.selected = game.pressed = -1;
    game.from = from;
    game.to = to;
    stage(Phase::swap, now);
}

void input_event(const touch_event_t& event, uint64_t now)
{
    if (game.phase != Phase::idle) return;
    if (event.type == TOUCH_DOWN) {
        if (game.pressed >= 0) return;
        const int at = cell_at(event.x, event.y);
        const int chosen = game.selected;
        if (at >= 0 && chosen >= 0 &&
            std::abs(at / side - chosen / side) + std::abs(at % side - chosen % side) == 1) {
            try_swap(chosen, at, now);
            return;
        }
        game.selected = at == chosen ? -1 : at;
        game.pressed = at;
        game.press_x = event.x;
        game.press_y = event.y;
        game.finger = event.id;
        game.dirty = true;
    } else if (game.pressed >= 0 && event.id == game.finger) {
        if (event.type == TOUCH_MOVE || event.type == TOUCH_UP) {
            const int dx = event.x - game.press_x, dy = event.y - game.press_y;
            if (std::abs(dx) >= cell / 3 || std::abs(dy) >= cell / 3) {
                int col = game.pressed % side, row = game.pressed / side;
                if (std::abs(dx) >= std::abs(dy)) col += dx > 0 ? 1 : -1;
                else row += dy > 0 ? 1 : -1;
                if (col >= 0 && col < side && row >= 0 && row < side) {
                    try_swap(game.pressed, row * side + col, now);
                }
            }
        }
        if (event.type == TOUCH_UP || event.type == TOUCH_CANCEL) game.pressed = -1;
    }
}

void jewel(int gem, float x, float y, float scale_x = 1, float scale_y = 1, int skew = 0)
{
    const int w = std::max(1, static_cast<int>(gem_side * scale_x + 0.5f));
    const int h = std::max(1, static_cast<int>(gem_side * scale_y + 0.5f));
    const int left = static_cast<int>(x + 0.5f) - w / 2;
    const int top = static_cast<int>(y + 0.5f) - h / 2;
    const uint32_t* image = gems_pixels + gem * gem_side * gem_side;
    for (int row = std::max(0, -top); row < std::min(h, canvas_side - top); ++row) {
        const uint32_t* src = image + (row * gem_side / h) * gem_side;
        const int lx = left + (row - h / 2) * skew / h;
        uint16_t* dst = output->canvas_pixels + (top + row) * canvas_side;
        const int end = std::min(w, canvas_side - lx);
        for (int col = std::max(0, -lx); col < end; ++col) {
            const uint32_t color = src[w == gem_side ? col : col * gem_side / w];
            const unsigned alpha = color >> 24;
            if (alpha == 255) dst[lx + col] = rgb565(color);
            else if (alpha) {
                const uint32_t base = scene_output::rgb888(dst[lx + col]);
                const uint32_t remaining = scene_output::blend_rgb(base, 0, alpha * 0x010101u);
                dst[lx + col] = rgb565((color & 0xffffffu) + remaining);
            }
        }
    }
}

void diamond(Surface& target, int x, int y, int radius, uint32_t color)
{
    for (int row = -radius; row <= radius; ++row) {
        const int half = radius - std::abs(row);
        target.drawFastHLine(x - half, y + row, 2 * half + 1, color);
    }
}

void backdrop()
{
    auto& screen = output->display;
    screen.startWrite();
    for (int y = 0; y < height; y += 16) {
        const int glow = std::max(0, 24 - std::abs(y - 550) / 29);
        screen.fillRect(0, y, width, 16, 0x080c20 + (glow << 8) + glow);
    }
    // Keep the frame above and below the board so it takes no horizontal space.
    for (int top : {board_y - 18, board_y + canvas_side}) {
        screen.fillRect(0, top, width, 18, 0x172b44);
        screen.drawFastHLine(0, top + 8, width, 0x33617b);
        for (int x : {14, width - 15}) {
            const int y = top + 8;
            diamond(screen, x, y, 7, 0xd8ad68);
            diamond(screen, x, y, 3, 0xffe4a0);
        }
    }
    for (int x : {124, 596}) screen.drawFastVLine(x, 60, board_y - 98, 0x223952);
    for (int x : {166, 554}) {
        const int start = board_y + canvas_side + 38;
        screen.drawFastVLine(x, start, height - 60 - start, 0x223952);
    }
    for (int y : {board_y / 2, height - board_y / 2}) {
        const bool crest = y < height / 2;
        screen.drawFastHLine(160, y, 400, 0x2a4662);
        diamond(screen, width / 2, y, crest ? 55 : 29, 0x345570);
        diamond(screen, width / 2, y, crest ? 52 : 26, 0x141d37);
        diamond(screen, width / 2, y, crest ? 29 : 13, 0x53a7af);
        diamond(screen, width / 2, y, crest ? 24 : 9, 0x255166);
        diamond(screen, width / 2 - 7, y - 10, 5, 0xaaf2df);
        for (int x : {192, 262, 458, 528}) diamond(screen, x, y, 4, 0x738399);
    }
    screen.endWrite();

    auto& tray = output->canvas;
    tray.fillRect(0, 0, canvas_side, canvas_side, 0x0b1325);
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            const uint32_t color = (x + y) % 2 ? 0x162941 : 0x1b304a;
            const int left = x * cell, top = y * cell;
            const int left_inset = x == 0 ? 0 : 1;
            const int right_inset = x == side - 1 ? 0 : 1;
            tray.fillRect(left + 3, top + 1, cell - 6, cell - 2, color);
            tray.fillRect(left + left_inset, top + 3, cell - left_inset - right_inset,
                          cell - 6, color);
            tray.drawFastHLine(left + 5, top + 2, cell - 10, color + 0x060811);
        }
    }
    std::memcpy(board_base, output->canvas_pixels, canvas_side * canvas_side * sizeof(uint16_t));
}

void draw(uint64_t now)
{
    auto& tray = output->canvas;
    std::memcpy(output->canvas_pixels, board_base, canvas_side * canvas_side * sizeof(uint16_t));
    if (game.selected >= 0) {
        const int x = game.selected % side * cell, y = game.selected / side * cell;
        tray.fillRect(x + 2, y + 2, cell - 4, cell - 4, 0x7fe0de);
        tray.fillRect(x + 5, y + 5, cell - 10, cell - 10, 0x294959);
    }

    const float t = std::min(1.0f, float(now - game.since) / duration());
    const bool swapping = game.phase == Phase::swap || game.phase == Phase::undo;
    for (int at = 0; at < side * side; ++at) {
        if (swapping && (at == game.from || at == game.to)) continue;
        const float x = at % side * cell + cell / 2;
        float y = at / side * cell + cell / 2;
        const int gem = game.stones[at];
        if (game.phase == Phase::burst && (game.lit & bit(at))) {
            const float size = t < 0.20f ? 1 + t * 0.7f : 1.14f * (1 - t) / 0.80f;
            jewel(gem, x, y, size, size);
            for (int p = 0; p < 6; ++p) {
                const float angle = p * 1.0472f + at * 0.73f;
                const float distance = (10 + t * (26 + p * 3)) * animation_scale;
                diamond(tray, static_cast<int>(x + std::cos(angle) * distance),
                        static_cast<int>(y + std::sin(angle) * distance + t * t * 26 * animation_scale),
                        static_cast<int>((1 - t) * 5 * animation_scale), p % 2 ? gem_color(gem) : 0xffebbe);
            }
        } else if (game.phase == Phase::fall && game.drop[at]) {
            const float landing = 0.48f + 0.056f * game.drop[at];
            const float f = std::min(1.0f, t / landing);
            const float settle_t = std::min(1.0f, std::max(0.0f, (t - landing) / (1 - landing)));
            const float squash = 0.14f * std::sin(3.14159f * settle_t) * (1 - settle_t);
            y -= (1 - f * f) * game.drop[at] * cell;
            y -= 6 * animation_scale * std::sin(3.14159f * settle_t);
            jewel(gem, x, y, 1 + squash, 1 - squash + 0.09f * f * (1 - f));
        } else {
            jewel(gem, x, y);
        }
    }
    if (swapping) {
        const float eased = t * t * (3 - 2 * t);
        const float arc = std::sin(3.14159f * t);
        const float travel = 13 * arc * animation_scale;
        const bool horizontal = game.from / side == game.to / side;
        const int a = game.phase == Phase::swap ? game.from : game.to;
        const int b = game.phase == Phase::swap ? game.to : game.from;
        const auto flipped = [&](int start, int end, int direction) {
            const float x = (start % side + (end % side - start % side) * eased) * cell + cell / 2;
            const float y = (start / side + (end / side - start / side) * eased) * cell + cell / 2;
            jewel(game.stones[start], x + (horizontal ? 0 : direction * travel),
                  y + (horizontal ? direction * travel : 0),
                  horizontal ? 1 - 0.64f * arc : 1 + 0.10f * arc,
                  horizontal ? 1 + 0.10f * arc : 1 - 0.64f * arc,
                  static_cast<int>(direction * 11 * arc * animation_scale));
        };
        flipped(b, a, 1);
        flipped(a, b, -1);
    }
    output->present_canvas(0, board_y);
    game.dirty = false;
}

} // namespace

bool start(const Output& target)
{
    output = &target;
    game = Game{};
    board_base = static_cast<uint16_t*>(output->allocate(canvas_side * canvas_side * sizeof(uint16_t)));
    gems_pixels = static_cast<uint32_t*>(output->allocate(gem_count * gem_side * gem_side * sizeof(uint32_t)));
    if (!board_base || !gems_pixels) {
        stop();
        return false;
    }
    for (int gem = 0; gem < gem_count; ++gem) {
        if (!raster_gem(gem, gems_pixels + gem * gem_side * gem_side)) {
            stop();
            return false;
        }
    }
    new_board();
    backdrop();
    return true;
}

void render(uint64_t time_us, const touch_t& touch)
{
    advance(time_us);
    touch_event_t event;
    while (touch.read_event(touch.context, &event)) input_event(event, time_us);
    if (game.dirty || game.phase != Phase::idle) draw(time_us);
}

void stop()
{
    std::free(board_base);
    std::free(gems_pixels);
    board_base = nullptr;
    gems_pixels = nullptr;
    output = nullptr;
}

} // namespace match3

#include "text_editor.h"
#include "kehmra.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace text_editor {
namespace {

constexpr int margin = 28;
constexpr int font_size = 30;
constexpr int line_height = 40;
constexpr int first_baseline = margin + 25;
constexpr int visible_lines = (height - 2 * margin) / line_height;
constexpr int text_width = width - 2 * margin;
constexpr int glyph_overhang = 2;
constexpr int caret_width = 2;
constexpr int caret_height = 32;
constexpr uint64_t blink_us = 500000;
constexpr uint32_t ink = 0xff000000u;
constexpr uint32_t blue = 0xff005cdbu;
constexpr uint32_t highlight = 0xffc7dfffu;

struct Position {
    Position(size_t row = 0, size_t column = 0) : row(row), column(column) {}
    size_t row, column;
};

bool operator<(Position a, Position b)
{
    return a.row < b.row || (a.row == b.row && a.column < b.column);
}

struct Selection {
    Position first, end;
    bool empty() const { return !(first < end); }
};

struct Document {
    std::vector<std::u32string> lines;
    Position caret, anchor;
    size_t top = 0;
    double left = 0, preferred_x = 0;
    bool has_preferred_x = false;
    int drag_id = -1;
    int pointer_x = 0, pointer_y = 0;
    bool dragging = false;
};

Document document;
Surface* display;
const Output* target;
uint64_t blink_start;
bool caret_visible;

double advance(const std::u32string& line, size_t index)
{
    const auto next = index + 1 < line.size() ? line[index + 1] : 0;
    return kehmra_glyph_advance(line[index], next, font_size);
}

Selection selection()
{
    if (document.caret < document.anchor) return {document.caret, document.anchor};
    return {document.anchor, document.caret};
}

double column_x(Position position)
{
    double x = 0;
    const auto& line = document.lines[position.row];
    for (size_t i = 0; i < position.column; ++i) x += advance(line, i);
    return x;
}

size_t column_at(const std::u32string& line, double x)
{
    double left = 0;
    for (size_t i = 0; i < line.size(); ++i) {
        const double step = advance(line, i);
        if (x < left + step / 2) return i;
        left += step;
    }
    return line.size();
}

void move_vertical(int direction)
{
    auto& caret = document.caret;
    if (direction < 0 && caret.row == 0) return;
    if (direction > 0 && caret.row + 1 == document.lines.size()) return;
    if (!document.has_preferred_x) {
        document.preferred_x = column_x(caret);
        document.has_preferred_x = true;
    }
    if (direction < 0) --caret.row;
    else ++caret.row;
    caret.column = column_at(document.lines[caret.row], document.preferred_x);
}

bool erase_selection()
{
    const auto range = selection();
    if (range.empty()) return false;
    auto& first = document.lines[range.first.row];
    if (range.first.row == range.end.row) {
        first.erase(range.first.column, range.end.column - range.first.column);
    } else {
        first.replace(range.first.column, std::u32string::npos,
                      document.lines[range.end.row], range.end.column, std::u32string::npos);
        document.lines.erase(document.lines.begin() + range.first.row + 1,
                             document.lines.begin() + range.end.row + 1);
    }
    document.caret = document.anchor = range.first;
    return true;
}

bool navigate(const keyboard_event_t& event)
{
    auto& caret = document.caret;
    const auto& line = document.lines[caret.row];
    const bool extend = event.modifiers & KEY_MOD_SHIFT;
    const auto range = selection();
    switch (event.key) {
    case KEY_SCAN_LEFT:
        if (!extend && !range.empty()) caret = range.first;
        else if (caret.column) --caret.column;
        else if (caret.row) caret.column = document.lines[--caret.row].size();
        break;
    case KEY_SCAN_RIGHT:
        if (!extend && !range.empty()) caret = range.end;
        else if (caret.column < line.size()) ++caret.column;
        else if (caret.row + 1 < document.lines.size()) {
            ++caret.row;
            caret.column = 0;
        }
        break;
    case KEY_SCAN_UP:
    case KEY_SCAN_DOWN:
        move_vertical(event.key == KEY_SCAN_UP ? -1 : 1);
        break;
    case KEY_SCAN_HOME:
        if (event.modifiers & KEY_MOD_CTRL) caret.row = 0;
        caret.column = 0;
        break;
    case KEY_SCAN_END:
        if (event.modifiers & KEY_MOD_CTRL) caret.row = document.lines.size() - 1;
        caret.column = document.lines[caret.row].size();
        break;
    default:
        return false;
    }
    if (event.key != KEY_SCAN_UP && event.key != KEY_SCAN_DOWN) document.has_preferred_x = false;
    if (!extend) document.anchor = caret;
    return true;
}

bool edit(const keyboard_event_t& event)
{
    auto& caret = document.caret;
    if (event.type == KEY_TEXT) {
        const uint32_t ch = event.codepoint;
        if (ch < 32 || ch == 127 || ch > 0x10ffff || (ch >= 0xd800 && ch <= 0xdfff)) return false;
        erase_selection();
        document.lines[caret.row].insert(caret.column++, 1, static_cast<char32_t>(ch));
        document.anchor = caret;
        document.has_preferred_x = false;
        return true;
    }
    if (event.type != KEY_DOWN) return false;
    if (event.key == KEY_SCAN_A && (event.modifiers & (KEY_MOD_CTRL | KEY_MOD_ALT | KEY_MOD_GUI)) == KEY_MOD_CTRL) {
        document.anchor = {};
        caret = {document.lines.size() - 1, document.lines.back().size()};
        document.has_preferred_x = false;
        return true;
    }
    if (navigate(event)) return true;

    switch (event.key) {
    case KEY_SCAN_ENTER:
    case KEY_SCAN_NUMPAD_ENTER: {
        erase_selection();
        auto& line = document.lines[caret.row];
        auto tail = line.substr(caret.column);
        line.erase(caret.column);
        ++caret.row;
        document.lines.insert(document.lines.begin() + caret.row, std::move(tail));
        caret.column = 0;
        break;
    }
    case KEY_SCAN_TAB:
        erase_selection();
        document.lines[caret.row].insert(caret.column, 4, U' ');
        caret.column += 4;
        break;
    case KEY_SCAN_BACKSPACE:
        if (erase_selection()) break;
        if (caret.column) {
            document.lines[caret.row].erase(--caret.column, 1);
        } else if (caret.row) {
            auto& previous = document.lines[caret.row - 1];
            caret.column = previous.size();
            previous += document.lines[caret.row];
            document.lines.erase(document.lines.begin() + caret.row);
            --caret.row;
        }
        break;
    case KEY_SCAN_DELETE: {
        if (erase_selection()) break;
        auto& line = document.lines[caret.row];
        if (caret.column < line.size()) {
            line.erase(caret.column, 1);
        } else if (caret.row + 1 < document.lines.size()) {
            line += document.lines[caret.row + 1];
            document.lines.erase(document.lines.begin() + caret.row + 1);
        }
        break;
    }
    default:
        return false;
    }
    document.anchor = caret;
    document.has_preferred_x = false;
    return true;
}

void reveal_caret()
{
    const auto caret = document.caret;
    if (caret.row < document.top) document.top = caret.row;
    if (caret.row - document.top >= visible_lines) document.top = caret.row - visible_lines + 1;
    const double x = column_x(caret);
    document.left = std::min(document.left, x);
    document.left = std::max(document.left, x - (text_width - caret_width));
}

void append_utf8(std::string& text, uint32_t ch)
{
    const auto push = [&](uint32_t byte) { text.push_back(static_cast<char>(byte)); };
    if (ch < 0x80) {
        push(ch);
        return;
    }
    if (ch < 0x800) push(0xc0 | (ch >> 6));
    else {
        if (ch < 0x10000) push(0xe0 | (ch >> 12));
        else {
            push(0xf0 | (ch >> 18));
            push(0x80 | ((ch >> 12) & 63));
        }
        push(0x80 | ((ch >> 6) & 63));
    }
    push(0x80 | (ch & 63));
}

void clear(uint32_t color)
{
    display->fillRect(0, 0, width, height, color & 0xffffffu);
}

void span(uint16_t x, uint16_t y, uint16_t count, uint32_t color)
{
    display->drawFastHLine(margin - glyph_overhang + x, y, count, color & 0xffffffu);
}

const video_t video{text_width + glyph_overhang, height, clear, nullptr, span, nullptr};

unsigned blend(unsigned background, unsigned foreground, unsigned mask)
{
    return (background * (255 - mask) + foreground * mask + 127) / 255;
}

void lcd_pixel(void* context, uint16_t x, uint16_t y, uint32_t color, uint32_t coverage)
{
    auto& pixel = static_cast<uint16_t*>(context)[y * width + margin - glyph_overhang + x];
    const unsigned r = blend((pixel >> 11) * 255 / 31, color >> 16, coverage >> 16);
    const unsigned g = blend((pixel >> 5 & 63) * 255 / 63, color >> 8 & 255, coverage >> 8 & 255);
    const unsigned b = blend((pixel & 31) * 255 / 31, color & 255, coverage & 255);
    pixel = static_cast<uint16_t>((r * 31 + 127) / 255 << 11 |
                                  (g * 63 + 127) / 255 << 5 |
                                  (b * 31 + 127) / 255);
}

void draw_line(const std::u32string& line, int baseline)
{
    // Send only the visible section to the renderer when a long line scrolls.
    double x = glyph_overhang - document.left;
    size_t first = 0;
    // Keep an extra em at either edge for glyphs whose ink overhangs the advance.
    while (first < line.size() && x + advance(line, first) <= -font_size) x += advance(line, first++);
    std::string utf8;
    double right = x;
    for (size_t i = first; i < line.size() && right < video.width + font_size; ++i) {
        append_utf8(utf8, line[i]);
        right += advance(line, i);
    }
    if (utf8.empty()) return;
    const auto status = kehmra_draw_string_lcd(video.width, height, static_cast<float>(x), baseline,
                                               font_size, ink, utf8.c_str(), lcd_pixel, target->canvas_pixels);
    if (status.code != K_OK) kehmra_draw_string(&video, static_cast<float>(x), baseline, font_size, ink, utf8.c_str());
}

void draw_box(float x, float y, float w, float h, uint32_t color)
{
    x += glyph_overhang;
    std::array<uint8_t, 23> program{K_FILL_COLOR};
    for (unsigned byte = 0; byte < 4; ++byte) program[1 + byte] = static_cast<uint8_t>(color >> (8 * byte));
    program[5] = K_DRAW_RECT;
    size_t offset = 6;
    for (const float value : {x, y, w, h}) {
        uint32_t bits;
        std::memcpy(&bits, &value, sizeof bits);
        for (unsigned byte = 0; byte < 4; ++byte) {
            program[offset++] = static_cast<uint8_t>(bits >> (8 * byte));
        }
    }
    program[offset] = K_END;
    kehmra_execute(&video, program.data(), program.size());
}

void draw_selection(Selection range, size_t row, int baseline)
{
    if (range.empty() || row < range.first.row || row > range.end.row) return;
    const double start = row == range.first.row ? column_x(range.first) : 0;
    // Include a visible space for each selected line break.
    const double end = row == range.end.row ? column_x(range.end)
        : column_x({row, document.lines[row].size()}) + kehmra_glyph_advance(U' ', 0, font_size);
    const double left = std::max(0.0, start - document.left);
    const double right = std::min(double(text_width), end - document.left);
    if (left < right) {
        draw_box(static_cast<float>(left), baseline - 25, static_cast<float>(right - left),
                 line_height, highlight);
    }
}

void draw()
{
    display->startWrite();
    const uint8_t background[] = {K_CLEAR, 0xff, 0xff, 0xff, 0xff, K_END};
    kehmra_execute(&video, background, sizeof background);
    const size_t bottom = std::min(document.lines.size(), document.top + visible_lines);
    const auto range = selection();
    int baseline = first_baseline;
    for (size_t row = document.top; row < bottom; ++row, baseline += line_height) {
        draw_selection(range, row, baseline);
        draw_line(document.lines[row], baseline);
    }
    if (caret_visible) {
        const auto caret = document.caret;
        const int row = static_cast<int>(caret.row - document.top);
        draw_box(static_cast<float>(column_x(caret) - document.left), first_baseline + row * line_height - 24,
                 caret_width, caret_height, blue);
    }
    display->endWrite();
    target->present_canvas(0, 0);
}

bool point(const touch_event_t& event)
{
    const bool begin = event.type == TOUCH_DOWN;
    if (begin) {
        if (document.drag_id >= 0) return false;
        document.drag_id = event.id;
        document.dragging = false;
    } else if (document.drag_id != event.id) {
        return false;
    }
    const bool end = event.type == TOUCH_UP || event.type == TOUCH_CANCEL;
    if (end) document.drag_id = -1;
    if (event.type == TOUCH_CANCEL) return true;
    if (!begin) {
        const int distance = std::abs(int(event.x) - document.pointer_x)
                           + std::abs(int(event.y) - document.pointer_y);
        // A little motion during a tap should not start a selection.
        if (distance <= (document.dragging ? 0 : 3)) return end;
        document.dragging = true;
    }
    document.pointer_x = event.x;
    document.pointer_y = event.y;
    const int view_row = std::min(visible_lines - 1, std::max(0, int(event.y) - margin) / line_height);
    const size_t row = std::min(document.top + view_row, document.lines.size() - 1);
    const size_t column = column_at(document.lines[row], int(event.x) - margin + document.left);
    document.caret = {row, column};
    if (begin) document.anchor = document.caret;
    document.has_preferred_x = false;
    return true;
}

} // namespace

bool start(const Output& output)
{
    if (!output.canvas_pixels || !output.present_canvas) return false;
    target = &output;
    display = &output.canvas;
    document = {};
    document.lines.emplace_back();
    blink_start = 0;
    caret_visible = true;
    draw();
    return true;
}

bool render(uint64_t time_us, const touch_t& touch, const keyboard_t& keyboard)
{
    bool dirty = false;
    touch_event_t pointer;
    while (touch.read_event(touch.context, &pointer)) dirty |= point(pointer);
    keyboard_event_t event;
    while (keyboard.read_event(keyboard.context, &event)) {
        if (event.type == KEY_DOWN && event.key == KEY_SCAN_ESCAPE) return false;
        if (edit(event)) {
            document.drag_id = -1;
            dirty = true;
        }
    }
    if (dirty) {
        reveal_caret();
        blink_start = time_us;
    }
    const bool visible = document.drag_id >= 0 || ((time_us - blink_start) / blink_us) % 2 == 0;
    if (dirty || visible != caret_visible) {
        caret_visible = visible;
        draw();
    }
    return true;
}

void stop()
{
    document = {};
    display = nullptr;
    target = nullptr;
}

} // namespace text_editor

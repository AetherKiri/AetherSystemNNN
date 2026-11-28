#include "emberfall/sdl_presentation.hpp"
#include <algorithm>

namespace emberfall::sdl {
namespace {
size_t End(const std::string &text, size_t i) {
    ++i;
    while (i < text.size() && (uint8_t(text[i]) & 0xc0) == 0x80)
        ++i;
    return i;
}
} // namespace
void Presentation::ParseDialogueMarkup(std::string &message, bool single,
                                       std::vector<Annotation> &annotations) const {
    if (message.find('#') == message.npos)
        return;
    const std::string ruby = single ? "[" : "［", emphasis = single ? "." : "強", close = single ? "]" : "］";
    const bool show = game_config_.integer("rubiFlag", 0) != 0 && game_config_.integer("rubiPercent", 40) > 0;
    std::string out;
    std::vector<size_t> line;
    for (size_t i = 0; i < message.size();) {
        const auto match = [&](size_t offset, const std::string &key) {
            return message.compare(offset, key.size(), key) == 0;
        };
        if (message[i] == '#' && i + 1 < message.size()) {
            if (match(i + 1, close)) {
                i += 1 + close.size();
                continue;
            }
            const bool marks = match(i + 1, emphasis);
            if (marks || match(i + 1, ruby)) {
                size_t pos = i + 1 + (marks ? emphasis.size() : ruby.size());
                unsigned count = 1;
                if (!marks && pos < message.size()) {
                    auto digit = message.substr(pos, End(message, pos) - pos);
                    const std::string digits = "１２３４５６７８９";
                    auto full = digits.find(digit);
                    count = digit.size() == 1 && digit[0] >= '1' && digit[0] <= '9' ? unsigned(digit[0] - '0')
                            : digit.size() == 3 && full != digits.npos              ? unsigned(full / 3 + 1)
                                                                                    : 0;
                    pos += digit.size();
                }
                const auto end = message.find(close, pos);
                if (count && end != message.npos && end > pos && end - pos <= 400 &&
                    message.find('\n', pos) >= end) {
                    size_t label_length = 0;
                    for (size_t k = pos; k < end; k = End(message, k))
                        ++label_length;
                    if (label_length >= 100) {
                        line.push_back(out.size());
                        out += message[i++];
                        continue;
                    }
                    if (marks)
                        count = unsigned(label_length);
                    if (show && count && count <= line.size())
                        annotations.push_back(
                            {line[line.size() - count], out.size(), message.substr(pos, end - pos), marks});
                    i = end + close.size();
                    continue;
                }
            }
        }
        const auto end = End(message, i);
        if (message[i] == '\n')
            line.clear();
        else
            line.push_back(out.size());
        out.append(message, i, end - i);
        i = end;
    }
    message = std::move(out);
}

render::Point Presentation::DrawDialogueText(SDL_Surface *dst, const std::string &line, size_t visible, int x,
                                             int y, int right, int size, int dx, int dy, int spacing,
                                             SDL_Color ink, SDL_Color shade,
                                             const std::vector<Annotation> &annotations) {
    SDL_Rect saved;
    SDL_GetClipRect(dst, &saved);
    const SDL_Rect clip{0, 0, std::clamp(right, 1, dst->w), dst->h};
    SDL_SetClipRect(dst, &clip);
    int px = x, py = y, row = 0;
    struct Glyph {
        size_t byte;
        int x, y, width;
    };
    std::vector<Glyph> positions;
    auto draw = [&](const std::string &value, int at_x, int at_y, int font) {
        Text(dst, value, at_x + 1, at_y + 1, font, dst->w * 2, shade);
        Text(dst, value, at_x, at_y, font, dst->w * 2, ink);
    };
    // Shape complete runs together; individual cells are needed only for wrapping, ruby and tracking.
    std::string run;
    int start = x;
    auto flush = [&] {
        if (!run.empty()) {
            draw(run, start, py, size);
            run.clear();
        }
    };
    TTF_SetFontSize(font_, size);
    for (size_t i = 0; i < line.size() && i < visible;) {
        const size_t end = End(line, i);
        if (line[i] == '\n') {
            flush();
            ++row;
            px = std::clamp(x + row * dx, 0, right - 1);
            py += dy;
            i = end;
            continue;
        }
        auto glyph = line.substr(i, end - i);
        int width = 0, height = 0;
        TTF_SizeUTF8(font_, glyph.c_str(), &width, &height);
        if (px > std::clamp(x + row * dx, 0, right - 1) && px + width > right) {
            flush();
            px = std::clamp(x + row * dx, 0, right - 1);
            py += dy;
        }
        if (!annotations.empty())
            positions.push_back({i, px, py, width});
        if (run.empty())
            start = px;
        run += glyph;
        if (spacing)
            flush();
        px += width + spacing;
        i = end;
    }
    flush();
    const int ruby_size =
        std::clamp(size * std::clamp(game_config_.integer("rubiPercent", 40), 0, 200) / 100, 1, 144);
    const int ruby_y = std::clamp(game_config_.integer("rubiDeltaY", 0), -256, 256) - ruby_size;
    ink = {Uint8(std::clamp(game_config_.integer("rubiColorR", 255), 0, 255)),
           Uint8(std::clamp(game_config_.integer("rubiColorG", 255), 0, 255)),
           Uint8(std::clamp(game_config_.integer("rubiColorB", 255), 0, 255)), 255};
    for (const auto &a : annotations) {
        if (a.end > visible)
            continue;
        auto first = std::lower_bound(positions.begin(), positions.end(), a.first,
                                      [](const Glyph &g, size_t byte) { return g.byte < byte; });
        auto last = std::lower_bound(first, positions.end(), a.end,
                                     [](const Glyph &g, size_t byte) { return g.byte < byte; });
        if (first == last)
            continue;
        if (a.emphasis) {
            size_t label = 0;
            for (auto g = first; g != last && label < a.label.size(); ++g) {
                auto end = End(a.label, label);
                draw(a.label.substr(label, end - label), g->x + (g->width - ruby_size) / 2, g->y + ruby_y,
                     ruby_size);
                label = end;
            }
        } else {
            TTF_SetFontSize(font_, ruby_size);
            int width = 0, height = 0;
            TTF_SizeUTF8(font_, a.label.c_str(), &width, &height);
            const auto &tail = *(last - 1);
            draw(a.label, first->x + std::max(0, (tail.x + tail.width - first->x - width) / 2), first->y + ruby_y,
                 ruby_size);
        }
    }
    SDL_SetClipRect(dst, &saved);
    return {px, py};
}
} // namespace emberfall::sdl

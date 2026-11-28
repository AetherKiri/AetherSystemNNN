#include "emberfall/sdl_presentation.hpp"
#include "nnn/runtime_text.hpp"
#include <SDL.h>
#include <algorithm>
#include <stdexcept>
#include <sstream>

namespace emberfall::sdl {
namespace {
namespace gfx = emberfall::render;
using Bitmap = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>;

Bitmap Wrap(void *pixels, int w, int h, bool rgba) {
    int depth = rgba ? 32 : 24;
    Bitmap bitmap(SDL_CreateRGBSurfaceWithFormatFrom(pixels, w, h, depth, w * (depth / 8),
        rgba ? SDL_PIXELFORMAT_RGBA32 : SDL_PIXELFORMAT_RGB24), SDL_FreeSurface);
    if (!bitmap) throw std::runtime_error(SDL_GetError());
    return bitmap;
}

void BlitPlane(SDL_Surface *dst, const gfx::Texture &texture, Rect source, int x, int y, int opacity) {
    const auto &pixels = texture.pixels;
    if (pixels.rgba.empty() || opacity <= 0)
        return;
    auto bitmap = Wrap(const_cast<uint8_t *>(pixels.rgba.data()), pixels.width, pixels.height, true);
    SDL_SetSurfaceBlendMode(bitmap.get(), SDL_BLENDMODE_BLEND);
    SDL_SetSurfaceAlphaMod(bitmap.get(), Uint8((std::clamp(opacity, 0, 100) * 255 + 50) / 100));
    SDL_Rect clip{source.x - texture.content.x, source.y - texture.content.y, source.width, source.height};
    SDL_Rect at{x, y, 0, 0};
    SDL_BlitSurface(bitmap.get(), &clip, dst, &at);
}

SDL_Color Color(const Config &cfg, const std::string &prefix, SDL_Color fallback = {255, 255, 255, 255}) {
    auto channel = [&](const char *suffix, int value) {
        return Uint8(std::clamp(cfg.integer(prefix + suffix, value), 0, 255));
    };
    return {channel("R", fallback.r), channel("G", fallback.g), channel("B", fallback.b), 255};
}

std::string Field(const Config &config, const std::string &key, std::string_view fallback = {}) {
    return std::string(config.field(key).value_or(fallback));
}
} // namespace

std::shared_ptr<const gfx::Texture> SystemTexture(GameSession &game, std::string name) {
    if (name.empty()) return {};
    if (name.find_first_of("/\\") == std::string::npos) name = "sys/" + name;
    try { return game.ui_texture(name); }
    catch (const std::runtime_error &) { return {}; } // Optional UI assets have text fallbacks.
}

Presentation::Presentation(const std::filesystem::path &root, const std::string &font)
    : text(root), title_(Config::menu(nnn::game_config::read(root, "init", "title.xtx"))),
      window_(Config::menu(nnn::game_config::read(root, "init", "messageWindow.xtx"))),
      print_(Config::menu(nnn::game_config::read(root, "init", "printmessage.xtx"))),
      game_config_(Config::menu(nnn::game_config::read(root, "init", "game.xtx"))),
      cursor_(Config::menu(nnn::game_config::read(root, "init", "messageCursor.xtx"))) {
    if (TTF_Init() < 0) throw std::runtime_error(TTF_GetError());
    font_ = TTF_OpenFont(font.c_str(), 24);
    if (!font_) {
        const std::string error = std::string("SystemNNN default_font: ") + TTF_GetError();
        TTF_Quit();
        throw std::runtime_error(error);
    }
    auto names = nnn::game_config::read(root, "spt", "namecol.xtx");
    std::istringstream rows(text.Decode(names));
    for (std::string line; std::getline(rows, line);) {
        std::istringstream fields(line);
        std::vector<std::string> parts;
        for (std::string part; fields >> part;)
            parts.push_back(std::move(part));
        if (parts.size() < 4 || parts[0][0] == '@' || parts[0].rfind("//", 0) == 0)
            continue;
        const size_t n = parts.size() - 3;
        std::string name = parts[0];
        for (size_t i = 1; i < n; ++i)
            name += " " + parts[i];
        SDL_Color ink{0, 0, 0, 255};
        Uint8 *channels[] = {&ink.r, &ink.g, &ink.b};
        bool valid = true;
        for (size_t i = 0; i < 3; ++i) {
            int v = 0;
            auto &field = parts[n + i];
            auto parsed = std::from_chars(field.data(), field.data() + field.size(), v);
            if (parsed.ec != std::errc{} || parsed.ptr != field.data() + field.size()) {
                valid = false;
                break;
            }
            *channels[i] = Uint8(v);
        }
        if (valid)
            speaker_colors_.emplace(std::move(name), ink);
    }
    compositor_.mailbox()->set_attached(true);
}

Presentation::~Presentation() {
    TTF_CloseFont(font_);
    TTF_Quit();
}

void Presentation::Text(SDL_Surface *target, const std::string &value, int x, int y, int size, int wrap, SDL_Color color) {
    if (value.empty() || wrap <= 0) return;
    if (TTF_SetFontSize(font_, std::clamp(size, 1, 144)) < 0)
        throw std::runtime_error(TTF_GetError());
    Bitmap bitmap(TTF_RenderUTF8_Blended_Wrapped(font_, value.c_str(), color, wrap), SDL_FreeSurface);
    if (!bitmap) throw std::runtime_error(TTF_GetError());
    SDL_Rect dst{x,y,0,0};
    SDL_BlitSurface(bitmap.get(), nullptr, target, &dst);
}

void Presentation::Label(Surface &surface, const std::string &value, int x, int y, int size, SDL_Color color,
                         int width) {
    auto target = Wrap(surface.rgb.data(), surface.width, surface.height, false);
    const int wrap = width > 0 ? width : int(surface.width) - x;
    Text(target.get(), value, x+1, y+1, size, wrap, {0,0,0,255});
    Text(target.get(), value, x, y, size, wrap, color);
}

size_t Presentation::FittingText(const std::string &line, int size, int width, int spacing) {
    if (line.empty())
        return 0;
    TTF_SetFontSize(font_, size);
    int pixels = 0;
    size_t end = 0;
    while (end < line.size()) {
        size_t next = end + 1;
        while (next < line.size() && (uint8_t(line[next]) & 0xc0) == 0x80)
            ++next;
        int w = 0, h = 0;
        TTF_SizeUTF8(font_, line.substr(end, next - end).c_str(), &w, &h);
        if (end && pixels + w > width)
            break;
        end = next;
        pixels += w + spacing;
    }
    return end;
}

void Presentation::StartTitle(GameSession &game) {
    title_elapsed_ = 0;
    title_frame_ = 0;
    const int fade = title_.integer("enterFadeInType", 0);
    title_fade_ =
        (fade == -1 || (fade >= 1 && fade <= 96)) ? std::clamp(title_.integer("enterFadeInTime", 10), 0, 1000) : 0;
    title_wait_ = std::clamp(title_.integer("menuStartWaitTime", 0), 0, 1000);
    title_reveal_ = std::clamp(title_.integer("menuStartEffectTime", 0), 0, 1000);
    title_effect_ = title_.integer("menuStartEffectType", 0);
    period_ = std::max(1, game.shared_config_snapshot().default_frame_ms);
    title_script_ = title_.integer("backScriptFlag", 0) ? Field(title_, "backScriptName") : "";
    title_loop_ = title_.integer("backScriptLoopFlag", 0) != 0;
    game.start_ui_background(title_script_, int(nnn::RuntimeMode::Title));
    if (!title_script_.empty()) game.step_ui_background({}, title_loop_);
    else {
        title_image_ = SystemTexture(game, Field(title_, "filenameBG", "title_bg"));
        title_surface_ = game.surface();
        if (title_image_) gfx::paint_texture(title_surface_, *title_image_,
            {0, 0, title_image_->canvas_width, title_image_->canvas_height}, {0, 0});
    }
    const int music = game.shared_config_snapshot().title_bgm_number;
    if (music > 0) game.audio().play_menu_music(music, title_.integer("bgmLoop", 0), title_.integer("bgmVolume", 0),
        title_.integer("bgmFadeInTime", -1), title_.integer("bgmRestartFlag", 1) != 0);
}

void Presentation::UpdateTitle(GameSession &game, const emberfall::scene::InputState &input, uint32_t ms) {
    const auto before = title_elapsed_;
    title_elapsed_ += ms;
    title_frame_ = int(std::min<uint64_t>(title_elapsed_ / period_, title_fade_ + title_wait_ + title_reveal_));
    const auto fade_end = uint64_t(title_fade_) * period_;
    if (!title_script_.empty() && title_elapsed_ >= fade_end)
        game.tick_ui_background(input, title_loop_, uint32_t(title_elapsed_ - std::max(before, fade_end)));
}

void Presentation::SkipTitleEntrance() {
    if (title_frame_ < title_fade_ && !title_.integer("enterFadeInSkipOkFlag", 1))
        return;
    title_frame_ = title_fade_ + title_wait_ + title_reveal_;
    title_elapsed_ = uint64_t(title_frame_) * period_;
}
const Surface &Presentation::TitleSurface(GameSession &game) {
    return title_script_.empty() ? title_surface_ : game.surface();
}

std::vector<Button> Presentation::Rows(const std::vector<std::string> &labels, unsigned width, unsigned height) const {
    std::vector<Button> buttons;
    const int h = std::min(int(height) / (int(labels.size()) + 2), std::max(32, int(height) / 12));
    const int x = int(width) / 6;
    int y = (int(height) - h * int(labels.size())) / 2;
    for (const auto &label : labels) {
        buttons.push_back({{x, y, int(width) - x * 2, h - 2}, label, int(buttons.size())});
        y += h;
    }
    return buttons;
}

void PaintButtonArt(Surface &, const Button &, int, uint64_t, int, int);

void Presentation::PaintButtons(Surface &surface, const std::vector<Button> &buttons, int selection, int pressed,
                                bool title) {
    auto target = Wrap(surface.rgb.data(), surface.width, surface.height, false);
    int reveal = 100;
    if (title && (title_wait_ || title_reveal_)) {
        const int frame = title_frame_ - title_fade_ - title_wait_;
        reveal = frame < 0 ? 0 : title_reveal_ ? std::min(100, frame * 100 / title_reveal_) : 100;
    }
    for (size_t i = 0; i < buttons.size(); ++i) {
        const auto &b = buttons[i];
        const auto r = b.bounds;
        if (b.hit_only || !reveal || r.width <= 0 || r.height <= 0)
            continue;
        bool selected = b.enabled && i == size_t(selection);
        if (b.art) {
            const int state = !b.enabled ? 3 : int(i) == pressed ? 2 : selected ? 1 : 0;
            PaintButtonArt(surface, b, state, button_ms_ / period_, reveal, title_effect_);
        } else {
            gfx::paint_rectangle(surface, r, selected ? std::array<int,3>{54,75,110} : std::array<int,3>{18,20,28}, 88);
            Text(target.get(), b.text, r.x + 12, r.y + 2, std::min(32, r.height * 2 / 3), r.width - 24);
        }
    }
    if (title && title_frame_ < title_fade_) {
        auto color = Color(title_, "enterFadeInColor", {0, 0, 0, 255});
        gfx::paint_rectangle(surface, {0, 0, int(surface.width), int(surface.height)}, {color.r, color.g, color.b},
                             (title_fade_ - title_frame_) * 100 / title_fade_);
    }
}

void Presentation::ResetStory() {
    sequence_ = UINT64_MAX;
    compositor_.reset_present_state();
    plane_key_.reset();
}

std::shared_ptr<const gfx::Texture> Presentation::WindowTexture(GameSession &game, bool name, int script, int font) const {
    const int variants = std::clamp(window_.integer("windowNumberConfig", 1), 1, 16);
    const int scripts = std::clamp(window_.integer("windowNumberScript", 1), 1, 16);
    const int fonts = std::clamp(window_.integer("windowNumberFontSizeType", 1), 1, 256 / (variants * scripts));
    const int variant = std::clamp(game.runtime()->message_window(), 0, variants - 1) + 1;
    script = std::clamp(script, 0, scripts - 1) + 1;
    font = std::clamp(font, 0, fonts - 1);
    const std::string prefix = name ? "filenameNameWindow" : "filenameWindow";
    std::string key = prefix + std::to_string(scripts > 1 ? script : variant);
    if (scripts > 1 && variants > 1) key += "_" + std::to_string(variant);
    if (font > 0) key += "_Font" + std::to_string(font);
    return SystemTexture(game, Field(window_, key, Field(window_, prefix, name ? "ta_namewin" : "ta_meswin")));
}

void Presentation::UpdatePlane(GameSession &game, const emberfall::scene::PlaneKey &key, uint32_t elapsed) {
    const auto &d = game.state().dialogue;
    const auto cfg = game.shared_config_snapshot();
    const bool dialogue = game.state().wait == emberfall::scene::Wait::Dialogue;
    const bool new_line = sequence_ != d.sequence;
    if (new_line) {
        sequence_ = d.sequence;
        body_ = text.Decode(d.display_bytes);
        body_.erase(std::remove(body_.begin(), body_.end(), '\r'), body_.end());
        speaker_.clear();
        name_window_ = false;
        const bool print =
            d.layout_command == 0x22220001 || game.draw_message() == scene::DrawMessage::RetainedMessage;
        if (print && !game.dialogue_visuals().cutin) {
            const auto end = body_.find('\n');
            const auto first = body_.substr(0, end);
            const bool automatic = print_.integer("autoNameWindowFlag", 0) != 0;
            name_window_ = automatic && speaker_colors_.count(first) != 0;
            if (print_.integer("nameFlag", 1) && (!automatic || name_window_)) {
                speaker_ = first;
                body_ = end == std::string::npos ? "" : body_.substr(end + 1);
            }
        }
        if (!body_.empty() && body_.back() == '\n')
            body_.pop_back();
        annotations_.clear();
        ParseDialogueMarkup(body_, cfg.code_byte == 1, annotations_);
        cursor_ms_ = 0;
        cursor_phase_ = -1;
        glyph_ends_.assign(1, 0);
        for (size_t i = 0; i < body_.size();) {
            size_t begin = i++;
            while (i < body_.size() && (uint8_t(body_[i]) & 0xc0) == 0x80) ++i;
            if (body_[begin] == '\n') glyph_ends_.back() = i;
            else glyph_ends_.push_back(i);
        }
    }
    if (dialogue) {
        if (new_line || !plane_key_ || (*plane_key_)[0] != key[0])
            game.set_text_length(static_cast<unsigned>(glyph_ends_.size() - 1));
        game.text_characters(elapsed);
    }
    const bool show_text = dialogue || game.draw_message() == scene::DrawMessage::RetainedMessage;
    const unsigned visible = dialogue ? game.visible_text() : static_cast<unsigned>(glyph_ends_.size() - 1);
    const bool long_print =
        d.layout_command == 0x22220002 || game.draw_message() == scene::DrawMessage::LongBackground;
    const bool waiting = dialogue && game.text_complete() && game_config_.integer("messageCursorCreateFlag", 1);
    const int kind = (game.get_system_parameter(nnn::NNNPARAM_AUTOMODE) ? 1 : 0) + (long_print ? 2 : 0);
    const auto suffix = std::to_string(kind + 1);
    auto cursorValue = [&](const std::string &field, int fallback) {
        return cursor_.integer(field + suffix, cursor_.integer(field + "1", fallback));
    };
    const int speed = std::clamp(cursorValue("animeSpeed", 1), 1, 1000);
    const int count = std::clamp(cursorValue("animePattern", 1), 1, 256);
    const bool reverse = cursorValue("animeReverse", 0) != 0;
    const int cycle = reverse ? std::max(1, 2 * (count - 1)) : count;
    if (waiting)
        cursor_ms_ += elapsed;
    else
        cursor_ms_ = 0;
    const auto frame = cursor_ms_ / std::max(1U, game.frame_ms());
    int pattern = int(frame / speed % cycle);
    if (pattern >= count)
        pattern = cycle - pattern;
    const int alphaFrom = std::clamp(cursorValue("percentStart", 100), 0, 100),
              alphaTo = std::clamp(cursorValue("percentEnd", 100), 0, 100);
    const int duration = std::clamp(cursorValue("percentLoop", 1), 1, 10000);
    const bool ping = cursorValue("percentReverse", 1) != 0;
    int alphaFrame = int(frame % (ping ? 2 * duration : duration));
    if (alphaFrame > duration)
        alphaFrame = 2 * duration - alphaFrame;
    const int alpha = alphaFrom + (alphaTo - alphaFrom) * alphaFrame / duration;
    const int phase = waiting ? ((kind * 256 + pattern) * 101 + alpha) : -1;
    if (!new_line && plane_key_ && *plane_key_ == key && visible_ == visible && phase == cursor_phase_)
        return;
    visible_ = visible;
    cursor_phase_ = phase;
    const int w = cfg.screen_width, h = cfg.screen_height;
    std::vector<uint8_t> plane(size_t(w) * h * 4);
    auto target = Wrap(plane.data(), w, h, true);
    auto drawWindow = [&](bool name) {
        const auto art = WindowTexture(game, name, d.window_type, d.font_type);
        if (!art)
            return false;
        const int x = window_.integer(name ? "namePrintX" : "printX", 0);
        const int y = window_.integer(name ? "namePrintY" : "printY", name ? 200 : 300);
        const int width = std::clamp(window_.integer(name ? "nameSizeX" : "sizeX", 640), 1, w);
        const int height = std::clamp(window_.integer(name ? "nameSizeY" : "sizeY", name ? 100 : 180), 1, h);
        const int layers = window_.integer(name ? "notTransNameWindowUse" : "notTransWindowUse", 0);
        if (layers & 2)
            BlitPlane(target.get(), *art, {0, height * ((layers & 1) ? 2 : 1), width, height}, x, y, 100);
        BlitPlane(target.get(), *art, {0, 0, width, height}, x, y, cfg.window_opacity_percent);
        if (layers & 1)
            BlitPlane(target.get(), *art, {0, height, width, height}, x, y, 100);
        return true;
    };
    const int fontType = std::clamp(d.font_type, 0, std::clamp(print_.integer("fontSizeTypeNumber", 0), 0, 63));
    const auto tag = fontType ? "ByFontSizeType" + std::to_string(fontType) : "";
    auto layout = [&](const std::string &field, int fallback) {
        return print_.integer(field + tag, print_.integer(field, fallback));
    };
    const int original = std::clamp(layout("fontSize", cfg.message_font_size), 1, 72);
    // PlayerSettings applies its 85% reading size to the body only.
    const int size = std::max(1, (original * 85 + 50) / 100);
    const int x = long_print ? cfg.lprint_x : layout("printX", cfg.print_x);
    const int y = long_print ? cfg.lprint_y : layout("printY", cfg.print_y);
    if (d.window_visible && !long_print) {
        if (!drawWindow(false)) {
            SDL_Rect area{0, std::max(0, y - original * 2), w, h};
            SDL_FillRect(target.get(), &area, SDL_MapRGBA(target->format, 0, 0, 0, 155));
        }
        if (show_text && name_window_ && window_.integer("nameWindowFlag", 0))
            drawWindow(true);
    }
    const bool read = game.runtime()->is_read(d.message_id) &&
                      game.get_system_parameter(nnn::NNNPARAM_CHANGEREADMESSAGECOLORSWITCH);
    const auto ink = read ? Color(print_, "readMessageColor", Color(print_, "color")) : Color(print_, "color");
    const int weight = game_config_.integer("fontWeight", 700);
    TTF_SetFontStyle(font_, weight >= 600 ? TTF_STYLE_BOLD : TTF_STYLE_NORMAL);
    const int deltaX = long_print ? cfg.lnext_x : layout("nextX", cfg.next_x);
    const int deltaY = std::max(1, long_print ? cfg.lnext_y : layout("nextY", cfg.next_y));
    int right = std::max(x + 1, w - std::min(80, w / 4));
    for (const auto &button : StoryButtons(game)) {
        const auto r = button.bounds;
        if (button.value != int(StoryControl::FilmSkip) && r.x > x + 80 && r.y < h && r.y + r.height > y)
            right = std::min(right, r.x - 8);
    }
    render::Point anchor{x, y};
    if (show_text)
        anchor = DrawDialogueText(target.get(), body_,
                                  glyph_ends_.at(std::min<size_t>(visible, glyph_ends_.size() - 1)), x, y, right,
                                  size, deltaX, deltaY, layout("space", 0), ink, {0, 0, 0, 255}, annotations_);
    if (show_text && !speaker_.empty() && !long_print) {
        const int font = std::clamp(print_.integer("nameFontSize", 20), 1, 72);
        const int gap = fontType                                      ? layout("nameSpace", 1)
                        : print_.integer("fontSizeTypeNumber", 0) > 0 ? 1
                                                                      : print_.integer("nameSpace", 1);
        const auto letters =
            std::count_if(speaker_.begin(), speaker_.end(), [](unsigned char c) { return (c & 0xc0) != 0x80; });
        const auto alignment = print_.integer("nameCenterFlag", 1);
        int nx = layout("nameX", cfg.print_x - cfg.next_x);
        if (alignment)
            nx += std::max(0, print_.integer("nameLengthMax", 5) - int(letters)) *
                  ((cfg.code_byte == 1 ? font / 2 : font) + gap) / (alignment == 1 ? 2 : 1);
        const auto it = speaker_colors_.find(speaker_);
        auto nameInk = it != speaker_colors_.end() ? it->second : Color(print_, "nameColor");
        if (read)
            nameInk = Color(print_, "readNameColor", nameInk);
        DrawDialogueText(target.get(), speaker_, speaker_.size(), nx, layout("nameY", cfg.print_y - cfg.next_y), w,
                         font, 0, font, gap, nameInk, Color(print_, "nameShadeColor", {0, 0, 0, 255}), {});
    }
    TTF_SetFontStyle(font_, TTF_STYLE_NORMAL);
    if (waiting) {
        const int ns = std::clamp(cursor_.integer("cursorNumberScript", 1), 1, 64),
                  nc = std::clamp(cursor_.integer("cursorNumberConfig", 1), 1, 64);
        const auto keyName = "filenameCursor" + suffix;
        std::string name = Field(cursor_, keyName, Field(cursor_, "filenameCursor1", "mes_cur"));
        if (ns > 1 || nc > 1) {
            const int s = std::clamp(game.state().script_cursor, 0, ns - 1) + 1,
                      c = std::clamp(game.runtime()->cursor_variants()[0], 0, nc - 1) + 1;
            const bool both = ns > 1 && nc > 1;
            name = Field(cursor_, keyName + (both ? "_1_1" : "_1"), name);
            name = Field(cursor_,
                         keyName + "_" +
                             (both ? std::to_string(s) + "_" + std::to_string(c) : std::to_string(ns > 1 ? s : c)),
                         name);
        }
        if (auto art = SystemTexture(game, name)) {
            const int cw = std::clamp(cursorValue("sizeX", 32), 1, 512),
                      ch = std::clamp(cursorValue("sizeY", 32), 1, 512);
            int cx = cursor_.integer("printX" + suffix,
                                     kind % 2 ? cursor_.integer("printX" + std::to_string(kind), 0) : 0);
            int cy = cursor_.integer("printY" + suffix,
                                     kind % 2 ? cursor_.integer("printY" + std::to_string(kind), 0) : 0);
            if (kind >= 2) {
                if (!cursor_.integer("fullFixX", 0))
                    cx += anchor.x;
                if (!cursor_.integer("fullFixY", 0))
                    cy += anchor.y;
            }
            const int columns = std::max(1, art->canvas_width / cw);
            if (pattern / columns * ch >= art->canvas_height)
                pattern = 0;
            BlitPlane(target.get(), *art, {pattern % columns * cw, pattern / columns * ch, cw, ch}, cx, cy, alpha);
        }
    }
    auto presented = key;
    if (game.text_complete()) presented[5] |= 1 << 17;
    compositor_.mailbox()->push(plane.data(), size_t(w)*4, w, h, presented);
    plane_key_ = key;
}

void Presentation::Story(GameSession &game, uint32_t elapsed, bool force, const std::function<void(const Surface &)> &submit) {
    if (force) plane_key_.reset(); // Settings can change the window on the current dialogue line.
    if (game.needs_message_plane()) UpdatePlane(game, game.expected_plane_key(), elapsed);
    else plane_key_.reset();
    compositor_.present(game, force, true, [&](const Surface &surface) { submit(surface); return true; });
}
} // namespace emberfall::sdl

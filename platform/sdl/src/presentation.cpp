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

void BlitPlane(SDL_Surface *dst, const gfx::Texture &texture, int x, int y, int opacity) {
    const auto &pixels = texture.pixels;
    if (pixels.rgba.empty()) return;
    auto bitmap = Wrap(const_cast<uint8_t *>(pixels.rgba.data()), pixels.width, pixels.height, true);
    SDL_SetSurfaceBlendMode(bitmap.get(), SDL_BLENDMODE_BLEND);
    SDL_SetSurfaceAlphaMod(bitmap.get(), Uint8(std::clamp(opacity, 0, 100) * 255 / 100));
    SDL_Rect at{x + texture.content.x, y + texture.content.y, 0, 0};
    SDL_BlitSurface(bitmap.get(), nullptr, dst, &at);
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
    : text(root), title_(nnn::game_config::read(root, "init", "title.xtx")),
      window_(Config::menu(nnn::game_config::read(root, "init", "messageWindow.xtx"))),
      print_(nnn::game_config::read(root, "init", "printmessage.xtx")) {
    if (TTF_Init() < 0) throw std::runtime_error(TTF_GetError());
    font_ = TTF_OpenFont(font.c_str(), 24);
    if (!font_) {
        const std::string error = std::string("SystemNNN default_font: ") + TTF_GetError();
        TTF_Quit();
        throw std::runtime_error(error);
    }
    compositor_.mailbox()->set_attached(true);
}

Presentation::~Presentation() {
    TTF_CloseFont(font_);
    TTF_Quit();
}

void Presentation::Text(SDL_Surface *target, const std::string &value, int x, int y, int size, int wrap, SDL_Color color) {
    if (value.empty() || wrap <= 0) return;
    if (TTF_SetFontSize(font_, std::clamp(size, 10, 100)) < 0) throw std::runtime_error(TTF_GetError());
    Bitmap bitmap(TTF_RenderUTF8_Blended_Wrapped(font_, value.c_str(), color, wrap), SDL_FreeSurface);
    if (!bitmap) throw std::runtime_error(TTF_GetError());
    SDL_Rect dst{x,y,0,0};
    SDL_BlitSurface(bitmap.get(), nullptr, target, &dst);
}

void Presentation::Label(Surface &surface, const std::string &value, int x, int y, int size, SDL_Color color) {
    auto target = Wrap(surface.rgb.data(), surface.width, surface.height, false);
    const int wrap = int(surface.width) - x;
    Text(target.get(), value, x+1, y+1, size, wrap, {0,0,0,255});
    Text(target.get(), value, x, y, size, wrap, color);
}

void Presentation::StartTitle(GameSession &game) {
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
    if (!title_script_.empty()) game.tick_ui_background(input, title_loop_, ms);
}

const Surface &Presentation::TitleSurface(GameSession &game) {
    return title_script_.empty() ? title_surface_ : game.surface();
}

std::vector<Button> Presentation::TitleButtons(GameSession &game, bool has_saves) {
    static const char *labels[] = {"New game", "Load", "Settings", "Extras", "Exit"};
    const auto config = game.shared_config_snapshot();
    auto buttons = Rows({std::begin(labels), std::end(labels)}, config.screen_width, config.screen_height);
    const bool skinned = title_.field("menu1Button1PrintX") || title_.field("menu1Button1FileName");
    int x = 0, y = 0, w = 16, h = 16, sx = 0, sy = 0, hx = 0, hy = 0;
    std::string name;
    const int count = std::clamp(title_.integer("basicButtonNumber", 5), 0, 64);
    buttons.resize(count);
    for (int i = 0; i < count; ++i) {
        auto &button = buttons[i];
        button.value = i;
        const auto key = "menu1Button" + std::to_string(i + 1);
        name = Field(title_, key + "FileName", name);
        x = title_.integer(key + "PrintX", x);
        y = title_.integer(key + "PrintY", y);
        w = std::clamp(title_.integer(key + "SizeX", w), 1, 8192);
        h = std::clamp(title_.integer(key + "SizeY", h), 1, 8192);
        sx = title_.integer(key + "PicSrcX1", sx); sy = title_.integer(key + "PicSrcY1", sy);
        hx = title_.integer(key + "PicSrcX2", i ? hx : w); hy = title_.integer(key + "PicSrcY2", hy);
        if (skinned) {
            button.bounds = {x, y, w, h};
            button.normal = {sx, sy}; button.selected = {hx, hy};
            button.art = SystemTexture(game, name);
        }
        button.enabled = title_.integer(key + "EnableFlag", 1) != 0 && (i != 1 || !title_.integer("noSaveDataToMaskMenu", 0) || has_saves);
        if (title_.integer(key + "ExistFlag", 1) == 0) { button.bounds = {}; button.enabled = false; }
        x += title_.integer("menuNextX", 0);
        y += title_.integer("menuNextY", h);
    }
    return buttons;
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

void Presentation::PaintButtons(Surface &surface, const std::vector<Button> &buttons, int selection) {
    auto target = Wrap(surface.rgb.data(), surface.width, surface.height, false);
    for (size_t i = 0; i < buttons.size(); ++i) {
        const auto &b = buttons[i];
        const auto r = b.bounds;
        if (r.width <= 0 || r.height <= 0) continue;
        bool selected = b.enabled && i == size_t(selection);
        if (b.art) {
            const auto at = selected ? b.selected : b.normal;
            gfx::PictureStyle style;
            style.color_key = !b.art->has_mask;
            style.opacity = b.enabled ? 100 : 45;
            gfx::paint_texture(surface, *b.art, {at.x, at.y, r.width, r.height}, {r.x, r.y}, style);
        } else {
            gfx::paint_rectangle(surface, r, selected ? std::array<int,3>{54,75,110} : std::array<int,3>{18,20,28}, 88);
            Text(target.get(), b.text, r.x + 12, r.y + 2, std::min(32, r.height * 2 / 3), r.width - 24);
        }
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
        body_.clear();
        std::istringstream lines(d.display_bytes);
        for (std::string line; std::getline(lines, line);) {
            if (!body_.empty()) body_ += '\n';
            body_ += text.Decode(nnn::runtime_text_summary(line, line.size(), line.size(), cfg.code_byte == 1));
        }
        glyph_ends_.assign(1, 0);
        for (size_t i = 0; i < body_.size();) {
            size_t begin = i++;
            while (i < body_.size() && (uint8_t(body_[i]) & 0xc0) == 0x80) ++i;
            if (body_[begin] == '\n') glyph_ends_.back() = i;
            else glyph_ends_.push_back(i);
        }
        if (dialogue) game.set_text_length(static_cast<unsigned>(glyph_ends_.size() - 1));
    }
    if (dialogue) game.text_characters(elapsed);
    const unsigned visible = dialogue ? game.visible_text() : static_cast<unsigned>(glyph_ends_.size() - 1);
    if (!new_line && plane_key_ && *plane_key_ == key && visible_ == visible) return;
    visible_ = visible;
    const int w = cfg.screen_width, h = cfg.screen_height;
    std::vector<uint8_t> plane(size_t(w) * h * 4);
    auto target = Wrap(plane.data(), w, h, true);
    const auto window = WindowTexture(game, false, d.window_type, d.font_type);
    const bool is_long = d.layout_command == 0x22220002 || game.draw_message() == emberfall::scene::DrawMessage::LongBackground;
    if (window && d.window_visible && !is_long) {
        BlitPlane(target.get(), *window, window_.integer("printX", 0), window_.integer("printY", 0), cfg.window_opacity_percent);
    }
    const std::string tag = d.font_type > 0 ? "ByFontSizeType" + std::to_string(d.font_type) : "";
    const int size = std::clamp(print_.integer("fontSize" + tag, cfg.message_font_size), 10, 100);
    const int x = is_long ? cfg.lprint_x : print_.integer("printX" + tag, cfg.print_x);
    const int y = is_long ? cfg.lprint_y : print_.integer("printY" + tag, cfg.print_y);
    if (!window && d.window_visible && !is_long) {
        SDL_Rect area{0, std::max(0,y-size*2), w, h};
        SDL_FillRect(target.get(), &area, SDL_MapRGBA(target->format, 0, 0, 0, 155));
    }
    if (dialogue || game.draw_message() == emberfall::scene::DrawMessage::RetainedMessage)
        Text(target.get(), body_.substr(0, glyph_ends_.at(std::min<size_t>(visible, glyph_ends_.size()-1))),
             x, y, size, std::max(1, w - x - size));
    if (!d.speaker.empty())
        Text(target.get(), text.Decode(d.speaker), print_.integer("nameX", x), print_.integer("nameY", y - size - 3),
             print_.integer("nameFontSize", size), w);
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

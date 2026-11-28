#include "emberfall/sdl_system_menu.hpp"
#include <algorithm>

namespace emberfall::sdl {
namespace {
using render::Point;

bool Inside(Rect r, int x, int y) {
    return x >= r.x && y >= r.y && int64_t(x) < int64_t(r.x) + r.width && int64_t(y) < int64_t(r.y) + r.height;
}

} // namespace

// Menu buttons inherit the preceding setup. Story buttons use independent, explicit atlases.
Button ReadPanelButton(GameSession &game, const Config &cfg, const std::string &key, Button b, bool first,
                       bool story) {
    auto &r = b.bounds;
    r.x = cfg.integer(key + "PrintX", r.x);
    r.y = cfg.integer(key + "PrintY", r.y);
    r.width = std::clamp(cfg.integer(key + "SizeX", r.width), 1, 4096);
    r.height = std::clamp(cfg.integer(key + "SizeY", r.height), 1, 4096);
    if (auto file = cfg.field(key + "FileName"))
        b.art = SystemTexture(game, std::string(*file));
    b.horizontal = cfg.integer(key + "TateYoko", b.horizontal) != 0;
    Point *origins[] = {&b.normal, &b.selected, &b.pressed, &b.disabled};
    for (int i = 0; i < 4; ++i) {
        const auto n = std::to_string(i + 1);
        auto &p = *origins[i];
        p.x = cfg.integer(key + "PicSrcX" + n, first ? (story ? b.normal.x : i * r.width) : p.x);
        p.y = cfg.integer(key + "PicSrcY" + n, first ? (story && i == 3 ? -1 : b.normal.y) : p.y);
        b.patterns[i] = std::clamp(cfg.integer(key + "AnimePattern" + n, b.patterns[i]), 1, 256);
        b.speeds[i] = std::clamp(cfg.integer(key + "AnimeSpeed" + n, b.speeds[i]), 1, 1000);
        b.types[i] = cfg.integer(key + "AnimeType" + n, b.types[i]);
    }
    b.sound = cfg.integer(key + "ClickSound", b.sound);
    b.voice = cfg.integer(key + "ClickVoice", b.voice);
    b.click_frames = std::clamp(cfg.integer(key + "ClickTime", first && !story ? 8 : b.click_frames), 0, 1000);
    b.hit = {r.x + cfg.integer(key + "CheckDeltaX", 0), r.y + cfg.integer(key + "CheckDeltaY", 0),
             std::clamp(cfg.integer(key + "CheckSizeX", r.width), 1, 4096),
             std::clamp(cfg.integer(key + "CheckSizeY", r.height), 1, 4096)};
    b.mask = {cfg.integer(key + "CheckPicX", b.normal.x), cfg.integer(key + "CheckPicY", b.normal.y), b.hit.width,
              b.hit.height};
    b.pixel_hit = cfg.integer(key + "PrintMode", 2) != 0;
    return b;
}
namespace {
int State(const Button &b, int i, int focus, int press) {
    return !b.enabled ? 3 : i == press ? 2 : i == focus ? 1 : 0;
}
Point AtlasPoint(const Button &b, Point start, int pattern) {
    if (!pattern || !b.art || start.x < 0 || start.y < 0)
        return start;
    const auto &r = b.bounds;
    if (b.horizontal) {
        const int first = std::max(1, (b.art->canvas_width - start.x) / r.width);
        if (pattern < first)
            return {start.x + pattern * r.width, start.y};
        const int columns = std::max(1, b.art->canvas_width / r.width);
        return {(pattern - first) % columns * r.width, start.y + (1 + (pattern - first) / columns) * r.height};
    }
    const int first = std::max(1, (b.art->canvas_height - start.y) / r.height);
    if (pattern < first)
        return {start.x, start.y + pattern * r.height};
    const int rows = std::max(1, b.art->canvas_height / r.height);
    return {start.x + (1 + (pattern - first) / rows) * r.width, (pattern - first) % rows * r.height};
}
} // namespace

bool Button::Contains(int x, int y) const {
    const Rect area = hit.width > 0 ? hit : bounds;
    if (!Inside(area, x, y))
        return false;
    if (!pixel_hit || !art)
        return true;
    const auto &image = art->pixels;
    const int px = x - area.x + mask.x - art->content.x, py = y - area.y + mask.y - art->content.y;
    return px >= 0 && py >= 0 && unsigned(px) < image.width && unsigned(py) < image.height &&
           image.rgba[(size_t(py) * image.width + px) * 4 + 3] != 0;
}

std::string Presentation::Website() const { return std::string(title_.field("HTMLaddr").value_or("")); }

std::vector<Button> Presentation::TitleButtons(GameSession &game, bool has_saves, bool has_last) {
    static const std::vector<std::string> labels{"New game", "Load", "Settings", "Extras", "Exit"};
    const auto info = game.shared_config_snapshot();
    auto fallback = Rows(labels, info.screen_width, info.screen_height);
    const bool skinned = title_.field("menu1Button1FileName") || title_.field("menu1Button1PrintX") ||
                         title_.field("menu1Button1PrintY");
    std::vector<Button> buttons;
    Button previous;
    previous.bounds = {0, 0, 16, 16};
    const int count = std::clamp(title_.integer("basicButtonNumber", 5), 0, 64);
    const int next_x = title_.integer("menuNextX", 0),
              next_y = title_.integer("menuNextY", title_.integer("menu1Button1SizeY", 16));
    const int modes = std::clamp(title_.integer("extModeNumber", 0), 0, 32);
    const int variant =
        modes ? game.named_variable(std::string(title_.field("extModeCheckVarName").value_or("")), true) : 0;
    for (int i = 0; i < count; ++i) {
        const auto suffix = "Button" + std::to_string(i + 1), key = "menu1" + suffix;
        if (i) {
            previous.bounds.x += next_x;
            previous.bounds.y += next_y;
        }
        previous = ReadPanelButton(game, title_, key, previous, i == 0, false);
        Button b = previous;
        bool exists = title_.integer(key + "ExistFlag", 1) != 0;
        bool enabled = title_.integer(key + "EnableFlag", exists) != 0;
        if (variant > 0 && variant <= modes)
            for (int v = 1; v <= variant; ++v) {
                const auto skin = "menu" + std::to_string(v + 1) + suffix;
                exists = title_.integer(skin + "ExistFlag", exists) != 0;
                enabled = title_.integer(skin + "EnableFlag", exists && enabled) != 0;
                b = ReadPanelButton(game, title_, skin, b, false, false);
            }
        if (!exists)
            continue;
        if (!skinned && i < int(fallback.size()))
            b = fallback[i];
        b.text = i < int(labels.size()) ? labels[i] : "Start";
        b.value = i;
        b.enabled = enabled && (i != 1 || !title_.integer("noSaveDataToMaskMenu", 0) || has_saves);
        buttons.push_back(std::move(b));
    }
    for (const bool last : {true, false}) {
        const std::string key = last ? "LastLoad" : "HTML";
        if (!skinned || !title_.integer("Enable" + key + "Button", 0))
            continue;
        Button b;
        b.bounds = {-1, -1, title_.integer("menu1Button1SizeX", 216), title_.integer("menu1Button1SizeY", 52)};
        b = ReadPanelButton(game, title_, key, std::move(b), true, true);
        if (b.bounds.x < 0 || b.bounds.y < 0)
            continue;
        b.value = int(last ? TitleAction::LastLoad : TitleAction::Website);
        b.text = last ? "Continue" : "Website";
        const auto url = Website();
        b.enabled = last ? has_last : (url.rfind("https://", 0) == 0 || url.rfind("http://", 0) == 0);
        buttons.push_back(std::move(b));
    }
    return buttons;
}

const std::vector<Button> &Presentation::StoryButtons(GameSession &game) {
    if (!controls_loaded_) {
        constexpr const char *names[] = {"optionButton",        "quickSaveButton",    "quickLoadButton",
                                         "quickConfigButton",   "quickBacklogButton", "freeSaveButton",
                                         "freeLoadButton",      "freeAutoButton",     "freeSkipButton",
                                         "freeWindowOffButton", "skipFilmButton"};
        for (int i = 0; i < 11; ++i) {
            const std::string key = names[i];
            if (!game_config_.integer(key + "CreateFlag", i == 0))
                continue;
            const int quick = game_config_.integer("quickSaveEnable", 0);
            if ((i == 1 && !quick) || (i == 2 && !game_config_.integer("quickLoadEnable", quick)))
                continue;
            const auto cfg = Config::menu(nnn::game_config::read(game.runtime()->root(), "init", key + ".xtx"));
            if (!cfg.field(key + "FileName"))
                continue;
            Button b;
            b.bounds = {0, 0, 16, 16};
            b.value = i;
            b = ReadPanelButton(game, cfg, key, std::move(b), true, true);
            if (b.art)
                story_buttons_.push_back(std::move(b));
        }
        controls_loaded_ = true;
    }
    visible_buttons_.clear();
    const auto wait = game.state().wait;
    const bool body =
        wait == scene::Wait::Dialogue || ((wait == scene::Wait::Draw || wait == scene::Wait::Overlap) &&
                                          print_.integer("drawOverrapOptionFlag", 1));
    for (const auto &b : story_buttons_) {
        if (b.value == int(StoryControl::FilmSkip) ? game.film_skip_available() : body && game.options_enabled())
            visible_buttons_.push_back(b);
    }
    return visible_buttons_;
}

void Presentation::AdvanceButtons(uint32_t elapsed, unsigned period, int focus, int pressed) {
    period_ = std::max(1U, period);
    if (last_focus_ != focus || last_pressed_ != pressed)
        button_ms_ = 0;
    else
        button_ms_ += elapsed;
    last_focus_ = focus;
    last_pressed_ = pressed;
}

bool Presentation::AnimatedButtons(const std::vector<Button> &buttons, int focus, int press) const {
    for (int i = 0; i < int(buttons.size()); ++i) {
        const auto &b = buttons[i];
        if (b.art && b.patterns[State(b, i, focus, press)] > 1)
            return true;
    }
    return false;
}

void PaintButtonArt(Surface &surface, const Button &b, int state, uint64_t frames, int reveal, int effect) {
    const Point origin[] = {b.normal, b.selected, b.pressed, b.disabled};
    auto start = origin[state];
    const int type = b.types[state], count = b.patterns[state], speed = b.speeds[state];
    const bool ping = type == 3 || type == 4 || type == 7 || type == 8;
    const int cycle = ping ? std::max(1, 2 * (count - 1)) : count;
    const bool once = type == 2 || type == 4 || type == 6 || type == 8;
    int at =
        once ? int(std::min<uint64_t>(frames / speed, ping ? cycle : count - 1)) : int(frames / speed % cycle);
    if (ping && at >= count)
        at = std::max(0, cycle - at);
    auto p = AtlasPoint(b, start, at);
    auto valid = [&](Point point) {
        return point.x >= 0 && point.y >= 0 && point.x < b.art->canvas_width && point.y < b.art->canvas_height;
    };
    if (!valid(p))
        p = start;
    const bool fallback = !valid(p);
    if (fallback)
        p = b.normal;
    auto opacity = fallback && !b.enabled ? 40 : 100;
    if (reveal < 100 && (effect & 1))
        opacity = opacity * reveal / 100;
    const auto r = b.bounds;
    if (reveal < 100 && effect / 2 >= 3 && effect / 2 <= 5) {
        // UiOpening scales the native button around its centre while revealing the title.
        const int w = effect / 2 == 4 ? r.width : std::max(1, r.width * reveal / 100);
        const int h = effect / 2 == 5 ? r.height : std::max(1, r.height * reveal / 100);
        const auto &tex = *b.art;
        using Bitmap = std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)>;
        Bitmap src(SDL_CreateRGBSurfaceWithFormatFrom(const_cast<uint8_t *>(tex.pixels.rgba.data()),
                                                      tex.pixels.width, tex.pixels.height, 32,
                                                      tex.pixels.width * 4, SDL_PIXELFORMAT_RGBA32),
                   SDL_FreeSurface);
        Bitmap dst(SDL_CreateRGBSurfaceWithFormatFrom(surface.rgb.data(), surface.width, surface.height, 24,
                                                      surface.width * 3, SDL_PIXELFORMAT_RGB24),
                   SDL_FreeSurface);
        if (src && dst) {
            SDL_SetSurfaceBlendMode(src.get(), SDL_BLENDMODE_BLEND);
            SDL_SetSurfaceAlphaMod(src.get(), Uint8(opacity * 255 / 100));
            SDL_Rect from{p.x - tex.content.x, p.y - tex.content.y, r.width, r.height};
            SDL_Rect to{r.x + (r.width - w) / 2, r.y + (r.height - h) / 2, w, h};
            SDL_BlitScaled(src.get(), &from, dst.get(), &to);
        }
    } else
        render::paint_texture(surface, *b.art, {p.x, p.y, r.width, r.height}, {r.x, r.y}, opacity);
}
} // namespace emberfall::sdl

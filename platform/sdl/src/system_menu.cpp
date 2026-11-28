#include "emberfall/sdl_system_menu.hpp"
#include <algorithm>
#include <cmath>

namespace emberfall::sdl {
namespace {
Config Load(const std::filesystem::path &root, const char *name) {
    return Config::menu(nnn::game_config::read(root, "init", name));
}
std::string Field(const Config &cfg, const char *key, std::string_view fallback = {}) {
    return std::string(cfg.field(key).value_or(fallback));
}
void Filter(Surface &picture, const Config &cfg) {
    const bool negative = cfg.integer("backScreenEffectNega", 0) != 0,
               grey = cfg.integer("backScreenEffectGrey", 0) != 0;
    int gain[3], add[3];
    for (int i = 0; i < 3; ++i) {
        const std::string channel(1, "RGB"[i]);
        gain[i] = cfg.integer("backScreenEffectMulti", 0)
                      ? std::clamp(cfg.integer("backScreenMulti" + channel, 100), 0, 100) * 256 / 100
                      : 256;
        add[i] = cfg.integer("backScreenEffectAddSub", 0)
                     ? std::clamp(cfg.integer("backScreenColor" + channel, 0), -255, 255)
                     : 0;
    }
    for (size_t i = 0; i < picture.rgb.size(); i += 3) {
        auto *p = picture.rgb.data() + i;
        if (negative)
            for (int j = 0; j < 3; ++j)
                p[j] = 255 - p[j];
        if (grey)
            p[0] = p[1] = p[2] = uint8_t((p[0] * 76 + p[1] * 150 + p[2] * 29) >> 8);
        for (int j = 0; j < 3; ++j)
            p[j] = uint8_t(std::clamp((p[j] * gain[j] >> 8) + add[j], 0, 255));
    }
}
void Picture(Surface &surface, const std::shared_ptr<const render::Texture> &image, int x, int y) {
    if (image)
        render::paint_texture(surface, *image, {0, 0, image->canvas_width, image->canvas_height}, {x, y});
}
} // namespace
std::unique_ptr<SystemMenu> SystemMenu::Open(GameSession &game, bool can_save) {
    auto config = Load(game.runtime()->root(), "systemmenu.xtx");
    if (!config.field("menu1Button1FileName"))
        return {};
    return std::unique_ptr<SystemMenu>(new SystemMenu(game, std::move(config), can_save));
}
PanelBackground::PanelBackground(GameSession &game, const Config &cfg, nnn::RuntimeMode mode, int page)
    : config_(cfg), mode_(mode) {
    const bool system = mode == nnn::RuntimeMode::SystemMenu, log = mode == nnn::RuntimeMode::Backlog;
    const bool scripted = cfg.integer("backScriptFlag", 0) != 0;
    int type = scripted ? 3 : system ? cfg.integer("backScreenType", 2) : log ? cfg.integer("bgMode", 0) : 1;
    const bool capture = type == 2 || (type == 3 && cfg.integer("screenToGetPutFlag", 0));
    if (capture) {
        base_ = cfg.integer("getWithMessageFlag", 0) ? game.presented_surface() : game.scene_surface();
        Filter(base_, cfg);
    } else {
        auto size = game.shared_config_snapshot();
        base_.width = size.screen_width;
        base_.height = size.screen_height;
        base_.rgb.assign(size_t(base_.width) * base_.height * 3, 0);
        const char *key = system ? "backScreenFileName" : log ? "backlogBGFileName" : "filenameBG";
        const char *fallback = log                              ? "bg_backlog"
                               : mode == nnn::RuntimeMode::Save ? "ta_savebg01"
                               : mode == nnn::RuntimeMode::Load ? "ta_loadbg01"
                                                                : "";
        if (type == 1)
            Picture(base_, SystemTexture(game, Field(cfg, key, fallback)), 0, 0);
    }
    if (scripted && !Field(cfg, "backScriptName").empty()) {
        scene::SessionOptions options;
        options.runtime = game.runtime();
        options.save_layout = game.runtime_ref().save_layout;
        options.filename_encoder = GameText::Filename;
        options.cache_bytes = 48U * 1024U * 1024U;
        script_ = GameSession::create_ui_preview(options.runtime->root(), options);
        script_->reset_ui_background(Field(cfg, "backScriptName"), int(mode), game.runtime());
        if (capture)
            script_->set_ui_saved_screen(base_);
        loop_ = cfg.integer("backScriptLoopFlag", 0) != 0;
    }
    SetPage(page);
}
void PanelBackground::SetPage(int page) {
    if (page == page_)
        return;
    const bool restart = page_ == 0 || config_.integer("changePageRestartScriptFlag", 0);
    if (script_) {
        if (page_ && restart)
            script_->start_ui_background(Field(config_, "backScriptName"), int(mode_));
        if (auto var = config_.field("pageNumberVarName"))
            script_->set_ui_variable(std::string(*var), page);
        if (restart)
            script_->step_ui_background({}, loop_);
    }
    page_ = page;
}
const Surface &PanelBackground::Frame(uint32_t ms, const scene::InputState &input) {
    if (!script_)
        return base_;
    const auto &state = script_->tick_ui_background(input, loop_, ms);
    if (state.wait == scene::Wait::Error)
        throw std::runtime_error(state.error);
    const auto &frame = script_->surface();
    script_->after_present();
    return frame;
}
SystemMenu::SystemMenu(GameSession &game, Config config, bool can_save)
    : cfg_(std::move(config)), background_(game, cfg_, nnn::RuntimeMode::SystemMenu) {
    base_ = SystemTexture(game, Field(cfg_, "filenameMenuBase"));
    base_x_ = cfg_.integer("basePrintX", 0);
    base_y_ = cfg_.integer("basePrintY", 0);
    constexpr const char *keys[] = {"saveButton",     "loadButton",        "configButton",
                                    "windowButton",   "messageSkipButton", "backlogButton",
                                    "autoModeButton", "cancelButton",      "exitButton"};
    constexpr const char *labels[] = {"Save",    "Load", "Settings", "Hide window", "Skip",
                                      "Backlog", "Auto", "Resume",   "Title"};
    constexpr int rows[] = {67, 115, 163, 259, 307, 211, 357, 404, 525};
    Button fallback;
    fallback.bounds = {940, 67, 320, 72};
    fallback = ReadPanelButton(game, cfg_, "menu1Button1", fallback, true, true);
    for (int i = 0; i < 9; ++i) {
        const int slot = cfg_.integer(keys[i], i + 1);
        if (slot <= 0)
            continue;
        auto b = fallback;
        b.bounds.x = 940;
        b.bounds.y = rows[i];
        b = ReadPanelButton(game, cfg_, "menu1Button" + std::to_string(slot), std::move(b), false, true);
        b.value = i;
        b.text = labels[i];
        b.enabled = i != int(SystemAction::Save) || can_save;
        buttons_.push_back(std::move(b));
    }
    dialog_x_ = cfg_.integer("dialogX", 331);
    dialog_y_ = cfg_.integer("dialogY", 277);
    dialog_ = SystemTexture(game, Field(cfg_, "filenameDialog", "ta_dialog_quit"));
    print_menu_ = cfg_.integer("warningMenuPrintFlag", 1) != 0;
    for (bool ok : {true, false}) {
        Button b;
        b.bounds = {ok ? 125 : 323, 54, 192, 72};
        b = ReadPanelButton(game, cfg_, ok ? "dialogOk" : "dialogCancel", std::move(b), true, true);
        b.bounds.x += dialog_x_;
        b.bounds.y += dialog_y_;
        b.hit.x += dialog_x_;
        b.hit.y += dialog_y_;
        b.value = int(ok ? SystemAction::ConfirmTitle : SystemAction::CancelTitle);
        b.text = ok ? "Confirm" : "Cancel";
        dialog_buttons_.push_back(std::move(b));
    }
}
const Surface &SystemMenu::Frame(Presentation &presentation, uint32_t ms, const scene::InputState &input) {
    output_ = background_.Frame(ms, input);
    Picture(output_, base_, base_x_, base_y_);
    if (confirming_) {
        if (print_menu_)
            presentation.PaintButtons(output_, buttons_, -1);
        if (print_menu_ || !cfg_.integer("backScriptFlag", 0))
            Picture(output_, dialog_, dialog_x_, dialog_y_);
    }
    return output_;
}
bool SystemMenu::AskTitle() {
    confirming_ = cfg_.integer("warningPrintFlag", 1) != 0;
    return confirming_;
}

GameNotice::GameNotice(const std::filesystem::path &root)
    : setup_(Load(root, "notice.xtx")), game_(Load(root, "game.xtx")) {}
void GameNotice::Quick(GameSession &game, bool saving) {
    if (game_.integer("noticeFlag", 0) && game_.integer(saving ? "quickSavePrint" : "quickLoadPrint", 1))
        Show(game, game_.integer(saving ? "saveNoticeNumber" : "loadNoticeNumber", saving ? 2 : 1));
}
void GameNotice::Show(GameSession &game, unsigned number) {
    if (number == 0 || number > unsigned(std::clamp(setup_.integer("noticeNumber", 1), 0, 64)) ||
        (number == number_ && setup_.integer("sameDontSetFlag", 1)))
        return;
    const int w = std::clamp(setup_.integer("sizeX", 160), 1, 4096),
              h = std::clamp(setup_.integer("sizeY", 80), 1, 4096);
    const auto cols = unsigned(std::clamp(setup_.integer("blockX", 1), 1, 64)),
               rows = unsigned(std::clamp(setup_.integer("blockY", 1), 1, 64));
    const unsigned cell = number - 1, sheet = cell / (cols * rows);
    auto name = Field(setup_, "filenameNoticeTag", "ta_notice");
    if (sheet)
        name += std::to_string(sheet + 1);
    auto image = SystemTexture(game, name);
    Rect source{int(cell % cols) * w, int(cell / cols % rows) * h, w, h};
    if (!image || source.x + w > image->canvas_width || source.y + h > image->canvas_height)
        return;
    phases_ = {};
    for (unsigned i = 1; i <= number; ++i) {
        for (int p = 0; p < 3; ++p) {
            static constexpr const char *keys[] = {"start", "wait", "end"};
            const auto key = std::string(keys[p]), n = std::to_string(i);
            auto &phase = phases_[p];
            auto prev = i == 1 && p > 0 ? phases_[p - 1] : phase;
            phase.x = setup_.integer(key + "X" + n, prev.x);
            phase.y = setup_.integer(key + "Y" + n, prev.y);
            phase.time = std::clamp(setup_.integer(key + "Time" + n, prev.time), 0, 3600);
            phase.alpha = std::clamp(setup_.integer(key + "Percent" + n, prev.alpha), 0, 100);
            phase.sound = setup_.integer(key + "Sound" + n, i == 1 ? 0 : phase.sound);
        }
    }
    source_ = source;
    image_ = std::move(image);
    number_ = number;
    elapsed_ = 0;
    phase_ = 0;
    period_ = std::clamp(game.frame_ms(), 1U, 1000U);
    if (phases_[0].sound > 0)
        game.audio().play_system_se(phases_[0].sound - 1);
}
bool GameNotice::Tick(GameSession &game, uint32_t ms) {
    if (!number_)
        return false;
    elapsed_ += ms;
    while (phase_ < 3 && elapsed_ >= uint64_t(phases_[phase_].time) * period_) {
        elapsed_ -= uint64_t(phases_[phase_].time) * period_;
        if (++phase_ < 3 && phases_[phase_].sound > 0)
            game.audio().play_system_se(phases_[phase_].sound - 1);
    }
    if (phase_ == 3)
        Clear();
    return true;
}
void GameNotice::Paint(Surface &surface) const {
    if (!number_)
        return;
    const auto &from = phases_[phase_ == 0 ? 0 : 1], &to = phases_[phase_ == 2 ? 2 : 1];
    const double t = double(elapsed_) / std::max<uint64_t>(1, uint64_t(phases_[phase_].time) * period_);
    const auto mix = [&](int a, int b) { return int(std::lround(double(a) + (double(b) - a) * t)); };
    render::paint_texture(surface, *image_, source_, {mix(from.x, to.x), mix(from.y, to.y)},
                          mix(from.alpha, to.alpha));
}
} // namespace emberfall::sdl

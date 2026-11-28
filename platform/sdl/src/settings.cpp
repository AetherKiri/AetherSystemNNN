#include "emberfall/sdl_settings.hpp"
#include <algorithm>
#include <map>

namespace emberfall::sdl {
namespace {
using render::Point;
using Texture = std::shared_ptr<const render::Texture>;
using Action = SettingsPage::Action;

std::string Field(const Config &c, std::string key, std::string_view fallback = {}) {
    return std::string(c.field(std::move(key)).value_or(fallback));
}

Config LoadConfig(const GameSession &game, const char *file) {
    return Config::menu(nnn::game_config::read(game.runtime()->root(), "init", file));
}

bool Contains(Rect r, int x, int y) {
    return x >= r.x && y >= r.y && int64_t(x) < int64_t(r.x)+r.width && int64_t(y) < int64_t(r.y)+r.height;
}

struct Sprite {
    std::string name;
    Rect rect{0,0,16,16};
    std::array<Point,4> source{};
    int sound = 0, voice = 0, volume_type = 0;
};

struct ButtonStates { Sprite off, on; };

Sprite ReadButton(const Config &c, const std::string &key, Sprite prior, bool reset_source) {
    auto &r = prior.rect;
    r = {c.integer(key+"PrintX", r.x), c.integer(key+"PrintY", r.y),
         std::clamp(c.integer(key+"SizeX", r.width), 1, 4096),
         std::clamp(c.integer(key+"SizeY", r.height), 1, 4096)};
    prior.name = Field(c, key+"FileName", prior.name);
    prior.sound = c.integer(key+"ClickSound", prior.sound);
    prior.voice = c.integer(key+"ClickVoice", prior.voice);
    prior.volume_type = c.integer(key+"VolumeType", prior.volume_type);
    for (int i=0; i<4; ++i) {
        auto &at = prior.source[i];
        const auto n = std::to_string(i+1);
        at = {c.integer(key+"PicSrcX"+n, reset_source ? i*r.width : at.x),
              c.integer(key+"PicSrcY"+n, reset_source ? 0 : at.y)};
    }
    return prior;
}

// CCommonSuperButtonSetup inherits the preceding control's ON artwork and
// coordinates before applying the new OFF/ON declarations.
ButtonStates Pair(const Config &c, const std::string &key, const ButtonStates *previous,
                  bool radio, bool reset_source, std::optional<Point> position = {}) {
    Sprite base;
    if (previous) {
        base = previous->on;
        base.rect.x += base.rect.width;
        if (!radio) base.rect.y += base.rect.height;
    }
    if (position) { base.rect.x=position->x; base.rect.y=position->y; }
    auto off = ReadButton(c, key+"1", std::move(base), !previous || (radio && reset_source));
    return {off, ReadButton(c, key+"2", off, false)};
}

enum class Kind { Page, Close, Toggle, Radio, Slider, VoiceSwitch, VoiceLevel, Theme, Window };
struct Control {
    Kind kind;
    int page;
    ButtonStates button;
    int parameter = 0; // Runtime parameter, character group or slider/table index.
    int value = 0;     // Target for a radio or page button.
    int switch_id = -1;
    int minimum = 0, maximum = 100, steps = 100;
    bool locked = false;
    int last_position = -1;
};

struct Volume { const char *name; nnn::Word parameter; int toggle; };
constexpr Volume volumes[]{
    {"messageSpeed", nnn::NNNPARAM_MESSAGESPEED, -1},
    {"music", nnn::NNNPARAM_MUSICVOLUME, nnn::NNNPARAM_MUSICSWITCH},
    {"sound", nnn::NNNPARAM_SOUNDVOLUME, nnn::NNNPARAM_SOUNDSWITCH},
    {"voice", nnn::NNNPARAM_VOICEVOLUME, nnn::NNNPARAM_VOICESWITCH},
    {"movie", nnn::NNNPARAM_MOVIEVOLUME, nnn::NNNPARAM_MOVIESWITCH},
    {"soundvoice", nnn::NNNPARAM_SOUNDVOICEVOLUME, nnn::NNNPARAM_SOUNDVOICESWITCH},
    {"windowPercent", nnn::NNNPARAM_WINDOWPERCENT, -1},
    {"autoSpeed", nnn::NNNPARAM_AUTOSPEEDSLIDER, -1},
    {"total", nnn::NNNPARAM_TOTALVOLUME, nnn::NNNPARAM_TOTALSWITCH},
    {"scriptse", nnn::NNNPARAM_SCRIPTSEVOLUME, nnn::NNNPARAM_SCRIPTSESWITCH}
};

int RawValue(const Control &c, int position) {
    if (c.kind == Kind::VoiceLevel) return c.minimum + position;
    switch (volumes[c.parameter].parameter) {
    case nnn::NNNPARAM_WINDOWPERCENT: return 100-position;
    case nnn::NNNPARAM_MESSAGESPEED: case nnn::NNNPARAM_AUTOSPEEDSLIDER: case nnn::NNNPARAM_TOTALVOLUME:
        return position;
    default:
        return int(std::clamp<int64_t>(c.minimum+(int64_t(c.maximum)-c.minimum)*position/c.steps,0,100));
    }
}

int Position(const Control &c, const GameSession &game) {
    if (c.kind == Kind::VoiceLevel)
        return std::clamp(game.get_system_parameter(nnn::NNNPARAM_CHARAVOICEVOLUME+c.parameter)-c.minimum,0,c.steps);
    const auto id = volumes[c.parameter].parameter;
    const auto raw = id == nnn::NNNPARAM_AUTOSPEEDSLIDER ? game.settings_auto_speed() : game.get_system_parameter(id);
    if (c.last_position >= 0 && RawValue(c,c.last_position)==raw) return c.last_position;
    int64_t pos = raw;
    switch (volumes[c.parameter].parameter) {
    case nnn::NNNPARAM_WINDOWPERCENT: pos=100LL-raw; break;
    case nnn::NNNPARAM_MESSAGESPEED: case nnn::NNNPARAM_AUTOSPEEDSLIDER: case nnn::NNNPARAM_TOTALVOLUME: break;
    default: pos=(int64_t(raw)-c.minimum)*c.steps/std::max<int64_t>(1,int64_t(c.maximum)-c.minimum); break;
    }
    return int(std::clamp<int64_t>(pos,0,c.steps));
}

bool IsBar(const Control &c) { return c.kind==Kind::Slider || c.kind==Kind::VoiceLevel; }

std::pair<int,int> SliderRange(const Config &c, bool xaudio) {
    int low=c.integer("volumeMin",80), high=c.integer("volumeMax",100);
    if (xaudio) {
        low=c.integer("volumeMinWin10",c.integer("volumeMinXAudio2",low));
        high=c.integer("volumeMaxWin10",c.integer("volumeMaxXAudio2",high));
    }
    return {low,high};
}

SDL_Color TextColor(const Config &c,const std::string &key, SDL_Color fallback = {255,255,255,255}) {
    return {Uint8(c.integer(key+"R",fallback.r)),Uint8(c.integer(key+"G",fallback.g)),
            Uint8(c.integer(key+"B",fallback.b)),255};
}
} // namespace

struct SettingsPage::Impl {
    GameSession &game;
    Presentation &presenter;
    Config config;
    const Config &window;
    const int pages, width, height;
    int current=0, focus=-1, held=-1, mouse_x=-1, mouse_y=-1;
    bool dirty=true, pointer_held=false, background_click=false;
    std::unique_ptr<GameSession> background;
    Texture static_image;
    std::map<std::string,Texture> textures;
    std::vector<Control> controls;
    Surface output;
    std::string script, page_var;
    bool loop=false, restart_on_page=false;
    uint64_t sample_ms=0;
    size_t sample_visible=0, sample_length=0;
    std::vector<std::string> sample_lines;

    Impl(GameSession &owner, Presentation &p, Config setup, int remembered)
        : game(owner), presenter(p), config(std::move(setup)), window(p.WindowConfig()),
          pages(std::clamp(config.integer("modePageMax",1),1,16)),
          width(game.shared_config_snapshot().screen_width), height(game.shared_config_snapshot().screen_height) {
        const auto game_config=LoadConfig(game,"game.xtx");
        const bool reset_source=game_config.integer("notSrcCopyFlagEnable",0)!=0;
        AddPages(reset_source);
        AddVolumes(reset_source);
        AddCharacters(reset_source);
        AddChoices(game_config,reset_source);
        AddPreview();
        Single(Kind::Close,0,"Back","ta_backButton",{width-245,height-65,220,54},0);
        script=config.integer("backScriptFlag",0) ? Field(config,"backScriptName") : "";
        page_var=Field(config,"pageNumberVarName");
        loop=config.integer("backScriptLoopFlag",1)!=0;
        restart_on_page=config.integer("changePageRestartScriptFlag",0)!=0;
        if (!script.empty()) {
            scene::SessionOptions options;
            options.runtime=game.runtime();
            options.save_layout=game.runtime_ref().save_layout;
            options.filename_encoder=GameText::Filename;
            options.cache_bytes=48U*1024U*1024U;
            background=GameSession::create_ui_preview(options.runtime->root(),options);
        }
        SetPage(config.integer("mustStartPage1Flag",0) ? 1 : std::clamp(remembered,1,pages));
    }

    const Texture &Art(const std::string &name) {
        auto [it,inserted]=textures.try_emplace(name);
        if (inserted) it->second=SystemTexture(game,name);
        return it->second;
    }

    void Single(Kind kind,int page,const std::string &key,const char *asset,Rect r,int choice) {
        Sprite base; base.name=asset; base.rect=r;
        auto sprite=ReadButton(config,key,base,false);
        Control c{kind,page,{sprite,sprite}}; c.value=choice;
        controls.push_back(std::move(c));
    }

    void AddPages(bool reset) {
        const int mode=config.integer("pageMode",pages>1?1:0);
        if (mode==2) {
            std::optional<ButtonStates> previous;
            for (int page=1;page<=pages;++page) {
                previous=Pair(config,"tab"+std::to_string(page)+"Button",previous?&*previous:nullptr,true,reset);
                Control c{Kind::Page,0,*previous}; c.value=page;
                controls.push_back(std::move(c));
            }
        } else if (mode==1) {
            for (int page=1;page<=pages;++page) {
                if (page>1) Single(Kind::Page,page,"Up","ta_up",{width-64,16,48,48},page-1);
                if (page<pages) Single(Kind::Page,page,"Down","ta_down",{width-64,height-74,48,48},page+1);
            }
        }
    }

    void AddVolumes(bool reset) {
        const auto range=SliderRange(config,game.runtime()->routing().use_xaudio2);
        int w=config.integer("volumeSizeX",338), h=config.integer("volumeSizeY",19);
        std::optional<ButtonStates> previous;
        const int count=std::clamp(config.integer("volumeNumber",6),0,10);
        for (int i=0;i<count;++i) {
            const auto &v=volumes[i];
            const std::string key=v.name,n=std::to_string(i+1);
            if (!config.integer(key+"VolumeExistFlag",i<6 || game.runtime()->legacy_volume_defaults())) continue;
            w=std::clamp(config.integer("volumeSizeX"+n,w),1,width);
            h=std::clamp(config.integer("volumeSizeY"+n,h),1,height);
            const auto x=config.integer(key+"VolumePrintX",0),y=config.integer(key+"VolumePrintY",i*h);
            const auto page=config.integer(key+"VolumePrintPage",1);
            if (v.toggle>=0) {
                previous=Pair(config,key+"Button",previous?&*previous:nullptr,false,reset);
                auto states=*previous;
                states.off.rect.x=states.on.rect.x=config.integer(key+"ButtonPrintX",x-states.off.rect.width);
                states.off.rect.y=states.on.rect.y=config.integer(key+"ButtonPrintY",y);
                controls.push_back({Kind::Toggle,page,std::move(states),v.toggle});
            }
            Sprite bar; bar.name=Field(config,key+"BarFileName","ta_opt_bar"); bar.rect={x,y,w,h};
            Control c{Kind::Slider,page,{bar,bar},i}; c.switch_id=v.toggle;
            c.steps=std::clamp(config.integer(key+"VolumeDevide",i==0||i==7?4:100),1,10000);
            c.minimum=config.integer(key+"RealVolumeMin",range.first);
            c.maximum=config.integer(key+"RealVolumeMax",range.second);
            controls.push_back(std::move(c));
        }
    }

    void AddCharacters(bool reset) {
        const int count=config.integer("voiceCutButtonFlag",1) ? std::clamp(config.integer("voiceCutButtonNumber",0),0,72) : 0;
        const int page=config.integer("voicePrintPage",1);
        const bool custom=config.integer("voiceCutButtonCustomFlag",0)!=0;
        const int nx=config.integer("voiceAutoLineNumberX",5),ny=config.integer("voiceAutoLineNumberY",0);
        int next_id=1;
        std::optional<ButtonStates> previous;
        for (int i=0;i<count;++i) {
            const auto n=std::to_string(i+1);
            std::optional<render::Point> position;
            if (config.integer("voiceAutoLineSetFlag",0) && (nx>0 || ny>0)) {
                const int col=ny>0?i/ny:i%nx, row=ny>0?i%ny:i/nx;
                position=render::Point{config.integer("voiceAutoLinePrintX",0)+col*config.integer("voiceAutoLineNextX",100),
                               config.integer("voiceAutoLinePrintY",0)+row*config.integer("voiceAutoLineNextY",30)};
            }
            previous=Pair(config,"voice"+n+"Button",previous?&*previous:nullptr,false,reset,position);
            Control c{Kind::VoiceSwitch,page,*previous,i};
            const int roles=custom?std::clamp(config.integer("voiceOffNumberByButton"+n,1),0,256):1;
            bool has_role = false, heard = false;
            for (int j=0;j<roles;++j) {
                const int id=custom?config.integer("voiceOffButton"+n+"chara"+std::to_string(j+1),next_id):i+1;
                if (id < 1 || id >= 1024) continue;
                has_role = true;
                heard = heard || game.runtime()->voice_role_heard(id);
                next_id = id+1;
            }
            if (!has_role || (config.integer("voiceCutButtonCheckAppearFlag",0) && !heard)) continue;
            if (config.integer("voiceNameChangeFlag",0)) {
                const int variant=game.named_variable(Field(config,"voiceNameChangeVar"+n),true);
                if (variant>0) for (auto *skin:{&c.button.on,&c.button.off}) {
                    auto name=skin->name+"_"+std::to_string(variant);
                    if (Art(name)) skin->name=std::move(name);
                }
            }
            controls.push_back(c);
            if (config.integer("charaVoiceVolumeFlag",0)) {
                Sprite bar; bar.name=Field(config,"filenameCharaVoiceVolume","ta_bar02");
                bar.rect={c.button.off.rect.x+config.integer("charaVolumePrintX",0),
                          c.button.off.rect.y+config.integer("charaVolumePrintY",30),
                          std::clamp(config.integer("charaVolumeSizeX",200),1,width),
                          std::clamp(config.integer("charaVolumeSizeY",20),1,height)};
                c.kind=Kind::VoiceLevel; c.button={bar,bar};
                c.minimum=std::clamp(config.integer("charaVoiceVolumeMin",-15),-15,15);
                c.maximum=std::clamp(config.integer("charaVoiceVolumeMax",15),c.minimum,15);
                c.steps=c.maximum-c.minimum;
                controls.push_back(std::move(c));
            }
        }
    }

    void Radios(std::string key,int count,int parameter,int page,bool reset,bool locked=false) {
        std::optional<ButtonStates> previous;
        for (int i=0;i<count;++i) {
            previous=Pair(config,key+std::to_string(i+1)+"Button",previous?&*previous:nullptr,true,reset);
            Control c{Kind::Radio,page,*previous,parameter,i}; c.locked=locked;
            controls.push_back(std::move(c));
        }
    }

    void AddChoices(const Config &game_config,bool reset) {
        for (auto [name,id]:{std::pair{"screen",4}, {"skip",2}, {"auto",6}}) {
            const std::string key=name;
            if (config.integer(key+"ModeButtonExistFlag",1))
                Radios(key,2,id,config.integer(key+"ModeButtonPrintPage",1),reset);
        }
        for (auto [name,id]:{std::pair{"autoContinue",210},{"autoSkip",211},{"changeReadColor",212},
                             {"changeSelectColor",213},{"continueVoice",214}}) {
            const std::string key=name;
            if (config.integer(key+"CheckButtonExistFlag",0))
                controls.push_back({Kind::Toggle,config.integer(key+"CheckButtonPrintPage",1),Pair(config,key+"Check",nullptr,false,reset),id});
        }
        const auto mask=game.state().config_mask;
        for (int i=0;i<std::clamp(config.integer("expRadioNumber",0),0,16);++i) {
            const auto key="exp"+std::to_string(i+1)+"Radio";
            Radios(key,std::clamp(config.integer(key,2),0,32),300+i,config.integer(key+"PrintPage",1),reset,i<8 && (mask&(1<<i)));
        }
        for (int i=0;i<std::clamp(config.integer("expCheckNumber",0),0,16);++i) {
            const auto key="exp"+std::to_string(i+1)+"Check";
            Control c{Kind::Toggle,config.integer(key+"PrintPage",1),Pair(config,key,nullptr,false,reset),400+i};
            c.locked=i<8 && (mask&(1<<(8+i))); controls.push_back(std::move(c));
        }
        const int themes=std::clamp(game_config.integer("useSystemVoice",0),0,72);
        std::optional<ButtonStates> previous;
        for (int i=0;themes && i<=themes;++i) {
            previous=Pair(config,"systemVoice"+std::to_string(i+1)+"Button",previous?&*previous:nullptr,true,reset);
            auto gate="systemVoice"+std::to_string(i)+"On";
            int role=config.integer(gate,0);
            if (i && role && !game.runtime()->voice_role_heard(role) && !game.named_variable(Field(config,gate+"VarName"),true)) continue;
            controls.push_back({Kind::Theme,config.integer("systemVoiceButtonPrintPage",1),*previous,0,i});
        }
    }

    void AddPreview() {
        const auto count=std::clamp(window.integer("windowNumberConfig",1),1,16);
        if (config.integer("windowPrintFlag",count-1)) {
            Sprite skin;
            skin.rect={config.integer("windowPrintX",0),config.integer("windowPrintY",0),
                       window.integer("sizeX",640),window.integer("sizeY",180)};
            controls.push_back({Kind::Window,config.integer("windowPrintPage",1),{skin,skin},0,count});
        }
        if (config.integer("useSampleText",0)) {
            for (int i=0;i<std::clamp(config.integer("sampleTextGyo",1),0,32);++i) {
                auto line = presenter.text.Decode(Field(config,"sampleText"+std::to_string(i+1)),true);
                sample_length += std::count_if(line.begin(), line.end(), [](unsigned char c){ return (c & 0xc0) != 0x80; });
                sample_lines.push_back(std::move(line));
            }
        }
    }

    void SetPage(int page) {
        const bool opening=current==0;
        current=page; focus=held=-1; sample_ms=0; sample_visible=0; dirty=true;
        if (background) {
            if (opening) background->reset_ui_background(script,int(nnn::RuntimeMode::Config),game.runtime());
            else if (restart_on_page) background->start_ui_background(script,int(nnn::RuntimeMode::Config));
            if (!page_var.empty()) background->set_ui_variable(page_var,current);
            if (opening || restart_on_page) {
                scene::InputState input; input.mouse_x=mouse_x; input.mouse_y=mouse_y;
                const auto &state=background->step_ui_background(input,loop);
                if (state.wait==scene::Wait::Error) throw std::runtime_error(state.error);
            }
        } else {
            std::string name="ta_cnf_bg0"+std::to_string(current);
            if (config.field("filenameBG") || config.field("filenameBG1")) {
                name=Field(config,"filenameBG","config_bg");
                for (int i=1;i<=current;++i) name=Field(config,"filenameBG"+std::to_string(i),name);
            }
            static_image=Art(name);
        }
    }

    bool Active(const Control &c) const {
        switch (c.kind) {
        case Kind::Page: return current==c.value;
        case Kind::Theme: return game.runtime()->system_voice_selection()==c.value;
        case Kind::VoiceSwitch: case Kind::VoiceLevel: {
            const auto group = unsigned(c.parameter);
            return (game.runtime()->voice_off()[group % 32] & (nnn::Word{1} << (group / 32))) == 0;
        }
        case Kind::Toggle: return game.get_system_parameter(c.parameter)!=0;
        case Kind::Radio: return game.get_system_parameter(c.parameter)==c.value;
        default: return false;
        }
    }
    bool Shown(const Control &c) const {
        return c.page == current || c.kind == Kind::Close || (c.kind == Kind::Page && c.page == 0);
    }
    bool Enabled(const Control &c) const {
        return !c.locked && (c.switch_id<0 || game.get_system_parameter(c.switch_id)) &&
            (c.kind!=Kind::VoiceLevel || Active(c)) && (c.kind!=Kind::Window || c.value>1);
    }
    const Sprite &Skin(const Control &c) const { return Active(c)?c.button.on:c.button.off; }

    void Cue(const Sprite &s) {
        if (s.sound>0) game.audio().play_system_se(s.sound-1,0,s.volume_type!=0);
        if (s.voice>0) game.audio().play_button_voice(s.voice-1);
    }

    void SetBar(Control &c,int position) {
        position=std::clamp(position,0,c.steps);
        if (c.last_position==position && Position(c,game)==position) return;
        c.last_position=position;
        auto id=c.kind==Kind::VoiceLevel ? nnn::NNNPARAM_CHARAVOICEVOLUME+c.parameter : volumes[c.parameter].parameter;
        game.set_system_parameter(id,RawValue(c,position));
        if (id==nnn::NNNPARAM_MESSAGESPEED) sample_ms=0;
        dirty=true;
    }
    void Drag(int x) {
        auto &c=controls.at(held);
        const auto r=c.button.off.rect;
        const auto delta=std::clamp<int64_t>(int64_t(x)-r.x,0,r.width);
        SetBar(c,int((delta*c.steps+r.width/2)/r.width));
    }
    void Feedback(const Control &c) {
        if (c.kind==Kind::Slider && config.integer("extSeFlag",0)) game.audio().play_config_feedback(c.parameter,Position(c,game),c.steps);
        if (c.kind==Kind::VoiceLevel) {
            const int cue=config.integer("charaVoiceVolumeSE"+std::to_string(c.parameter+1),0);
            if (cue>0) game.audio().play_system_se(cue-1);
        }
    }

    Action Activate(const Control &c) {
        if (!Enabled(c)) return Action::None;
        Cue(Skin(c)); dirty=true;
        switch (c.kind) {
        case Kind::Page: if (current!=c.value) SetPage(c.value); break;
        case Kind::Close: return Action::Close;
        case Kind::Toggle: game.set_system_parameter(c.parameter,!Active(c)); break;
        case Kind::Radio:
            game.set_system_parameter(c.parameter,c.value);
            if (c.parameter==nnn::NNNPARAM_SCREENMODE) return c.value ? Action::Fullscreen : Action::Windowed;
            break;
        case Kind::VoiceSwitch: {
            auto flags=game.runtime()->voice_off();
            // The mixer maps the one-based character IDs to this zero-based button group.
            const auto group = unsigned(c.parameter);
            flags[group % 32] ^= nnn::Word{1} << (group / 32);
            game.runtime()->set_voice_off(flags);
            game.apply_runtime_parameters();
            break;
        }
        case Kind::Theme:
            game.runtime()->set_system_voice_selection(c.value); game.apply_runtime_parameters(); break;
        case Kind::Window:
            game.runtime()->set_message_window((std::clamp(game.runtime()->message_window(),0,c.value-1)+1)%c.value); break;
        default: break;
        }
        return Action::None;
    }

    int Hit(int x,int y) const {
        for (size_t i=controls.size();i-->0;) {
            const auto &c=controls[i];
            if (!Shown(c) || !Enabled(c)) continue;
            Rect r=Skin(c).rect;
            if (IsBar(c)) {r.y-=10; r.height+=20;}
            if (Contains(r,x,y)) return int(i);
        }
        return -1;
    }

    void DrawWindow(const Control &c) {
        const auto r=c.button.off.rect;
        const int opacity=game.window_opacity_percent();
        auto draw=[&](bool name,int x,int y){
            auto texture=presenter.WindowTexture(game,name);
            if (texture) render::paint_texture(output,*texture,{0,0,texture->canvas_width,texture->canvas_height},{x,y},opacity);
        };
        draw(false,r.x,r.y);
        if (window.integer("nameWindowFlag",0))
            draw(true,r.x+window.integer("namePrintX",0)-window.integer("printX",0),
                 r.y+window.integer("namePrintY",200)-window.integer("printY",300));
        const int font=config.integer("messageFontSize",24);
        const auto color=TextColor(config,"messageColor");
        const int line_h=std::max(font,config.integer("messageNextY",30));
        auto label=[&](std::string key,int x,int y,int size,SDL_Color ink){
            const auto value=Field(config,std::move(key));
            if (!value.empty() && value.front()!='@') presenter.Label(output,presenter.text.Decode(value,true),x,y,size,ink);
        };
        for (int i=0;i<std::clamp(config.integer("windowMessageNumber",0),0,32);++i)
            label("windowMessage"+std::to_string(i+1),r.x+config.integer("messagePrintX",0)+i*config.integer("messageNextX",0),
                  r.y+config.integer("messagePrintY",0)+i*line_h,font,color);
        label("nameWindowMessage",r.x+config.integer("namePrintX",0),r.y+config.integer("namePrintY",0),
              config.integer("nameFontSize",font),TextColor(config,"nameColor",color));
    }

    void DrawSample() {
        if (current!=config.integer("sampleTextPrintPage",1)) return;
        size_t chars=sample_visible;
        const int size=config.integer("sampleTextFontSize",24), next=std::max(size,config.integer("sampleTextNextY",28));
        int y=config.integer("sampleTextPrintY",0);
        for (const auto &line:sample_lines) {
            size_t end=0;
            while (end<line.size() && chars) {
                ++end;
                while (end<line.size() && (uint8_t(line[end])&0xc0)==0x80) ++end;
                --chars;
            }
            if (end) presenter.Label(output,line.substr(0,end),config.integer("sampleTextPrintX",0),y,size,TextColor(config,"sampleTextColor"));
            y+=next;
        }
    }

    void DrawControls() {
        for (int index=0;index<int(controls.size());++index) {
            const auto &c=controls[index];
            if (!Shown(c)) continue;
            if (c.kind==Kind::Window) {DrawWindow(c); continue;}
            const auto &s=Skin(c);
            const auto &art=Art(s.name);
            if (!art) continue;
            Rect source{0,0,s.rect.width,s.rect.height};
            render::PictureStyle style;
            if (IsBar(c)) {
                const int position=Position(c,game);
                source.width=c.steps ? int((int64_t(source.width)*position+c.steps/2)/c.steps) : source.width;
                if (!Enabled(c)) style.opacity=43;
            } else {
                const auto frame=!Enabled(c)?3:held==index?2:focus==index?1:0;
                auto origin=s.source[frame];
                if (origin.x<0 || origin.y<0 || origin.x>=art->canvas_width || origin.y>=art->canvas_height) origin=s.source[0];
                source.x=origin.x; source.y=origin.y;
            }
            render::paint_texture(output,*art,source,{s.rect.x,s.rect.y},style);
        }
        DrawSample();
    }

    const Surface *Frame(uint32_t ms) {
        if (background) {
            scene::InputState input; input.mouse_x=mouse_x; input.mouse_y=mouse_y;
            input.held=pointer_held; input.advance=background_click; background_click=false;
            const auto &state=background->tick_ui_background(input,loop,ms);
            if (state.wait==scene::Wait::Error) throw std::runtime_error(state.error);
            dirty=dirty || background->needs_redraw();
        }
        if (sample_length && current==config.integer("sampleTextPrintPage",1)) {
            const auto rate=game.settings_text_rate(game.get_system_parameter(nnn::NNNPARAM_MESSAGESPEED),
                                                  game.get_system_parameter(nnn::NNNPARAM_AUTOMODE)!=0);
            if (rate) {
                const uint64_t duration = (uint64_t(sample_length) * 1000 + rate - 1) / rate;
                sample_ms += ms;
                if (config.integer("sampleTextLoop",0))
                    sample_ms %= duration + std::max(0,config.integer("sampleTextWait",5000));
                else sample_ms = std::min(sample_ms, duration);
                const size_t visible = std::min<uint64_t>(sample_length, std::min(sample_ms,duration)*rate/1000);
                dirty = dirty || visible != sample_visible;
                sample_visible = visible;
            }
        }
        if (!dirty) return nullptr;
        if (background) output=background->surface();
        else {
            output.width=width; output.height=height;
            output.rgb.assign(size_t(width)*height*3,0);
            if (static_image) render::paint_texture(output,*static_image,{0,0,static_image->canvas_width,static_image->canvas_height},{0,0});
        }
        DrawControls();
        if (background) background->after_present();
        dirty=false;
        return &output;
    }
};

std::unique_ptr<SettingsPage> SettingsPage::Open(GameSession &game,Presentation &presentation,int remembered_page) {
    auto config=LoadConfig(game,"config.xtx");
    if (!(config.field("musicVolumePrintX") && config.field("musicBarFileName")) &&
        config.integer("expRadioNumber",0)<=0 && config.integer("expCheckNumber",0)<=0) return {};
    return std::unique_ptr<SettingsPage>(new SettingsPage(std::make_unique<Impl>(game,presentation,std::move(config),remembered_page)));
}
SettingsPage::SettingsPage(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
SettingsPage::~SettingsPage() = default;
const Surface *SettingsPage::Frame(uint32_t elapsed_ms) { return impl_->Frame(elapsed_ms); }
int SettingsPage::page() const { return impl_->current; }

Action SettingsPage::Point(Pointer event,int x,int y) {
    auto &m=*impl_;
    m.mouse_x=x; m.mouse_y=y;
    const auto hit=m.Hit(x,y);
    if (m.focus!=hit || event!=Pointer::Move) m.dirty=true;
    m.focus=hit;
    switch (event) {
    case Pointer::Down:
        m.held=hit; m.pointer_held=true; m.background_click=true;
        if (hit>=0 && IsBar(m.controls[hit])) m.Drag(x);
        break;
    case Pointer::Move:
        if (m.held>=0 && IsBar(m.controls[m.held])) m.Drag(x);
        break;
    case Pointer::Up: {
        const int pressed=m.held;
        m.pointer_held=false;
        if (pressed>=0 && IsBar(m.controls[pressed])) {
            m.Drag(x); m.Feedback(m.controls[pressed]);
        }
        m.held=-1;
        if (pressed>=0 && pressed==hit && !IsBar(m.controls[hit])) return m.Activate(m.controls[hit]);
        break;
    }
    case Pointer::Cancel: m.held=-1; m.pointer_held=false; m.background_click=false; break;
    }
    return Action::None;
}

Action SettingsPage::Press(Key key) {
    auto &m=*impl_;
    if (key==Key::Confirm && m.focus>=0) return m.Activate(m.controls[m.focus]);
    const int direction=key==Key::Previous || key==Key::Left ? -1 : 1;
    if ((key==Key::Left || key==Key::Right) && m.focus>=0 && IsBar(m.controls[m.focus]) && m.Enabled(m.controls[m.focus])) {
        auto &c=m.controls[m.focus];
        m.SetBar(c,Position(c,m.game)+direction); m.Feedback(c);
    } else if (key!=Key::Confirm) {
        int index=m.focus;
        for (size_t i=0;i<m.controls.size();++i) {
            index=(index+direction+int(m.controls.size()))%int(m.controls.size());
            if (m.Shown(m.controls[index]) && m.Enabled(m.controls[index])) { m.focus=index; break; }
        }
        m.dirty=true;
    }
    return Action::None;
}

} // namespace emberfall::sdl

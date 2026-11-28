#pragma once

#include "nnn/runtime_context.hpp"
#include "nnn/snapshot.hpp"

namespace emberfall::sdl {

// Companion to the game's ordinary PC story slots. Keep desktop preferences,
// read flags and unlocks together without rewriting the PC global archive.
inline nnn::snapshot::Bytes SystemProgress(const nnn::RuntimeContext &runtime) {
    nnn::snapshot::Writer out;
    const auto state = runtime.preview_state();
    out(uint32_t{0x32504745}); // EGP2
    out(state.variables, state.progress, state.text.surname, state.text.given_name, state.text.system_replacements);
    out(state.optional_progress->terms, state.optional_progress->voice_words, state.optional_progress->voice_role_words);
    std::vector<std::pair<nnn::Word, nnn::Value>> parameters;
    for (nnn::Word id = 0; id < nnn::NNNPARAM_CHARAVOICEVOLUME + nnn::runtime_character_volume_count; ++id) {
        nnn::Value value;
        if (state.parameters.get(id,value)) parameters.emplace_back(id,value);
    }
    out.records(parameters,256,[](auto &writer,const auto &item){ writer(item.first,item.second); });
    out(state.voice_off,state.system_voice,state.window);
    auto words = [](auto &writer, nnn::Word word) { writer(word); };
    out.records(runtime.snapshot_read(), nnn::RuntimeContext::max_read_messages, words);
    out.records(runtime.snapshot_gallery(), nnn::RuntimeContext::max_gallery_unlocks, words);
    return std::move(out.bytes);
}

// The caller owns a fresh context until every field has passed validation.
inline void RestoreSystemProgress(nnn::RuntimeContext &runtime, const nnn::snapshot::Bytes &bytes) {
    nnn::snapshot::Reader in(bytes);
    uint32_t magic = 0;
    in(magic);
    if (magic != 0x31504745 && magic != 0x32504745) throw std::runtime_error("Unknown Emberfall SDL global save");
    nnn::SystemVariables vars{};
    nnn::ScriptProgress progress{};
    nnn::RuntimeTextState text;
    nnn::RuntimeOptionalProgress optional;
    std::vector<std::pair<nnn::Word,nnn::Value>> parameters;
    std::array<nnn::Word,32> voice_off{};
    nnn::Value system_voice=0, window=0;
    in(vars, progress, text.surname, text.given_name, text.system_replacements);
    in(optional.terms, optional.voice_words, optional.voice_role_words);
    if (magic == 0x31504745) {
        nnn::Value automatic, volume;
        in(automatic,volume);
        parameters={{nnn::NNNPARAM_AUTOMODE,automatic},{nnn::NNNPARAM_TOTALVOLUME,volume}};
    } else {
        in.records(parameters,256,[](auto &reader,auto &item){ reader(item.first,item.second); });
        in(voice_off,system_voice,window);
        runtime.set_voice_off(voice_off);
        runtime.set_system_voice_selection(system_voice);
        runtime.set_message_window(window);
    }
    std::vector<nnn::Word> read, gallery;
    auto words = [](auto &reader, nnn::Word &word) { reader(word); };
    in.records(read, nnn::RuntimeContext::max_read_messages, words);
    in.records(gallery, nnn::RuntimeContext::max_gallery_unlocks, words);
    if (in.remaining() || !runtime.restore_runtime_text(std::move(text), true) ||
        !runtime.restore_read(read) || !runtime.replace_gallery(gallery))
        throw std::runtime_error("Invalid Emberfall SDL global save");
    runtime.set_system_variables(vars);
    runtime.set_script_progress(progress);
    runtime.restore_optional_progress(optional);
    if (!runtime.update_system_parameters(parameters))
        throw std::runtime_error("Invalid settings in Emberfall SDL global save");
}
} // namespace emberfall::sdl

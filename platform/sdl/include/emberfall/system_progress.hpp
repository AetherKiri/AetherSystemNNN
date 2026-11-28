#pragma once

#include "nnn/runtime_context.hpp"
#include "nnn/snapshot.hpp"

namespace emberfall::sdl {

// Companion to the game's ordinary PC story slots. Keep desktop preferences,
// read flags and unlocks together without rewriting the PC global archive.
inline nnn::snapshot::Bytes SystemProgress(const nnn::RuntimeContext &runtime) {
    nnn::snapshot::Writer out;
    const auto state = runtime.preview_state();
    out(uint32_t{0x31504745}); // EGP1
    out(state.variables, state.progress, state.text.surname, state.text.given_name, state.text.system_replacements);
    out(state.optional_progress->terms, state.optional_progress->voice_words, state.optional_progress->voice_role_words);
    for (auto id : {nnn::NNNPARAM_AUTOMODE, nnn::NNNPARAM_TOTALVOLUME}) out(state.parameters.get(id));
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
    if (magic != 0x31504745) throw std::runtime_error("Unknown Emberfall SDL global save");
    nnn::SystemVariables vars{};
    nnn::ScriptProgress progress{};
    nnn::RuntimeTextState text;
    nnn::RuntimeOptionalProgress optional;
    int32_t automatic = 0, volume = 0;
    in(vars, progress, text.surname, text.given_name, text.system_replacements);
    in(optional.terms, optional.voice_words, optional.voice_role_words, automatic, volume);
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
    runtime.update_system_parameters({{nnn::NNNPARAM_AUTOMODE, automatic}, {nnn::NNNPARAM_TOTALVOLUME, volume}});
}
} // namespace emberfall::sdl

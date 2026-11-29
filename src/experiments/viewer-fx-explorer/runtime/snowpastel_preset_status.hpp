// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include <algorithm>
#include <chrono>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace snowpastel::preset_status
{
// Author's compatibility note: ipsushade-reference/README.md, "shadows ... too dark".
// This is an exact filename/name mapping, not a general unknown-technique fallback.
template <typename Has>
inline std::string canonical(const std::string &key, Has has)
{
    if (key == "qMXAO@qUINT_mxao.fx" && !has("qMXAO", "qUINT_mxao.fx") && has("MXAO", "qUINT_mxao.fx"))
        return "MXAO@qUINT_mxao.fx";
    return key;
}

template <typename Has>
inline void normalize(std::vector<std::string> &keys, Has has)
{
    std::vector<std::string> result;
    for (const auto &key : keys)
    {
        auto name = canonical(key, has);
        // Preserve the explicit canonical technique's original sorting position.
        if (name != key && std::find(keys.begin(), keys.end(), name) != keys.end()) continue;
        if (std::find(result.begin(), result.end(), name) == result.end()) result.push_back(std::move(name));
    }
    keys = std::move(result);
}

enum class issue_kind { missing_file, compilation, technique, input, image };
struct issue { issue_kind kind; std::string key; };
struct report { size_t enabled = 0, aliases = 0; std::vector<issue> issues; };

// Inputs are the native runtime's actual loaded objects, never TechniqueSorting.
// Kept templated so classification and alias handling have small standalone tests.
template <typename Effects, typename Techniques, typename Textures, typename Missing>
inline report inspect(const std::vector<std::string> &requests, const Effects &effects,
    const Techniques &techniques, const Textures &textures, bool loading, Missing missing)
{
    report out;
    // Worker threads may still be growing native effect/technique arrays.
    if (loading) return out;
    const auto has = [&](const std::string &name, const std::string &file) {
        return std::any_of(techniques.begin(), techniques.end(), [&](const auto &t) {
            return t.name == name && effects[t.effect_index].source_file.filename().u8string() == file;
        });
    };
    const auto add = [&](issue_kind kind, std::string key) {
        if (std::none_of(out.issues.begin(), out.issues.end(), [&](const auto &i) { return i.kind == kind && i.key == key; }))
            out.issues.push_back({kind, std::move(key)});
    };
    for (const auto &raw : requests)
    {
        const auto key = canonical(raw, has);
        out.aliases += key != raw;
        if (loading) continue;
        const auto at = key.find('@');
        const auto name = key.substr(0, at);
        const auto file = at == std::string::npos ? std::string() : key.substr(at + 1);
        const auto e = std::find_if(effects.begin(), effects.end(), [&](const auto &e) { return e.source_file.filename().u8string() == file; });
        if (!file.empty() && e == effects.end()) { add(issue_kind::missing_file, raw); continue; }
        if (e != effects.end() && e->skipped) continue; // Native deferred load, not an unsupported FX.
        if (e != effects.end() && !e->compiled) { add(issue_kind::compilation, raw); continue; }
        if (std::none_of(techniques.begin(), techniques.end(), [&](const auto &t) {
            return t.name == name && (file.empty() || effects[t.effect_index].source_file.filename().u8string() == file);
        })) add(issue_kind::technique, raw);
    }
    for (const auto &t : techniques)
    {
        if (!t.enabled) continue;
        const auto &e = effects[t.effect_index];
        if (!e.compiled) continue;
        ++out.enabled;
        if (loading) continue;
        const auto key = t.name + '@' + e.source_file.filename().u8string();
        const std::string_view input = missing(e, t);
        if (!input.empty()) add(issue_kind::input, key + " (" + std::string(input) + ')');
        for (const auto &tex : textures)
            if (tex.resource != 0 && tex.semantic.empty() && !tex.loaded && !tex.annotation_as_string("source").empty() &&
                std::find(tex.shared.begin(), tex.shared.end(), t.effect_index) != tex.shared.end())
                add(issue_kind::image, key + " (" + std::string(tex.annotation_as_string("source")) + ')');
    }
    return out;
}

enum class state { stopped, loading, preparing, working, partial, failed, empty };
inline state classify(bool enabled, bool loading, int result, size_t issues, size_t active)
{
    if (!enabled) return state::stopped;
    if (loading) return state::loading;
    if (result < 0) return state::failed;
    if (issues) return state::partial;
    if (!active) return state::empty;
    return result == 1 ? state::working : state::preparing;
}
inline const char *label(state s, bool ja)
{
    switch (s) {
    case state::stopped: return ja ? u8"停止中" : "Off";
    case state::loading: return ja ? u8"読み込み中" : "Loading";
    case state::preparing: return ja ? u8"描画待ち" : "Awaiting render";
    case state::working: return ja ? u8"動作中" : "Working";
    case state::partial: return ja ? u8"一部未解決" : "Partial";
    case state::failed: return ja ? u8"FX処理失敗" : "FX processing failed";
    default: return ja ? u8"有効な効果なし" : "No active effects";
    }
}
inline const char *issue_label(issue_kind k, bool ja)
{
    switch (k) {
    case issue_kind::missing_file: return ja ? u8"FXファイルなし" : "Missing FX file";
    case issue_kind::compilation: return ja ? u8"コンパイル失敗" : "Compilation failed";
    case issue_kind::technique: return ja ? u8"効果名が見つからない" : "Unknown technique";
    case issue_kind::input: return ja ? u8"入力未接続" : "Missing input";
    default: return ja ? u8"素材画像を読み込めない" : "Image not loaded";
    }
}
struct runtime_state
{
    int render_result = 0, capture_result = 0;
    bool incomplete = false;
    std::string notice;
    std::chrono::steady_clock::time_point capture_time{};
    void capture(int result) { capture_result = result; capture_time = std::chrono::steady_clock::now(); }
    bool capture_recent() const { return capture_result && std::chrono::steady_clock::now() - capture_time < std::chrono::seconds(8); }
};
// Runtime calls and GUI are on the GL owner thread. Erased before runtime disposal.
inline std::unordered_map<const void *, runtime_state> states;
}

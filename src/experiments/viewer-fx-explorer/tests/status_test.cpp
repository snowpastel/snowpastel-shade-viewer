#include "../runtime/snowpastel_preset_status.hpp"
#include <cassert>
#include <filesystem>
#include <iostream>
using namespace snowpastel::preset_status;
struct effect { std::filesystem::path source_file; bool skipped = false, compiled = true; };
struct technique { std::string name; size_t effect_index = 0; bool enabled = true; };
struct texture {
    std::string semantic, source; bool loaded = false; std::vector<size_t> shared; unsigned resource = 1;
    std::string_view annotation_as_string(const char *) const { return source; }
};
int main()
{
    int checks = 0;
    const auto check = [&](bool ok) { ++checks; if (!ok) { std::cerr << "Failed check " << checks << '\n'; std::abort(); } };
    auto official = [](const std::string &n, const std::string &f) { return n == "MXAO" && f == "qUINT_mxao.fx"; };
    auto both = [](const std::string &n, const std::string &f) { return (n == "MXAO" || n == "qMXAO") && f == "qUINT_mxao.fx"; };
    const std::string q = "qMXAO@qUINT_mxao.fx", m = "MXAO@qUINT_mxao.fx";
    check(canonical(q, official) == m);
    check(canonical(q, both) == q);
    check(canonical("qMXAO@other.fx", official) == "qMXAO@other.fx");
    check(canonical("qMXAO", official) == "qMXAO");
    std::vector<std::string> keys = {q,"Before@x.fx",m,"After@y.fx"};
    normalize(keys,official);
    check(keys == std::vector<std::string>({"Before@x.fx",m,"After@y.fx"}));
    keys = {q}; normalize(keys, official); check(keys == std::vector<std::string>{m});
    keys = {q,m}; normalize(keys,both); check(keys.size() == 2);
    std::vector<effect> es = {{"qUINT_mxao.fx"},{"Broken.fx",false,false},{"Skipped.fx",true,false}};
    std::vector<technique> ts = {{"MXAO"}};
    std::vector<texture> xs;
    const auto no_input = [](const auto &, const auto &) { return std::string_view(); };
    auto r = inspect({q,m},es,ts,xs,false,no_input);
    check(r.enabled == 1 && r.aliases == 1 && r.issues.empty());
    r = inspect({"Unknown@none.fx","Unknown@none.fx","Unknown@qUINT_mxao.fx","Broken@Broken.fx","X@Skipped.fx"},es,ts,xs,false,no_input);
    check(r.issues.size() == 3);
    check(r.issues[0].kind == issue_kind::missing_file);
    check(r.issues[1].kind == issue_kind::technique);
    check(r.issues[2].kind == issue_kind::compilation);
    xs.push_back({{},"missing.png",false,{0}});
    r = inspect({m},es,ts,xs,false,[](const auto &, const auto &) { return "DEPTH"; });
    check(r.issues.size() == 2 && r.issues[0].kind == issue_kind::input && r.issues[1].kind == issue_kind::image);
    xs[0].resource = 0;
    r = inspect({m},es,ts,xs,false,no_input); check(r.issues.empty());
    ts[0].enabled = false;
    r = inspect({m},es,ts,xs,false,no_input); check(r.enabled == 0 && r.issues.empty());
    r = inspect({"Missing@none.fx"},es,ts,xs,true,no_input); check(r.issues.empty() && r.enabled == 0);
    check(classify(false,false,-7,2,11) == state::stopped);
    check(classify(true,true,-7,2,11) == state::loading);
    check(classify(true,false,-7,2,11) == state::failed);
    check(classify(true,false,1,2,11) == state::partial);
    check(classify(true,false,0,0,11) == state::preparing);
    check(classify(true,false,1,0,11) == state::working);
    check(classify(true,false,1,0,0) == state::empty);
    runtime_state s; check(!s.capture_recent()); s.capture(-9); check(s.capture_recent());
    states[&s] = s; states.erase(&s); check(states.empty());
    std::cout << checks << " status/alias checks passed\n";
}

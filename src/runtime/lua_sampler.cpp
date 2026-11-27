// A sampling profiler for the Lua scripts (setting LuaProfile, or started by a slow [PERF] window): a thread asks the Lua state to take a sample about
// every half millisecond; the report lists the functions by the time spent in them and in what they call, and (with LuaHost_PrintNativeTiming) the natives.

#include "lua_sampler.h"
#include "lua_include.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

void LuaHost_NativeTiming(bool on);
void LuaHost_PrintNativeTiming(int top);

namespace {

lua_State* s_L = nullptr;
std::atomic<bool> s_active{ false };
std::atomic<bool> s_quit{ false };
std::thread s_thread;
std::unordered_map<std::string, int> s_self, s_incl, s_pair;
int s_samples = 0;

std::string frame_name(lua_Debug& ar) {
    std::string src = ar.short_src ? ar.short_src : "?";
    const size_t slash = src.find_last_of("/\\");
    if (slash != std::string::npos) src = src.substr(slash + 1);
    if (ar.source && ar.source[0] != '@' && ar.source[0] != '=') {
        // an embedded chunk: tell them apart by the beginning of their text
        std::string head(ar.source, std::min<size_t>(std::strlen(ar.source), 28));
        for (char& c : head) if (static_cast<unsigned char>(c) < 32) c = ' ';
        src = "<" + head + ">";
    }
    char buf[64];
    std::snprintf(buf, sizeof(buf), ":%d ", ar.linedefined);
    std::string name = ar.name ? ar.name : "";
    if (ar.what && ar.what[0] == 'C') return std::string("[C] ") + name;
    return src + buf + name;
}

void sample_hook(lua_State* L, lua_Debug*) {
    lua_sethook(L, nullptr, 0, 0);
    if (!s_active.load()) return;
    ++s_samples;
    std::vector<std::string> seen;
    lua_Debug ar;
    for (int level = 0; level < 60 && lua_getstack(L, level, &ar); ++level) {
        if (!lua_getinfo(L, "nSl", &ar)) break;
        std::string key = frame_name(ar);
        if (level == 0) ++s_self[key];
        if (level == 1 && !seen.empty()) ++s_pair[seen[0] + "  <-  " + key];
        if (std::find(seen.begin(), seen.end(), key) == seen.end()) {
            seen.push_back(key);
            ++s_incl[key];
        }
    }
}

void sampler_thread() {
    while (!s_quit.load()) {
        std::this_thread::sleep_for(std::chrono::microseconds(500));
        if (s_active.load() && s_L) lua_sethook(s_L, sample_hook, LUA_MASKCOUNT, 1);
    }
}

void print_top(const std::unordered_map<std::string, int>& m, const char* title, int n) {
    std::vector<std::pair<std::string, int>> v(m.begin(), m.end());
    std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    std::cout << "[LUAPROF] ---- " << title << " (" << s_samples << " samples, ~0.5 ms each)" << std::endl;
    for (int i = 0; i < n && i < (int)v.size(); ++i)
        std::cout << "[LUAPROF] " << v[i].second * 100.0 / (s_samples ? s_samples : 1) << "%  " << v[i].first << std::endl;
}

void stop_thread() {
    s_active = false;
    s_quit = true;
    if (s_thread.joinable()) s_thread.join();
}
struct ThreadGuard { ~ThreadGuard() { stop_thread(); } } s_guard;

int l_start(lua_State* L) {
    stop_thread();
    s_self.clear(); s_incl.clear(); s_pair.clear(); s_samples = 0;
    LuaHost_NativeTiming(true);
    s_L = L;
    s_quit = false;
    s_active = true;
    s_thread = std::thread(sampler_thread);
    return 0;
}

int l_stop(lua_State* L) {
    stop_thread();
    lua_sethook(L, nullptr, 0, 0);
    const int n = lua_isnumber(L, 1) ? (int)lua_tonumber(L, 1) : 35;
    print_top(s_self, "self", n);
    print_top(s_incl, "inclusive", n);
    print_top(s_pair, "self <- caller", n);
    LuaHost_NativeTiming(false);
    LuaHost_PrintNativeTiming(14);
    return 0;
}

}  // namespace

void LuaSampler_Shutdown() {
    stop_thread();
    s_L = nullptr;
}

void LuaSampler_Register(lua_State* L) {
    lua_register(L, "__LuaProfStart", l_start);
    lua_register(L, "__LuaProfStop", l_stop);
}

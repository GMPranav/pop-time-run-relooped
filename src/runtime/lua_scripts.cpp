#include "lua_scripts.h"
#include "lua_include.h"
#include "diagnostics.h"
#include "log.h"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;

namespace {

// The parts of a module as (file, text): from TIMERUN_SCRIPTS when that is set (developer diagnostics only), else the compiled-in ones.
std::vector<std::pair<std::string, std::string>> LoadParts(const char* module) {
    std::vector<std::pair<std::string, std::string>> parts;
    if (const char* dir = Diag_Getenv("TIMERUN_SCRIPTS")) {
        std::error_code ec;
        const fs::path folder = fs::path(dir) / module;
        if (fs::is_directory(folder, ec)) {
            std::vector<fs::path> files;
            for (const auto& entry : fs::directory_iterator(folder, ec))
                if (entry.path().extension() == ".lua") files.push_back(entry.path());
            std::sort(files.begin(), files.end());
            for (const auto& f : files) {
                std::ifstream in(f, std::ios::binary);
                std::stringstream ss;
                ss << in.rdbuf();
                std::string text = ss.str();
                text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
                parts.push_back({ std::string(module) + "/" + f.filename().string(), text });
            }
            if (!parts.empty()) return parts;
        }
    }
    for (int i = 0; i < g_lua_script_module_count; ++i) {
        if (strcmp(g_lua_script_modules[i].name, module) != 0) continue;
        for (int p = 0; p < g_lua_script_modules[i].count; ++p)
            parts.push_back({ g_lua_script_modules[i].parts[p].file, g_lua_script_modules[i].parts[p].text });
    }
    return parts;
}

void DumpIfAsked(const char* module, const std::string& text) {
    const char* dir = Diag_Getenv("TIMERUN_DUMP_SCRIPTS");
    if (!dir) return;
    std::error_code ec;
    fs::create_directories(dir, ec);
    std::ofstream out(fs::path(dir) / (std::string(module) + ".lua"), std::ios::binary);
    out << text;
}

}  // namespace

void LuaScripts_InstallLogMapper() { Log_SetLineMapper(LuaScripts_Locate); }

std::string LuaScripts_Joined(const char* module) {
    std::string text;
    for (const auto& part : LoadParts(module)) text += part.second;
    if (text.empty()) std::cerr << "[LUA] no scripts for the module '" << module << "'" << std::endl;
    DumpIfAsked(module, text);
    return text;
}

int LuaScripts_Do(lua_State* L, const char* module) {
    const std::string text = LuaScripts_Joined(module);
    const std::string chunk = std::string("=engine/") + module;
    int rc = luaL_loadbuffer(L, text.data(), text.size(), chunk.c_str());
    if (rc == 0) rc = lua_pcall(L, 0, LUA_MULTRET, 0);
    return rc;
}

std::string LuaScripts_Locate(const std::string& line) {
    static const char kPrefix[] = "engine/";
    size_t at = line.find(kPrefix);
    if (at == std::string::npos) return line;
    at += sizeof(kPrefix) - 1;
    const size_t colon = line.find(':', at);
    if (colon == std::string::npos || colon == at) return line;
    const std::string module = line.substr(at, colon - at);
    size_t digits = colon + 1, end = digits;
    while (end < line.size() && line[end] >= '0' && line[end] <= '9') ++end;
    if (end == digits || end >= line.size() || line[end] != ':') return line;
    const int number = atoi(line.substr(digits, end - digits).c_str());
    int first = 1;   // the number of the first line of the part in the chunk
    for (const auto& part : LoadParts(module.c_str())) {
        const int lines = (int)std::count(part.second.begin(), part.second.end(), '\n');
        if (number < first + std::max(lines, 1)) return line + "  [" + part.first + ":" + std::to_string(number - first + 1) + "]";
        first += lines;
    }
    return line;
}

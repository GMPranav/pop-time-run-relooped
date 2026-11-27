// The virtual file system: the game's data folders (the extracted Spark2 engine and PoPRunner projects, loose files, overrides) are indexed once at
// start-up into one list of virtual paths; a path or a bare file name is resolved to the real file of the highest layer.  Files that exist only in memory
// (VFS_SetMemoryFile) are part of it.

#include "vfs.h"
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <unordered_set>
#include <algorithm>
#include <iostream>

namespace fs = std::filesystem;

static std::unordered_map<std::string, std::string> s_virtual_to_real;
static std::unordered_map<std::string, std::string> s_filename_to_real;
static std::unordered_map<std::string, std::string> s_memory_files;
static std::unordered_set<std::string> s_virtual_dirs;
static bool s_initialized = false;

static std::string normalize_path(const std::string& path) {
    std::string norm = path;
    std::replace(norm.begin(), norm.end(), '\\', '/');
    while (!norm.empty() && norm.front() == '/') {
        norm.erase(norm.begin());
    }
    while (!norm.empty() && norm.back() == '/') {
        norm.pop_back();
    }
    // Lowercase for case-insensitive lookup
    std::string lower = norm;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    return lower;
}

static void index_single_root(const std::string& root_dir, 
                              const std::vector<std::string>& aliases, 
                              const std::vector<std::string>& sub_strip = {}) {
    std::error_code ec;
    if (!fs::exists(root_dir, ec)) return;

    size_t root_len = root_dir.size();
    while (root_len > 0 && (root_dir[root_len - 1] == '/' || root_dir[root_len - 1] == '\\')) {
        root_len--;
    }

    for (const auto& entry : fs::recursive_directory_iterator(root_dir, fs::directory_options::skip_permission_denied, ec)) {
        if (!entry.is_regular_file(ec)) continue;

        std::string full_path = entry.path().generic_string();
        if (full_path.size() <= root_len) continue;
        std::string rel_path = full_path.substr(root_len + 1);

        for (const auto& alias : aliases) {
            std::string virt_path = alias.empty() ? rel_path : (alias + "/" + rel_path);
            std::string key = normalize_path(virt_path);
            if (s_virtual_to_real.find(key) == s_virtual_to_real.end()) {
                s_virtual_to_real[key] = full_path;
            }
        }

        for (const auto& sub : sub_strip) {
            if (rel_path.rfind(sub, 0) == 0) {
                std::string stripped = rel_path.substr(sub.size());
                std::string key = normalize_path(stripped);
                if (s_virtual_to_real.find(key) == s_virtual_to_real.end()) {
                    s_virtual_to_real[key] = full_path;
                }
            }
        }

        std::string filename = entry.path().filename().generic_string();
        std::string fn_key = normalize_path(filename);
        if (s_filename_to_real.find(fn_key) == s_filename_to_real.end()) {
            s_filename_to_real[fn_key] = full_path;
        }

        // Index all directory prefixes for fast O(1) VFS_DirectoryExists checks
        {
            std::string virt_path;
            if (!aliases.empty() && !aliases[0].empty()) {
                virt_path = aliases[0] + "/" + rel_path;
            } else {
                virt_path = rel_path;
            }
            std::string key = normalize_path(virt_path);
            size_t pos = 0;
            while ((pos = key.find('/', pos)) != std::string::npos) {
                s_virtual_dirs.insert(key.substr(0, pos + 1));
                pos++;
            }
        }
    }
}

static std::string s_data_prefix = "";
static bool s_overlay_enabled = false;
void VFS_EnableCustomSkins(bool on) { s_overlay_enabled = on; }   // before VFS_Init

void VFS_Shutdown() {
    s_virtual_to_real.clear();
    s_filename_to_real.clear();
    s_memory_files.clear();
    s_virtual_dirs.clear();
    s_initialized = false;
}

void VFS_Init() {
    if (s_initialized) return;

    if (fs::exists("data/extracted_Spark2Engine")) {
        s_data_prefix = "data/";
    } else if (fs::exists("game/data/extracted_Spark2Engine")) {
        s_data_prefix = "game/data/";
    } else if (fs::exists("extracted_Spark2Engine")) {
        s_data_prefix = "";
    } else if (fs::exists("../data/extracted_Spark2Engine")) {
        s_data_prefix = "../data/";
    } else if (fs::exists("../game/data/extracted_Spark2Engine")) {
        s_data_prefix = "../game/data/";
    }

    s_virtual_to_real.reserve(32768);
    s_filename_to_real.reserve(16384);
    s_virtual_dirs.reserve(8192);

    // 0. Optional mod assets (made with tools/skin_tool, or placed by hand; same layout as the PoPRunner root), above everything else
    if (s_overlay_enabled) index_single_root(s_data_prefix + "mods/custom_skins", { "", "PoPRunner", "extracted_PoPRunner" });

    // 1. CosmosOverrides (highest priority)
    index_single_root(s_data_prefix + "extracted_Spark2Projects_loose/CosmosOverrides", { "CosmosOverrides", "" });

    // 2. PoPRunner
    index_single_root(s_data_prefix + "extracted_PoPRunner",
                      { "", "PoPRunner", "extracted_PoPRunner" },
                      { "Code/", "Data/", "Resources/" });

    // 3. Spark2Projects loose
    index_single_root(s_data_prefix + "extracted_Spark2Projects_loose",
                      { "", "Spark2Projects", "extracted_Spark2Projects_loose" });

    // 4. Spark2Engine
    index_single_root(s_data_prefix + "extracted_Spark2Engine",
                      { "", "Spark2Engine", "extracted_Spark2Engine" },
                      { "_Common/", "_GeeaEngine/", "_Freetype/", "__ClassSystem/" });

    std::cout << "[VFS] Indexed " << s_virtual_to_real.size() << " unique virtual paths across game directories (prefix: '" << s_data_prefix << "')." << std::endl;
    s_initialized = true;
}

void VFS_SetMemoryFile(const std::string& virtual_path, const std::string& content) {
    std::string key = normalize_path(virtual_path);
    s_memory_files[key] = content;
}

bool VFS_GetMemoryFile(const std::string& virtual_path, std::string& out_content) {
    std::string key = normalize_path(virtual_path);
    auto it = s_memory_files.find(key);
    if (it != s_memory_files.end()) {
        out_content = it->second;
        return true;
    }
    return false;
}

bool VFS_Resolve(const std::string& virtual_path, std::string& out_real_path) {
    if (!s_initialized) VFS_Init();

    // 0. Check in-memory files first
    std::string key = normalize_path(virtual_path);
    if (s_memory_files.find(key) != s_memory_files.end()) {
        out_real_path = virtual_path;
        return true;
    }

    // 1. Direct filesystem check first if path exists as given
    if (fs::exists(virtual_path)) {
        out_real_path = virtual_path;
        std::replace(out_real_path.begin(), out_real_path.end(), '\\', '/');
        return true;
    }

    // 2. Exact virtual path lookup
    auto it = s_virtual_to_real.find(key);
    if (it != s_virtual_to_real.end()) {
        out_real_path = it->second;
        return true;
    }

    // 3. Try stripping known folder prefixes
    std::vector<std::string> prefixes_to_strip = {
        "game/data/extracted_spark2projects_loose/",
        "game/data/extracted_poprunner/",
        "game/data/extracted_spark2engine/",
        "game/data/",
        "data/extracted_spark2projects_loose/",
        "data/extracted_poprunner/",
        "data/extracted_spark2engine/",
        "data/",
        "extracted_spark2projects_loose/",
        "extracted_poprunner/",
        "extracted_spark2engine/",
        "spark2projects/",
        "poprunner/",
        "spark2engine/"
    };
    for (const auto& pfx : prefixes_to_strip) {
        if (key.rfind(pfx, 0) == 0) {
            std::string sub = key.substr(pfx.size());
            auto sub_it = s_virtual_to_real.find(sub);
            if (sub_it != s_virtual_to_real.end()) {
                out_real_path = sub_it->second;
                return true;
            }
        }
    }

    // 4. Try prefixing with project root folders on disk in priority order
    std::vector<std::string> roots_to_try = {
        s_data_prefix + "extracted_Spark2Projects_loose/CosmosOverrides/",
        s_data_prefix + "extracted_PoPRunner/",
        s_data_prefix + "extracted_Spark2Projects_loose/",
        s_data_prefix + "extracted_Spark2Engine/"
    };
    for (const auto& r : roots_to_try) {
        std::string test_path = r + key;
        if (fs::exists(test_path)) {
            out_real_path = test_path;
            return true;
        }
    }

    // 5. Filename lookup as last resort (only if no directory match succeeded)
    fs::path p(virtual_path);
    std::string fn_key = normalize_path(p.filename().generic_string());
    auto fn_it = s_filename_to_real.find(fn_key);
    if (fn_it != s_filename_to_real.end()) {
        out_real_path = fn_it->second;
        return true;
    }

    return false;
}

bool VFS_ResolveIndexed(const std::string& virtual_path, std::string& out_real_path) {
    if (!s_initialized) VFS_Init();
    std::string key = normalize_path(virtual_path);
    auto it = s_virtual_to_real.find(key);
    if (it != s_virtual_to_real.end()) {
        out_real_path = it->second;
        return true;
    }
    static const char* const prefixes[] = {
        "game/data/extracted_spark2projects_loose/", "game/data/extracted_poprunner/", "game/data/extracted_spark2engine/",
        "game/data/", "data/extracted_spark2projects_loose/", "data/extracted_poprunner/", "data/extracted_spark2engine/",
        "data/", "extracted_spark2projects_loose/", "extracted_poprunner/", "extracted_spark2engine/",
        "spark2projects/", "poprunner/", "spark2engine/" };
    for (const char* pfx : prefixes) {
        const size_t n = std::char_traits<char>::length(pfx);
        if (key.compare(0, n, pfx) == 0) {
            auto sub_it = s_virtual_to_real.find(key.substr(n));
            if (sub_it != s_virtual_to_real.end()) {
                out_real_path = sub_it->second;
                return true;
            }
        }
    }
    auto fn_it = s_filename_to_real.find(normalize_path(fs::path(virtual_path).filename().generic_string()));
    if (fn_it != s_filename_to_real.end()) {
        out_real_path = fn_it->second;
        return true;
    }
    return false;
}

bool VFS_FindFile(const std::string& filename, std::string& out_real_path) {
    if (!s_initialized) VFS_Init();

    std::string fn_key = normalize_path(filename);
    if (s_memory_files.find(fn_key) != s_memory_files.end()) {
        out_real_path = filename;
        return true;
    }

    auto it = s_filename_to_real.find(fn_key);
    if (it != s_filename_to_real.end()) {
        out_real_path = it->second;
        return true;
    }

    return VFS_Resolve(filename, out_real_path);
}

bool VFS_FileExists(const std::string& virtual_path) {
    std::string dummy;
    return VFS_Resolve(virtual_path, dummy);
}

bool VFS_DirectoryExists(const std::string& virtual_dir) {
    if (!s_initialized) VFS_Init();
    std::string norm = normalize_path(virtual_dir);
    if (norm.empty()) return false;
    if (norm.back() != '/') norm += '/';

    // O(1) lookup in pre-built directory prefix index
    if (s_virtual_dirs.count(norm)) return true;

    // Fallback: check physical roots on disk
    std::vector<std::string> roots = {
        s_data_prefix + "extracted_Spark2Projects_loose/CosmosOverrides/",
        s_data_prefix + "extracted_PoPRunner/",
        s_data_prefix + "extracted_Spark2Projects_loose/",
        s_data_prefix + "extracted_Spark2Engine/"
    };
    for (const auto& r : roots) {
        std::string test_dir = r + norm;
        if (fs::is_directory(test_dir)) return true;
    }

    if (fs::is_directory(virtual_dir)) return true;

    return false;
}

bool VFS_ReadFile(const std::string& virtual_path, std::vector<uint8_t>& out_bytes) {
    std::string mem_content;
    if (VFS_GetMemoryFile(virtual_path, mem_content)) {
        out_bytes.assign(mem_content.begin(), mem_content.end());
        return true;
    }

    std::string real_path;
    if (!VFS_Resolve(virtual_path, real_path)) {
        return false;
    }

    // Check if resolved path is in memory
    if (VFS_GetMemoryFile(real_path, mem_content)) {
        out_bytes.assign(mem_content.begin(), mem_content.end());
        return true;
    }

    std::ifstream file(real_path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) return false;

    std::streamsize size = file.tellg();
    file.seekg(0, std::ios::beg);

    out_bytes.resize(static_cast<size_t>(size));
    if (!file.read(reinterpret_cast<char*>(out_bytes.data()), size)) {
        return false;
    }
    return true;
}

bool VFS_ReadString(const std::string& virtual_path, std::string& out_str) {
    if (VFS_GetMemoryFile(virtual_path, out_str)) {
        return true;
    }
    std::vector<uint8_t> bytes;
    if (!VFS_ReadFile(virtual_path, bytes)) return false;
    out_str.assign(bytes.begin(), bytes.end());
    return true;
}

static std::vector<std::string> get_layer_roots() {
    std::string pfx = normalize_path(s_data_prefix);
    if (!pfx.empty() && pfx.back() != '/') {
        pfx += "/";
    }
    return {
        pfx + "extracted_spark2projects_loose/cosmosoverrides/",
        pfx + "extracted_poprunner/",
        pfx + "extracted_spark2projects_loose/",
        pfx + "extracted_spark2engine/"
    };
}

static std::string get_layer_subpath(const std::string& real_norm, int& out_layer) {
    auto layer_roots = get_layer_roots();
    for (size_t i = 0; i < layer_roots.size(); ++i) {
        if (real_norm.rfind(layer_roots[i], 0) == 0) {
            out_layer = static_cast<int>(i);
            return real_norm.substr(layer_roots[i].size());
        }
    }
    static const std::vector<std::string> bare_roots = {
        "extracted_spark2projects_loose/cosmosoverrides/",
        "extracted_poprunner/",
        "extracted_spark2projects_loose/",
        "extracted_spark2engine/"
    };
    for (size_t i = 0; i < bare_roots.size(); ++i) {
        if (real_norm.rfind(bare_roots[i], 0) == 0) {
            out_layer = static_cast<int>(i);
            return real_norm.substr(bare_roots[i].size());
        }
    }
    out_layer = 999;
    return real_norm;
}

std::vector<std::string> VFS_ListFiles(const std::string& dir, const std::string& ext) {
    if (!s_initialized) VFS_Init();
    std::string norm_dir = normalize_path(dir);
    std::string norm_ext = ext;
    std::transform(norm_ext.begin(), norm_ext.end(), norm_ext.begin(), ::tolower);

    // Build candidate search directory prefixes
    std::vector<std::string> search_dirs;
    if (!norm_dir.empty()) {
        search_dirs.push_back(norm_dir);
        
        if (norm_dir.rfind("poprunner/", 0) == 0) {
            search_dirs.push_back(norm_dir.substr(10));
        } else {
            search_dirs.push_back("poprunner/" + norm_dir);
        }
        if (norm_dir.rfind("spark2engine/", 0) == 0) {
            search_dirs.push_back(norm_dir.substr(13));
        } else {
            search_dirs.push_back("spark2engine/" + norm_dir);
        }
        if (norm_dir.rfind("spark2projects/", 0) == 0) {
            search_dirs.push_back(norm_dir.substr(15));
        } else {
            search_dirs.push_back("spark2projects/" + norm_dir);
        }

        // Handle repeated path pattern (e.g. "A/B/A/B" -> "A/B", "_ai/_ai" -> "_ai")
        size_t len = norm_dir.size();
        if (len >= 3 && (len % 2 == 1)) {
            size_t half = len / 2;
            if (norm_dir[half] == '/' && norm_dir.substr(0, half) == norm_dir.substr(half + 1)) {
                std::string single_part = norm_dir.substr(0, half);
                search_dirs.push_back(single_part);
                if (single_part.rfind("poprunner/", 0) == 0 && single_part.size() > 10) {
                    search_dirs.push_back(single_part.substr(10));
                } else if (single_part.rfind("spark2engine/", 0) == 0 && single_part.size() > 13) {
                    search_dirs.push_back(single_part.substr(13));
                } else if (single_part.rfind("spark2projects/", 0) == 0 && single_part.size() > 15) {
                    search_dirs.push_back(single_part.substr(15));
                }
            }
        }
        auto slash_pos = norm_dir.find('/');
        if (slash_pos != std::string::npos) {
            std::string first_part = norm_dir.substr(0, slash_pos);
            std::string second_part = norm_dir.substr(slash_pos + 1);
            if (first_part == second_part) {
                search_dirs.push_back(first_part);
            }
        }
    }

    struct Candidate {
        int layer;
        std::string subpath;
        std::string real;
    };
    std::unordered_map<std::string, Candidate> best_candidates;
    std::vector<std::string> insertion_order;

    for (const auto& kv : s_virtual_to_real) {
        const std::string& key = kv.first;
        const std::string& real = kv.second;

        bool dir_matched = search_dirs.empty();
        for (const auto& sdir : search_dirs) {
            if (key.rfind(sdir, 0) == 0) {
                if (key.size() == sdir.size() || key[sdir.size()] == '/') {
                    dir_matched = true;
                    break;
                }
            }
        }
        if (!dir_matched) continue;

        if (!norm_ext.empty()) {
            if (key.size() < norm_ext.size() || key.substr(key.size() - norm_ext.size()) != norm_ext) {
                continue;
            }
        }

        std::string real_norm = normalize_path(real);
        int layer = 999;
        std::string subpath = get_layer_subpath(real_norm, layer);

        auto it = best_candidates.find(subpath);
        if (it == best_candidates.end()) {
            best_candidates[subpath] = { layer, subpath, real };
            insertion_order.push_back(subpath);
        } else if (layer < it->second.layer) {
            // Higher priority layer override replaces lower priority one
            it->second = { layer, subpath, real };
        }
    }

    std::vector<std::string> results;
    std::unordered_set<std::string> seen_reals;
    for (const auto& sub : insertion_order) {
        const auto& cand = best_candidates[sub];
        if (seen_reals.insert(cand.real).second) {
            results.push_back(cand.real);
        }
    }
    return results;
}


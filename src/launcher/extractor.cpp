// First-run extraction: the game data is taken from the user's own .ipa (a zip; the files are decrypted and decompressed with src/launcher/codec.cpp),
// written to the data folders, and the text patches of tools/data_patches (embedded in the program) are applied to it.

#include "extractor.h"
#include "codec.h"
#include "embedded_patches.h"
#include "miniz.h"
#ifdef _WIN32
#include <windows.h>
#endif
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

const uint8_t AES_KEY[16] = { 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01, 0x0a };
const uint8_t AES_IV[16] = { 0 };
const char* VIGENERE_KEY = "UBICOSMOS";

struct Reporter {
    ExtractionProgressCallback cb;
    void operator()(float p, const std::string& msg) const { if (cb) cb(p, msg.c_str()); }
};

// ---- names and paths -------------------------------------------------------------------------

std::string decrypt_vigenere(const std::string& name) {
    std::string res;
    size_t k = 0;
    const size_t klen = strlen(VIGENERE_KEY);
    for (char c : name) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
            const int shift = VIGENERE_KEY[k] - 'A';
            const char base = (c >= 'A' && c <= 'Z') ? 'A' : 'a';
            res.push_back((char)((c - base - shift + 26) % 26 + base));
            k = (k + 1) % klen;
        } else {
            res.push_back(c);
        }
    }
    return res;
}

// base / rel, refusing anything that would leave base (absolute paths, "..").
bool safe_join(const fs::path& base, const std::string& rel, fs::path& out) {
    fs::path r = fs::u8path(rel).lexically_normal();
    if (r.empty() || r.is_absolute() || r.has_root_name() || r.has_root_directory()) return false;
    for (const auto& part : r) {
        if (part == "..") return false;
    }
    out = base / r;
    return true;
}

#ifdef _WIN32
// Windows only allows 260 characters in a normal path; the extended "\?\" form lifts that for the deep game
// folders.  Plain Win32 calls are used because the C++ filesystem library does not cope with that form.
std::wstring extended_path(const fs::path& p) {
    std::wstring w = fs::absolute(p).lexically_normal().make_preferred().wstring();
    if (w.rfind(L"\\\\?\\", 0) != 0) w = L"\\\\?\\" + w;
    return w;
}

// Deletes a directory tree, including paths longer than MAX_PATH (std::filesystem::remove_all spins on those).
void remove_tree_w(const std::wstring& dir) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring name = fd.cFileName;
            if (name == L"." || name == L"..") continue;
            const std::wstring full = dir + L"\\" + name;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) remove_tree_w(full);
                else RemoveDirectoryW(full.c_str());
            } else {
                SetFileAttributesW(full.c_str(), FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(full.c_str());
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(dir.c_str());
}

void remove_tree(const fs::path& dir) {
    std::error_code ec;
    if (fs::exists(dir, ec)) remove_tree_w(extended_path(dir));
}

bool write_file(const fs::path& path, const void* data, size_t size) {
    const std::wstring w = extended_path(path);
    // create every missing directory above the file
    for (size_t i = 4; i < w.size(); ++i) {
        if (w[i] == L'\\') CreateDirectoryW(w.substr(0, i).c_str(), nullptr);   // fails harmlessly when it exists
    }
    // a virus scanner may hold a freshly created file for a moment: retry a few times
    HANDLE h = INVALID_HANDLE_VALUE;
    for (int attempt = 0; attempt < 8 && h == INVALID_HANDLE_VALUE; ++attempt) {
        if (attempt) Sleep(25 * attempt);
        h = CreateFileW(w.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    }
    if (h == INVALID_HANDLE_VALUE) { return false; }
    bool ok = true;
    const char* p = (const char*)data;
    while (size > 0 && ok) {
        DWORD chunk = (DWORD)std::min<size_t>(size, 1u << 28), written = 0;
        ok = WriteFile(h, p, chunk, &written, nullptr) && written == chunk;
        p += chunk;
        size -= chunk;
    }
    CloseHandle(h);
    return ok;
}

#else
void remove_tree(const fs::path& dir) {
    std::error_code ec;
    fs::remove_all(dir, ec);
}

bool write_file(const fs::path& path, const void* data, size_t size) {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write((const char*)data, (std::streamsize)size);
    return (bool)f;
}

#endif

bool read_file(const fs::path& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

// ---- Spark2 archive formats -------------------------------------------------------------------

bool decrypt_aes(const uint8_t* data, size_t len, Bytes& out) {
    if (!aes128_cbc_decrypt(AES_KEY, AES_IV, data, len, out)) return false;
    if (!out.empty()) {
        const uint8_t pad = out.back();
        if (pad >= 1 && pad <= 16 && out.size() >= pad) {
            bool ok = true;
            for (size_t i = out.size() - pad; i < out.size(); ++i) ok = ok && out[i] == pad;
            if (ok) out.resize(out.size() - pad);
        }
    }
    return true;
}

// Spark compression header: u32 uncompressed size, u32 method (1 = LZ4).
Bytes decompress_spark(const Bytes& data) {
    if (data.size() < 8) return data;
    uint32_t size, method;
    memcpy(&size, data.data(), 4);
    memcpy(&method, data.data() + 4, 4);
    if (method == 1) {
        Bytes out;
        if (lz4_block_decompress(data.data() + 8, data.size() - 8, size, out)) return out;
    }
    return data;
}

// A ".spd" file is AES encrypted with a Vigenere ciphered name; "<name>.compressed" is also LZ4 packed.
bool process_file_data(const uint8_t* data, size_t len, const std::string& original_name, std::string& final_name, Bytes& out) {
    if (original_name.size() >= 4 && original_name.compare(original_name.size() - 4, 4, ".spd") == 0) {
        Bytes dec;
        if (!decrypt_aes(data, len, dec)) return false;
        std::string real_name = decrypt_vigenere(original_name.substr(0, original_name.size() - 4));
        static const std::string suffix = ".compressed";
        if (real_name.size() >= suffix.size() && real_name.compare(real_name.size() - suffix.size(), suffix.size(), suffix) == 0) {
            final_name = real_name.substr(0, real_name.size() - suffix.size());
            out = decompress_spark(dec);
        } else {
            final_name = real_name;
            out = std::move(dec);
        }
        return true;
    }
    final_name = original_name;
    out.assign(data, data + len);
    return true;
}

struct SpaStats {
    int files = 0;
    int failed = 0;
};

void extract_spa_dir(const JsonValue& node, const Bytes& spa, size_t base_offset, const fs::path& current, SpaStats& stats,
                     const std::function<void()>& tick) {
    if (const JsonValue* files = node.get("f")) {
        for (const JsonValue& entry : files->items) {
            const JsonValue* n = entry.get("n");
            const JsonValue* o = entry.get("o");
            const JsonValue* s = entry.get("s");
            if (!n || !o || !s) { ++stats.failed; continue; }
            const size_t off = (size_t)o->number, size = (size_t)s->number;
            if (base_offset + off + size > spa.size()) { ++stats.failed; continue; }
            std::string final_name;
            Bytes data;
            fs::path out_file;
            const bool p1 = process_file_data(spa.data() + base_offset + off, size, n->str, final_name, data);
            const bool p2 = p1 && safe_join(current, final_name, out_file);
            if (!p2 || !write_file(out_file, data.data(), data.size())) {
                ++stats.failed;
                continue;
            }
            ++stats.files;
            tick();
        }
    }
    if (const JsonValue* dirs = node.get("d")) {
        for (const JsonValue& sub : dirs->items) {
            const JsonValue* dn = sub.get("n");
            fs::path sub_path = current;
            if (dn && !dn->str.empty() && !safe_join(current, dn->str, sub_path)) continue;
            extract_spa_dir(sub, spa, base_offset, sub_path, stats, tick);
        }
    }
}

// Layout: u32 toc size, u8 encrypted flag, toc (JSON), then the file data.
bool extract_spa(const Bytes& spa, const fs::path& out_dir, SpaStats& stats, const std::function<void()>& tick, std::string& error) {
    if (spa.size() < 5) { error = "archive too small"; return false; }
    uint32_t toc_size;
    memcpy(&toc_size, spa.data(), 4);
    const bool encrypted = spa[4] != 0;
    if (5 + (size_t)toc_size > spa.size()) { error = "table of contents is truncated"; return false; }
    Bytes toc;
    if (encrypted) {
        if (!decrypt_aes(spa.data() + 5, toc_size, toc)) { error = "table of contents could not be decrypted"; return false; }
    } else {
        toc.assign(spa.begin() + 5, spa.begin() + 5 + toc_size);
    }
    while (!toc.empty() && toc.back() == 0) toc.pop_back();
    std::string json(toc.begin(), toc.end());
    size_t last = json.rfind('}');
    if (last == std::string::npos) { error = "table of contents is not JSON"; return false; }
    json.resize(last + 1);
    JsonValue root;
    if (!json_parse(json, root)) { error = "table of contents could not be parsed"; return false; }
    std::error_code ec;
    fs::create_directories(out_dir, ec);
    extract_spa_dir(root, spa, 5 + toc_size, out_dir, stats, tick);
    return true;
}

// ---- IPA ---------------------------------------------------------------------------------------

struct Zip {
    mz_zip_archive z;
    FILE* file = nullptr;
    bool open = false;
    ~Zip() {
        if (open) mz_zip_reader_end(&z);
        if (file) fclose(file);
    }
};

bool zip_read(Zip& zip, mz_uint index, Bytes& out) {
    size_t size = 0;
    void* p = mz_zip_reader_extract_to_heap(&zip.z, index, &size, 0);
    if (!p) return false;
    out.assign((const uint8_t*)p, (const uint8_t*)p + size);
    mz_free(p);
    return true;
}

bool ends_with(const std::string& s, const char* suffix) {
    const size_t n = strlen(suffix);
    return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

// ---- patches -----------------------------------------------------------------------------------

std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> lines;
    size_t start = 0;
    for (;;) {
        size_t nl = text.find('\n', start);
        if (nl == std::string::npos) { lines.push_back(text.substr(start)); break; }
        lines.push_back(text.substr(start, nl - start));
        start = nl + 1;
    }
    return lines;
}

std::string normalise_lf(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\r' && i + 1 < s.size() && s[i + 1] == '\n') continue;
        out.push_back(s[i]);
    }
    return out;
}

// "textpatch v1" files (tools/textpatch.py): unified hunks with exact line matching and sha256 checks.
bool apply_textpatch(const std::string& base_lf, const std::string& patch_text, std::string& result, std::string& error) {
    std::vector<std::string> lines = split_lines(patch_text);
    if (lines.empty() || lines[0] != "# textpatch v1") { error = "not a textpatch v1 file"; return false; }
    std::string base_sha, target_sha;
    size_t i = 1;
    for (; i < lines.size() && lines[i].rfind("# ", 0) == 0; ++i) {
        if (lines[i].rfind("# base-sha256: ", 0) == 0) base_sha = lines[i].substr(15);
        else if (lines[i].rfind("# target-sha256: ", 0) == 0) target_sha = lines[i].substr(17);
    }
    if (!base_sha.empty() && sha256_hex(base_lf) != base_sha) {
        error = "base file differs from the one the patch was made against";
        return false;
    }
    std::vector<std::string> src = split_lines(base_lf), dst;
    size_t pos = 0;
    while (i < lines.size()) {
        const std::string& h = lines[i];
        if (h.rfind("@@ -", 0) != 0) {
            if (h.empty()) { ++i; continue; }
            error = "bad patch line: " + h;
            return false;
        }
        long start = 0, count = 1;
        {
            const char* p = h.c_str() + 4;
            char* end;
            start = strtol(p, &end, 10);
            if (*end == ',') count = strtol(end + 1, &end, 10);
        }
        size_t first = (size_t)(count ? start - 1 : start);
        ++i;
        if (first < pos || first > src.size()) { error = "overlapping or out of range hunk"; return false; }
        dst.insert(dst.end(), src.begin() + pos, src.begin() + first);
        pos = first;
        while (i < lines.size() && lines[i].rfind("@@", 0) != 0) {
            const std::string& l = lines[i];
            if (!l.empty() && l[0] == '\\') { ++i; continue; }
            if (l.empty()) { ++i; break; }
            const char tag = l[0];
            const std::string body = l.substr(1);
            if (tag == ' ') {
                if (pos >= src.size() || src[pos] != body) { error = "context mismatch at line " + std::to_string(pos + 1); return false; }
                dst.push_back(src[pos++]);
            } else if (tag == '-') {
                if (pos >= src.size() || src[pos] != body) { error = "removal mismatch at line " + std::to_string(pos + 1); return false; }
                ++pos;
            } else if (tag == '+') {
                dst.push_back(body);
            } else {
                error = "bad hunk line: " + l;
                return false;
            }
            ++i;
        }
    }
    dst.insert(dst.end(), src.begin() + pos, src.end());
    result.clear();
    for (size_t k = 0; k < dst.size(); ++k) {
        if (k) result.push_back('\n');
        result += dst[k];
    }
    if (!target_sha.empty() && sha256_hex(result) != target_sha) {
        error = "patched result does not match the expected checksum";
        return false;
    }
    return true;
}

bool replace_once(std::string& text, const std::string& from, const std::string& to) {
    size_t at = text.find(from);
    if (at == std::string::npos) return false;
    text.replace(at, from.size(), to);
    return true;
}

// Engine stability fixes in FlashExtractor.lua that are not part of data_patches (exact text replacements).
void apply_flash_extractor_fixes(const fs::path& spark_dir, std::string& log) {
    const fs::path file = spark_dir / "_LevelLoader" / "FlashExtractor.lua";
    std::string content;
    if (!read_file(file, content)) return;
    content = normalise_lf(content);

    const std::string old_p1 =
        "local transform = o.symbols[currentEntity.Id].AnimationTable[currentEntity.CurrentAnimation]\n"
        "\t\t\t\t\tif transform.StartAnim == true and transform.AnimTriggered == true then";
    const std::string new_p1 =
        "local animTable = currentSymbol and currentSymbol.AnimationTable\n"
        "\t\t\t\t\tlocal transform = animTable and currentEntity.CurrentAnimation and animTable[currentEntity.CurrentAnimation]\n"
        "\t\t\t\t\tif transform and transform.StartAnim == true and transform.AnimTriggered == true then";
    replace_once(content, old_p1, new_p1);

    const std::string old_p2 =
        "checkAnimationEndEvent = function (o, entity)\n"
        "\tif entity.CurrentAnimation and not o.symbols[entity.Id].animationTable[entity.CurrentAnimation].AnimTriggered then\n"
        "\t\tif o.symbols[entity.Id].animationTable[entity.CurrentAnimation-1] and o.symbols[entity.Id].animationTable[entity.CurrentAnimation-1].IsFinished then\n"
        "\t\t\to.symbols[entity.Id].animationTable[entity.CurrentAnimation-1].IsFinished = false\n"
        "\t\t\to.groupManager:updateMasks()\n"
        "\t\t\tentity:OnAutomaticAnimationsFinished()\n"
        "\t\t\to.automaticAnimationsFinished = true\n"
        "\t\tend\n"
        "\tend\n"
        "end,";
    const std::string new_p2 =
        "checkAnimationEndEvent = function (o, entity)\n"
        "\tlocal sym = o.symbols and o.symbols[entity.Id]\n"
        "\tlocal at = sym and (sym.AnimationTable or sym.animationTable)\n"
        "\tif entity.CurrentAnimation and at and at[entity.CurrentAnimation] and not at[entity.CurrentAnimation].AnimTriggered then\n"
        "\t\tif at[entity.CurrentAnimation-1] and at[entity.CurrentAnimation-1].IsFinished then\n"
        "\t\t\tat[entity.CurrentAnimation-1].IsFinished = false\n"
        "\t\t\to.groupManager:updateMasks()\n"
        "\t\t\tentity:OnAutomaticAnimationsFinished()\n"
        "\t\t\to.automaticAnimationsFinished = true\n"
        "\t\tend\n"
        "\tend\n"
        "end,";
    replace_once(content, old_p2, new_p2);

    std::string crlf;
    for (char c : content) {
        if (c == '\n') crlf += "\r\n"; else crlf.push_back(c);
    }
    write_file(file, crlf.data(), crlf.size());
    log = "Applied engine stability fixes to FlashExtractor.lua.";
}

// tools/data_patches mirrors data/: "<file>.patch" is a delta against the extracted file, anything else is
// authored by the port and copied as is.
void apply_embedded_patches(const fs::path& data_dir, int& patched, int& copied, std::vector<std::string>& failures) {
    for (size_t i = 0; i < g_embedded_patch_count; ++i) {
        const EmbeddedFile& f = g_embedded_patches[i];
        const std::string rel = f.path;
        const std::string content((const char*)f.data, f.size);
        if (ends_with(rel, ".patch")) {
            fs::path dst;
            if (!safe_join(data_dir, rel.substr(0, rel.size() - 6), dst)) { failures.push_back(rel + ": bad path"); continue; }
            std::string base, result, error;
            if (!read_file(dst, base)) { failures.push_back(rel + ": file to patch was not extracted"); continue; }
            const bool crlf = base.find("\r\n") != std::string::npos;
            if (!apply_textpatch(normalise_lf(base), content, result, error)) { failures.push_back(rel + ": " + error); continue; }
            if (crlf) {
                std::string with_crlf;
                for (char c : result) { if (c == '\n') with_crlf += "\r\n"; else with_crlf.push_back(c); }
                result.swap(with_crlf);
            }
            if (!write_file(dst, result.data(), result.size())) { failures.push_back(rel + ": could not write"); continue; }
            ++patched;
        } else {
            fs::path dst;
            if (!safe_join(data_dir, rel, dst) || !write_file(dst, f.data, f.size)) { failures.push_back(rel + ": could not copy"); continue; }
            ++copied;
        }
    }
}

}  // namespace

bool is_game_installed(const char *target_dir) {
    const fs::path data = fs::path(target_dir) / "data";
    std::error_code ec;
    return fs::exists(data / "extracted_PoPRunner", ec) && fs::exists(data / "extracted_Spark2Engine", ec);
}

bool extract_ipa_to_dir(const char *ipa_path, const char *target_dir, ExtractionProgressCallback callback) {
    Reporter report{ callback };
    std::error_code ec;
    const fs::path ipa = fs::u8path(ipa_path);
    if (!fs::is_regular_file(ipa, ec)) {
        report(0.0f, "Error: the IPA file does not exist.");
        return false;
    }

    // Everything is built in data.partial and only replaces data/ when it is complete, so a failed or
    // cancelled extraction never leaves a half populated install behind.
    const fs::path root = fs::absolute(fs::path(target_dir), ec);
    const fs::path data_dir = root / "data";
    const fs::path stage = root / "data.partial";
    remove_tree(stage);
    fs::create_directories(stage, ec);
    if (ec) {
        report(0.0f, "Error: cannot write to " + root.string());
        return false;
    }
    auto fail = [&](const std::string& msg) {
        if (!getenv("TIMERUN_KEEP_STAGE")) remove_tree(stage);
        report(0.0f, "Error: " + msg);
        return false;
    };

    report(0.01f, "Opening IPA...");
    Zip zip;
    memset(&zip.z, 0, sizeof(zip.z));
#ifdef _WIN32
    zip.file = _wfopen(ipa.wstring().c_str(), L"rb");   // wide path: IPA locations may contain non-ASCII characters
#else
    zip.file = fopen(ipa.string().c_str(), "rb");
#endif
    if (!zip.file || !mz_zip_reader_init_cfile(&zip.z, zip.file, 0, 0)) {
        return fail("this is not a readable IPA (zip) file.");
    }
    zip.open = true;
    const mz_uint count = mz_zip_reader_get_num_files(&zip.z);

    std::vector<std::string> names(count);
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat st;
        if (mz_zip_reader_file_stat(&zip.z, i, &st)) names[i] = st.m_filename;
    }
    auto find = [&](const char* suffix) -> int {
        for (mz_uint i = 0; i < count; ++i)
            if (ends_with(names[i], suffix)) return (int)i;
        return -1;
    };

    const fs::path pop_dir = stage / "extracted_PoPRunner";
    const fs::path spark_dir = stage / "extracted_Spark2Engine";
    const fs::path loose_dir = stage / "extracted_Spark2Projects_loose";
    fs::create_directories(pop_dir, ec);
    fs::create_directories(spark_dir, ec);
    fs::create_directories(loose_dir, ec);

    // 1 + 2: the two archives
    struct Archive { const char* suffix; const fs::path* dir; float from, to; const char* label; };
    const Archive archives[] = {
        { "Spark2Engine.spa", &spark_dir, 0.03f, 0.12f, "Unpacking Spark2Engine.spa" },
        { "PoPRunner.spa", &pop_dir, 0.12f, 0.62f, "Unpacking PoPRunner.spa" },
    };
    for (const Archive& a : archives) {
        const int idx = find(a.suffix);
        if (idx < 0) return fail(std::string(a.suffix) + " is not in this IPA. Is it the right game (Prince of Persia: Time Run v2.0.5)?");
        report(a.from, std::string(a.label) + "...");
        Bytes spa;
        if (!zip_read(zip, (mz_uint)idx, spa)) return fail(std::string("could not read ") + a.suffix + " from the IPA.");
        SpaStats stats;
        std::string error;
        int ticks = 0;
        auto tick = [&]() {
            if (++ticks % 200 == 0) report(a.from + (a.to - a.from) * 0.5f, std::string(a.label) + "... " + std::to_string(ticks) + " files");
        };
        if (!extract_spa(spa, *a.dir, stats, tick, error)) return fail(std::string(a.suffix) + ": " + error);
        if (stats.failed > 0) return fail(std::to_string(stats.failed) + " files of " + a.suffix + " could not be unpacked or written (disk full?).");
        if (stats.files == 0) return fail(std::string(a.suffix) + " contained no files (is it the right game?).");
        report(a.to, std::string(a.suffix) + ": " + std::to_string(stats.files) + " files" +
                         (stats.failed ? " (" + std::to_string(stats.failed) + " failed)" : ""));
    }

    // 3: loose Spark2Projects files
    report(0.63f, "Extracting loose Spark2Projects files...");
    for (mz_uint i = 0; i < count; ++i) {
        const std::string& name = names[i];
        if (name.find("Spark2Projects") == std::string::npos || !ends_with(name, ".spd")) continue;
        Bytes raw;
        if (!zip_read(zip, i, raw)) continue;
        const std::string base = name.substr(name.find_last_of('/') == std::string::npos ? 0 : name.find_last_of('/') + 1);
        std::string real_name;
        Bytes content;
        if (!process_file_data(raw.data(), raw.size(), base, real_name, content)) continue;
        const size_t idx = name.find("Spark2Projects");
        std::string sub_path = name.substr(std::min(name.size(), idx + strlen("Spark2Projects") + 1));
        const size_t slash = sub_path.find_last_of('/');
        const std::string sub_dir = slash == std::string::npos ? "" : sub_path.substr(0, slash);
        fs::path out;
        if (safe_join(loose_dir, (sub_dir.empty() ? "" : sub_dir + "/") + real_name, out)) write_file(out, content.data(), content.size());
    }

    // 4: media and launcher artwork
    report(0.72f, "Extracting audio, video and artwork...");
    int media = 0;
    for (mz_uint i = 0; i < count; ++i) {
        const std::string& name = names[i];
        const size_t m = name.find("PoPRunner/Media/");
        if (m != std::string::npos && !name.empty() && name.back() != '/') {
            Bytes data;
            fs::path out;
            if (zip_read(zip, i, data) && safe_join(pop_dir / "Media", name.substr(m + strlen("PoPRunner/Media/")), out)) {
                write_file(out, data.data(), data.size());
                ++media;
                if (media % 50 == 0) report(0.72f + 0.2f * std::min(1.0f, (float)i / (float)count), "Extracting audio, video and artwork...");
            }
        } else if (name.find("iTunesArtwork") != std::string::npos) {
            Bytes data;
            if (zip_read(zip, i, data)) write_file(stage / "app_icon.png", data.data(), data.size());
        } else if (name.find("LaunchImage-Portrait-736h@3x.png") != std::string::npos || name.find("LaunchImage-Portrait.png") != std::string::npos) {
            Bytes data;
            if (zip_read(zip, i, data)) write_file(stage / "app_splash.png", data.data(), data.size());
        }
    }

    // 5: the port's script changes
    report(0.93f, "Applying port patches...");
    int patched = 0, copied = 0;
    // TIMERUN_NO_PATCHES=1 leaves the data as extracted (to regenerate a patch against the pristine file)
    if (!getenv("TIMERUN_NO_PATCHES")) {
        std::string flash_note;
        apply_flash_extractor_fixes(spark_dir, flash_note);
        std::vector<std::string> failures;
        apply_embedded_patches(stage, patched, copied, failures);
        if (!failures.empty()) {
            std::string msg = "the extracted data does not match what the port's patches expect (wrong IPA version?):";
            for (size_t i = 0; i < failures.size() && i < 3; ++i) msg += "\n  " + failures[i];
            return fail(msg);
        }
    }

    // 6: install
    report(0.98f, "Finishing...");
    for (const char* icon : { "app_icon.png", "app_splash.png" }) {
        if (fs::exists(stage / icon, ec)) {
            fs::copy_file(stage / icon, root / icon, fs::copy_options::overwrite_existing, ec);
            fs::remove(stage / icon, ec);
        }
    }
    remove_tree(data_dir);
    fs::rename(stage, data_dir, ec);
    if (ec) {
        remove_tree(stage);
        report(0.0f, "Error: could not move the extracted data into place: " + ec.message());
        return false;
    }
    report(1.0f, "Extraction complete. " + std::to_string(patched) + " patches, " + std::to_string(copied) + " port files applied.");
    return true;
}

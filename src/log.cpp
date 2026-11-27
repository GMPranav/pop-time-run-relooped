// Logging: stdout / stderr are copied into game/logs/timerun.log (the 10 newest runs are kept), every line is tagged with the frame number (f123),
// errors with !.  Log_Limit() rate-limits repeated messages; Log_PerfFrame() writes a [PERF] summary every 300 frames; frames and loads that took long
// leave [HITCH] and [SLOW] lines (what a phone's slow stretches are looked up in).

#include "log.h"
#include "diagnostics.h"
#include "render/renderer/renderer.h"
#include <algorithm>
#include <chrono>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <map>
#include <mutex>
#include <streambuf>
#include <string>
#include <vector>
#include <sys/stat.h>
#ifdef __ANDROID__
#include <android/log.h>
#endif

namespace {

std::mutex s_mutex;
FILE* s_file = nullptr;
int s_frame = 0;
bool s_verbose = false;
long s_stderr_lines = 0;
std::string s_log_path;
std::string (*s_line_mapper)(const std::string&) = nullptr;

// Writes to the console stream it replaced and to the log file.
class TeeBuf : public std::streambuf {
public:
    TeeBuf(std::streambuf* console, bool is_err) : m_console(console), m_err(is_err) {}

protected:
    int_type overflow(int_type c) override {
        if (c == traits_type::eof()) return traits_type::not_eof(c);
        char ch = (char)c;
        return xsputn(&ch, 1) == 1 ? c : traits_type::eof();
    }
    std::streamsize xsputn(const char* s, std::streamsize n) override {
        m_console->sputn(s, n);
#ifdef __ANDROID__
        __android_log_print(m_err ? ANDROID_LOG_WARN : ANDROID_LOG_INFO, "TimeRun", "%.*s", (int)n, s);
#endif
        std::lock_guard<std::mutex> lock(s_mutex);
        if (!s_file) return n;
        // A line is written to the file when it is complete, so that the position of an error inside an engine script can get its file and line
        // appended (Log_SetLineMapper).
        for (std::streamsize i = 0; i < n; ++i) {
            if (m_line_start) {
                m_prefix.clear();
                if (s_frame > 0) m_prefix = "f" + std::to_string(s_frame) + " " + (m_err ? "!" : "");
                else if (m_err) m_prefix = "!";
                if (m_err) ++s_stderr_lines;
                m_line.clear();
                m_line_start = false;
                m_prefix_written = false;
            }
            if (s[i] != '\n') { m_line.push_back(s[i]); continue; }
            if (!m_prefix_written) fputs(m_prefix.c_str(), s_file);
            if (s_line_mapper && !m_prefix_written) fputs(s_line_mapper(m_line).c_str(), s_file);
            else fputs(m_line.c_str(), s_file);
            fputc('\n', s_file);
            m_line_start = true;
#ifdef __ANDROID__
            fflush(s_file);   // the app can be killed at any moment: keep the log complete
#endif
        }
        return n;
    }
    int sync() override {
        m_console->pubsync();
        std::lock_guard<std::mutex> lock(s_mutex);
        if (s_file) {
            if (!m_line_start && !m_line.empty()) {   // an unfinished line (no newline yet) is written as it is, the rest follows
                if (!m_prefix_written) { fputs(m_prefix.c_str(), s_file); m_prefix_written = true; }
                fputs(m_line.c_str(), s_file);
                m_line.clear();
            }
            fflush(s_file);
        }
        return 0;
    }

private:
    std::streambuf* m_console;
    bool m_err;
    bool m_line_start = true;
    bool m_prefix_written = false;   // the prefix of the current line is already in the file (an unfinished line was written out)
    std::string m_prefix, m_line;
};

TeeBuf* s_out_tee = nullptr;
TeeBuf* s_err_tee = nullptr;

struct Limit { int count = 0; int limit = 1; };
std::map<std::string, Limit> s_limits;
int s_hitches = 0;
int s_worst_frame = 0;
double s_worst_ms = 0.0;

}  // namespace

namespace {
// The log of the run before is kept under the time it was last written (timerun_20261111_160320.log); the 10 newest runs are kept, this one included.
void RotateLogs() {
    namespace fs = std::filesystem;
    std::error_code ec;
    auto archive = [&](const char* from) {
        if (!fs::exists(from, ec)) return;
        struct stat st;
        char name[64] = "logs/timerun_old.log";
        if (stat(from, &st) == 0) {
            time_t t = (time_t)st.st_mtime;
            tm lt;
#ifdef _WIN32
            localtime_s(&lt, &t);
#else
            localtime_r(&t, &lt);
#endif
            std::strftime(name, sizeof(name), "logs/timerun_%Y%m%d_%H%M%S.log", &lt);
        }
        std::string to = name;
        for (int n = 2; fs::exists(to, ec); ++n) to = std::string(name).substr(0, std::string(name).size() - 4) + "_" + std::to_string(n) + ".log";
        fs::rename(from, to, ec);
    };
    archive("logs/timerun.prev.log");   // (the name of the old scheme)
    archive("logs/timerun.log");
    std::vector<std::string> old;
    for (const auto& e : fs::directory_iterator("logs", ec)) {
        const std::string n = e.path().filename().string();
        if (n.rfind("timerun_", 0) == 0 && n.size() > 4 && n.compare(n.size() - 4, 4, ".log") == 0) old.push_back(n);
    }
    std::sort(old.begin(), old.end());   // (the time is in the name: oldest first)
    const size_t keep = 9;
    for (size_t i = 0; old.size() > keep && i < old.size() - keep; ++i) fs::remove(fs::path("logs") / old[i], ec);
}
}  // namespace

void Log_Init(int argc, char** argv, bool verbose) {
    s_verbose = verbose;
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories("logs", ec);
    RotateLogs();
    // A second instance (or a read only folder) just means no file; the console log still works.
    s_file = fopen("logs/timerun.log", "wb");
    if (!s_file) return;
    s_log_path = (fs::current_path(ec) / "logs" / "timerun.log").string();
    s_out_tee = new TeeBuf(std::cout.rdbuf(), false);
    s_err_tee = new TeeBuf(std::cerr.rdbuf(), true);
    std::cout.rdbuf(s_out_tee);
    std::cerr.rdbuf(s_err_tee);

    std::cout << "[LOG] writing " << s_log_path << (s_verbose ? " (verbose)" : "") << std::endl;
    std::cout << "[LOG] args:";
    for (int i = 1; i < argc; ++i) std::cout << ' ' << argv[i];
    std::cout << std::endl;
    std::cout << "[LOG] cwd: " << fs::current_path(ec).string() << std::endl;
}

void Log_SetLineMapper(std::string (*mapper)(const std::string&)) { s_line_mapper = mapper; }

void Log_SetFrame(int frame) { s_frame = frame; }

bool Log_Verbose() { return s_verbose; }

void Log_SetVerbose(bool on) {
    if (on == s_verbose) return;
    s_verbose = on;
    if (on) std::cout << "[LOG] verbose: per-asset chatter is on" << std::endl;
}

bool Log_Limit(const std::string& key, int limit) {
    std::lock_guard<std::mutex> lock(s_mutex);
    Limit& l = s_limits[key];
    l.limit = limit;
    return ++l.count <= limit;
}

static double s_asset_ms = 0.0;
static std::map<std::string, std::pair<double, int>> s_asset_kinds;
void Log_AddAssetTime(const char* kind, double ms) {
    s_asset_ms += ms;
    auto& e = s_asset_kinds[kind];
    e.first += ms; ++e.second;
}

void Log_FrameTime(int frame, double tick_ms, double render_ms) {
    const double asset_ms = s_asset_ms;
    s_asset_ms = 0.0;
    const auto kinds = std::move(s_asset_kinds);
    s_asset_kinds.clear();
    const double total = tick_ms + render_ms;
    if (total > s_worst_ms) { s_worst_ms = total; s_worst_frame = frame; }
    // TIMERUN_FRAMESTATS=1: a line every 120 frames with the average Lua time, render time (CPU side) and the real time between frames.
    // When the real time is much longer than the two together, the frame waits for the GPU (or for the display).
    static const bool stats_on = Diag_Getenv("TIMERUN_FRAMESTATS") != nullptr;
    if (stats_on) {
        static auto last = std::chrono::steady_clock::now();
        static double sum_tick = 0, sum_render = 0, sum_wall = 0, max_wall = 0; static int n = 0;
        const auto now = std::chrono::steady_clock::now();
        const double wall = std::chrono::duration<double, std::milli>(now - last).count();
        last = now;
        sum_tick += tick_ms; sum_render += render_ms; sum_wall += wall; if (wall > max_wall) max_wall = wall; ++n;
        if (n >= 120) {
            std::cout << "[FRAMES] f" << frame << " avg lua " << sum_tick / n << " ms, render " << sum_render / n << " ms, wall " << sum_wall / n
                      << " ms (" << 1000.0 * n / sum_wall << " fps), worst wall " << max_wall << " ms" << std::endl;
            sum_tick = sum_render = sum_wall = max_wall = 0; n = 0;
        }
    }
    static const double threshold = Diag_Getenv("TIMERUN_HITCH_MS") ? std::atof(Diag_Getenv("TIMERUN_HITCH_MS")) : 60.0;
    static const int max_lines = Diag_Getenv("TIMERUN_HITCH_MS") ? 400 : 120;   // (the first 120 slow frames; frames over 150 ms are always listed, up to 300)
    if (total < threshold) return;
    ++s_hitches;
    static int big_lines = 0;
    const bool big = total >= 150.0 && big_lines < 300;
    if (big) ++big_lines;
    if (s_hitches <= max_lines || big) {
        std::cout << "[HITCH] frame " << frame << " took " << total << " ms (lua tick " << tick_ms
                  << ", render " << render_ms << ", asset loads " << asset_ms << ")" << std::endl;
        for (const auto& kv : kinds) std::cout << "[HITCH]   " << kv.first << ": " << kv.second.second << " x, " << kv.second.first << " ms" << std::endl;
    }
}


// A [PERF] line every 300 frames: how long frames took (average, median, slowest 5% and 1%, worst), how the time splits (the Lua scripts, the renderer's CPU
// side with its parts, the buffer swap which also waits for the GPU and the display) and how much there was to draw.  The "bound" word names the part that
// takes most of an average frame.  Cheap enough to be always on: it is what a phone's slow stretches are looked up in.
double Log_PerfFrame(int frame, double wall_ms, double lua_ms, double render_ms, double swap_ms, const RendererPerf& rp, const char* page, double lua_mem_kb, int colliders) {
    static std::vector<double> walls;
    static double s_lua = 0, s_render = 0, s_swap = 0, s_gather = 0, s_3d = 0, s_gui = 0, s_part = 0, s_post = 0, s_meshes = 0, s_drawn = 0;
    static double m_lua = 0, m_render = 0, m_swap = 0; static int m_colliders = 0;
    static int n = 0;
    walls.push_back(wall_ms);
    s_lua += lua_ms; s_render += render_ms; s_swap += swap_ms; s_gather += rp.gather_ms; s_3d += rp.scene3d_ms; s_gui += rp.gui_ms;
    s_part += rp.particles_ms; s_post += rp.postfx_ms; s_meshes += rp.meshes; s_drawn += rp.drawn;
    if (colliders > m_colliders) m_colliders = colliders;
    if (lua_ms > m_lua) m_lua = lua_ms;
    if (render_ms > m_render) m_render = render_ms;
    if (swap_ms > m_swap) m_swap = swap_ms;
    if (++n < 300) return 0.0;
    std::vector<double> sorted = walls;
    std::sort(sorted.begin(), sorted.end());
    auto pct = [&](double p) { return sorted[std::min(sorted.size() - 1, (size_t)(p * sorted.size()))]; };
    double wall_sum = 0; for (double w : walls) wall_sum += w;
    const double inv = 1.0 / n;
    const double avg_wall = wall_sum * inv;
    const char* bound = "balanced";
    const double lua = s_lua * inv, render = s_render * inv, swap = s_swap * inv;
    if (swap > 0.5 * avg_wall) bound = "GPU/display-bound (waits in the buffer swap)";
    else if (lua > render * 1.2) bound = "Lua-bound";
    else if (render > lua * 1.2) bound = "render-CPU-bound";
    // (Android: what the device says about its heat and its processor speed: a phone slows down when it gets warm, which looks like the game getting slower
    // the longer a run lasts.  Not every phone lets an app read these files: what cannot be read is left out.)
    char dev[160]; dev[0] = 0;
#ifdef __ANDROID__
    {
        auto read_long = [](const char* path, long& v) { FILE* f = fopen(path, "r"); if (!f) return false; const int r = fscanf(f, "%ld", &v); fclose(f); return r == 1; };
        long v = 0; int off = 0;
        if (read_long("/sys/class/power_supply/battery/temp", v)) off += snprintf(dev + off, sizeof dev - off, " | battery %.1f C", v / 10.0);
        long fmax = 0, fmin = 0; int cores = 0;
        for (int c = 0; c < 12; ++c) {
            char path[96]; snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq", c);
            if (!read_long(path, v)) continue;
            if (!cores || v > fmax) fmax = v;
            if (!cores || v < fmin) fmin = v;
            ++cores;
        }
        if (cores && off < (int)sizeof dev - 40) snprintf(dev + off, sizeof dev - off, " | cpu %ld-%ld MHz", fmin / 1000, fmax / 1000);
    }
#endif
    char buf[900];
    snprintf(buf, sizeof buf,
        "[PERF] f%d page=%s fps=%.1f | frame ms avg %.1f p50 %.1f p95 %.1f p99 %.1f max %.1f | lua avg %.1f max %.1f | render avg %.1f max %.1f "
        "(gather %.1f, 3D %.1f, gui %.1f, of which particles %.1f, postfx %.1f) | swap avg %.1f max %.1f | meshes %.0f drawn %.0f | lua mem %.0f MB, colliders max %d%s | %s%s",
        frame, page && *page ? page : "?", 1000.0 / avg_wall, avg_wall, pct(0.5), pct(0.95), pct(0.99), sorted.back(), lua, m_lua, render, m_render,
        s_gather * inv, s_3d * inv, s_gui * inv, s_part * inv, s_post * inv, swap, m_swap, s_meshes * inv, s_drawn * inv, lua_mem_kb / 1024.0, m_colliders, dev, bound,
        1000.0 / avg_wall < 45.0 ? " | SLOW" : "");
    std::cout << buf << std::endl;
    const double window_fps = 1000.0 / avg_wall;
    walls.clear(); n = 0;
    s_lua = s_render = s_swap = s_gather = s_3d = s_gui = s_part = s_post = s_meshes = s_drawn = 0;
    m_lua = m_render = m_swap = 0; m_colliders = 0;
    return window_fps;
}

void Log_Summary(int frames) {
    std::cout << "[SUMMARY] frames=" << frames << " hitches(>60ms)=" << s_hitches
              << " worst_frame=" << s_worst_frame << " (" << s_worst_ms << " ms)"
              << " stderr_lines=" << s_stderr_lines << std::endl;
    std::map<std::string, Limit> limits;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        limits = s_limits;   // printing takes the same lock
    }
    for (const auto& kv : limits) {
        if (kv.second.count > kv.second.limit)
            std::cout << "[SUMMARY] " << kv.second.count << "x (" << kv.second.count - kv.second.limit << " hidden): " << kv.first << std::endl;
    }
    if (!s_log_path.empty()) std::cout << "[SUMMARY] full log: " << s_log_path << std::endl;
}

void Log_Slow(const char* kind, const std::string& name, double ms) {
    static int logged = 0;
    if (logged++ < 100) std::cout << "[SLOW] " << kind << " " << name << " " << (int)ms << " ms" << std::endl;
}

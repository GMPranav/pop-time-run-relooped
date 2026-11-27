#pragma once
// Run log: everything written to std::cout / std::cerr is also appended to logs/timerun.log with the
// frame number in front of each line ("f1234 " for stdout, "f1234 !" for stderr), so a report like
// "it broke around frame 3000" can be matched to the log.  The previous run is kept as timerun.prev.log.
//
// Per-asset chatter (every texture, mesh, font string, bytecode fallback, ...) is only printed with
// --verbose or TIMERUN_VERBOSE=1 (developer diagnostics only: a release build ignores both unless diagnostics are turned on, src/diagnostics.h);
// the default log keeps errors, state changes and a summary.
#include <string>
#include <chrono>

void Log_Init(int argc, char** argv, bool verbose);
void Log_SetFrame(int frame);
// Every line written to the log FILE (not the console) goes through the mapper first: it may return the line with something appended (the position of a
// Lua error in assets/scripts, see lua_scripts.h).  Null: lines are written as they are.
void Log_SetLineMapper(std::string (*mapper)(const std::string&));
bool Log_Verbose();
// Turns the per-asset chatter on or off; main calls it once the developer diagnostics are decided (src/diagnostics.h).
void Log_SetVerbose(bool on);
// True the first `limit` times a key is seen (default once); use it to stop a repeating warning from flooding.
bool Log_Limit(const std::string& key, int limit = 1);
// A hitch (frame far over budget) is worth a line; the first few are printed, all are counted in the summary.
void Log_FrameTime(int frame, double tick_ms, double render_ms);
// Counters for the end of run summary.
struct RendererPerf;
// The performance log: a [PERF] line every 300 frames (frame times and where they go), see docs/LOGGING.md.  Returns the frame rate of the window just logged (0 in between).
double Log_PerfFrame(int frame, double wall_ms, double lua_ms, double render_ms, double swap_ms, const RendererPerf& rp, const char* page, double lua_mem_kb, int colliders);
void Log_Summary(int frames);

// Logs "[SLOW] <kind> <name> <ms> ms" when the scope lasts longer than `limit_ms` (first 100 only): shows what a
// hitch frame spent its time on (font baking, mesh loads, ...).
void Log_Slow(const char* kind, const std::string& name, double ms);
// Time spent loading assets (textures, meshes, fonts, shaders, buffers) since the last frame; printed with a hitch.
void Log_AddAssetTime(const char* kind, double ms);
struct SlowScope {
    const char* kind; std::string name; double limit_ms; std::chrono::steady_clock::time_point t0;
    SlowScope(const char* k, std::string n, double limit = 15.0) : kind(k), name(std::move(n)), limit_ms(limit), t0(std::chrono::steady_clock::now()) {}
    ~SlowScope() {
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        Log_AddAssetTime(kind, ms);
        if (ms > limit_ms) Log_Slow(kind, name, ms);
    }
};

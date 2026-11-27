#include "diagnostics.h"
#include <cstdlib>

#ifndef TIMERUN_DEBUG
#define TIMERUN_DEBUG 0
#endif

namespace {
// Until main calls Diag_Set: on in a debug build, or with TIMERUN_DIAGNOSTICS in the environment.
bool& state() {
    static bool on = (TIMERUN_DEBUG != 0) || std::getenv("TIMERUN_DIAGNOSTICS") != nullptr;
    return on;
}
}  // namespace

bool Diag_Enabled() { return state(); }

void Diag_Set(bool requested) {
    state() = (TIMERUN_DEBUG != 0) || requested || std::getenv("TIMERUN_DIAGNOSTICS") != nullptr;
}

const char* Diag_Getenv(const char* name) {
    return state() ? std::getenv(name) : nullptr;
}

#pragma once
// Developer diagnostics: the opt-in debugging aids (the TIMERUN_LIST_* / TIMERUN_LOG_* switches, --verbose chatter, --log-anims,
// --audio-log, --perf, --scan-*, the kill switches for the optimisations ...), as opposed to the default log, which keeps errors,
// state changes, [PERF] / [HITCH] lines and the summary (docs/LOGGING.md).
//
// They are ON in a debug build (TIMERUN_DEBUG=1).  In a release build they are OFF and every switch above is ignored, unless
// the player turns them on:  the launcher's "Developer diagnostics" checkbox ([Debug] Diagnostics = 1 in config.ini),
// --diagnostics on the command line (args.txt on the phone), or TIMERUN_DIAGNOSTICS=1 in the environment.

bool Diag_Enabled();
// Called once by main after config.ini is read (and the command line parsed): `requested` is the setting / flag / environment.
void Diag_Set(bool requested);
// getenv() for the developer switches: returns nullptr (as if the variable were not set) unless diagnostics are on.
const char* Diag_Getenv(const char* name);

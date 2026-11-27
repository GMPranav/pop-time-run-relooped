#ifndef EXTRACTOR_H
#define EXTRACTOR_H

#include <functional>
#include <string>

typedef std::function<void(float progress, const char *status_msg)> ExtractionProgressCallback;

// True when the game data has been extracted into <target_dir>/data.
bool is_game_installed(const char *target_dir = ".");

// Unpacks the user's IPA (the encryption of the iOS executable does not matter: only the game's own archives are read) into <target_dir>/data (plus app_icon.png / app_splash.png in
// <target_dir>) and applies the port's script patches.  Needs nothing but the IPA and this program:
// no external tools, and nothing outside <target_dir> is read or written.
bool extract_ipa_to_dir(const char *ipa_path, const char *target_dir = ".", ExtractionProgressCallback callback = nullptr);

#endif // EXTRACTOR_H

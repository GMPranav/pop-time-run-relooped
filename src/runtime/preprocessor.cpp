// The script preprocessor: the game's Lua files carry #ifdef / #ifndef / #else / #endif lines of the engine's own preprocessor; they are resolved here
// against the symbols defined in Preprocessor_Init (PC, WINDOWS, RELEASE, DIRECT3D ...) before a script is compiled.

#include "preprocessor.h"
#include <sstream>
#include <vector>
#include <cctype>

static std::unordered_set<std::string> s_defines;
static bool s_initialized = false;

void Preprocessor_Init() {
    if (s_initialized) return;
    s_defines = {
        "PC",
        "WINDOWS",
        "RELEASE",
        "FINAL",
        "GEEA",
        "DIRECT3D",
        "D3D11",
        "ENABLE_AUDIO",
        "SOUND"
    };
    s_initialized = true;
}

void Preprocessor_Define(const std::string& symbol) {
    if (!s_initialized) Preprocessor_Init();
    s_defines.insert(symbol);
}

void Preprocessor_Undefine(const std::string& symbol) {
    if (!s_initialized) Preprocessor_Init();
    s_defines.erase(symbol);
}

bool Preprocessor_IsDefined(const std::string& symbol) {
    if (!s_initialized) Preprocessor_Init();
    return s_defines.find(symbol) != s_defines.end();
}

static std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        start++;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        end--;
    }
    return s.substr(start, end - start);
}

std::string Preprocessor_Process(const std::string& script_source) {
    if (!s_initialized) Preprocessor_Init();

    std::istringstream stream(script_source);
    std::string line;
    std::ostringstream output;
    std::vector<bool> stack = { true };

    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        std::string trimmed = trim(line);

        if (trimmed.rfind("#ifdef", 0) == 0 || trimmed.rfind("#ifndef", 0) == 0) {
            bool is_ifndef = (trimmed.rfind("#ifndef", 0) == 0);
            std::string rest = trimmed.substr(is_ifndef ? 7 : 6);
            std::istringstream sym_stream(rest);
            std::string sym;
            bool any_match = false;
            while (sym_stream >> sym) {
                // Remove trailing punctuation or comments
                while (!sym.empty() && !std::isalnum(static_cast<unsigned char>(sym.back())) && sym.back() != '_') {
                    sym.pop_back();
                }
                if (Preprocessor_IsDefined(sym)) {
                    any_match = true;
                    break;
                }
            }
            bool cond = is_ifndef ? !any_match : any_match;
            bool parent_active = stack.back();
            stack.push_back(parent_active && cond);
            output << "\n"; // Blank line preserves line numbers
        } else if (trimmed.rfind("#else", 0) == 0) {
            if (stack.size() > 1) {
                bool parent_active = stack[stack.size() - 2];
                bool current_active = stack.back();
                stack.back() = parent_active && !current_active;
            }
            output << "\n";
        } else if (trimmed.rfind("#endif", 0) == 0) {
            if (stack.size() > 1) {
                stack.pop_back();
            }
            output << "\n";
        } else {
            if (stack.back()) {
                output << line << "\n";
            } else {
                // Comment out inactive code to preserve line numbers
                output << "-- [PREPROCESSED OUT] " << line << "\n";
            }
        }
    }

    return output.str();
}

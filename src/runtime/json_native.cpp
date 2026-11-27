#include "json_native.h"
#include "lua_include.h"
#include <cstdlib>
#include <cstring>
#include <string>

// Native JSON decoder with the semantics of the engine's JSON4Lua (_Http/JSON.lua), which the Flash GUI
// layouts go through: objects and arrays become tables, null values (and null array items) are dropped,
// strings follow the Lua lexer's escapes, commas are optional.  Anything unusual makes it return nil and the
// Lua decoder then deals with the text, so the result only differs in speed (the Lua decoder took about a
// third of the time it takes to open a menu page).
namespace {

struct JsonParser {
    lua_State* L;
    const char* s;
    size_t n;
    size_t i = 0;
    bool fail = false;
    int depth = 0;

    void skip_ws() {
        while (i < n && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) ++i;
    }

    bool starts_with(const char* word, size_t len) const {
        return i + len <= n && std::strncmp(s + i, word, len) == 0;
    }

    // Pushes the value and returns true; returns false with nothing pushed for null (or after a failure).
    bool value() {
        skip_ws();
        if (i >= n || depth > 200) { fail = true; return false; }
        const char c = s[i];
        if (c == '{') return object();
        if (c == '[') return array();
        if (c == '"' || c == '\'') return string(c);
        if (std::strchr("+-0123456789.e", c)) return number();
        if (starts_with("true", 4)) { i += 4; lua_pushboolean(L, 1); return true; }
        if (starts_with("false", 5)) { i += 5; lua_pushboolean(L, 0); return true; }
        if (starts_with("null", 4)) { i += 4; return false; }
        fail = true;
        return false;
    }

    bool object() {
        ++i; ++depth;
        lua_newtable(L);
        for (;;) {
            skip_ws();
            if (i >= n) { fail = true; return false; }
            if (s[i] == '}') { ++i; --depth; return true; }
            if (s[i] == ',') { ++i; skip_ws(); }
            if (i >= n) { fail = true; return false; }
            if (!value() || fail) { fail = true; return false; }   // the key (a null key is an error in Lua too)
            skip_ws();
            if (i >= n || s[i] != ':') { fail = true; return false; }
            ++i;
            skip_ws();
            if (i >= n) { fail = true; return false; }
            if (value()) {
                lua_settable(L, -3);
            } else {
                if (fail) return false;
                lua_pop(L, 1);                                       // null value: the key is not set
            }
        }
    }

    bool array() {
        ++i; ++depth;
        lua_newtable(L);
        int idx = 0;
        for (;;) {
            skip_ws();
            if (i >= n) { fail = true; return false; }
            if (s[i] == ']') { ++i; --depth; return true; }
            if (s[i] == ',') { ++i; skip_ws(); }
            if (i >= n) { fail = true; return false; }
            if (value()) {
                lua_rawseti(L, -2, ++idx);
            } else if (fail) {
                return false;
            }
        }
    }

    bool number() {
        size_t j = i + 1;
        while (j < n && s[j] != '\0' && std::strchr("+-0123456789.e", s[j])) ++j;
        if (s[i] == '+') { fail = true; return false; }            // "return +5" is a syntax error in Lua
        const std::string tok(s + i, j - i);
        char* end = nullptr;
        const double d = std::strtod(tok.c_str(), &end);
        if (end == tok.c_str() || *end != '\0') { fail = true; return false; }
        i = j;
        lua_pushnumber(L, d);
        return true;
    }

    bool string(char quote) {
        size_t j = i + 1;
        std::string out;
        for (;;) {
            if (j >= n) { fail = true; return false; }
            const char c = s[j];
            if (c == quote) { ++j; break; }
            if (c == '\n' || c == '\r') { fail = true; return false; }   // the Lua lexer rejects a raw line break
            if (c == '\\') {
                if (j + 1 >= n) { fail = true; return false; }
                const char e = s[j + 1];
                j += 2;
                switch (e) {
                case 'a': out += '\a'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'v': out += '\v'; break;
                case '\n': out += '\n'; break;
                default:
                    if (e >= '0' && e <= '9') {                       // \ddd (decimal, up to 3 digits)
                        int v = e - '0';
                        for (int k = 0; k < 2 && j < n && s[j] >= '0' && s[j] <= '9'; ++k, ++j) v = v * 10 + (s[j] - '0');
                        if (v > 255) { fail = true; return false; }
                        out += (char)v;
                    } else {
                        out += e;                                     // \\ \" \' and any other escaped character
                    }
                }
                continue;
            }
            out += c;
            ++j;
        }
        i = j;
        lua_pushlstring(L, out.data(), out.size());
        return true;
    }
};

}  // namespace

// __JSON_Decode(text) -> table / value, or nothing if the text is not handled here.
int JsonNative_Decode(lua_State* L) {
    size_t len = 0;
    const char* text = luaL_checklstring(L, 1, &len);
    const int top = lua_gettop(L);
    JsonParser p{ L, text, len };
    const bool pushed = p.value();
    if (p.fail || !pushed) {
        lua_settop(L, top);
        return 0;
    }
    return 1;
}

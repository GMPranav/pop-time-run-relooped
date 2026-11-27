// The decoders the extraction needs: AES-128-CBC decryption, LZ4 block decompression, SHA-256 and a small JSON reader.

#include "codec.h"
#include <cstring>

// ---------------------------------------------------------------------------------------------
// AES-128 (decryption only)
// ---------------------------------------------------------------------------------------------
namespace {

uint8_t s_sbox[256], s_inv_sbox[256];
bool s_tables_ready = false;

uint8_t xtime(uint8_t x) { return (uint8_t)((x << 1) ^ ((x & 0x80) ? 0x1b : 0)); }

uint8_t gmul(uint8_t a, uint8_t b) {
    uint8_t p = 0;
    while (b) {
        if (b & 1) p ^= a;
        a = xtime(a);
        b >>= 1;
    }
    return p;
}

void build_tables() {
    if (s_tables_ready) return;
    // S-box from the multiplicative inverse in GF(2^8) followed by the affine transform.
    uint8_t p = 1, q = 1;
    do {
        p = (uint8_t)(p ^ (p << 1) ^ ((p & 0x80) ? 0x1b : 0));    // p *= 3
        q ^= (uint8_t)(q << 1);                                    // q /= 3
        q ^= (uint8_t)(q << 2);
        q ^= (uint8_t)(q << 4);
        if (q & 0x80) q ^= 0x09;
        uint8_t x = (uint8_t)(q ^ ((q << 1) | (q >> 7)) ^ ((q << 2) | (q >> 6)) ^ ((q << 3) | (q >> 5)) ^ ((q << 4) | (q >> 4)));
        s_sbox[p] = (uint8_t)(x ^ 0x63);
    } while (p != 1);
    s_sbox[0] = 0x63;
    for (int i = 0; i < 256; ++i) s_inv_sbox[s_sbox[i]] = (uint8_t)i;
    s_tables_ready = true;
}

void expand_key(const uint8_t key[16], uint8_t round_keys[176]) {
    memcpy(round_keys, key, 16);
    uint8_t rcon = 1;
    for (int i = 16; i < 176; i += 4) {
        uint8_t t[4] = { round_keys[i - 4], round_keys[i - 3], round_keys[i - 2], round_keys[i - 1] };
        if (i % 16 == 0) {
            uint8_t first = t[0];
            t[0] = (uint8_t)(s_sbox[t[1]] ^ rcon);
            t[1] = s_sbox[t[2]];
            t[2] = s_sbox[t[3]];
            t[3] = s_sbox[first];
            rcon = xtime(rcon);
        }
        for (int j = 0; j < 4; ++j) round_keys[i + j] = (uint8_t)(round_keys[i - 16 + j] ^ t[j]);
    }
}

void add_round_key(uint8_t s[16], const uint8_t* rk) {
    for (int i = 0; i < 16; ++i) s[i] ^= rk[i];
}

void inv_sub_shift(uint8_t s[16]) {
    uint8_t t[16];
    // InvShiftRows (state is column major: s[col*4 + row])
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            t[((c + r) % 4) * 4 + r] = s[c * 4 + r];
    for (int i = 0; i < 16; ++i) s[i] = s_inv_sbox[t[i]];
}

void inv_mix_columns(uint8_t s[16]) {
    for (int c = 0; c < 4; ++c) {
        uint8_t* col = s + c * 4;
        uint8_t a0 = col[0], a1 = col[1], a2 = col[2], a3 = col[3];
        col[0] = (uint8_t)(gmul(a0, 14) ^ gmul(a1, 11) ^ gmul(a2, 13) ^ gmul(a3, 9));
        col[1] = (uint8_t)(gmul(a0, 9) ^ gmul(a1, 14) ^ gmul(a2, 11) ^ gmul(a3, 13));
        col[2] = (uint8_t)(gmul(a0, 13) ^ gmul(a1, 9) ^ gmul(a2, 14) ^ gmul(a3, 11));
        col[3] = (uint8_t)(gmul(a0, 11) ^ gmul(a1, 13) ^ gmul(a2, 9) ^ gmul(a3, 14));
    }
}

}  // namespace

bool aes128_cbc_decrypt(const uint8_t key[16], const uint8_t iv[16], const uint8_t* in, size_t len, Bytes& out) {
    if (len % 16 != 0) return false;
    build_tables();
    uint8_t rk[176];
    expand_key(key, rk);
    out.resize(len);
    uint8_t prev[16];
    memcpy(prev, iv, 16);
    for (size_t off = 0; off < len; off += 16) {
        uint8_t s[16];
        memcpy(s, in + off, 16);
        add_round_key(s, rk + 160);
        for (int round = 9; round >= 1; --round) {
            inv_sub_shift(s);
            add_round_key(s, rk + round * 16);
            inv_mix_columns(s);
        }
        inv_sub_shift(s);
        add_round_key(s, rk);
        for (int i = 0; i < 16; ++i) out[off + i] = (uint8_t)(s[i] ^ prev[i]);
        memcpy(prev, in + off, 16);
    }
    return true;
}

// ---------------------------------------------------------------------------------------------
// LZ4 block
// ---------------------------------------------------------------------------------------------
bool lz4_block_decompress(const uint8_t* in, size_t in_len, size_t out_size, Bytes& out) {
    out.clear();
    out.reserve(out_size);
    size_t ip = 0;
    while (ip < in_len) {
        const uint8_t token = in[ip++];
        size_t lit = token >> 4;
        if (lit == 15) {
            uint8_t b;
            do {
                if (ip >= in_len) return false;
                b = in[ip++];
                lit += b;
            } while (b == 255);
        }
        if (ip + lit > in_len) return false;
        out.insert(out.end(), in + ip, in + ip + lit);
        ip += lit;
        if (ip >= in_len) break;   // the last sequence has literals only
        if (ip + 2 > in_len) return false;
        const size_t offset = in[ip] | (in[ip + 1] << 8);
        ip += 2;
        if (offset == 0 || offset > out.size()) return false;
        size_t match = token & 15;
        if (match == 15) {
            uint8_t b;
            do {
                if (ip >= in_len) return false;
                b = in[ip++];
                match += b;
            } while (b == 255);
        }
        match += 4;
        size_t from = out.size() - offset;
        for (size_t i = 0; i < match; ++i) out.push_back(out[from + i]);   // may overlap: byte by byte
    }
    return out.size() == out_size;
}

// ---------------------------------------------------------------------------------------------
// SHA-256
// ---------------------------------------------------------------------------------------------
namespace {
const uint32_t K256[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };

inline uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
}  // namespace

std::string sha256_hex(const std::string& data) {
    uint32_t h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    std::string msg = data;
    const uint64_t bit_len = (uint64_t)data.size() * 8;
    msg.push_back((char)0x80);
    while (msg.size() % 64 != 56) msg.push_back(0);
    for (int i = 7; i >= 0; --i) msg.push_back((char)(bit_len >> (i * 8)));
    for (size_t off = 0; off < msg.size(); off += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            const uint8_t* p = (const uint8_t*)msg.data() + off + i * 4;
            w[i] = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
        }
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            uint32_t ch = (e & f) ^ (~e & g);
            uint32_t t1 = hh + S1 + ch + K256[i] + w[i];
            uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + maj;
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    static const char* hex = "0123456789abcdef";
    std::string out;
    for (int i = 0; i < 8; ++i)
        for (int j = 7; j >= 0; --j) out.push_back(hex[(h[i] >> (j * 4)) & 15]);
    return out;
}

// ---------------------------------------------------------------------------------------------
// JSON
// ---------------------------------------------------------------------------------------------
namespace {

struct JsonReader {
    const std::string& s;
    size_t p = 0;
    explicit JsonReader(const std::string& text) : s(text) {}

    void ws() { while (p < s.size() && (s[p] == ' ' || s[p] == '\t' || s[p] == '\n' || s[p] == '\r')) ++p; }

    static void put_utf8(std::string& out, uint32_t cp) {
        if (cp < 0x80) out.push_back((char)cp);
        else if (cp < 0x800) { out.push_back((char)(0xC0 | (cp >> 6))); out.push_back((char)(0x80 | (cp & 0x3F))); }
        else if (cp < 0x10000) { out.push_back((char)(0xE0 | (cp >> 12))); out.push_back((char)(0x80 | ((cp >> 6) & 0x3F))); out.push_back((char)(0x80 | (cp & 0x3F))); }
        else { out.push_back((char)(0xF0 | (cp >> 18))); out.push_back((char)(0x80 | ((cp >> 12) & 0x3F))); out.push_back((char)(0x80 | ((cp >> 6) & 0x3F))); out.push_back((char)(0x80 | (cp & 0x3F))); }
    }

    bool hex4(uint32_t& v) {
        if (p + 4 > s.size()) return false;
        v = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s[p++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= (uint32_t)(c - '0');
            else if (c >= 'a' && c <= 'f') v |= (uint32_t)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= (uint32_t)(c - 'A' + 10);
            else return false;
        }
        return true;
    }

    bool string(std::string& out) {
        if (p >= s.size() || s[p] != '"') return false;
        ++p;
        while (p < s.size() && s[p] != '"') {
            char c = s[p++];
            if (c != '\\') { out.push_back(c); continue; }
            if (p >= s.size()) return false;
            char e = s[p++];
            switch (e) {
                case 'n': out.push_back('\n'); break;
                case 't': out.push_back('\t'); break;
                case 'r': out.push_back('\r'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'u': {
                    uint32_t cp;
                    if (!hex4(cp)) return false;
                    if (cp >= 0xD800 && cp < 0xDC00 && p + 1 < s.size() && s[p] == '\\' && s[p + 1] == 'u') {
                        p += 2;
                        uint32_t lo;
                        if (!hex4(lo)) return false;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    put_utf8(out, cp);
                    break;
                }
                default: out.push_back(e); break;   // " \ /
            }
        }
        if (p >= s.size()) return false;
        ++p;
        return true;
    }

    bool value(JsonValue& v, int depth) {
        if (depth > 64) return false;
        ws();
        if (p >= s.size()) return false;
        char c = s[p];
        if (c == '{') {
            ++p;
            v.type = JsonValue::Object;
            ws();
            if (p < s.size() && s[p] == '}') { ++p; return true; }
            for (;;) {
                ws();
                std::string key;
                if (!string(key)) return false;
                ws();
                if (p >= s.size() || s[p++] != ':') return false;
                if (!value(v.members[key], depth + 1)) return false;
                ws();
                if (p >= s.size()) return false;
                if (s[p] == ',') { ++p; continue; }
                if (s[p] == '}') { ++p; return true; }
                return false;
            }
        }
        if (c == '[') {
            ++p;
            v.type = JsonValue::Array;
            ws();
            if (p < s.size() && s[p] == ']') { ++p; return true; }
            for (;;) {
                v.items.emplace_back();
                if (!value(v.items.back(), depth + 1)) return false;
                ws();
                if (p >= s.size()) return false;
                if (s[p] == ',') { ++p; continue; }
                if (s[p] == ']') { ++p; return true; }
                return false;
            }
        }
        if (c == '"') { v.type = JsonValue::String; return string(v.str); }
        if (s.compare(p, 4, "true") == 0) { p += 4; v.type = JsonValue::Bool; v.boolean = true; return true; }
        if (s.compare(p, 5, "false") == 0) { p += 5; v.type = JsonValue::Bool; return true; }
        if (s.compare(p, 4, "null") == 0) { p += 4; v.type = JsonValue::Null; return true; }
        size_t start = p;
        while (p < s.size() && (isdigit((unsigned char)s[p]) || s[p] == '-' || s[p] == '+' || s[p] == '.' || s[p] == 'e' || s[p] == 'E')) ++p;
        if (p == start) return false;
        v.type = JsonValue::Number;
        v.number = strtod(s.substr(start, p - start).c_str(), nullptr);
        return true;
    }
};

}  // namespace

bool json_parse(const std::string& text, JsonValue& out) {
    JsonReader r(text);
    out = JsonValue();
    return r.value(out, 0);
}

#pragma once
// Small self contained decoders used by the IPA extractor (no external libraries or tools):
// AES-128-CBC decryption, LZ4 block decompression, SHA-256 and a minimal JSON reader.
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

typedef std::vector<uint8_t> Bytes;

// AES-128 CBC decrypt (no padding removal).  Returns false if the size is not a multiple of 16.
bool aes128_cbc_decrypt(const uint8_t key[16], const uint8_t iv[16], const uint8_t* in, size_t len, Bytes& out);

// LZ4 block format.  `out_size` is the exact decoded size.
bool lz4_block_decompress(const uint8_t* in, size_t in_len, size_t out_size, Bytes& out);

std::string sha256_hex(const std::string& data);

// Minimal JSON value: enough for the archive table of contents.
struct JsonValue {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    double number = 0;
    bool boolean = false;
    std::string str;
    std::vector<JsonValue> items;                 // Array
    std::map<std::string, JsonValue> members;     // Object

    const JsonValue* get(const std::string& key) const {
        auto it = members.find(key);
        return it == members.end() ? nullptr : &it->second;
    }
};
bool json_parse(const std::string& text, JsonValue& out);

#pragma once
#include <Arduino.h>
#include <map>
#include <vector>
extern std::map<std::string, std::vector<uint8_t>> fakeFlash;
struct Preferences {
    std::string ns;
    std::vector<uint8_t>& at(const char* k) { return fakeFlash[ns + "/" + k]; }
    bool has(const char* k) { return fakeFlash.count(ns + "/" + k); }
    void begin(const char* n, bool) { ns = n; }
    size_t getBytesLength(const char* k) { return has(k) ? at(k).size() : 0; }
    size_t getBytes(const char* k, void* d, size_t n) { if(!has(k) || at(k).size() > n) return 0; memcpy(d, at(k).data(), at(k).size()); return at(k).size(); }
    void putBytes(const char* k, const void* d, size_t n) { at(k).assign((const uint8_t*)d, (const uint8_t*)d + n); }
    template<class T> void put(const char* k, T v) { putBytes(k, &v, sizeof v); }
    template<class T> T get(const char* k, T d) { if(has(k)) getBytes(k, &d, sizeof d); return d; }
    void putInt(const char* k, int v) { put(k, v); }
    int getInt(const char* k, int d) { return get(k, d); }
    void putUInt(const char* k, uint32_t v) { put(k, v); }
    uint32_t getUInt(const char* k, uint32_t d) { return get(k, d); }
    void putUShort(const char* k, uint16_t v) { put(k, v); }
    uint16_t getUShort(const char* k, uint16_t d) { return get(k, d); }
    void putString(const char* k, const String& v) { putBytes(k, v.data(), v.size()); }
    String getString(const char* k, const char* d) { return has(k) ? String(std::string(at(k).begin(), at(k).end())) : String(d); }
    void remove(const char* k) { fakeFlash.erase(ns + "/" + k); }
    void clear() { for(auto it = fakeFlash.begin(); it != fakeFlash.end();) it = it->first.rfind(ns + "/", 0) == 0 ? fakeFlash.erase(it) : std::next(it); }
};

// Just enough Arduino to run the timer's logic on a PC.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <string>
#include <ctype.h>
using std::min; using std::max;
#define PI 3.14159265f
#define constrain(v,a,b) ((v)<(a)?(a):((v)>(b)?(b):(v)))
extern uint32_t fakeMs;
inline uint32_t millis() { return fakeMs; }
#if !defined(__GLIBC__) || !__GLIBC_PREREQ(2, 38)
inline size_t strlcpy(char* d, const char* s, size_t n) { size_t l = strlen(s); if(n) { size_t k = l < n - 1 ? l : n - 1; memcpy(d, s, k); d[k] = 0; } return l; }
#endif
struct String : std::string {
    using std::string::string;
    String(const std::string& s) : std::string(s) {}
    String() {}
    String& operator+=(char c) { push_back(c); return *this; }
    String& operator+=(const char* c) { append(c); return *this; }
};
struct FakeSerial { template<class... A> void printf(const char*, A...) {} };
extern FakeSerial Serial;

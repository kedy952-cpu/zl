#include <cstring>
#include <cctype>
extern "C" long kare(long x) { return x * x; }
extern "C" long harf_say(const char* s) { long n = 0; for (; *s; s++) if (isalpha((unsigned char)*s)) n++; return n; }
extern "C" long topla_dizi(const long* a, long n) { long t = 0; for (long i = 0; i < n; i++) t += a[i]; return t; }

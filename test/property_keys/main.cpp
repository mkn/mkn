#include <cmath>
#include <cstdio>

#if !defined(FROM_PROP) || !defined(TWO) || !defined(PUB)
#error properties
#endif

int main(int c, char**) { std::printf("%d\n", static_cast<int>(std::sqrt(1764.0 + c - 1))); }

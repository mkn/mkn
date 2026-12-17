#include "n.hpp"

#include <cmath>
#include <cstdio>

#if !defined(NIX) || defined(WIN) || !defined(NIX_BIN) || defined(WIN_BIN) || defined(LIBONLY)
#error if_arg keys
#endif
#if !defined(PUBNIX) || !defined(NIXINC) || !defined(COMPILER)
#error pub_arg / if_inc / compiler keys
#endif

int main(int c, char**) { std::printf("%d\n", static_cast<int>(std::sqrt(1764.0 + c - 1))); }

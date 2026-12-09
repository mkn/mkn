#include "a.hpp"
#include "b.hpp"

#include <cstdio>

#ifndef FROM_A
#error a.s pub_arg missing
#endif

int main() { std::printf("%d\n", a() + b() - 39); }

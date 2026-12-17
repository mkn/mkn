#include "a.hpp"
#include "b.hpp"

#include <stdio.h>

#ifndef FROM_A
#error a.s pub_arg missing
#endif

int main() { printf("%d\n", a() + b() - 39); }

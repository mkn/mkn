#include "a.hpp"
#ifndef FROM_A
#error a.s pub_arg missing
#endif
int b() { return a() + 1; }

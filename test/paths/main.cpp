#include <stdio.h>

#if defined(PATHS_SETTINGS)  // the settings file's inc: "inc dir"
#include "paths_inc.hpp"
int main() { printf("%d\n", PATHS_INC); }
#else
int main() { printf("42\n"); }
#endif

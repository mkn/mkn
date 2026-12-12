#include <stdio.h>

#if defined(PATHS_SETTINGS)  // inc: "inc dir", from the settings file or the profile
#include "paths_inc.hpp"
int main() { printf("%d\n", PATHS_INC); }
#else
int main() { printf("42\n"); }
#endif

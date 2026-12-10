#include <stdio.h>

#if defined(FEATURE)
#error FEATURE defined: the parent's arg -UFEATURE was not after the child's pub_arg -DFEATURE
#endif
#if !defined(MKN_WITH_FOO)
#error MKN_WITH_FOO undefined: the parent's with: -DMKN_WITH_FOO was not after the child's arg -UMKN_WITH_FOO
#endif

int main() { printf("42\n"); }

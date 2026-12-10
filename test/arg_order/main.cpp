#include <stdio.h>

#if defined(FEATURE)
#error the child's pub_arg -DFEATURE comes before the parent's arg -UFEATURE
#endif
#if !defined(MKN_WITH_FOO)
#error the child's arg -UMKN_WITH_FOO comes before the parent's with: -DMKN_WITH_FOO
#endif

int main() { printf("42\n"); }

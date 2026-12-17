#include <stdio.h>
// super/mkn.yaml is beside the root's mkn.yaml, not in cwd/; C only: any compiler's defaults
int main() {
  FILE* const f = fopen("super/mkn.yaml", "r");
  puts(f ? "walk top" : "not the top");
  if (f) fclose(f);
}

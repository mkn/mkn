#include <stdio.h>
#include <stdlib.h>

int main() {
  auto const get = [](char const* n) { auto const* v = getenv(n); return v ? v : "-"; };
  printf("%s %s %s\n", get("MKN_T_LINE"), get("MKN_T_ESC"), get("MKN_T_MAP"));
}

#include <cstdio>
#include <cstdlib>

int main() {
  auto const get = [](char const* n) { auto const* v = std::getenv(n); return v ? v : "-"; };
  std::printf("%s %s %s\n", get("MKN_T_LINE"), get("MKN_T_ESC"), get("MKN_T_MAP"));
}

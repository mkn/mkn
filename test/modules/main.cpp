#include <cstdio>
import maths;
int four();
int three();
int main() {  // four and three from objects importing maths: stale ones print what they read
  std::printf("four=%d three=%d\n", four(), three());
  return twice(add(1, 2)) == 6 ? 0 : 1;
}

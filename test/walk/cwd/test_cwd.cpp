#include <cstdio>
#include <filesystem>
// super/ is beside the root's mkn.yaml, not in cwd/
int main() { std::puts(std::filesystem::is_directory("super") ? "walk top" : "not the top"); }

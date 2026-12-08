

#include "maiken/project.hpp"
#include "mkn/kul/map.hpp"
#include "mkn/kul/string.hpp"
#include "yaml-cpp/yaml.h"

#include <string>
#include <vector>

mkn::kul::hash::map::S2S maiken::Project::populate_tests(std::string const& test) {
  mkn::kul::hash::map::S2S tests;

  for (auto const& line : mkn::kul::String::LINES(test)) {
    for (auto const& file : mkn::kul::String::SPLIT(line, ' ')) {
      tests.insert(file, file);
    }
  }
  return tests;
}

/**
Copyright (c) 2026, Philip Deegan.
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are
met:

    * Redistributions of source code must retain the above copyright
notice, this list of conditions and the following disclaimer.
    * Redistributions in binary form must reproduce the above
copyright notice, this list of conditions and the following disclaimer
in the documentation and/or other materials provided with the
distribution.
    * Neither the name of Philip Deegan nor the names of its
contributors may be used to endorse or promote products derived from
this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
"AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/
#include "mkn/kul/io.hpp"
#include "mkn/kul/string.hpp"
#include "maiken/project.hpp"
#include "maiken/git/git.hpp"
#include "mkn/kul/except.hpp"
#include "mkn/kul/yaml.hpp"

#include <algorithm>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

maiken::ProjectInfo maiken::ProjectInfo::PARSE_LINE(
    std::string const& line, [[maybe_unused]] std::string const& cacheDirName) {
  std::string local /*&*/, profiles, proj = line, version /*#*/, scm, bon;

  auto get_between = [&](auto& var, auto lbrak, auto rbrak) {
    auto between = mkn::kul::String::BETWEEN(proj, lbrak, rbrak);
    if (between.found) proj = between.remaining, var = *between.found;
    return !between.error;
  };

  if (!get_between(scm, "(", ")")) KEXIT(1, "Invalid -m - missing right ) bracket");
  if (!get_between(profiles, "[", "]")) KEXIT(1, "Invalid -m - missing right ] bracket");
  if (!get_between(bon, "{", "}")) KEXIT(1, "Invalid -m - missing right } bracket");

  mkn::kul::String::REPLACE_ALL(profiles, ",", " ");

  auto am = proj.find("&"), ha = proj.find("#");
  if (am != std::string::npos && ha != std::string::npos)
    if (ha > am) KEXIT(1, "invalid input, version & must before location #");
  auto if_set = [&](auto s, auto& v) {
    if (s != std::string::npos) v = proj.substr(s + 1), proj = proj.substr(0, s);
  };
  if_set(am, local);
  if_set(ha, version);

  if (version.size() == 0 && scm.size()) version = Git::resolveSCMBranch(scm, cacheDirName);

  return {local, profiles, proj, version, scm.size() ? scm : proj, bon};
}

mkn::kul::yaml::Validator maiken::Project::validator() const {
  return mkn::kul::yaml::Validator({mkn::kul::yaml::NodeValidator("*")});
}

void maiken::Project::readSchema() KTHROW(ProjectException) {
  try {
    // an empty file (comments only): a walked project marking a directory, like __init__.py
    if (root().IsNull())
      m_schema = {};
    else
      m_schema = mkn::kul::dao::read<schema::Project>(root(), file());
  } catch (mkn::kul::dao::Exception const& e) {
    KEXCEPT(ProjectException, std::string{"project file refused: "} + e.what());
  }
  m_parent.clear();  // a reload's schema decides it again
  if (!m_schema.name.empty()) return;
  // walked: like a python package, its parent the nearest directory above with a mkn file
  namespace fs = std::filesystem;
  auto const here = fs::path(m_dir.real());
  for (auto d = here.parent_path();; d = d.parent_path()) {
    if (auto const f = Projects::FILE_IN(mkn::kul::Dir{d.string()})) {
      auto const& parent = *Projects::INSTANCE().getOrCreate(*f);
      m_parent = parent.dir().real();
      auto rel = here.lexically_relative(d).generic_string();
      std::replace(rel.begin(), rel.end(), '/', '.');
      m_schema.name = parent.schema().name + "." + rel;
      return;
    }
    if (d == d.parent_path())
      KEXCEPT(ProjectException, "no name: and no mkn file above it to be walked from\n" + file());
  }
}

void maiken::NewProject::write() {
  {
    mkn::kul::io::Writer w(file().full());
    w.write("\n", true);
    w.write("name: hello_world", true);
    w.write("#inc: ./inc\n#src: ./src", true);
    w.write("main: cpp.cpp", true);
  }
  {
    mkn::kul::io::Writer w("cpp.cpp");
    w.write("\n\n#include <iostream>", true);
    w.write("\n", true);
    w.write("int main(int argc, char* argv[]){", true);
    w.write("\n", true);
    w.write("    std::cout << \"HELLO WORLD!\" << std::endl;", true);
    w.write("\n", true);
    w.write("    return 0;", true);
    w.write("}", true);
  }
}

#include "maiken/app.hpp"

std::vector<maiken::Application const*> maiken::Project::getBinaryTargets() const {
  std::vector<Application const*> ret;
  for (auto const* app : maiken::Applications::INSTANCE().applicationsFor(*this))
    if (app->main()) ret.emplace_back(app);
  return ret;
}

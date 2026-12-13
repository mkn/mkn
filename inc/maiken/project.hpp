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
#ifndef MAIKEN_PROJECT_HPP
#define MAIKEN_PROJECT_HPP

#include "mkn/kul/os.hpp"
#include "mkn/kul/log.hpp"
#include "mkn/kul/yaml.hpp"
#include "maiken/defs.hpp"
#include "maiken/schema.hpp"
#include "mkn/kul/defs.hpp"
#include "mkn/kul/env.hpp"
#include "mkn/kul/except.hpp"
#include "mkn/kul/map.hpp"

#include <cstdint>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace YAML {
class Node;
}  // namespace YAML

namespace maiken {

struct ProjectInfo {
  std::string local /*&*/, profiles, name, version /*#*/, scm, bon = "";

  ProjectInfo static PARSE_LINE(std::string const& line,
                                [[maybe_unused]] std::string const& cacheDirName = "dep");
};

class Application;

class ProjectException : public mkn::kul::Exception {
 public:
  ProjectException(char const* f, uint16_t const& l, std::string const& s)
      : mkn::kul::Exception(f, l, s) {}
};

class Projects;

class MKN_KUL_PUBLISH Project : public mkn::kul::yaml::File, public Constants {
 public:
  Project(mkn::kul::File const& f) : mkn::kul::yaml::File(f.real()), m_dir(f.dir().real()) {}
  Project(Project const& p)
      : mkn::kul::yaml::File(p), m_dir(p.m_dir.real()), m_schema(p.m_schema) {}
  mkn::kul::Dir const& dir() const { return m_dir; }
  // the file as written, checked: see schema.hpp. Without name: (a walked project) named after
  //  its parent and its path from there, dotted: tst/core under plamn is plamn.tst.core
  schema::Project const& schema() const { return m_schema; }
  // a walked project's parent: the nearest directory above with a mkn file, else ""
  std::string const& parentDir() const { return m_parent; }
  // schema.hpp's DAOs are the schema: no NodeValidator list
  mkn::kul::yaml::Validator validator() const;

  std::vector<Application const*> getBinaryTargets() const;

 private:
  void readSchema() KTHROW(ProjectException);

  mkn::kul::Dir const m_dir;
  schema::Project m_schema;
  std::string m_parent;
  friend class Projects;
  friend class Application;
  friend class mkn::kul::yaml::File;
};

class Projects {
 public:
  static Projects& INSTANCE() {
    static Projects p;
    return p;
  }
  // a directory's mkn file: mkn.yaml or mkn.yml, else .mkn.yaml or .mkn.yml
  static std::optional<mkn::kul::File> FILE_IN(mkn::kul::Dir const& d) {
    for (auto const* const name : {"mkn.yaml", "mkn.yml", ".mkn.yaml", ".mkn.yml"})
      if (mkn::kul::File f(name, d); f.is()) return f;
    return std::nullopt;
  }
  Project const* getOrCreate(mkn::kul::Dir const& d) {
    if (!d) KEXCEPT(ProjectException, "Directory does not exist:\n" + d.path());
    return getOrCreate(FILE_IN(d).value_or(mkn::kul::File("mkn.yaml", d)));
  }
  Project const* getOrCreate(mkn::kul::File const& f) {
    if (!f.is()) KEXCEPT(ProjectException, "project file does not exist:\n" + f.full());
    if (!m_projects.count(f.real())) {
      auto project = std::make_unique<Project>(f);
      project->readSchema();
      auto pp = project.get();
      m_pps.push_back(std::move(project));
      m_projects.insert(f.real(), pp);
    }
    return m_projects[f.real()];
  }
  void reload(Project const& proj) {
    if (!m_reloaded.count(proj.file())) {
      m_projects[proj.file()]->reload();
      m_projects[proj.file()]->readSchema();
      m_reloaded.insert(proj.file());
    }
  }

 private:
  std::vector<std::unique_ptr<Project>> m_pps;
  mkn::kul::hash::set::String m_reloaded;
  mkn::kul::hash::map::S2T<Project*> m_projects;
};

class NewProject {
 private:
  mkn::kul::File f;
  void write();
  mkn::kul::File const& file() const { return f; }

 public:
  NewProject() KTHROW(ProjectException) : f("mkn.yaml", mkn::kul::env::CWD()) {
    if (!f.is())
      write();
    else
      KEXCEPT(ProjectException, "mkn.yaml already exists");
  }
};
}  // namespace maiken
#endif /* MAIKEN_PROJECT_HPP */

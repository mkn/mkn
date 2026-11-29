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
#include "maiken/modules.hpp"

#include "maiken/app.hpp"
#include "maiken/compiler/compilers.hpp"
#include "maiken/defs.hpp"
#include "maiken/global.hpp"
#include "maiken/project.hpp"
#include "mkn/kul/except.hpp"
#include "mkn/kul/io.hpp"
#include "mkn/kul/log.hpp"
#include "mkn/kul/os.hpp"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace maiken::modules {
namespace {

// a compile command as JSON's string
std::string json_string(std::string const& s) {
  std::string out = "\"";
  for (char const c : s) {
    if (c == '"' || c == '\\') out += '\\';
    if (c == '\n') {
      out += "\\n";
      continue;
    }
    out += c;
  }
  return out + "\"";
}

// a path as escm() gives it, unescaped: the scan database's paths are read as they are
std::string plain(std::string const& s) {
  std::string out;
#if MKN_KUL_IS_WIN
  for (std::size_t i = 0; i < s.size(); ++i)  // backslashes doubled
    if (out += s[i]; s[i] == '\\' && i + 1 < s.size() && s[i + 1] == '\\') ++i;
#else
  for (std::size_t i = 0; i < s.size(); ++i)  // a backslash before what it escapes
    if (s[i] != '\\' || ++i < s.size()) out += s[i];
#endif
  return out;
}

// a directory holding built module interfaces
bool has_interfaces(std::string const& dir) {
  std::error_code ec;
  for (auto const& e : std::filesystem::directory_iterator(dir, ec))
    if (e.path().extension() == ".pcm") return true;
  return false;
}

std::string pcm_dir(Application const& app) { return app.buildDir().join("pcm"); }

// the command without launcher prefixes (ccache ...): the scanner reads the compiler's own
std::string scan_command(CompilationUnit const& unit) {
  std::string cmd = unit.compileString();
  for (auto const& word : Compilers::INSTANCE().identify(unit.compiler).prefix)
    if (cmd.rfind(word + " ", 0) == 0) cmd = cmd.substr(word.size() + 1);
  return cmd;
}

// the compiler string without launcher prefixes: ccache hashes a unit's preprocessed source, where
//  an import is the same text whatever the module it reads holds, so it would reuse a stale object
std::string without_launcher(std::string const& compiler) {
  std::string c = compiler;
  for (auto const& word : Compilers::INSTANCE().identify(compiler).prefix)
    if (auto const at = c.find(word); at != std::string::npos) c.erase(at, word.size());
  auto const first = c.find_first_not_of(' ');
  return first == std::string::npos ? c : c.substr(first);
}

// unit with extra arguments, and without launchers if it provides or imports a module
CompilationUnit with_args(CompilationUnit const& unit, std::vector<std::string> const& extra,
                          bool const modular) {
  std::vector<std::string> args = unit.args;
  args.insert(args.end(), extra.begin(), extra.end());
  return CompilationUnit(unit.app, unit.comp,
                         modular ? without_launcher(unit.compiler) : unit.compiler, args, unit.in,
                         unit.out, unit.mode, unit.dryRun);
}

// the module interface directories units of app find: its own, then its dependencies'
std::vector<std::string> prebuilt_dirs(Application const& app, bool const own) {
  std::vector<std::string> dirs;
  if (own) dirs.push_back(mkn::kul::Dir(app.buildDir().join("pcm"), true).escr());
  for (auto const* dep : app.dependencies())
    if (mkn::kul::Dir const d(dep->buildDir().join("pcm")); d)
      if (std::find(dirs.begin(), dirs.end(), d.escr()) == dirs.end()) dirs.push_back(d.escr());
  return dirs;
}

struct Rule {
  std::vector<std::string> provides, requires_;
};

// P1689 rules by primary output
std::map<std::string, Rule> scan(Application const& app, std::vector<CompilationUnit> const& units,
                                 mkn::kul::Dir const& pcm) {
  mkn::kul::File const db("compile_commands.json", pcm);
  {
    mkn::kul::io::Writer w(db.full());
    w << "[";
    for (std::size_t i = 0; i < units.size(); ++i) {
      auto const& u = units[i];
      w << (i ? ",\n" : "\n") << "{\"directory\": " << json_string(app.project().dir().real())
        << ", \"command\": " << json_string(scan_command(u))
        << ", \"file\": " << json_string(plain(u.in))
        << ", \"output\": " << json_string(plain(u.out)) << "}";
    }
    w << "\n]\n";
  }
  auto const& first = units.front();
  auto const pc = first.comp->scanModules(first.compiler, db.real(), AppVars::INSTANCE().threads());
  if (pc.exception()) {
    KERR << pc.errs();
    KEXIT(1, "C++ module scan failed: " + pc.cmd());
  }

  std::map<std::string, Rule> rules;
  for (auto const& r : YAML::Load(pc.outs())["rules"]) {
    Rule rule;
    for (auto const& p : r["provides"])
      rule.provides.push_back(p["logical-name"].as<std::string>());
    for (auto const& q : r["requires"])
      rule.requires_.push_back(q["logical-name"].as<std::string>());
    rules[r["primary-output"].as<std::string>()] = std::move(rule);
  }
  return rules;
}

}  // namespace

bool is_interface(std::string const& file) {
  auto const dot = file.rfind('.');
  if (dot == std::string::npos) return false;
  auto const ext = file.substr(dot + 1);
  for (auto const* e : {"cppm", "ccm", "cxxm", "c++m"})
    if (ext == e) return true;
  return false;
}

std::vector<std::vector<CompilationUnit>> waves(Application const& app,
                                                std::vector<CompilationUnit> const& units) {
  std::vector<CompilationUnit> modular, other;  // compilers with named modules, and without
  for (auto const& u : units) (u.comp->namedModules() ? modular : other).push_back(u);
  // its own: interfaces to build, or built before (MKN_TIMESTAMPS: only importers changed)
  bool const own =
      has_interfaces(pcm_dir(app)) ||
      std::any_of(modular.begin(), modular.end(), [](auto const& u) { return is_interface(u.in); });
  auto const dirs = prebuilt_dirs(app, own);
  if (modular.empty() || dirs.empty()) return {units};

  mkn::kul::Dir const pcm(app.buildDir().join("pcm"), true);  // the scan's database too
  auto const prebuilt = [&](CompilationUnit const& u) {
    std::vector<std::string> args;
    for (auto const& d : dirs)
      for (auto const& a : u.comp->prebuiltModulesArgs(d)) args.push_back(a);
    return args;
  };

  std::vector<std::vector<CompilationUnit>> out;
  auto const rules = scan(app, modular, pcm);  // also with only prebuilt modules: who imports
  std::set<std::string> provided, done;
  for (auto const& [_, r] : rules) provided.insert(r.provides.begin(), r.provides.end());

  std::vector<CompilationUnit const*> pending;
  for (auto const& u : modular) pending.push_back(&u);
  out.emplace_back(other);  // units without modules go with the first wave
  for (bool first = true; !pending.empty(); first = false) {
    std::vector<CompilationUnit const*> ready, later;
    for (auto const* u : pending) {
      auto const it = rules.find(plain(u->out));
      bool const go =
          it == rules.end() ||
          std::all_of(it->second.requires_.begin(), it->second.requires_.end(),
                      [&](auto const& m) { return !provided.count(m) || done.count(m); });
      (go ? ready : later).push_back(u);
    }
    if (ready.empty()) {
      std::string names;
      for (auto const* u : later) names += " " + u->in;
      KEXIT(1, "C++ modules: an import cycle among" + names);
    }
    if (!first) out.emplace_back();
    for (auto const* u : ready) {
      auto args = prebuilt(*u);
      bool modular_unit = false;
      if (auto const it = rules.find(plain(u->out)); it != rules.end()) {
        modular_unit = !it->second.provides.empty() || !it->second.requires_.empty();
        for (auto const& m : it->second.provides)
          for (auto const& a :
               u->comp->moduleOutputArgs(mkn::kul::File(u->comp->moduleFile(m), pcm).escm()))
            args.push_back(a);
      }
      out.back().push_back(with_args(*u, args, modular_unit));
    }
    for (auto const* u : ready)
      if (auto const it = rules.find(plain(u->out)); it != rules.end())
        done.insert(it->second.provides.begin(), it->second.provides.end());
    pending = std::move(later);
  }
  return out;
}

bool used(Application const& app, std::vector<std::string> const& sources) {
  if (std::any_of(sources.begin(), sources.end(), [](auto const& s) { return is_interface(s); }) ||
      has_interfaces(pcm_dir(app)))
    return true;
  auto const& deps = app.dependencies();
  return std::any_of(deps.begin(), deps.end(),
                     [](auto const* d) { return has_interfaces(pcm_dir(*d)); });
}

std::optional<std::filesystem::file_time_type> newest_dependency_interface(Application const& app) {
  std::optional<std::filesystem::file_time_type> newest;
  for (auto const* dep : app.dependencies()) {
    std::error_code ec;
    for (auto const& e : std::filesystem::directory_iterator(pcm_dir(*dep), ec))
      if (e.path().extension() == ".pcm")
        if (auto const t = e.last_write_time(ec); !ec && (!newest || t > *newest)) newest = t;
  }
  return newest;
}

}  // namespace maiken::modules

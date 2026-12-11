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
#include "maiken/app.hpp"
#include "maiken/defs.hpp"
#include "maiken/regex.hpp"
#include "maiken/property.hpp"
#include "maiken/compiler/compilers.hpp"
#include "maiken/project.hpp"
#include "maiken/source.hpp"
#include "mkn/kul/except.hpp"
#include "mkn/kul/lang/compiler.hpp"
#include "mkn/kul/lang/cpp/compilers.hpp"
#include "mkn/kul/map.hpp"
#include "mkn/kul/os.hpp"
#include "mkn/kul/string.hpp"

#include <cstddef>
#include <algorithm>
#include <regex>
#include <filesystem>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

void maiken::Application::addMainLine(std::string const& o) KTHROW(mkn::kul::Exception) {
  std::vector<std::string> v(mkn::kul::String::SPLIT(o, ","));
  if (v.size() == 0 || v.size() > 2) KEXIT(1, "main invalid format\n" + project().dir().path());
  mkn::kul::File f(Properties::RESOLVE(*this, v.front()));
  main_ = Source(f.real(), v.size() == 2 ? Properties::RESOLVE(*this, v[1]) : "");
}

namespace {
// extensions a compiler builds, a src: directory's file of one without a compiler is an error.
//  Objective-C only on Apple, elsewhere its files are another platform's, as in glfw's src
constexpr std::string_view KNOWN_SOURCE_TYPES[]{
    "c",   "C",    "cc", "cp",  "cpp", "cxx", "c++", "s",   "S",   "sx",  "asm",
    "cu",  "hip",  "f",  "for", "f77", "f90", "f95", "f03", "f08", "F",   "F90",
    "F95", "ispc", "cs", "F03", "F08", "FOR", "FTN", "FPP", "fpp", "ftn",
#if defined(__APPLE__)
    "m",   "mm",
#endif
};

// the part of the file name after its last ".", empty for none or a hidden file's leading one
std::string extension(std::filesystem::path const& p) {
  auto const name = p.filename().string();
  auto const dot = name.rfind('.');
  return dot == std::string::npos || dot == 0 ? "" : name.substr(dot + 1);
}
}  // namespace

void maiken::Application::addSourceMap(YAML::Node const& n) KTHROW(mkn::kul::Exception) {
  for (auto it = n.begin(); it != n.end(); ++it)
    if (auto const k = it->first.Scalar();
        k != STR_SRC_PATHS && k != STR_SRC_FILES && k != STR_SRC_SKIP)
      KEXIT(1, "src: unknown key \"" + k + "\", expects paths, files or skip\n" + project().file());

  if (n[STR_SRC_PATHS])
    for (auto const& o : mkn::kul::String::LINES(n[STR_SRC_PATHS].Scalar())) {
      for (auto const& p : SourceParser::patterns(o, *this))
        if (!mkn::kul::Dir(p).is())
          KEXIT(1, "src: paths: not a directory: " + p + "\n" + project().file());
      srcs.add(o, this);
    }
  if (n[STR_SRC_FILES])
    for (auto const& o : mkn::kul::String::LINES(n[STR_SRC_FILES].Scalar())) {
      for (auto const& p : SourceParser::patterns(o, *this))
        if (mkn::kul::Dir(p).is())
          KEXIT(1, "src: files: a directory (paths: takes those): " + p + "\n" + project().file());
      srcs.add(o, this);
    }
  if (n[STR_SRC_SKIP])
    for (auto const& o : mkn::kul::String::LINES(n[STR_SRC_SKIP].Scalar())) skip.add(o, this);
}

mkn::kul::hash::map::S2T<mkn::kul::hash::map::S2T<std::vector<maiken::Source>>>
maiken::Application::sourceMap() const {
  mkn::kul::hash::set::String const iMs = inactiveMains();
  mkn::kul::hash::map::S2T<mkn::kul::hash::map::S2T<std::vector<maiken::Source>>> sm;

  auto check_replace = [&](std::string const& src, std::string args,
                           std::vector<maiken::Source>& v) {
    auto it =
        std::find_if(v.begin(), v.end(), [&](Source const& element) { return element.in == src; });
    if (it != v.end()) {
      args += " " + (*it).args;
      v.erase(it);
    }
    v.emplace_back(src, args);
  };

  // src: skip: an entry matching no source is an error (a typo would otherwise do nothing)
  auto const& skips = skip.values();
  std::vector<std::optional<std::regex>> regexes;  // skips' regexes, none for a path
  for (auto const& s : skips)
    regexes.push_back(s.path ? std::nullopt : std::optional{std::regex(s.entry)});
  std::vector<bool> used(skips.size());
  auto const skipping = [&](std::string const& rl) {
    bool out = false;
    auto mini = mkn::kul::fsys::mini(rl);  // regexes see "/" on every OS
    std::replace(mini.begin(), mini.end(), '\\', '/');
    for (std::size_t i = 0; i < skips.size(); ++i)
      if (skips[i].path
              ? rl == skips[i].entry || rl.starts_with(skips[i].entry + mkn::kul::Dir::SEP())
              : std::regex_search(mini, *regexes[i]))
        out = used[i] = true;
    return out;
  };

  for (auto const& sourceDir : sources()) {
    std::string const& in = sourceDir.first.in;
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    if (std::filesystem::is_directory(in, ec)) {
      // files without a compiler are skipped, an error if one is a known source type
      std::size_t skipped = 0;
      std::vector<std::string> unbuilt;
      for (auto& file : mkn::kul::fsys::files(in, {.recursive = sourceDir.second})) {
        if (file.filename().string()[0] == '.' || skipping(mkn::kul::fsys::real(file))) continue;
        auto const ft = extension(file);
        if (fs.count(ft)) {
          files.emplace_back(std::move(file));
          continue;
        }
        ++skipped;
        if (std::ranges::find(KNOWN_SOURCE_TYPES, ft) != std::end(KNOWN_SOURCE_TYPES))
          unbuilt.emplace_back(mkn::kul::fsys::mini(file));
      }
      if (!unbuilt.empty()) {
        std::string list;
        for (auto const& f : unbuilt) list += "\n  " + f;
        KEXIT(1, "Unable to handle sources in: \"", in, "\" - ", unbuilt.size(),
              " with types not in file list, of ", skipped, " files skipped:", list, "\n",
              project().file());
      }
    } else {  // a file named in src: is compiled
      if (skipping(mkn::kul::fsys::real(in))) continue;
      if (!fs.count(extension(in)))
        KEXIT(1, "Unable to handle source: \"" + in + "\" - type is not in file list\n",
              project().file());
      files.emplace_back(in);
    }
    for (auto const& file : files) {
      auto const rl = mkn::kul::fsys::real(file);
      if (iMs.count(rl)) continue;
      auto const dir = mkn::kul::fsys::real(std::filesystem::absolute(file).parent_path());
      check_replace(rl, sourceDir.first.args, sm[extension(file)][dir]);
    }
  }
  for (std::size_t i = 0; i < skips.size(); ++i)
    if (!used[i])
      KEXIT(1, skips[i].path ? "src: skip: no source under " : "src: skip: no source matches ",
            skips[i].entry, "\n", project().file());
  return sm;
}

std::vector<maiken::Source> maiken::tests_for(Application const& app) {
  std::vector<maiken::Source> testV;
  for (auto const& p : app.testFiles()) {
    auto& file = p.first;
    if (app.files().count(file.substr(file.rfind(".") + 1)) == 0) continue;
    testV.emplace_back(mkn::kul::File(file).real());
  }
  return testV;
}

std::vector<std::pair<maiken::Source, std::string>> maiken::all_sources_from(
    Application const& app, Application::SourceMap const& sources,
    mkn::kul::hash::set::String& objects) {
  mkn::kul::os::PushDir pushd(app.project().dir());

  mkn::kul::Dir const objD(app.buildDir().join("obj"), 1), tmpD(app.buildDir().join("tmp"), 1);
  std::vector<std::pair<maiken::Source, std::string>> source_objects;

  auto const _source = [&](auto& s, auto dir) {
    mkn::kul::File const source(s.in);
    mkn::kul::File object(source_object(s.in), dir);
    source_objects.emplace_back(Source(source.mini(), s.args), object.mini());
  };

  auto const handle_source = [&](auto& s, auto dir) {
    mkn::kul::File const source(s.in);
    if (app.main() && Source(source.real()) == *app.main()) return;

    _source(s, dir);
  };

  for (auto const& ft : sources) {
    auto compiler =
        maiken::Compilers::INSTANCE().get(app.files().at(ft.first).at(Constants::STR_COMPILER));
    if (compiler->sourceIsBin()) {
      for (auto const& kv : ft.second)
        for (auto const& s : kv.second) {
          mkn::kul::File source(s.in);
          objects.insert(source.mini());
        }
    } else {
      for (auto const& kv : ft.second)
        for (auto const& s : kv.second) handle_source(s, objD);
    }
  }

  if (auto const& entry = app.main()) {
    auto const& type = entry->in.substr(entry->in.rfind(".") + 1);
    if (maiken::Compilers::INSTANCE()
            .get(app.files().at(type).at(Constants::STR_COMPILER))
            ->sourceIsBin()) {  // e.g. C#: linked as it is, like the other sources of its type
      mkn::kul::File source(entry->in);
      objects.insert(source.mini());
    } else
      _source(*entry, tmpD);
  }
  for (auto const& test : tests_for(app)) handle_source(test, tmpD);
  return source_objects;
}

void maiken::CompilerValidation::check_compiler_for(
    maiken::Application const& app, maiken::Application ::SourceMap const& sources) {
  for (auto const& ft : sources) {
    try {
      if (!app.files().at(ft.first).count(STR_COMPILER))
        KEXIT(1, "No compiler found for filetype " + ft.first);
      Compilers::INSTANCE().get(app.files().at(ft.first).at(STR_COMPILER));
    } catch (CompilerNotFoundException const& e) {
      KEXIT(1, e.what());
    }
  }
}

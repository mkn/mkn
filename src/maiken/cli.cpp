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
#include "mkn/kul/cli.hpp"
#include "mkn/kul/env.hpp"
#include "mkn/kul/except.hpp"
#include "mkn/kul/os.hpp"
#include "mkn/kul/string.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

void maiken::Application::addCLIArgs(mkn::kul::cli::Args const& args) {
  auto addIncsOrPaths = [&args](Application& a) {
    auto splitPathAndCheck = [](std::string const& path, std::string const& type) {
      auto const v(mkn::kul::String::SPLIT(path, mkn::kul::env::SEP()));
      for (auto const& s : v) {
        mkn::kul::Dir d(s);
        if (!d) KEXIT(1, type + " directory does not exist: ", s);
      }
      return v;
    };

    // each once: a walked project inherits its parent's, then gets them for its own dependencies
    auto const has_inc = [&a](std::string const& s) {
      return std::any_of(a.incs.begin(), a.incs.end(), [&](auto const& i) { return i.first == s; });
    };
    auto const has_path = [&a](std::string const& s) {
      return std::find(a.paths.begin(), a.paths.end(), s) != a.paths.end();
    };
    if (args.has(STR_FINC))
      for (auto const& s : splitPathAndCheck(args.get(STR_FINC), "front include"))
        if (!has_inc(s)) a.incs.insert(a.incs.begin(), std::make_pair(s, true));
    if (args.has(STR_BINC))
      for (auto const& s : splitPathAndCheck(args.get(STR_BINC), "back include"))
        if (!has_inc(s)) a.incs.push_back(std::make_pair(s, true));
    if (args.has(STR_FPATH))
      for (auto const& s : splitPathAndCheck(args.get(STR_FPATH), "front path"))
        if (!has_path(s)) a.paths.insert(a.paths.begin(), s);
    if (args.has(STR_BPATH))
      for (auto const& s : splitPathAndCheck(args.get(STR_BPATH), "back path"))
        if (!has_path(s)) a.paths.push_back(s);
  };

  addIncsOrPaths(*this);
  for (auto* d : deps) addIncsOrPaths(*d);
}

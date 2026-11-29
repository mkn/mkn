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
#include "mkn/kul/dbg.hpp"
#include "mkn/kul/io.hpp"
#include "maiken/app.hpp"
#include "maiken/source.hpp"
#include "maiken/compiler.hpp"
#include "maiken/defs.hpp"
#include "maiken/dependencies.hpp"
#include "maiken/global.hpp"
#include "maiken/modules.hpp"
#include "maiken/project.hpp"
#include "mkn/kul/defs.hpp"
#include "mkn/kul/except.hpp"
#include "mkn/kul/lang/compiler.hpp"
#include "mkn/kul/log.hpp"
#include "mkn/kul/map.hpp"
#include "mkn/kul/os.hpp"
#if defined(MKN_WITH_MKN_RAM) && defined(MKN_WITH_IO_CEREAL)
#include "maiken/dist.hpp"
#endif  //  MKN_WITH_MKN_RAM) && defined(MKN_WITH_IO_CEREAL)
#include "mkn/kul/threads.hpp"

#include <mutex>
#include <algorithm>
#include <exception>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace maiken {
class CompilerPrinter {
 public:
  static void print_for(Application const& app) {
    if (!AppVars::INSTANCE().dryRun()) {
      std::stringstream ss;
      ss << MKN_PROJECT << ": " << app.project().dir().path();
      if (app.profile().size() > 0) ss << " [" << app.profile() << "]";
      KOUT(NON) << ss.str();
    }
    if (!AppVars::INSTANCE().dryRun() && mkn::kul::LogMan::INSTANCE().inf() &&
        app.includes().size()) {
      KOUT(NON) << "INCLUDES";
      for (auto const& s : app.includes()) KOUT(NON) << "\t" << s.first;
    }

    if (!AppVars::INSTANCE().dryRun() && mkn::kul::LogMan::INSTANCE().inf()) {
      if (auto const a = app.compileArg(); !a.empty()) KOUT(NON) << "ARGUMENTS\n\t" << a;
      if (app.arguments().size()) {
        KOUT(NON) << "FILE ARGUMENTS";
        for (auto const& kv : app.arguments())
          for (std::string const& s : kv.second) KOUT(NON) << "\t" << kv.first << " : " << s;
      }
      if (!AppVars::INSTANCE().args().empty())
        KOUT(NON) << "ADDITIONAL ARGUMENTS: \n\t" << AppVars::INSTANCE().args();
      if (AppVars::INSTANCE().jargs().size()) {
        KOUT(NON) << "ADDITIONAL FILE ARGUMENTS:";
        for (auto const& kv : AppVars::INSTANCE().jargs())
          KOUT(NON) << "\t" << kv.first << " : " << kv.second;
      }
    }
    if (!AppVars::INSTANCE().envVars().count("MKN_OBJ")) KEXCEPTION("INTERNAL BADNESS ERROR!");
  }
};
}  // namespace maiken

void maiken::Application::compile(mkn::kul::hash::set::String& objects)
    KTHROW(mkn::kul::Exception) {
  MKN_KUL_DBG_FUNC_ENTER;

  auto sources = sourceMap();

  showConfig();
  CompilerPrinter::print_for(*this);

  CompilerValidation::check_compiler_for(*this, sources);
  auto src_objs = all_sources_from(*this, sources, objects);

  compile(src_objs, objects);
}

void maiken::Application::compile(std::vector<std::pair<maiken::Source, std::string>>& src_objs,
                                  mkn::kul::hash::set::String& objects)
    KTHROW(mkn::kul::Exception) {
#if defined(MKN_WITH_MKN_RAM) && defined(MKN_WITH_IO_CEREAL)
  std::vector<std::shared_ptr<maiken::dist::Post>> posts;
  auto compile_lambda = [](std::shared_ptr<maiken::dist::Post> post, dist::Host const& host) {
    post->send(host);
    dist::FileWriter fw;
    dist::Blob b;
    do {
      auto dowd = std::make_shared<maiken::dist::Post>(
          maiken::dist::RemoteCommandManager::INST().build_download_request());
      dowd->send(host);
      std::string body(dowd->body());
      std::istringstream iss(body);
      {
        cereal::PortableBinaryInputArchive iarchive(iss);
        iarchive(b);
      }
      if (!b.file.empty()) {
        if (!fw.bw) {
          mkn::kul::File obj(b.file);
          if (obj) obj = mkn::kul::File(std::string(b.file + ".new"));
          fw.bw = std::make_unique<mkn::kul::io::BinaryWriter>(obj.full());
        }
        fw.bw->write(b.c1, b.len);
      }
      if (b.last_packet) fw.bw.reset();
    } while (b.files_left > 0);
  };
  size_t threads = 0;

  auto& hosts(maiken::dist::RemoteCommandManager::INST().hosts());
  std::vector<std::string> names;
  for (auto const& so : src_objs) names.push_back(so.first.in);
  // C++ modules compile in import order, on this host
  if (AppVars::INSTANCE().nodes() && !modules::used(*this, names)) {
    threads =
        (hosts.size() < AppVars::INSTANCE().nodes()) ? hosts.size() : AppVars::INSTANCE().nodes();
  }
  mkn::kul::ThreadPool<> ctp(threads);
  auto compile_ex = [&](mkn::kul::Exception const& e) {
    ctp.stop();
    throw e;
  };
  {
    size_t sources = src_objs.size();
    size_t divisor = std::floor(sources / (threads + 1));
    for (size_t i = 0; i < threads; i++) {
      std::vector<std::pair<maiken::Source, std::string>> remote_src_objs;
      for (size_t k = 0; k < divisor; k++) {
        remote_src_objs.push_back(src_objs[0]);
        src_objs.erase(src_objs.begin());
      }

      if (!remote_src_objs.empty()) {
        posts.emplace_back(std::make_shared<maiken::dist::Post>(
            maiken::dist::RemoteCommandManager::INST().build_compile_request(
                this->project().dir().real(), remote_src_objs)));
        ctp.async(std::bind(compile_lambda, posts[i], std::ref(hosts[i])), compile_ex);
      }
    }
  }

#endif  //  MKN_WITH_MKN_RAM) && defined(MKN_WITH_IO_CEREAL)
  std::queue<std::pair<maiken::Source, std::string>> sourceQueue;
  for (auto& so : src_objs) {
    sourceQueue.emplace(so.first, so.second);
    mkn::kul::File object_file(so.second);
    if (!object_file.dir()) object_file.dir().mk();
  }
  compile(sourceQueue, objects);  // none left too: their records and objects go
#if defined(MKN_WITH_MKN_RAM) && defined(MKN_WITH_IO_CEREAL)
  ctp.finish().join();
  ctp.rethrow();
#endif  //  MKN_WITH_MKN_RAM) && defined(MKN_WITH_IO_CEREAL)
}

namespace {
// units with their dependency file arguments and commands (by object), those whose objects are up
//  to date left out, and the importers of C++ modules whose interfaces are rebuilt put back
std::vector<maiken::CompilationUnit> to_build(std::vector<maiken::CompilationUnit> const& units,
                                              maiken::dependencies::Records& records,
                                              std::map<std::string, std::string>& commands) {
  std::vector<maiken::CompilationUnit> all;
  std::set<std::string> stale;
  for (auto const& u : units) {
    auto args = u.args;
    auto const dep = u.comp->dependencyArgs(maiken::dependencies::file_for(u.out));
    args.insert(args.end(), dep.begin(), dep.end());
    auto const& unit =
        all.emplace_back(u.app, u.comp, u.compiler, args, u.in, u.out, u.mode, u.dryRun);
    auto const& command = commands[u.out] = unit.compileString();
    if (dep.empty() || !records.fresh(u.out, command)) stale.insert(u.out);
  }
  std::map<std::string, std::string> provider;  // module, object
  for (auto const& [object, r] : records.all())
    for (auto const& m : r.provides) provider[m] = object;
  // an import provided here by a unit compiled again or gone, else by a built interface other
  //  than the recorded one (another dependency's): its importer compiles again
  for (auto const& u : all)
    if (auto const it = records.all().find(u.out); it != records.all().end() && !stale.count(u.out))
      for (auto const& m : it->second.imports) {
        if (provider.count(m)) continue;
        auto const found = maiken::modules::built_interface(u.app, *u.comp, m);
        auto const& files = it->second.files;
        if (!found || std::none_of(files.begin(), files.end(), [&](auto const& f) {
              return std::filesystem::path(f.first).lexically_normal() ==
                     std::filesystem::path(*found).lexically_normal();
            })) {
          stale.insert(u.out);
          break;
        }
      }
  for (bool more = true; more;) {
    more = false;
    for (auto const& [object, r] : records.all())
      if (commands.count(object) && !stale.count(object))
        for (auto const& m : r.imports)
          if (auto const it = provider.find(m);
              it != provider.end() && (stale.count(it->second) || !commands.count(it->second))) {
            stale.insert(object);
            more = true;
            break;
          }
  }
  std::vector<maiken::CompilationUnit> out;
  for (auto const& u : all)
    if (stale.count(u.out)) out.push_back(u);
  return out;
}
}  // namespace

void maiken::Application::compile(std::queue<std::pair<maiken::Source, std::string>>& sourceQueue,
                                  mkn::kul::hash::set::String& objects)
    KTHROW(mkn::kul::Exception) {
  MKN_KUL_DBG_FUNC_ENTER;

  auto const dryRun = AppVars::INSTANCE().dryRun();

  ThreadingCompiler tc(*this);

  std::vector<maiken::CompilationUnit> c_units;
  std::queue<std::pair<maiken::Source, std::string>> cQueue;

  std::set<std::string> current;  // every object of the profile's sources
  while (sourceQueue.size() > 0) {
    cQueue.push(sourceQueue.front());
    current.insert(sourceQueue.front().second);
    c_units.emplace_back(tc.compilationUnit(sourceQueue.front()));
    sourceQueue.pop();
  }

  // incremental: only objects not up to date are built (doc/mkn/man/behaviour.md)
  std::optional<dependencies::Records> records;
  std::map<std::string, std::string> commands;
  std::map<std::string, modules::Uses> uses;
  bool remote = false;  // --nodes: everything is built
#if defined(MKN_WITH_MKN_RAM) && defined(MKN_WITH_IO_CEREAL)
  remote = AppVars::INSTANCE().nodes();
#endif  //  MKN_WITH_MKN_RAM) && defined(MKN_WITH_IO_CEREAL)
  if (dependencies::enabled() && !remote)
    c_units = to_build(c_units, records.emplace(*this), commands);
  else if (!dryRun)
    dependencies::clear(*this);
  // what compiles has no record until recorded again: an interrupted build leaves none to trust
  if (records && !dryRun) {
    for (auto const& u : c_units) records->forget(u.out);
    records->save();
  }
  std::vector<std::string> built;

  std::mutex mute;
  std::vector<CompilerProcessCapture> cpcs;

  mkn::kul::Dir cmdLogDir(".mkn/log/" + buildDir().name() + "/obj/cmd");
  mkn::kul::Dir outLogDir(".mkn/log/" + buildDir().name() + "/obj/out");
  mkn::kul::Dir errLogDir(".mkn/log/" + buildDir().name() + "/obj/err");

  if (AppVars::INSTANCE().dump()) {
    cmdLogDir.mk();
    outLogDir.mk();
    errLogDir.mk();
  }

  auto lambda = [&](maiken::CompilationUnit const& c_unit, auto& ctp) {
    CompilerProcessCapture const cpc = c_unit.compile();
    if (!dryRun)
      showOutput(cpc);
    else
      KOUT(NON) << cpc.cmd();

    if (AppVars::INSTANCE().dump()) {
      auto const eol = mkn::kul::os::EOL();
      std::string base = mkn::kul::File(cpc.file()).name();
      mkn::kul::io::Writer(mkn::kul::File(base + ".txt", cmdLogDir).full()) << cpc.cmd() << eol;
      if (cpc.outs().size())
        mkn::kul::io::Writer(mkn::kul::File(base + ".txt", outLogDir).full()) << cpc.outs() << eol;
      if (cpc.errs().size())
        mkn::kul::io::Writer(mkn::kul::File(base + ".txt", errLogDir).full()) << cpc.errs() << eol;
    }

    {
      std::lock_guard<std::mutex> lock(mute);
      cpcs.push_back(cpc);
      if (!cpc.exception()) built.push_back(c_unit.out);
    }

    try {
      if (cpc.exception()) std::rethrow_exception(cpc.exception());
    } catch (mkn::kul::Exception const&) {
      ctp.stop();
    } catch (std::exception const& e) {
      KLOG(ERR) << e.what();
    }
  };

  // a wave's units at once, the next wave once it is done (C++ modules: imports first)
  bool failed = false, pool_failed = false;
  for (auto const& wave : modules::waves(*this, c_units, records ? &uses : nullptr)) {
    if (failed || wave.empty()) continue;
    mkn::kul::ThreadPool<> ctp(AppVars::INSTANCE().threads());
    for (auto const& unit : wave) {
      mkn::kul::this_thread::nSleep(1000000);  // dup appears to be overloaded with too many threads
      ctp.async([&lambda, &ctp, unit] { lambda(unit, ctp); },
                [&ctp](mkn::kul::Exception const&) { ctp.stop(); });
    }
    ctp.finish().join();
    // a failed unit: later waves would import what it did not build
    failed = ctp.exception() || std::any_of(cpcs.begin(), cpcs.end(), [](auto const& c) {
               return static_cast<bool>(c.exception());
             });
    pool_failed = pool_failed || static_cast<bool>(ctp.exception());
  }

  if (records && !dryRun) {  // what each object built was built from; failed ones built again
    std::set<std::string> const ok(built.begin(), built.end());
    for (auto const& u : c_units) {
      auto files =
          ok.count(u.out) ? u.comp->dependencies(dependencies::file_for(u.out)) : std::nullopt;
      if (!files) {
        records->forget(u.out);
        continue;
      }
      modules::Uses used;
      if (auto const it = uses.find(u.out); it != uses.end()) used = it->second;
      for (auto const& m : used.imports)
        if (auto const f = modules::built_interface(*this, *u.comp, m)) files->push_back(*f);
      records->record(u.out, commands.at(u.out), *files, used.imports, used.provides);
    }
    if (!failed) records->prune(current);
    records->save();
  }

  if (AppVars::INSTANCE().dump()) {
    auto delEmpty = [](auto& dir) {
      if (dir.files().empty()) dir.rm();
    };

    delEmpty(cmdLogDir);
    delEmpty(outLogDir);
    delEmpty(errLogDir);
  }

  if (pool_failed) KEXIT(1, "Compile error detected");

  for (auto& cpc : cpcs)
    if (cpc.exception()) std::rethrow_exception(cpc.exception());

  mkn::kul::Dir tmpD(buildDir().join("tmp"), 1);
  while (cQueue.size()) {
    mkn::kul::Dir dir(mkn::kul::File(cQueue.front().second).dir());
    if (dir.real() != tmpD.real()) {
      objects.insert(cQueue.front().second);
    }
    cQueue.pop();
  }
}

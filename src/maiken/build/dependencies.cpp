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
#include "maiken/dependencies.hpp"

#include "maiken/app.hpp"
#include "maiken/project.hpp"
#include "maiken/settings.hpp"

#include <filesystem>
#include <fstream>
#include <ios>
#include <sstream>
#include <system_error>

namespace maiken::dependencies {
namespace fs = std::filesystem;

namespace {
constexpr std::uint64_t FNV_BASIS = 14695981039346656037ull, FNV_PRIME = 1099511628211ull;
constexpr char const* HEADER = "mkn deps 1";

std::optional<std::uint64_t> file_hash(fs::path const& f) {
  std::ifstream in(f, std::ios::binary);
  if (!in) return std::nullopt;
  std::uint64_t h = FNV_BASIS;
  char buf[1 << 16];
  while (in.read(buf, sizeof buf) || in.gcount() > 0)
    for (std::streamsize i = 0; i < in.gcount(); ++i) {
      h ^= static_cast<unsigned char>(buf[i]);
      h *= FNV_PRIME;
    }
  return h;
}

std::string hex(std::uint64_t const v) {
  std::ostringstream os;
  os << std::hex << v;
  return os.str();
}

std::uint64_t unhex(std::string const& s) {
  std::uint64_t v = 0;
  std::istringstream(s) >> std::hex >> v;
  return v;
}
}  // namespace

std::uint64_t hash(std::string_view const s) {
  std::uint64_t h = FNV_BASIS;
  for (char const c : s) {
    h ^= static_cast<unsigned char>(c);
    h *= FNV_PRIME;
  }
  return h;
}

bool enabled() { return Settings::INSTANCE().propertyBool("mkn.compile.incremental", true); }

std::string file_for(std::string const& object) { return object + ".d"; }

namespace {
fs::path records_file(Application const& app) {
  return fs::path(app.buildDir().join(".mkn")) / "deps";
}
}  // namespace

void clear(Application const& app) {
  std::error_code ec;
  fs::remove(records_file(app), ec);
}

Records::Records(Application const& app)
    : path(records_file(app).string()),
      project(app.project().dir().real()) {
  std::ifstream in(path);
  std::string line;
  if (!std::getline(in, line) || line != HEADER) return;  // none, or another format: rebuilt
  Record* r = nullptr;
  while (std::getline(in, line)) {
    if (line.size() < 2) continue;
    std::istringstream is(line.substr(2));
    std::string rest;
    switch (line[0]) {
      case 'o': {  // o <command> <object>
        std::string command;
        is >> command;
        std::getline(is >> std::ws, rest);
        r = &records[rest];
        r->command = unhex(command);
        break;
      }
      case 'f': {  // f <mtime> <size> <hash> <file>
        if (!r) break;
        Stamp s;
        std::string h;
        is >> s.mtime >> s.size >> h;
        s.hash = unhex(h);
        std::getline(is >> std::ws, rest);
        r->files.emplace_back(rest, s);
        break;
      }
      case 'i':
        if (r) r->imports.push_back(line.substr(2));
        break;
      case 'p':
        if (r) r->provides.push_back(line.substr(2));
        break;
      default:
        break;
    }
  }
}

std::optional<Stamp> Records::now(std::string const& file, bool const with_hash) {
  auto it = stamps.find(file);
  if (it == stamps.end()) {
    fs::path const p = fs::path(file).is_absolute() ? fs::path(file) : fs::path(project) / file;
    std::error_code ec;
    auto const t = fs::last_write_time(p, ec);
    std::optional<Stamp> s;
    if (!ec) {
      auto const size = fs::file_size(p, ec);
      if (!ec) s = Stamp{static_cast<std::int64_t>(t.time_since_epoch().count()), size, 0};
    }
    it = stamps.emplace(file, s).first;
  }
  if (with_hash && it->second && !it->second->hash) {
    fs::path const p = fs::path(file).is_absolute() ? fs::path(file) : fs::path(project) / file;
    if (auto const h = file_hash(p))
      it->second->hash = *h;
    else
      it->second.reset();
  }
  return it->second;
}

bool Records::fresh(std::string const& object, std::string const& command) {
  std::error_code ec;
  if (!fs::exists(fs::path(project) / object, ec)) return false;
  auto const it = records.find(object);
  if (it == records.end() || it->second.command != hash(command)) return false;
  for (auto& [file, stamp] : it->second.files) {
    auto const s = now(file, false);
    if (!s) return false;
    if (s->mtime == stamp.mtime && s->size == stamp.size) continue;
    auto const h = now(file, true);
    if (!h || h->hash != stamp.hash) return false;
    stamp = *h;  // touched, not changed
    changed = true;
  }
  return true;
}

void Records::record(std::string const& object, std::string const& command,
                     std::vector<std::string> const& files, std::vector<std::string> imports,
                     std::vector<std::string> provides) {
  Record r;
  r.command = hash(command);
  std::set<std::string> seen;
  for (auto const& f : files) {
    auto const abs =
        (fs::path(f).is_absolute() ? fs::path(f) : fs::path(project) / f).lexically_normal();
    auto const key = abs.string();
    if (!seen.insert(key).second) continue;
    stamps.erase(key);  // as it is now the compile wrote or read it
    auto const s = now(key, true);
    if (!s) return forget(object);  // gone already: built again next time
    r.files.emplace_back(key, *s);
  }
  r.imports = std::move(imports);
  r.provides = std::move(provides);
  records[object] = std::move(r);
  changed = true;
}

void Records::forget(std::string const& object) {
  if (records.erase(object)) changed = true;
}

void Records::prune(std::set<std::string> const& current) {
  for (auto it = records.begin(); it != records.end();) {
    if (current.count(it->first)) {
      ++it;
      continue;
    }
    std::error_code ec;
    fs::remove(fs::path(project) / it->first, ec);
    fs::remove(fs::path(project) / file_for(it->first), ec);
    it = records.erase(it);
    changed = true;
  }
}

void Records::save() const {
  if (!changed) return;
  std::error_code ec;
  fs::create_directories(fs::path(path).parent_path(), ec);
  auto const tmp = path + ".new";
  bool written = false;
  {
    std::ofstream out(tmp, std::ios::trunc);
    out << HEADER << '\n';
    for (auto const& [object, r] : records) {
      out << "o " << hex(r.command) << ' ' << object << '\n';
      for (auto const& [file, s] : r.files)
        out << "f " << s.mtime << ' ' << s.size << ' ' << hex(s.hash) << ' ' << file << '\n';
      for (auto const& m : r.imports) out << "i " << m << '\n';
      for (auto const& m : r.provides) out << "p " << m << '\n';
    }
    out.close();
    written = static_cast<bool>(out);
  }
  if (written) fs::rename(tmp, path, ec);
  if (!written || ec) fs::remove(tmp, ec);  // the records before: those rebuilt since fail them
}

}  // namespace maiken::dependencies

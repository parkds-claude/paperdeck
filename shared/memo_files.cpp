#include "memo_files.h"

#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>
#include <cstdio>
#include <map>

#include "memo_name.h"

namespace memofiles {

namespace {

bool fileExists(const std::string& path) {
  struct stat st;
  return stat(path.c_str(), &st) == 0;
}

// 앞 limit 바이트까지 읽는다(limit 0 = 끝까지). 더 있었으면 *cut 을 켠다.
bool readFile(const std::string& path, std::string& out, size_t limit, bool* cut = nullptr) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  std::string s;
  char buf[1024];
  size_t got;
  // 한도를 넘는지 알려고 한 바이트 더 읽는다
  while ((got = std::fread(buf, 1, sizeof(buf), f)) > 0) {
    s.append(buf, got);
    if (limit != 0 && s.size() > limit) break;
  }
  const bool ok = !std::ferror(f);
  std::fclose(f);
  if (!ok) return false;
  const bool over = limit != 0 && s.size() > limit;
  if (over) s.resize(limit);
  if (cut) *cut = over;
  out.swap(s);
  return true;
}

}  // namespace

Folder::Folder(const std::string& dir) : dir_(dir) {}

std::string Folder::pathOf(const std::string& name) const { return dir_ + "/" + name; }

std::vector<std::pair<int, std::string> > Folder::scan() const {
  std::vector<std::pair<int, std::string> > out;
  DIR* d = opendir(dir_.c_str());
  if (!d) return out;
  struct dirent* e;
  while ((e = readdir(d)) != nullptr) {
    const std::string name = e->d_name;
    const int n = memoname::numberOf(name);
    if (n > 0) out.push_back(std::make_pair(n, name));
  }
  closedir(d);
  std::sort(out.begin(), out.end(),
            [](const std::pair<int, std::string>& a, const std::pair<int, std::string>& b) { return a.second < b.second; });
  return out;
}

std::vector<int> Folder::list() const {
  std::vector<int> out;
  for (const auto& e : scan()) out.push_back(e.first);
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

std::string Folder::nameOf(int n) const {
  for (const auto& e : scan()) {
    if (e.first == n) return e.second;
  }
  return std::string();
}

bool Folder::exists(int n) const { return !nameOf(n).empty(); }

bool Folder::load(int n, std::string& out, size_t limit, bool* cut) const {
  const std::string name = nameOf(n);
  return !name.empty() && readFile(pathOf(name), out, limit, cut);
}

bool Folder::save(int n, const std::string& utf8) {
  const std::string want = memoname::fileNameOf(n, memoname::titleOf(utf8));
  const std::string have = nameOf(n);
  std::string dest = want;
  if (!have.empty() && have != want) {
    // 새 이름의 파일이 따로 있으면(한 번호에 둘) 덮지 않고 옛 이름에 쓴다.
    // 이름을 못 바꿔도 옛 이름에 쓴다. 글을 잃는 것보다 이름이 늦는 편이 낫다.
    // 대소문자만 다르면 대소문자를 가리지 않는 파일 체계에서 새 이름이 옛 파일 자신이다: 그대로 바꾼다.
    const bool free = memoname::caseOnlyDiffers(have, want) || !fileExists(pathOf(want));
    if (!free || std::rename(pathOf(have).c_str(), pathOf(want).c_str()) != 0) dest = have;
  }

  char tmpName[24];
  std::snprintf(tmpName, sizeof(tmpName), "%04d.tmp", n);
  const std::string tmp = pathOf(tmpName);
  FILE* f = std::fopen(tmp.c_str(), "wb");
  if (!f) return false;
  const size_t wrote = utf8.empty() ? 0 : std::fwrite(utf8.data(), 1, utf8.size(), f);
  bool ok = wrote == utf8.size();
  if (std::fflush(f) != 0) ok = false;
  if (std::fclose(f) != 0) ok = false;
  if (!ok) {
    std::remove(tmp.c_str());
    return false;
  }
  // 이름 바꾸기는 있던 파일을 한 번에 갈아 끼운다(LittleFS · POSIX). 실패해도 원본을 지우지 않는다.
  if (std::rename(tmp.c_str(), pathOf(dest).c_str()) != 0) {
    std::remove(tmp.c_str());
    return false;
  }
  return true;
}

Fix Folder::normalize() {
  Fix fx;
  // 저장 도중 꺼져 남은 임시 파일: 다시 쓰이지 않고 칸만 차지한다(글은 그 번호의 .txt 에 남아 있다).
  DIR* d = opendir(dir_.c_str());
  if (d) {
    std::vector<std::string> temps;
    struct dirent* e;
    while ((e = readdir(d)) != nullptr) {
      if (memoname::isTempName(e->d_name)) temps.push_back(e->d_name);
    }
    closedir(d);
    for (const std::string& t : temps) {
      if (std::remove(pathOf(t).c_str()) == 0) ++fx.tempRemoved;
    }
  }
  const std::vector<std::pair<int, std::string> > all = scan();
  std::map<int, int> count;
  for (const auto& e : all) ++count[e.first];
  for (const auto& c : count) {
    if (c.second > 1) ++fx.duplicates;
  }
  for (const auto& e : all) {
    if (count[e.first] > 1) continue;
    std::string head;
    if (!readFile(pathOf(e.second), head, memoname::TITLE_SCAN_BYTES)) {
      ++fx.failed;
      continue;
    }
    const std::string want = memoname::fileNameOf(e.first, memoname::titleOf(head));
    if (want == e.second) continue;
    const bool free = memoname::caseOnlyDiffers(e.second, want) || !fileExists(pathOf(want));
    if (!free || std::rename(pathOf(e.second).c_str(), pathOf(want).c_str()) != 0) {
      ++fx.failed;
      continue;
    }
    ++fx.renamed;
  }
  return fx;
}

}  // namespace memofiles

#include "sync_plan.h"

#include <cstdio>
#include <cstdlib>

#include "memo_hash.h"

namespace syncplan {

namespace {

// s[i..] 의 UTF-8 글자 하나의 길이. 깨졌으면 0(너무 긴 꼴 · 서로게이트 · U+10FFFF 넘음 · 잘림 포함).
size_t utf8Len(const std::string& s, size_t i) {
  const unsigned char c = (unsigned char)s[i];
  size_t len;
  uint32_t v;
  if (c < 0x80) return 1;
  if ((c & 0xE0) == 0xC0) {
    len = 2;
    v = c & 0x1F;
  } else if ((c & 0xF0) == 0xE0) {
    len = 3;
    v = c & 0x0F;
  } else if ((c & 0xF8) == 0xF0) {
    len = 4;
    v = c & 0x07;
  } else {
    return 0;
  }
  if (i + len > s.size()) return 0;
  for (size_t k = 1; k < len; ++k) {
    const unsigned char d = (unsigned char)s[i + k];
    if ((d & 0xC0) != 0x80) return 0;
    v = (v << 6) | (d & 0x3F);
  }
  if ((len == 2 && v < 0x80) || (len == 3 && v < 0x800) || (len == 4 && v < 0x10000)) return 0;
  if ((v >= 0xD800 && v <= 0xDFFF) || v > 0x10FFFF) return 0;
  return len;
}

void appendJsonString(std::string& out, const std::string& s) {
  out += '"';
  size_t i = 0;
  while (i < s.size()) {
    const unsigned char c = (unsigned char)s[i];
    const size_t len = utf8Len(s, i);
    if (len == 0) {
      out += "\\ufffd";
      ++i;
      continue;
    }
    if (len == 1) {
      switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
          if (c < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "\\u%04x", c);
            out += buf;
          } else {
            out += (char)c;
          }
      }
    } else {
      out.append(s, i, len);
    }
    i += len;
  }
  out += '"';
}

}  // namespace

std::vector<Sent> parseSent(const std::string& text) {
  std::vector<Sent> out;
  size_t pos = 0;
  while (pos < text.size()) {
    size_t end = text.find('\n', pos);
    if (end == std::string::npos) end = text.size();
    const std::string line = text.substr(pos, end - pos);
    pos = end + 1;
    int n = 0;
    unsigned long size = 0, hash = 0;
    char tail = 0;
    if (std::sscanf(line.c_str(), "%d %lu %lx %c", &n, &size, &hash, &tail) == 3 && n > 0) {
      Sent s;
      s.n = n;
      s.size = (uint32_t)size;
      s.hash = (uint32_t)hash;
      out.push_back(s);
    }
  }
  return out;
}

std::string formatSent(const std::vector<Sent>& v) {
  std::string out;
  for (const Sent& s : v) {
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%d %lu %lx\n", s.n, (unsigned long)s.size, (unsigned long)s.hash);
    out += buf;
  }
  return out;
}

bool needsSend(const std::vector<Sent>& v, int n, const std::string& text) {
  for (const Sent& s : v) {
    if (s.n == n) return !(s.size == text.size() && s.hash == memohash::fnv1a(text));
  }
  return true;
}

void markSent(std::vector<Sent>& v, int n, const std::string& text) {
  Sent now;
  now.n = n;
  now.size = (uint32_t)text.size();
  now.hash = memohash::fnv1a(text);
  for (Sent& s : v) {
    if (s.n == n) {
      s = now;
      return;
    }
  }
  v.push_back(now);
}

bool dueAuto(bool pending, uint32_t nowMs, uint32_t lastKeyMs, uint32_t lastFailMs, const Timing& t) {
  if (!pending) return false;
  if (nowMs - lastKeyMs < t.idleMs) return false;
  if (lastFailMs != 0 && nowMs - lastFailMs < t.retryMs) return false;
  return true;
}

std::string memoJson(int n, const std::string& name, const std::string& text) {
  char head[24];
  std::snprintf(head, sizeof(head), "{\"n\":%d,\"name\":", n);
  std::string out = head;
  appendJsonString(out, name);
  out += ",\"text\":";
  appendJsonString(out, text);
  out += '}';
  return out;
}

bool worthSending(const std::string& text) {
  for (char c : text) {
    if (c != ' ' && c != '\t' && c != '\n' && c != '\r') return true;
  }
  return false;
}

std::string toHex(const uint8_t* b, size_t len) {
  static const char* digits = "0123456789abcdef";
  std::string out;
  out.reserve(len * 2);
  for (size_t i = 0; i < len; ++i) {
    out += digits[b[i] >> 4];
    out += digits[b[i] & 0x0F];
  }
  return out;
}

}  // namespace syncplan

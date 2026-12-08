// Kho file trong RAM cho test host (thay LittleFS): gia lap day bo nho va loi ghi.
#pragma once
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "imgstore.h"

struct MemFs : ImgFs {
  std::map<std::string, std::string> files;
  uint64_t cap = 8u << 20;
  long failWriteAfter = -1;  // >= 0: so byte ghi duoc truoc khi write bat dau tra false
  long written = 0;
  int opens = 0;  // so lan open() (do cong viec moi tick cua man cho)
  bool failRename = false;
  bool failClose = false;  // ImgWriter::close() that bai (loi flush cuoi)

  struct W : ImgWriter {
    MemFs& fs;
    std::string name;
    W(MemFs& f, const std::string& n) : fs(f), name(n) {}
    bool write(const uint8_t* d, size_t n) override {
      if (fs.failWriteAfter >= 0 && fs.written + (long)n > fs.failWriteAfter) return false;
      if (fs.used() + n > fs.cap) return false;
      fs.files[name].append((const char*)d, n);
      fs.written += (long)n;
      return true;
    }
    bool close() override { return !fs.failClose; }
  };
  struct R : RvSrc {
    const std::string& d;
    size_t pos = 0;
    explicit R(const std::string& s) : d(s) {}
    size_t read(uint8_t* b, size_t n) override {
      size_t k = d.size() - pos < n ? d.size() - pos : n;
      std::memcpy(b, d.data() + pos, k);
      pos += k;
      return k;
    }
    bool rewind() override { pos = 0; return true; }
    size_t size() override { return d.size(); }
  };

  std::unique_ptr<ImgWriter> create(const std::string& n) override {
    files[n] = std::string();
    return std::unique_ptr<ImgWriter>(new W(*this, n));
  }
  std::unique_ptr<RvSrc> open(const std::string& n) override {
    ++opens;
    auto it = files.find(n);
    if (it == files.end()) return nullptr;
    return std::unique_ptr<RvSrc>(new R(it->second));
  }
  bool readAll(const std::string& n, std::string& out) override {
    auto it = files.find(n);
    if (it == files.end()) return false;
    out = it->second;
    return true;
  }
  bool writeAll(const std::string& n, const std::string& s) override {
    if (failWriteAfter >= 0 && written + (long)s.size() > failWriteAfter) return false;
    uint64_t other = used() - (files.count(n) ? files[n].size() : 0);
    if (other + s.size() > cap) return false;
    files[n] = s;
    written += (long)s.size();
    return true;
  }
  bool rename(const std::string& a, const std::string& b) override {
    if (failRename) return false;
    auto it = files.find(a);
    if (it == files.end()) return false;
    files[b] = it->second;  // ghi de dich (nhu LittleFS)
    files.erase(a);
    return true;
  }
  bool remove(const std::string& n) override { return files.erase(n) > 0; }
  bool exists(const std::string& n) override { return files.count(n) > 0; }
  size_t fileSize(const std::string& n) override { auto it = files.find(n); return it == files.end() ? 0 : it->second.size(); }
  std::vector<std::string> list() override {
    std::vector<std::string> v;
    for (auto& kv : files) v.push_back(kv.first);
    return v;
  }
  uint64_t total() override { return cap; }
  uint64_t used() override { uint64_t u = 0; for (auto& kv : files) u += kv.second.size(); return u; }
};

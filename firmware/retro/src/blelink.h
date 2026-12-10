// Loi BLE thuan (khong phu thuoc phan cung): cat goi, loc lenh theo kenh, cong gac phien tai anh.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

enum class Chan : uint8_t { Usb, Ble };

// Chi mot kenh giu phien tai anh moi luc. Lenh phien (img_begin/chunk/end/abort) tu kenh khac bi tu choi khi dang tai.
class ChanGate {
 public:
  bool allow(Chan c, const std::string& cmd, bool uploading) const;
  void began(Chan c) { held_ = true; owner_ = c; }
  void ended() { held_ = false; }
  Chan owner() const { return owner_; }
  bool held() const { return held_; }

 private:
  bool held_ = false;
  Chan owner_ = Chan::Usb;
};

// Them '\n' vao cuoi dong roi cat thanh cac goi <= maxLen byte (maxLen 0 thi dung 244).
std::vector<std::string> splitPackets(const std::string& line, size_t maxLen = 244);

// 8 lenh BLE duoc nhan: hello, img_list, img_begin, img_chunk, img_end, img_abort, img_del, img_order.
bool bleAllowed(const std::string& cmd);
// img_begin/img_chunk/img_end/img_abort
bool isSessionCmd(const std::string& cmd);

// Hang doi byte mot-ghi (callback BLE) mot-doc (loop), chi so atomic, khong khoa. Day thi bo byte moi va ghi lai diem roi:
// phia doc goi takeDrop() truoc moi pop; true khi da doc het byte hop le truoc diem roi -> LineReader::discardLine(),
// nen dong tot ke tiep khong bi ghep voi phan dau dong hong. cap phai la luy thua cua 2.
class ByteRing {
 public:
  explicit ByteRing(size_t cap = 4096) : buf_(cap), mask_((uint32_t)cap - 1) {}
  void push(const uint8_t* d, size_t n) {  // chi task ghi
    uint32_t h = head_.load(std::memory_order_relaxed);
    const uint32_t t = tail_.load(std::memory_order_acquire);
    for (size_t i = 0; i < n; ++i) {
      if (h - t >= buf_.size()) {
        if (!dropped_.load(std::memory_order_relaxed)) {
          dropAt_.store(h, std::memory_order_relaxed);
          dropNl_.store(false, std::memory_order_relaxed);
          dropped_.store(true, std::memory_order_release);
        }
        for (size_t j = i; j < n; ++j) if (d[j] == '\n') dropNl_.store(true, std::memory_order_relaxed);  // byte roi co xuong dong
        break;
      }
      buf_[h & mask_] = d[i];
      ++h;
    }
    head_.store(h, std::memory_order_release);
  }
  // 0 = khong roi / chua toi diem roi; 1 = roi byte khong co '\n' (phia doc: discardLine, bo toi het dong);
  // 2 = byte roi co '\n' (dong hong da ket thuc o do: phia doc bo dong dang do + bao loi mot lan, dong ke tiep nguyen ven).
  int takeDrop() {  // chi task doc
    if (!dropped_.load(std::memory_order_acquire)) return 0;
    if (tail_.load(std::memory_order_relaxed) != dropAt_.load(std::memory_order_relaxed)) return 0;
    dropped_.store(false, std::memory_order_relaxed);
    return dropNl_.load(std::memory_order_relaxed) ? 2 : 1;
  }
  bool pop(uint8_t& c) {  // chi task doc
    const uint32_t t = tail_.load(std::memory_order_relaxed);
    if (t == head_.load(std::memory_order_acquire)) return false;
    c = buf_[t & mask_];
    tail_.store(t + 1, std::memory_order_release);
    return true;
  }
  size_t size() const {  // so byte dang cho (xap xi neu dang ghi)
    return head_.load(std::memory_order_acquire) - tail_.load(std::memory_order_acquire);
  }
  void clear() {  // task doc: bo het byte dang cho (ket noi mat / tat)
    tail_.store(head_.load(std::memory_order_acquire), std::memory_order_release);
    dropped_.store(false, std::memory_order_relaxed);
  }

 private:
  std::vector<uint8_t> buf_;
  uint32_t mask_;
  std::atomic<uint32_t> head_{0}, tail_{0}, dropAt_{0};
  std::atomic<bool> dropped_{false}, dropNl_{false};
};

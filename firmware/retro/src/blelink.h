// Loi BLE thuan (khong phu thuoc phan cung): cat goi, loc lenh theo kenh, cong gac phien tai anh.
#pragma once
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

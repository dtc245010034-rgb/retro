#include "blelink.h"

bool isSessionCmd(const std::string& cmd) {
  return cmd == "img_begin" || cmd == "img_chunk" || cmd == "img_end" || cmd == "img_abort";
}

bool bleAllowed(const std::string& cmd) {
  return cmd == "hello" || cmd == "img_list" || cmd == "img_del" || cmd == "img_order" || isSessionCmd(cmd);
}

bool ChanGate::allow(Chan c, const std::string& cmd, bool uploading) const {
  if (!isSessionCmd(cmd)) return true;
  if (!uploading || !held_) return true;  // khong co phien dang tai thi ai cung duoc bat dau
  return c == owner_;
}

std::vector<std::string> splitPackets(const std::string& line, size_t maxLen) {
  if (maxLen == 0) maxLen = 244;
  const std::string s = line + '\n';
  std::vector<std::string> out;
  for (size_t i = 0; i < s.size(); i += maxLen) out.push_back(s.substr(i, maxLen));
  return out;
}

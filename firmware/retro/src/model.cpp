#include "model.h"
#include "text.h"

static const int kPageCount = 5;
static const size_t kMaxNotes = 20;

void Model::press(Key k, uint32_t now) {
  lastInput = now;
  if (idle) {  // phim dau chi danh thuc
    idle = false;
    return;
  }
  switch (k) {
    case Key::Up:
    case Key::Down:
      if (!inside) {
        int d = (k == Key::Down) ? 1 : kPageCount - 1;
        page = static_cast<Page>((static_cast<int>(page) + d) % kPageCount);
        sel = 0;
      } else {
        int hi = itemCount > 0 ? itemCount - 1 : 0;
        int s = sel + (k == Key::Down ? 1 : -1);
        sel = s < 0 ? 0 : (s > hi ? hi : s);
      }
      break;
    case Key::Ok:
      if (!inside) inside = true;
      break;
    case Key::Back:
      if (inside) {
        inside = false;
      } else {
        page = Page::Home;
        sel = 0;
      }
      break;
  }
}

void Model::addNote(Notification n, uint32_t now) {
  n.app = cleanText(n.app, 32);
  n.sender = cleanText(n.sender, 64);
  n.body = cleanText(n.body, 1024);
  n.read = false;
  notes.push_front(n);
  while (notes.size() > kMaxNotes) notes.pop_back();
  page = Page::Notify;
  inside = false;
  sel = 0;
  idle = false;
  lastInput = now;
}

void Model::tick(uint32_t now) {
  if (cfg.idleSec > 0 && (uint32_t)(now - lastInput) >= (uint32_t)cfg.idleSec * 1000u) idle = true;
}

int Model::unread() const {
  int c = 0;
  for (const Notification& n : notes) if (!n.read) ++c;
  return c;
}

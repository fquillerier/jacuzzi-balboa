// Decoding of the Balboa GL bus frames, straight from the bytes.
//
// Pure C++ (no Arduino, no String): it runs in the time-critical bus loop without any memory allocation,
// and it is unit-tested on the PC with the captures of reverse-engineering/dumps (test/test_glframe).
//
// FA status frame, 23 bytes (index: meaning):
//    0-1  fa 14
//    2-5  the 4 display characters ("380C", "----", "OHH ", …); byte 5 'C' / 'F' / '-' when it is a temperature
//    6    low nibble: pumps, bits 0-1 pump 1 level, bits 2-3 pump 2 level (0 off, 1 low, 2 high)
//    7    high nibble: heater (0 off, 1 heating, 2 checking the water temperature); low nibble: light (3 on)
//    8    low nibble: heating mode / state (1 Standard, 2 Economy, 4 Sleep, 9 circulation, …)
//    9    menu shown on the panel (00 idle, 4c mode, 46 set temperature, 5a standby, others: other menus)
//    14-15 spa clock hour, minute (ff ff: not set)
//    17-21 button code echoed by the controller (all zero: no button)
//    22   check byte (glCheckOk)
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <string>

#define GL_FA_LEN 23
#define GL_AE_LEN 16
#define GL_FB_LEN 9

#define MENU_IDLE 0x00
#define MENU_SET_TEMP 0x46
#define MENU_MODE 0x4c
#define MENU_STANDBY 0x5a

// Frame length from its first byte, 0 if it is not a frame start
inline uint8_t glFrameLen(uint8_t first) {
  switch (first) {
    case 0xFA: return GL_FA_LEN;
    case 0xAE: return GL_AE_LEN;
    case 0xFB: return GL_FB_LEN;
    default: return 0;
  }
}

// Check byte (last byte of every frame): c = (c ^ b) * 7 without carries, kept on 8 bits, then a constant per frame
// type. Found on 2026-12-22 from the captures of two spas (this one and reverse-engineering/dumps).
// b: the frame without its check byte, n bytes.
inline uint8_t glCheckByte(const uint8_t* b, size_t n) {
  uint8_t c = b[0] == 0xFA ? 0x31 : b[0] == 0xAE ? 0xB6 : 0xE2;
  uint8_t r = 0;
  for (size_t i = 0; i < n; i++) {
    r ^= b[i];
    r = (uint8_t)(r ^ (r << 1) ^ (r << 2));
  }
  return (uint8_t)(r ^ c);
}
inline bool glCheckOk(const uint8_t* b, size_t len) { return len >= 2 && glCheckByte(b, len - 1) == b[len - 1]; }

struct GlStatus {
  char disp[5];        // display text up to the first NUL byte (as the panel sends it), NUL-terminated
  bool isStatus;       // display is a temperature ('C' / 'F') or "----": the frame carries the status fields
  bool isTemp;         // display is a temperature ('C' / 'F')
  double tempC;        // temperature shown (valid when isTemp)
  uint8_t pump1Lvl;    // 0..3, as reported
  uint8_t pump2Lvl;
  uint8_t heat;        // 0 off, 1 heating, 2 checking, other values kept as they are
  uint8_t lightNib;    // 0 off, 3 on, others: unknown (keep the previous state)
  uint8_t modeNib;
  uint8_t menu;
  int8_t hour;         // -1 when the spa clock is not set
  int8_t minute;
  uint8_t cmd[5];      // echoed button code
  bool cmdIdle;        // cmd is all zero
};

// Decode an FA frame. Returns false if it is not a complete "fa 14" frame.
inline bool glDecodeFA(const uint8_t* b, size_t len, GlStatus& s) {
  if (len < GL_FA_LEN || b[0] != 0xFA || b[1] != 0x14) return false;
  size_t n = 0;
  while (n < 4 && b[2 + n] != 0) {
    s.disp[n] = (char)b[2 + n];
    n++;
  }
  s.disp[n] = 0;
  uint8_t unit = b[5];
  s.isTemp = unit == 'C' || unit == 'F';
  s.isStatus = s.isTemp || unit == '-';
  s.tempC = 0;
  if (s.isTemp) {
    // same as the original String code: the 3 characters before the unit, read as a number, / 10 ("380C" -> 38.0)
    char t[4];
    size_t k = 0;
    while (k < 3 && b[2 + k] != 0) {
      t[k] = (char)b[2 + k];
      k++;
    }
    t[k] = 0;
    s.tempC = strtod(t, nullptr) / 10;
  }
  s.pump1Lvl = b[6] & 0x03;
  s.pump2Lvl = (b[6] >> 2) & 0x03;
  s.heat = b[7] >> 4;
  s.lightNib = b[7] & 0x0F;
  s.modeNib = b[8] & 0x0F;
  s.menu = b[9];
  if (b[14] == 0xFF && b[15] == 0xFF) {
    s.hour = -1;
    s.minute = -1;
  } else if (b[14] < 24 && b[15] < 60) {
    s.hour = (int8_t)b[14];
    s.minute = (int8_t)b[15];
  } else {
    s.hour = -2;  // invalid value on the bus: keep the previous clock
    s.minute = -2;
  }
  memcpy(s.cmd, b + 17, 5);
  s.cmdIdle = (s.cmd[0] | s.cmd[1] | s.cmd[2] | s.cmd[3] | s.cmd[4]) == 0;
  return true;
}

// Is the temperature shown that of the water? No in the set point menu, nor just after: when the menu closes, the spa
// still shows the set point for a frame, with the idle menu (seen in the dump-temp capture).
struct GlWater {
  bool menuSeen = false;
  uint32_t menuMs = 0;
  bool shown(const GlStatus& s, uint32_t ms) {
    if (s.menu == MENU_SET_TEMP) {
      menuSeen = true;
      menuMs = ms;
      return false;
    }
    if (menuSeen && ms - menuMs < 2000) return false;
    menuSeen = false;
    return s.isTemp;
  }
};

// Button frame from a panel: fb 06 aa bb cc 00 XX ~XX crc, XX = 0 is "no button"
inline bool glIsButtonFrame(const uint8_t* p, size_t len) {
  return len >= GL_FB_LEN && p[0] == 0xFB && p[1] == 0x06 && (uint8_t)(p[6] + p[7]) == 0xFF && p[6] != 0;
}

// Hex text of bytes [from, to) into out (needs 2 * (to - from) + 1 chars). Lower case.
inline void glHex(const uint8_t* b, size_t from, size_t to, char* out) {
  static const char hx[] = "0123456789abcdef";
  size_t k = 0;
  for (size_t i = from; i < to; i++) {
    out[k++] = hx[b[i] >> 4];
    out[k++] = hx[b[i] & 0xF];
  }
  out[k] = 0;
}

// 18 hex characters -> 9-byte button frame. Returns false if the text is not exactly that.
inline bool glParseKey(const char* h, uint8_t out[GL_FB_LEN]) {
  if (!h || strlen(h) != GL_FB_LEN * 2) return false;
  for (int i = 0; i < GL_FB_LEN; i++) {
    uint8_t v = 0;
    for (int j = 0; j < 2; j++) {
      char c = h[i * 2 + j];
      uint8_t d;
      if (c >= '0' && c <= '9') d = c - '0';
      else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
      else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
      else return false;
      v = (uint8_t)(v << 4 | d);
    }
    out[i] = v;
  }
  return out[0] == 0xFB && out[1] == 0x06;
}

// 2 * n hex characters -> n bytes. Returns false if the text is not exactly that.
inline bool glHexBytes(const char* h, uint8_t* out, size_t n) {
  if (!h || strlen(h) != n * 2) return false;
  for (size_t i = 0; i < n * 2; i++) {
    char c = h[i];
    uint8_t d;
    if (c >= '0' && c <= '9') d = c - '0';
    else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
    else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
    else return false;
    out[i / 2] = i % 2 ? (uint8_t)(out[i / 2] << 4 | d) : d;
  }
  return true;
}

// Button frame of a panel (3-byte id) and a key: the last two bytes are computed
inline void glMakeKey(const uint8_t id[3], uint8_t key, uint8_t out[GL_FB_LEN]) {
  out[0] = 0xFB;
  out[1] = 0x06;
  memcpy(out + 2, id, 3);
  out[5] = 0;
  out[6] = key;
  out[7] = (uint8_t)~key;
  out[8] = glCheckByte(out, GL_FB_LEN - 1);
}

// Key labels (labels.h): one line "key label\n" each, key = "64d4060a\t". Sets, replaces or removes (empty label)
// one line. Returns 1 if the text changed, 0 if not, -1 if there are already max labels.
inline int glLabelSet(std::string& s, const char* key, const char* label, size_t max) {
  size_t klen = strlen(key), count = 0, at = std::string::npos, end = 0;
  for (size_t p = 0; p < s.size();) {
    size_t e = s.find('\n', p);
    e = e == std::string::npos ? s.size() : e + 1;
    count++;
    if (s.compare(p, klen, key) == 0) {
      at = p;
      end = e;
    }
    p = e;
  }
  bool found = at != std::string::npos;
  if (!*label) {
    if (!found) return 0;
    s.erase(at, end - at);
    return 1;
  }
  std::string line = std::string(key) + label + "\n";
  if (found) {
    if (s.compare(at, end - at, line) == 0) return 0;
    s.replace(at, end - at, line);
    return 1;
  }
  if (count >= max) return -1;
  if (!s.empty() && s.back() != '\n') s += '\n';
  s += line;
  return 1;
}

// Printable part of the display, without '"' and '\' (safe in JSON), trimmed. out needs 5 chars.
inline void glCleanDisp(const char* disp, char* out) {
  size_t k = 0;
  for (size_t i = 0; disp[i] && i < 4; i++) {
    char c = disp[i];
    if (c >= 0x20 && c < 0x7f && c != '"' && c != '\\') out[k++] = c;
  }
  out[k] = 0;
  size_t st = 0;
  while (out[st] == ' ') st++;
  if (st) memmove(out, out + st, k - st + 1);
  k = strlen(out);
  while (k && out[k - 1] == ' ') out[--k] = 0;
}

// Fixed-size command queue of 9-byte button frames (replaces ArduinoQueue<String>: no heap allocation).
// Not thread-safe on its own: every user runs in the main loop task.
template <uint8_t N>
class GlCmdQueue {
 public:
  // test: a key tried from Dépannage (given up sooner, its result is shown on the page)
  bool enqueue(const uint8_t f[GL_FB_LEN], bool test = false) {
    if (count_ >= N) return false;
    memcpy(buf_[(head_ + count_) % N], f, GL_FB_LEN);
    test_[(head_ + count_) % N] = test;
    count_++;
    return true;
  }
  bool isEmpty() const { return count_ == 0; }
  uint8_t itemCount() const { return count_; }
  bool headIsTest() const { return count_ && test_[head_]; }
  const uint8_t* head() const { return count_ ? buf_[head_] : nullptr; }
  void dequeue() {
    if (!count_) return;
    head_ = (head_ + 1) % N;
    count_--;
  }
  void clear() { head_ = count_ = 0; }
  bool contains(const uint8_t f[GL_FB_LEN]) const {
    for (uint8_t i = 0; i < count_; i++)
      if (memcmp(buf_[(head_ + i) % N], f, GL_FB_LEN) == 0) return true;
    return false;
  }

 private:
  uint8_t buf_[N][GL_FB_LEN];
  bool test_[N] = {false};
  uint8_t head_ = 0;
  uint8_t count_ = 0;
};

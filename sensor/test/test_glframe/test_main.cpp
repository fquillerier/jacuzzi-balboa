// Unit tests of the bus frame decoding (src/glframe.h), run on the PC:  pio test -e native
//
// The main test reads every FA frame of the bus captures in reverse-engineering/dumps and checks that the new
// byte decoder gives the same fields as the String-based code of version 2.x (copied below as the reference).

#include <unity.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "../../src/glframe.h"

#ifndef DUMPS_DIR
#define DUMPS_DIR "../reverse-engineering/dumps"
#endif

void setUp() {}
void tearDown() {}

// ---- reference: the 2.x decoding, on the hex text of the frame ----

static std::string toHex(const uint8_t* b, size_t n) {
  static const char hx[] = "0123456789abcdef";
  std::string s;
  for (size_t i = 0; i < n; i++) {
    s += hx[b[i] >> 4];
    s += hx[b[i] & 0xF];
  }
  return s;
}

static std::string hexToAscii(const std::string& h) {  // HexString2ASCIIString
  std::string out;
  for (size_t i = 0; i + 1 < h.size() + 1 && i < h.size(); i += 2) {
    char c = (char)strtol(h.substr(i, 2).c_str(), nullptr, 16);
    if (c == 0) break;
    out += c;
  }
  return out;
}

struct Ref {
  bool isStatus;
  bool isTemp;
  double temp;
  int pumpNib, heatNib, lightNib, modeNib, menu;
  int hour, minute;  // -1: ffff, -2: invalid (kept), else value
  std::string cmd;
  std::string disp;
};

static Ref refDecode(const std::string& r) {
  Ref x;
  std::string u = r.substr(10, 2);
  x.isTemp = u == "43" || u == "46";
  x.isStatus = x.isTemp || u == "2d";
  x.temp = x.isTemp ? atof(hexToAscii(r.substr(4, 6)).c_str()) / 10 : 0;
  x.pumpNib = (int)strtol(r.substr(13, 1).c_str(), nullptr, 16);
  x.heatNib = (int)strtol(r.substr(14, 1).c_str(), nullptr, 16);
  x.lightNib = (int)strtol(r.substr(15, 1).c_str(), nullptr, 16);
  x.modeNib = (int)strtol(r.substr(17, 1).c_str(), nullptr, 16);
  x.menu = (int)strtol(r.substr(18, 2).c_str(), nullptr, 16);
  if (r.substr(28, 4) == "ffff") {
    x.hour = x.minute = -1;
  } else {
    int hh = (int)strtol(r.substr(28, 2).c_str(), nullptr, 16);
    int mm = (int)strtol(r.substr(30, 2).c_str(), nullptr, 16);
    if (hh < 24 && mm < 60) {
      x.hour = hh;
      x.minute = mm;
    } else {
      x.hour = x.minute = -2;
    }
  }
  x.cmd = r.substr(34, 10);
  x.disp = hexToAscii(r.substr(4, 8));
  return x;
}

// ---- helpers ----

static std::vector<std::vector<uint8_t>> faFramesFromDumps() {
  const char* files[] = {"dump", "dump-36vs38", "dump-7", "dump-8", "dump-et", "dump-light", "dump-net",
                         "dump-nonight", "dump-pump1", "dump-pump2", "dump-temp", "dump.cap"};
  std::vector<std::vector<uint8_t>> out;
  for (const char* f : files) {
    std::ifstream in(std::string(DUMPS_DIR) + "/" + f, std::ios::binary);
    if (!in) continue;
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    for (size_t i = 0; i + GL_FA_LEN <= d.size(); i++) {
      if (d[i] == 0xFA && d[i + 1] == 0x14) out.emplace_back(d.begin() + i, d.begin() + i + GL_FA_LEN);
    }
  }
  return out;
}

// ---- tests ----

void test_same_as_v2_on_captures() {
  auto frames = faFramesFromDumps();
  TEST_ASSERT_TRUE_MESSAGE(frames.size() > 1000, "captures not found or too small (DUMPS_DIR)");
  size_t temps = 0, texts = 0, clocks = 0;
  for (auto& f : frames) {
    std::string hex = toHex(f.data(), f.size());
    Ref r = refDecode(hex);
    GlStatus s;
    TEST_ASSERT_TRUE(glDecodeFA(f.data(), f.size(), s));
    TEST_ASSERT_EQUAL_MESSAGE(r.isStatus, s.isStatus, hex.c_str());
    TEST_ASSERT_EQUAL_MESSAGE(r.isTemp, s.isTemp, hex.c_str());
    if (r.isTemp) {
      TEST_ASSERT_TRUE_MESSAGE(std::fabs(r.temp - s.tempC) < 1e-9, hex.c_str());
      temps++;
    } else {
      texts++;
    }
    TEST_ASSERT_EQUAL_MESSAGE(r.pumpNib & 3, s.pump1Lvl, hex.c_str());
    TEST_ASSERT_EQUAL_MESSAGE((r.pumpNib >> 2) & 3, s.pump2Lvl, hex.c_str());
    TEST_ASSERT_EQUAL_MESSAGE(r.heatNib, s.heat, hex.c_str());
    TEST_ASSERT_EQUAL_MESSAGE(r.lightNib, s.lightNib, hex.c_str());
    TEST_ASSERT_EQUAL_MESSAGE(r.modeNib, s.modeNib, hex.c_str());
    TEST_ASSERT_EQUAL_MESSAGE(r.menu, s.menu, hex.c_str());
    TEST_ASSERT_EQUAL_MESSAGE(r.hour, s.hour, hex.c_str());
    TEST_ASSERT_EQUAL_MESSAGE(r.minute, s.minute, hex.c_str());
    if (r.hour != -1) clocks++;  // clock bytes present (valid or not)
    TEST_ASSERT_EQUAL_STRING_MESSAGE(r.cmd.c_str(), toHex(s.cmd, 5).c_str(), hex.c_str());
    TEST_ASSERT_EQUAL_MESSAGE(r.cmd == "0000000000", s.cmdIdle, hex.c_str());
    TEST_ASSERT_EQUAL_STRING_MESSAGE(r.disp.c_str(), s.disp, hex.c_str());
  }
  // the captures must really exercise the decoder
  TEST_ASSERT_TRUE(temps > 100);
  TEST_ASSERT_TRUE(texts > 10);
  TEST_ASSERT_TRUE(clocks > 100);
  printf("FA frames checked: %zu (temperature %zu, other display %zu, with clock bytes %zu)\n", frames.size(), temps,
         texts, clocks);
}

// dump-temp: the water stays at 38.5 while the set point goes from 38.0 to 40.0, then to 35.0.
void test_water_is_not_the_set_point() {
  std::ifstream in(std::string(DUMPS_DIR) + "/dump-temp", std::ios::binary);
  std::vector<uint8_t> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  GlWater water;
  size_t read = 0, left = 0;
  uint32_t ms = 0xFFFFF000;  // the millisecond counter wraps during the test
  for (size_t i = 0; i + GL_FA_LEN <= d.size(); i++) {
    GlStatus s;
    if (!glDecodeFA(&d[i], d.size() - i, s)) continue;
    ms += 100;
    bool idle = s.isTemp && s.menu == MENU_IDLE;
    if (idle && std::fabs(s.tempC - 38.5) > 0.01) left++;
    if (!water.shown(s, ms)) continue;
    TEST_ASSERT_TRUE(std::fabs(s.tempC - 38.5) < 0.01);
    read++;
  }
  TEST_ASSERT_EQUAL(2, left);  // the frames that were taken for the water
  TEST_ASSERT_TRUE(read > 500);
}

void test_pump_levels_match_v2_states() {
  // v2.x mapped the pump nibble with an if-chain (single-speed pumps: high = 1) and left the state unchanged
  // for the values it did not list. The new code maps every value: min(level, high).
  const int v2p1[16] = {0, 1, 1, -1, 0, 1, 1, -1, 0, 1, 1, -1, -1, -1, -1, -1};
  const int v2p2[16] = {0, 0, 0, -1, 1, 1, 1, -1, 1, 1, 1, -1, -1, -1, -1, -1};
  for (int n = 0; n < 16; n++) {
    int p1 = n & 3, p2 = (n >> 2) & 3;
    int s1 = p1 < 1 ? p1 : 1, s2 = p2 < 1 ? p2 : 1;
    if (v2p1[n] >= 0) TEST_ASSERT_EQUAL(v2p1[n], s1);
    if (v2p2[n] >= 0) TEST_ASSERT_EQUAL(v2p2[n], s2);
  }
}

void test_parse_key() {
  uint8_t f[GL_FB_LEN];
  TEST_ASSERT_TRUE(glParseKey("fb0603450e0001fe66", f));
  const uint8_t up[] = {0xfb, 0x06, 0x03, 0x45, 0x0e, 0x00, 0x01, 0xfe, 0x66};
  TEST_ASSERT_EQUAL_UINT8_ARRAY(up, f, GL_FB_LEN);
  TEST_ASSERT_TRUE(glIsButtonFrame(f, GL_FB_LEN));
  TEST_ASSERT_TRUE(glParseKey("FB0603450E0001FE66", f));
  // what /send used to accept and write past the 9-byte buffer
  TEST_ASSERT_FALSE(glParseKey("fb0603450e0001fe66fb0603450e0001fe66", f));
  TEST_ASSERT_FALSE(glParseKey("fb0603450e0001fe6", f));
  TEST_ASSERT_FALSE(glParseKey("fb0603450e0001fe6g", f));
  TEST_ASSERT_FALSE(glParseKey("fa0603450e0001fe66", f));
  TEST_ASSERT_FALSE(glParseKey("", f));
  TEST_ASSERT_FALSE(glParseKey(nullptr, f));
  // "no button" frame is not a button press
  TEST_ASSERT_TRUE(glParseKey("fb0603450e0000ff74", f));
  TEST_ASSERT_FALSE(glIsButtonFrame(f, GL_FB_LEN));
}

void test_queue() {
  GlCmdQueue<3> q;
  uint8_t a[GL_FB_LEN] = {0xfb, 0x06, 1}, b[GL_FB_LEN] = {0xfb, 0x06, 2}, c[GL_FB_LEN] = {0xfb, 0x06, 3};
  TEST_ASSERT_TRUE(q.isEmpty());
  TEST_ASSERT_NULL(q.head());
  TEST_ASSERT_TRUE(q.enqueue(a));
  TEST_ASSERT_TRUE(q.enqueue(b));
  TEST_ASSERT_TRUE(q.enqueue(c));
  TEST_ASSERT_FALSE(q.enqueue(a));  // full
  TEST_ASSERT_EQUAL(3, q.itemCount());
  TEST_ASSERT_EQUAL(1, q.head()[2]);
  q.dequeue();
  TEST_ASSERT_TRUE(q.enqueue(a));  // wraps round
  TEST_ASSERT_EQUAL(2, q.head()[2]);
  TEST_ASSERT_TRUE(q.contains(a));
  q.dequeue();
  TEST_ASSERT_FALSE(q.contains(b));  // already sent
  TEST_ASSERT_EQUAL(3, q.head()[2]);
  q.dequeue();
  TEST_ASSERT_EQUAL(1, q.head()[2]);
  q.dequeue();
  TEST_ASSERT_TRUE(q.isEmpty());
  q.dequeue();  // no effect when empty
  TEST_ASSERT_EQUAL(0, q.itemCount());
  q.enqueue(a);
  q.clear();
  TEST_ASSERT_TRUE(q.isEmpty());
}

void test_clean_display() {
  char out[5];
  glCleanDisp(" OH ", out);
  TEST_ASSERT_EQUAL_STRING("OH", out);
  glCleanDisp("38\"C", out);
  TEST_ASSERT_EQUAL_STRING("38C", out);
  glCleanDisp("", out);
  TEST_ASSERT_EQUAL_STRING("", out);
}

void test_frame_len_and_hex() {
  TEST_ASSERT_EQUAL(23, glFrameLen(0xFA));
  TEST_ASSERT_EQUAL(16, glFrameLen(0xAE));
  TEST_ASSERT_EQUAL(9, glFrameLen(0xFB));
  TEST_ASSERT_EQUAL(0, glFrameLen(0x00));
  const uint8_t b[] = {0x00, 0x0f, 0xa5, 0xff};
  char h[9];
  glHex(b, 1, 4, h);
  TEST_ASSERT_EQUAL_STRING("0fa5ff", h);
}

void test_reject_short_or_wrong_frames() {
  uint8_t f[GL_FA_LEN] = {0xFA, 0x14};
  GlStatus s;
  TEST_ASSERT_FALSE(glDecodeFA(f, GL_FA_LEN - 1, s));
  f[1] = 0x13;
  TEST_ASSERT_FALSE(glDecodeFA(f, GL_FA_LEN, s));
}

static std::vector<uint8_t> hexFrame(const char* h) {
  std::vector<uint8_t> f;
  for (size_t i = 0; h[i] && h[i + 1]; i += 2) f.push_back((uint8_t)strtol(std::string(h + i, 2).c_str(), nullptr, 16));
  return f;
}

// Frames recorded on the spa (December 2026): idle, filter cycle, pumps, light, menus, button echo, panel keys.
void test_check_byte() {
  const char* good[] = {
      "fa142d2d2d2d0000040000008002ffffff000000000068", "fa143233354301006c0004008202ffff4a000000000061",
      "fa14323330430200640004008202ffff4a0b000000002a", "fa14323435432110610014008002ffff4c0d000000002e",
      "fa1432343543c100640004048002ffff4c1000000000f0", "fa14323435430000640000008002ffff4c0000000000a9",
      "fa14323132340000110000008002ffffff00000000001e", "fa14323330350000114a00008002ffffff000000000073",
      "ae0d000000000000000000000000002d", "ae0d010000000000000000000000005a", "ae0d02000000000000000000000000c3",
      "ae0d03000000000000000000000000b4", "ae0d0055534552205052454653202050", "fb0664d4060000ff40",
      "fb0664d4060001fe52", "fb0664d4060004fb08", "fb0603450e0001fe66"};
  for (const char* g : good) {
    auto f = hexFrame(g);
    TEST_ASSERT_TRUE_MESSAGE(glCheckOk(f.data(), f.size()), g);
    for (size_t i = 0; i < f.size() * 8; i++) {  // any single wrong bit is seen
      f[i / 8] ^= (uint8_t)(1 << (i % 8));
      if (i >= 8) TEST_ASSERT_FALSE_MESSAGE(glCheckOk(f.data(), f.size()), g);  // byte 0 chooses the frame type
      f[i / 8] ^= (uint8_t)(1 << (i % 8));
    }
  }
  // Damaged frames that versions up to 5.6.5 took for a state (two frames run together)
  const char* bad[] = {"fa143233304301006c0004008202ffff4afa1432333043", "fa142d2d2d2d00000400000080022d2d2d2d0000040000",
                       "fa142d000d000000000000000000000000002dfa142d2d", "fa1432ae0d02000000000000000000000000c3fa143233"};
  for (const char* b : bad) {
    auto f = hexFrame(b);
    GlStatus s;
    TEST_ASSERT_TRUE(glDecodeFA(f.data(), f.size(), s));
    TEST_ASSERT_FALSE_MESSAGE(glCheckOk(f.data(), f.size()), b);
  }
}

// Frames recorded on the spa or accepted by it, rebuilt from the panel id and the key
void test_make_key() {
  const char* fr[] = {"fb0664d4060000ff40", "fb0664d4060001fe52", "fb0664d4060002fd64", "fb0664d4060004fb08",
                      "fb0664d406000af5f4", "fb0664d406000df28a", "fb0603450e0002fd50", "fb0603450e000af5c0",
                      "fb06034306000af57a", "fb060343060007f8b0", "fb06112233000af592"};
  for (const char* h : fr) {
    uint8_t want[GL_FB_LEN], got[GL_FB_LEN];
    TEST_ASSERT_TRUE(glParseKey(h, want));
    glMakeKey(want + 2, want[6], got);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(want, got, GL_FB_LEN);
    TEST_ASSERT_TRUE(glCheckOk(got, GL_FB_LEN));
  }
  uint8_t b[3];
  TEST_ASSERT_TRUE(glHexBytes("64D40a", b, 3));
  TEST_ASSERT_EQUAL_HEX8(0x0a, b[2]);
  TEST_ASSERT_FALSE(glHexBytes("64d4", b, 3));
  TEST_ASSERT_FALSE(glHexBytes("64d4zz", b, 3));
}

void test_queue_test_flag() {
  GlCmdQueue<2> q;
  uint8_t f[GL_FB_LEN] = {0xFB, 0x06};
  TEST_ASSERT_FALSE(q.headIsTest());
  q.enqueue(f, true);
  q.enqueue(f);
  TEST_ASSERT_TRUE(q.headIsTest());
  q.dequeue();
  TEST_ASSERT_FALSE(q.headIsTest());
  q.enqueue(f);   // the slot of the test is used again
  q.dequeue();
  TEST_ASSERT_FALSE(q.headIsTest());
}

void test_labels() {
  std::string s;
  TEST_ASSERT_EQUAL(1, glLabelSet(s, "64d4060a\t", "Pompe 3", 2));
  TEST_ASSERT_EQUAL(1, glLabelSet(s, "0343060a\t", "Blower", 2));
  TEST_ASSERT_EQUAL(-1, glLabelSet(s, "64d4060b\t", "Lampe", 2));
  TEST_ASSERT_EQUAL(0, glLabelSet(s, "0343060a\t", "Blower", 2));
  TEST_ASSERT_EQUAL(1, glLabelSet(s, "64d4060a\t", "Jets", 2));
  TEST_ASSERT_EQUAL_STRING("64d4060a\tJets\n0343060a\tBlower\n", s.c_str());
  TEST_ASSERT_EQUAL(1, glLabelSet(s, "64d4060a\t", "", 2));
  TEST_ASSERT_EQUAL(0, glLabelSet(s, "64d4060a\t", "", 2));
  TEST_ASSERT_EQUAL_STRING("0343060a\tBlower\n", s.c_str());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_same_as_v2_on_captures);
  RUN_TEST(test_water_is_not_the_set_point);
  RUN_TEST(test_pump_levels_match_v2_states);
  RUN_TEST(test_parse_key);
  RUN_TEST(test_queue);
  RUN_TEST(test_clean_display);
  RUN_TEST(test_frame_len_and_hex);
  RUN_TEST(test_reject_short_or_wrong_frames);
  RUN_TEST(test_check_byte);
  RUN_TEST(test_make_key);
  RUN_TEST(test_queue_test_flag);
  RUN_TEST(test_labels);
  return UNITY_END();
}

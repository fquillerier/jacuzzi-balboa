// Network client used by the MQTT library. It forwards every call to the client chosen
// at start-up: WiFiClient (plain MQTT, port 1883) or WiFiClientSecure (MQTT over TLS, 8883).
// The MQTT library needs its client when it is created, before the settings are read,
// hence this small switch.
#pragma once
#include <Client.h>
#ifdef ESP32
#include <WiFiClientSecure.h>
#endif

#define MQTT_TLS_PORT 8883

class SwitchClient : public Client {
 public:
  void use(Client* c) { _c = c; }
  int connect(IPAddress ip, uint16_t port) override { return _c ? _c->connect(ip, port) : 0; }
  int connect(const char* host, uint16_t port) override { return _c ? _c->connect(host, port) : 0; }
  size_t write(uint8_t b) override { return _c ? _c->write(b) : 0; }
  size_t write(const uint8_t* buf, size_t size) override { return _c ? _c->write(buf, size) : 0; }
  int available() override { return _c ? _c->available() : 0; }
  int read() override { return _c ? _c->read() : -1; }
  int read(uint8_t* buf, size_t size) override { return _c ? _c->read(buf, size) : -1; }
  int peek() override { return _c ? _c->peek() : -1; }
  void flush() override { if (_c) _c->flush(); }
  void stop() override { if (_c) _c->stop(); }
  uint8_t connected() override { return _c ? _c->connected() : 0; }
  operator bool() override { return _c && (bool)(*_c); }

 private:
  Client* _c = nullptr;
};

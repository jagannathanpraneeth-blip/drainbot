// Stand-in for the ESP32 Arduino headers: only checks that the sketch's types and calls line up.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <initializer_list>
#define CONFIG_IDF_TARGET_ESP32 1
#ifndef ESP_ARDUINO_VERSION_MAJOR
#define ESP_ARDUINO_VERSION_MAJOR 3
#endif
#define HIGH 1
#define LOW 0
#define INPUT 1
#define OUTPUT 3
#define BIN 2
#define F(x) x
#define degrees(r) ((r) * 57.29578)
#define radians(d) ((d) * 0.0174533)
#define bit(b) (1UL << (b))
#define portMAX_DELAY 0xffffffffu
typedef void* SemaphoreHandle_t;
SemaphoreHandle_t xSemaphoreCreateMutex();
int xSemaphoreTake(SemaphoreHandle_t, uint32_t);
int xSemaphoreGive(SemaphoreHandle_t);
void pinMode(uint8_t, uint8_t);
void digitalWrite(uint8_t, uint8_t);
int digitalRead(uint8_t);
uint32_t analogReadMilliVolts(uint8_t);
unsigned long millis();
unsigned long micros();
void delay(uint32_t);
void delayMicroseconds(uint32_t);
#if ESP_ARDUINO_VERSION_MAJOR >= 3
bool ledcAttachChannel(uint8_t pin, uint32_t freq, uint8_t resolution, int8_t channel);
bool ledcWrite(uint8_t pin, uint32_t duty);
#else
uint32_t ledcSetup(uint8_t channel, uint32_t freq, uint8_t resolution);
void ledcAttachPin(uint8_t pin, uint8_t channel);
void ledcWrite(uint8_t channel, uint32_t duty);
#endif
struct String { std::string s; const char* c_str() const { return s.c_str(); } };
struct HardwareSerial {
  void begin(unsigned long); int available(); int read();
  size_t println(const char*); size_t print(const char*);
  size_t printf(const char*, ...) __attribute__((format(printf, 2, 3)));
};
extern HardwareSerial Serial;

#ifndef AUDIO_STREAM_H
#define AUDIO_STREAM_H

class AsyncWebServer;
class AsyncWebServerRequest;

// Optional hardware mod: the stock board has no audio path into the ESP32.
// Wire an I2S ADC (e.g. PCM1808, slave mode) to the unused pins below and
// feed it from the headphone output. Streams 16 kHz mono s16le over /audio.
#define AUDIO_I2S_BCK   11
#define AUDIO_I2S_LRCK  12
#define AUDIO_I2S_DOUT  13  // ADC data out -> ESP32 input
#define AUDIO_I2S_MCLK  14  // ADC system clock (SCKI)
#define AUDIO_RATE      16000

extern bool audioStreamEnabled;

void audioRegister(AsyncWebServer &server, bool (*auth)(AsyncWebServerRequest *));
void audioTick(); // Start the I2S reader once enabled

#endif // AUDIO_STREAM_H

#include "AudioStream.h"
#include <Arduino.h>
#include <ESP_I2S.h>
#include <ESPAsyncWebServer.h>

bool audioStreamEnabled = false;

static AsyncWebSocket audioWs("/audio");
static I2SClass i2s;

static void audioTask(void *)
{
  // PCM1808 sends 24-bit samples in 32-bit stereo frames
  static int32_t in[512 * 2];
  static int16_t out[512];
  const uint32_t decimate = 3; // 48 kHz capture -> 16 kHz

  for(;;)
  {
    size_t got = i2s.readBytes((char *)in, sizeof(in));
    if(!audioStreamEnabled || !audioWs.count() || !got) { delay(20); continue; }

    size_t frames = got / (2 * sizeof(int32_t)), n = 0;
    for(size_t i = 0; i + decimate <= frames; i += decimate)
    {
      int64_t sum = 0;
      for(size_t j = 0; j < decimate; j++) sum += (int64_t)in[2 * (i + j)] + in[2 * (i + j) + 1];
      out[n++] = (sum / (2 * decimate)) >> 16;
    }
    // Drop rather than queue when the network is behind
    if(audioWs.availableForWriteAll()) audioWs.binaryAll((uint8_t *)out, n * sizeof(int16_t));
  }
}

void audioRegister(AsyncWebServer &server, bool (*auth)(AsyncWebServerRequest *))
{
  audioWs.handleHandshake([auth](AsyncWebServerRequest *request) { return auth(request); });
  server.addHandler(&audioWs);
}

void audioTick()
{
  static bool started = false;
  if(started || !audioStreamEnabled) return;
  started = true;
  i2s.setPins(AUDIO_I2S_BCK, AUDIO_I2S_LRCK, -1, AUDIO_I2S_DOUT, AUDIO_I2S_MCLK);
  if(i2s.begin(I2S_MODE_STD, AUDIO_RATE * 3, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO))
    xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, 5, nullptr, 0);
}

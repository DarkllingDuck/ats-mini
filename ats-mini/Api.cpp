#include "Common.h"
#include "Api.h"
#include "AudioStream.h"
#include "Storage.h"
#include "Themes.h"
#include "Utils.h"
#include "Menu.h"
#include "Memories.h"
#include "BleMode.h"

#include <ArduinoJson.h>
#include <ESPAsyncWebServer.h>
#include <WiFi.h>
#include <deque>
#include <mutex>

static constexpr size_t API_MAX_REQUEST = 16384;
static constexpr int SWEEP_MAX_POINTS = 200;

static uint32_t netRestartAt = 0; // Delayed so the reply gets out first

//
// Settings: every entry is readable and writable as {"cmd":"set",name:value}
//
struct Setting
{
  const char *name;
  int minimum, maximum;
  int (*get)();
  void (*set)(int);
};

#define ACCESS(expr) []() -> int { return (expr); }
#define ASSIGN(stmt) [](int v) { stmt; }

static const Setting settingList[] =
{
  { "brightness",   10, 255, ACCESS(currentBrt), ASSIGN(currentBrt = v; doBrt(0)) },
  { "sleepTimer",    0, 255, ACCESS(currentSleep), ASSIGN(currentSleep = v) },
  { "sleepMode",     0,   2, ACCESS(sleepModeIdx), ASSIGN(sleepModeIdx = v) },
  { "offTimer",      0, 240, ACCESS(offTimerMinutes), ASSIGN(offTimerMinutes = v; offTimerRestart()) },
  { "theme",         0,  99, ACCESS(themeIdx), ASSIGN(if(v < getTotalThemes()) themeIdx = v) },
  { "layout",        0,   2, ACCESS(uiLayoutIdx), ASSIGN(uiLayoutIdx = v) },
  { "zoom",          0,   1, ACCESS(zoomMenu), ASSIGN(zoomMenu = v) },
  { "reverseScroll", 0,   1, ACCESS(scrollDirection < 0), ASSIGN(scrollDirection = v ? -1 : 1) },
  { "encoderAccel",  0,   1, ACCESS(encoderAcceleration), ASSIGN(encoderAcceleration = v) },
  { "halfStep",      0,   1, ACCESS(encoderHalfStep), ASSIGN(setEncoderHalfStep(v)) },
  { "dialVolume",    0,   1, ACCESS(dialVolume), ASSIGN(dialVolume = v) },
  { "rds",           0,   8, ACCESS(rdsModeIdx), ASSIGN(doRDSMode(v - rdsModeIdx)) },
  { "fmStereo",      0,   1, ACCESS(fmStereoIdx), ASSIGN(doFmStereo(v - fmStereoIdx)) },
  { "fmRegion",      0,   1, ACCESS(FmRegionIdx), ASSIGN(doFmRegion(v - FmRegionIdx)) },
  { "utcOffset",     0,  99, ACCESS(utcOffsetIdx), ASSIGN(if(v < getTotalUTCOffsets()) utcOffsetIdx = v) },
  { "usbMode",       0,   3, ACCESS(usbModeIdx), ASSIGN(usbModeIdx = v) },
  { "tcpMode",       0,   3, ACCESS(tcpModeIdx), ASSIGN(tcpModeIdx = v) },
  { "bleMode",       0,   4, ACCESS(bleModeIdx), ASSIGN(if(bleModeIdx != v) { bleModeIdx = v; bleInit(v); }) },
  { "wifiPower",     2,  20, ACCESS(wifiPowerDbm.load()),
    ASSIGN(if(wifiPowerValid(v)) { wifiPowerDbm = v; wifiApplyPower(); }) },
  { "blePower",    -24,  21, ACCESS(blePowerDbm),
    ASSIGN(if(blePowerValid(v)) { blePowerDbm = v; bleApplyPower(); }) },
  { "audioClamp",    0,   1, ACCESS(audioClamp),
    ASSIGN(audioClamp = v; if(AUDIO_MUTE >= 0 && muteOn(MUTE_FORCE)) muteOn(MUTE_FORCE, true)) },
  { "autoAntCap",    0,   1, ACCESS(autoAntennaCapacitor),
    ASSIGN(if(autoAntennaCapacitor != (bool)v) { autoAntennaCapacitor = v; if(currentMode != FM) selectBand(bandIdx, false); }) },
  { "autoSquelch",   0,   3, ACCESS(autoSquelch), ASSIGN(autoSquelch = v) },
  { "audioStream",   0,   1, ACCESS(audioStreamEnabled), ASSIGN(audioStreamEnabled = v) },
};

static String ascii(const char *text)
{
  String out;
  for(; text && *text; text++)
    if(*text >= 0x20 && *text < 0x7f) out += *text;
  return out;
}

static int findMode(const char *name)
{
  for(int i = 0; name && i < getTotalModes(); i++)
    if(!strcasecmp(name, bandModeDesc[i])) return i;
  return -1;
}

static int findDesc(const char *(*desc)(int), const char *name)
{
  for(int i = 0; name && desc(i); i++)
    if(!strcasecmp(name, desc(i))) return i;
  return -1;
}

static void addState(JsonObject o)
{
  o["freq"] = currentFrequency;
  o["band"] = getCurrentBand()->bandName;
  o["bandIndex"] = bandIdx;
  o["bandMin"] = getCurrentBand()->minimumFreq;
  o["bandMax"] = getCurrentBand()->maximumFreq;
  o["mode"] = bandModeDesc[currentMode];
  o["step"] = getCurrentStep()->desc;
  o["stepHz"] = getCurrentStep()->step;
  o["bw"] = getCurrentBandwidth()->desc;
  o["agc"] = agcIdx;
  o["agcMax"] = currentMode == FM ? 27 : isSSB() ? 1 : 37;
  o["volume"] = volume;
  o["mute"] = muteOn(MUTE_MAIN);
  o["speaker"] = !speakerIsOff();
  o["squelch"] = currentSquelch[currentMode] & 0x7f;
  o["autoSquelch"] = autoSquelch;
  o["squelched"] = muteOn(MUTE_SQUELCH);
  o["squelchSnr"] = (currentSquelch[currentMode] & 0x80) != 0;
  o["softmute"] = softMuteMaxAttIdx;
  o["avc"] = isSSB() ? SsbAvcIdx : AmAvcIdx;
  o["vfo"] = vfoIdx;
  o["rssi"] = rssi;
  o["snr"] = snr;
  const char *station = getStationName();
  o["station"] = ascii((uint8_t)*station == 0xFF ? station + 1 : station);
  o["text"] = ascii(getRadioText());
  o["battery"] = batteryMonitor();
  o["version"] = getVersion(true);
  o["ip"] = getWiFiIPAddress(); // Empty unless joined to a network
}

static void addOptions(JsonObject o)
{
  JsonArray list = o["bands"].to<JsonArray>();
  for(int i = 0; i < getTotalBands(); i++)
  {
    JsonObject b = list.add<JsonObject>();
    b["name"] = bands[i].bandName;
    b["mode"] = bandModeDesc[bands[i].defaultMode];
    b["min"] = bands[i].minimumFreq;
    b["max"] = bands[i].maximumFreq;
  }
  list = o["modes"].to<JsonArray>();
  for(int i = 0; i < getTotalModes(); i++) list.add(bandModeDesc[i]);
  list = o["steps"].to<JsonArray>();
  for(int i = 0; stepDesc(i); i++) list.add(stepDesc(i));
  list = o["bws"].to<JsonArray>();
  for(int i = 0; bandwidthDesc(i); i++) list.add(bandwidthDesc(i));
  list = o["themes"].to<JsonArray>();
  for(int i = 0; i < getTotalThemes(); i++) list.add(theme[i].name);
  list = o["utcOffsets"].to<JsonArray>();
  for(int i = 0; i < getTotalUTCOffsets(); i++) list.add(utcOffsets[i].desc);
  JsonObject s = o["settings"].to<JsonObject>();
  for(const Setting &setting : settingList) s[setting.name] = setting.get();
  s["wifiMode"] = wifiModeIdx;
  o["name"] = receiverName;
  o["blePin"] = blePin();
}

static const char *applySet(JsonObjectConst in)
{
  if(!in["bandIndex"].isNull()) // Band names repeat (15M), indexes do not
  {
    int i = in["bandIndex"].as<int>();
    if(i < 0 || i >= getTotalBands()) return "unknown band";
    if(i != bandIdx) doBand(i - bandIdx);
  }
  if(in["band"].is<const char *>())
  {
    int i = 0;
    while(i < getTotalBands() && strcasecmp(in["band"], bands[i].bandName)) i++;
    if(i >= getTotalBands()) return "unknown band";
    if(i != bandIdx) doBand(i - bandIdx);
  }
  if(!in["freq"].isNull())
  {
    if(!setVfoFrequency(vfoIdx, in["freq"].as<uint32_t>())) return "frequency not supported";
  }
  if(in["mode"].is<const char *>())
  {
    int mode = findMode(in["mode"]);
    if(mode < 0 || !setMode(mode)) return "mode not available on this band";
    // The old mode may have rounded the frequency: apply it again
    if(!in["freq"].isNull()) setVfoFrequency(vfoIdx, in["freq"].as<uint32_t>());
  }
  if(!in["step"].isNull())
  {
    int i = findDesc(stepDesc, in["step"]);
    if(i < 0) return "unknown step";
    doStep(i - getCurrentBand()->currentStepIdx);
  }
  if(!in["bw"].isNull())
  {
    int i = findDesc(bandwidthDesc, in["bw"]);
    if(i < 0) return "unknown bandwidth";
    doBandwidth(i - getCurrentBand()->bandwidthIdx);
  }
  if(!in["vfo"].isNull() && !selectVfo(in["vfo"].as<int>())) return "invalid vfo";
  if(!in["volume"].isNull()) doVolume(constrain(in["volume"].as<int>(), 0, 63) - volume);
  if(!in["mute"].isNull()) muteOn(MUTE_MAIN, in["mute"].as<bool>());
  if(!in["speaker"].isNull()) speakerSet(in["speaker"].as<bool>());
  if(!in["agc"].isNull())
  {
    int limit = currentMode == FM ? 27 : isSSB() ? 1 : 37;
    doAgc(constrain(in["agc"].as<int>(), 0, limit) - agcIdx);
  }
  if(!in["squelchSnr"].isNull())
    currentSquelch[currentMode] = (currentSquelch[currentMode] & 0x7f) | (in["squelchSnr"].as<bool>() ? 0x80 : 0);
  if(!in["squelch"].isNull())
    doSquelch(constrain(in["squelch"].as<int>(), 0, 127) - (currentSquelch[currentMode] & 0x7f));
  if(!in["softmute"].isNull() && currentMode != FM)
    doSoftMute(constrain(in["softmute"].as<int>(), 0, 32) - softMuteMaxAttIdx);
  if(!in["avc"].isNull() && currentMode != FM)
    doAvc((constrain(in["avc"].as<int>(), 12, 90) - (isSSB() ? SsbAvcIdx : AmAvcIdx)) / 2);

  for(const Setting &setting : settingList)
    if(!in[setting.name].isNull())
      setting.set(constrain(in[setting.name].as<int>(), setting.minimum, setting.maximum));

  if(!in["time"].isNull()) clockSetEpoch(in["time"].as<uint32_t>());
  if(in["name"].is<const char *>())
  {
    String name = in["name"].as<const char *>();
    if(!receiverNameValid(name) || !prefsSaveReceiverName(name)) return "invalid name";
  }
  prefsRequestSave(SAVE_SETTINGS | SAVE_CUR_BAND);
  return nullptr;
}

static void addMemories(JsonArray list)
{
  for(int i = 0; i < getTotalMemories(); i++)
  {
    const Memory mem = getMemory(i);
    if(!mem.freq || mem.band >= getTotalBands() || mem.mode >= getTotalModes()) continue;
    JsonObject o = list.add<JsonObject>();
    char name[sizeof(mem.name) + 1] = {};
    memcpy(name, mem.name, sizeof(mem.name));
    o["slot"] = i + 1;
    o["freq"] = mem.freq;
    o["band"] = bands[mem.band].bandName;
    o["mode"] = bandModeDesc[mem.mode];
    o["name"] = ascii(name);
  }
}

// Slot 1..99; freq 0 clears. Band is optional: the narrowest match is used.
static const char *parseMemory(JsonObjectConst in, Memory &mem, int &slot)
{
  slot = in["slot"].as<int>() - 1;
  if(slot < 0 || slot >= getTotalMemories()) return "invalid slot";
  mem = {};
  mem.freq = in["freq"].as<uint32_t>();
  mem.mode = AM;
  if(!mem.freq) return nullptr;

  const char *bandName = in["band"];
  int mode = findMode(in["mode"]);
  uint32_t best = UINT32_MAX;
  for(int i = 0; i < getTotalBands(); i++)
  {
    if(bandName && strcasecmp(bandName, bands[i].bandName)) continue;
    Memory probe = mem;
    probe.mode = mode < 0 ? bands[i].defaultMode : mode;
    uint32_t width = bands[i].maximumFreq - bands[i].minimumFreq;
    if(width >= best || !isMemoryInBand(&bands[i], &probe)) continue;
    best = width;
    mem.band = i;
    mem.mode = probe.mode;
  }
  if(best == UINT32_MAX) return "frequency or mode does not match a band";
  strlcpy(mem.name, ascii(in["name"] | "").c_str(), sizeof(mem.name));
  return nullptr;
}

struct SweepContext
{
  JsonArray rssi, snr;
};

static bool sweepSample(uint32_t, uint8_t r, uint8_t s, void *context)
{
  SweepContext *out = static_cast<SweepContext *>(context);
  out->rssi.add(r);
  out->snr.add(s);
  return true;
}

// Sweep within the current band. Audio is muted meanwhile.
static const char *sweep(JsonObjectConst in, JsonObject o)
{
  const Band *band = getCurrentBand();
  const uint32_t unit = currentMode == FM ? 10000 : 1000;
  int points = constrain(in["points"] | 100, 10, SWEEP_MAX_POINTS);
  uint32_t step = in["step"] | (currentMode == FM ? 100000 : 5000);
  step = max(unit, step / unit * unit);

  int64_t span = (int64_t)step * (points - 1);
  int64_t from = in["from"].is<uint32_t>() ? (int64_t)in["from"].as<uint32_t>() : (int64_t)currentFrequency - span / 2;
  if(from + span > band->maximumFreq) from = (int64_t)band->maximumFreq - span;
  if(from < band->minimumFreq) from = band->minimumFreq;
  from = (from + unit - 1) / unit * unit;
  uint32_t to = min<int64_t>(from + span, band->maximumFreq);

  SweepContext context = { o["rssi"].to<JsonArray>(), o["snr"].to<JsonArray>() };
  o["from"] = (uint32_t)from;
  o["step"] = step;

  const uint32_t saved = currentFrequency;
  muteOn(MUTE_TEMP, true);
  seekStop = false;
  if(isSSB()) rx.setSSBBfo(0);
  bool complete = scanSweep(from, to, step, sweepSample, &context);
  if(isSSB()) rx.setFrequencyConfirmed(getReceiverFrequency(saved));
  updateFrequency(saved, false);
  muteOn(MUTE_TEMP, false);
  return complete ? nullptr : "sweep aborted";
}

static const char *setWiFi(JsonObjectConst in)
{
  prefs.begin("network", false, STORAGE_PARTITION);
  JsonArrayConst networks = in["networks"];
  for(size_t i = 0; i < 3 && i < networks.size(); i++)
  {
    char key[16];
    snprintf(key, sizeof(key), "wifissid%d", (int)i + 1);
    prefs.putString(key, networks[i]["ssid"] | "");
    snprintf(key, sizeof(key), "wifipass%d", (int)i + 1);
    prefs.putString(key, networks[i]["pass"] | "");
  }
  if(in["user"].is<const char *>()) prefs.putString("loginusername", in["user"].as<const char *>());
  if(in["password"].is<const char *>()) prefs.putString("loginpassword", in["password"].as<const char *>());
  prefs.end();

  if(!in["mode"].isNull())
  {
    int mode = in["mode"].as<int>();
    if(mode < 0 || mode >= getTotalWiFiModes()) return "invalid Wi-Fi mode";
    wifiModeIdx = mode;
    prefsRequestSave(SAVE_SETTINGS, true);
  }
  netRestartAt = millis() + 1000;
  return nullptr;
}

String apiHandle(const char *json)
{
  JsonDocument in, out;
  const char *error = nullptr;
  if(deserializeJson(in, json) || !in.is<JsonObject>()) return "{\"ok\":false,\"error\":\"invalid JSON\"}";

  JsonObjectConst request = in.as<JsonObjectConst>();
  const String cmd = request["cmd"] | "get";
  JsonObject reply = out.to<JsonObject>();
  reply["cmd"] = cmd;
  if(!request["id"].isNull()) reply["id"] = request["id"];

  if(cmd == "get") addState(reply["state"].to<JsonObject>());
  else if(cmd == "options") addOptions(reply);
  else if(cmd == "set")
  {
    error = applySet(request);
    addState(reply["state"].to<JsonObject>());
  }
  else if(cmd == "seek")
  {
    if(!seekStation((request["dir"] | 1) > 0)) error = "seek needs FM or AM";
    addState(reply["state"].to<JsonObject>());
  }
  else if(cmd == "key")
  {
    const String key = request["key"] | "";
    if(key == "click") handleClick(false);
    else if(key == "press") handleClick(true);
    else if(key == "left") handleRotation(-1, -1);
    else if(key == "right") handleRotation(1, 1);
    else error = "unknown key";
    addState(reply["state"].to<JsonObject>());
  }
  else if(cmd == "memories") addMemories(reply["list"].to<JsonArray>());
  else if(cmd == "setMemory" || cmd == "save")
  {
    Memory mem;
    int slot;
    JsonDocument current;
    JsonObjectConst source = request;
    if(cmd == "save") // Store the current station
    {
      current["slot"] = request["slot"];
      current["freq"] = currentFrequency;
      current["band"] = getCurrentBand()->bandName;
      current["mode"] = bandModeDesc[currentMode];
      current["name"] = request["name"] | "";
      source = current.as<JsonObjectConst>();
    }
    error = parseMemory(source, mem, slot);
    if(!error)
    {
      setMemory(slot, mem);
      prefsRequestSave(SAVE_MEMORIES);
    }
  }
  else if(cmd == "setMemories")
  {
    // Validate everything before touching live slots
    Memory *pending = static_cast<Memory *>(ps_calloc(getTotalMemories(), sizeof(Memory)));
    if(!pending) error = "out of memory";
    else
    {
      if(!(request["replace"] | false))
        for(int i = 0; i < getTotalMemories(); i++) pending[i] = getMemory(i);
      for(JsonObjectConst item : request["list"].as<JsonArrayConst>())
      {
        Memory mem;
        int slot;
        if((error = parseMemory(item, mem, slot))) break;
        pending[slot] = mem;
      }
      if(!error)
      {
        setMemories(pending);
        prefsRequestSave(SAVE_MEMORIES);
      }
      free(pending);
    }
  }
  else if(cmd == "recall")
  {
    int slot = (request["slot"] | 0) - 1;
    Memory mem = slot >= 0 && slot < getTotalMemories() ? getMemory(slot) : Memory{};
    if(!tuneToMemory(&mem)) error = "empty or invalid slot";
    else memoryIdx = slot;
    addState(reply["state"].to<JsonObject>());
  }
  else if(cmd == "sweep") error = sweep(request, reply);
  else if(cmd == "wifi") error = setWiFi(request);
  else error = "unknown cmd";

  reply["ok"] = !error;
  if(error) reply["error"] = error;
  String result;
  serializeJson(out, result);
  return result;
}

//
// Network transports queue requests for the main task
//
struct Pending
{
  String body;
  uint32_t client = 0; // WebSocket client, or 0 for HTTP
  AsyncWebServerRequestPtr http;
};

static std::mutex queueMutex;
static std::deque<Pending> queue;
static AsyncWebSocket apiWs("/ws");
static bool (*webAuth)(AsyncWebServerRequest *) = nullptr;

static bool enqueue(Pending &&item)
{
  std::lock_guard<std::mutex> lock(queueMutex);
  if(queue.size() >= 8) return false;
  queue.push_back(std::move(item));
  return true;
}

static void wsEvent(AsyncWebSocket *, AsyncWebSocketClient *client, AwsEventType type,
                    void *arg, uint8_t *data, size_t len)
{
  if(type != WS_EVT_DATA) return;
  AwsFrameInfo *info = static_cast<AwsFrameInfo *>(arg);
  if(info->len > API_MAX_REQUEST || info->opcode == WS_BINARY) return;
  if(!info->final || info->index || info->len != len)
  {
    // Reassemble a single fragmented message at a time
    static String partial;
    static uint32_t owner = 0;
    if(!info->index && !info->num) { partial = ""; owner = client->id(); }
    if(owner != client->id() || partial.length() + len > API_MAX_REQUEST) return;
    partial.concat((const char *)data, len);
    if(info->final && info->index + len == info->len)
    {
      enqueue({partial, client->id(), {}});
      partial = "";
    }
    return;
  }
  String body;
  body.concat((const char *)data, len);
  enqueue({body, client->id(), {}});
}

void apiRegister(AsyncWebServer &server, bool (*auth)(AsyncWebServerRequest *))
{
  webAuth = auth;
  apiWs.onEvent(wsEvent);
  // Reject cross-site browser connections; non-browser clients send no Origin
  auto handshake = [](AsyncWebServerRequest *request) {
    if(!webAuth(request)) return false;
    if(!request->hasHeader("Origin")) return true;
    return request->header("Origin").endsWith("//" + request->host());
  };
  apiWs.handleHandshake(handshake);
  server.addHandler(&apiWs);
  audioRegister(server, handshake);

  server.on("/api", HTTP_POST,
    [](AsyncWebServerRequest *request) {
      if(!webAuth(request)) return request->requestAuthentication();
      // Requiring this type blocks cross-site form posts
      if(!request->contentType().startsWith("application/json"))
        return request->send(415, "text/plain", "Use Content-Type: application/json");
      if(!request->_tempObject) return request->send(400, "text/plain", "Missing or oversized body");
      Pending item;
      item.body = (const char *)request->_tempObject;
      item.http = request->pause();
      if(!enqueue(std::move(item))) request->send(503, "text/plain", "Busy");
    },
    nullptr,
    [](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
      if(total > API_MAX_REQUEST) return;
      if(!index) request->_tempObject = calloc(1, total + 1); // Freed by the server
      if(request->_tempObject) memcpy((char *)request->_tempObject + index, data, len);
    });
}

bool apiTick()
{
  audioTick();
  if(netRestartAt && (int32_t)(millis() - netRestartAt) >= 0)
  {
    netRestartAt = 0;
    netInit(wifiModeIdx);
    return true;
  }

  Pending item;
  {
    std::lock_guard<std::mutex> lock(queueMutex);
    if(queue.empty()) return false;
    item = std::move(queue.front());
    queue.pop_front();
  }
  String result = apiHandle(item.body.c_str());
  if(item.client) apiWs.text(item.client, result);
  else if(auto request = item.http.lock()) request->send(200, "application/json", result);
  apiWs.cleanupClients();
  // Polling must not force a redraw
  return item.body.indexOf("\"get\"") < 0 && item.body.indexOf("\"options\"") < 0;
}

// USB CDC accepts only part of a long reply per call; keep writing until the
// host stops reading for a second.
static void serialSend(const String &text)
{
  size_t sent = 0;
  uint32_t progressed = millis();
  while(sent < text.length() && millis() - progressed < 1000)
  {
    // Never hand over more than fits: a full buffer drops bytes
    size_t room = min<size_t>(max(Serial.availableForWrite(), 0), text.length() - sent);
    size_t n = room ? Serial.write((const uint8_t *)text.c_str() + sent, room) : 0;
    if(n) { sent += n; progressed = millis(); }
    else delay(1);
  }
  Serial.println();
}

struct LineReader
{
  String line;
  bool collecting = false;
  uint32_t lastByte = 0;
};

// Collect '{...}\n' lines from a byte stream and write the replies back.
static bool apiStreamLoop(Stream &stream, LineReader &reader, bool discardOther, bool &redraw, void (*send)(const String &))
{
  String &line = reader.line;
  bool &collecting = reader.collecting;
  uint32_t &lastByte = reader.lastByte;
  if(collecting && millis() - lastByte > 5000) collecting = false;

  if(!collecting)
  {
    while(stream.available() && discardOther && stream.peek() != '{') stream.read();
    if(!stream.available() || stream.peek() != '{') return false;
    collecting = true;
    line = "";
  }
  while(stream.available())
  {
    char c = stream.read();
    lastByte = millis();
    if(c == '\n' || c == '\r')
    {
      send(apiHandle(line.c_str()));
      redraw = line.indexOf("\"get\"") < 0;
      collecting = false;
      line = "";
      break;
    }
    if(line.length() >= API_MAX_REQUEST) { collecting = false; break; }
    line += c;
  }
  return true;
}

bool apiSerialLoop(bool discardOther, bool &redraw)
{
  static LineReader reader;
  return apiStreamLoop(Serial, reader, discardOther, redraw, serialSend);
}

bool apiBleLoop(Stream &stream, void (*send)(const String &), bool &redraw)
{
  static LineReader reader;
  return apiStreamLoop(stream, reader, false, redraw, send);
}

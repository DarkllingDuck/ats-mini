#ifndef API_H
#define API_H

#include <Arduino.h>

class AsyncWebServer;
class AsyncWebServerRequest;

// JSON control API shared by HTTP (/api), WebSocket (/ws) and USB serial.
// All commands execute on the main task: the radio and I2C are not thread safe.
String apiHandle(const char *json);

// Register /api, /ws and /audio. auth() checks the web login.
void apiRegister(AsyncWebServer &server, bool (*auth)(AsyncWebServerRequest *));

// Main task: run queued network requests; returns redraw status.
bool apiTick();

// USB serial lines starting with '{'. Returns true if input was consumed.
bool apiSerialLoop(bool discardOther, bool &redraw);

// Same for the Bluetooth serial service.
bool apiBleLoop(Stream &stream, void (*send)(const String &), bool &redraw);

#endif // API_H

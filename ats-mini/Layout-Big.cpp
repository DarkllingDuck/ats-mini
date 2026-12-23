#include "Common.h"
#include "Themes.h"
#include "Utils.h"
#include "Menu.h"
#include "Draw.h"
#include <WiFi.h>

// Large-text main screen. Menus use the default layout with its sidebar.
void drawLayoutBig()
{
  if(currentCmd != CMD_NONE && currentCmd != CMD_TUNE && currentCmd != CMD_SEEK)
  {
    drawLayoutDefault();
    return;
  }

  char text[64];

  // Top row: band, mode, indicators
  snprintf(text, sizeof(text), "%s %s %s", getCurrentBand()->bandName, bandModeDesc[currentMode], vfoIdx ? "B" : "A");
  spr.setTextDatum(TL_DATUM);
  spr.setTextColor(TH.band_text);
  spr.drawString(text, 2, 2, FONT_LARGE);
  drawSaveIndicator(200, SAVE_OFFSET_Y);
  drawBleIndicator(214, BLE_OFFSET_Y);
  bool hasVoltage = drawBattery(BATT_OFFSET_X, BATT_OFFSET_Y);
  drawWiFiIndicator(hasVoltage ? WIFI_OFFSET_X : BATT_OFFSET_X - 13, WIFI_OFFSET_Y);

  // Frequency, scaled 7-segment digits
  if(currentMode == FM) snprintf(text, sizeof(text), "%.2f", currentFrequency / 1000000.0);
  else if(isSSB()) snprintf(text, sizeof(text), "%lu.%03lu", (unsigned long)currentFrequency / 1000, (unsigned long)currentFrequency % 1000);
  else snprintf(text, sizeof(text), "%lu", (unsigned long)currentFrequency / 1000);
  spr.setTextDatum(TC_DATUM);
  spr.setTextColor(TH.freq_text);
  spr.setTextSize(1.35f);
  spr.drawString(text, 138, 30, FONT_DIGITS);
  spr.setTextSize(1);
  spr.setTextDatum(TL_DATUM);
  spr.setTextColor(TH.funit_text);
  spr.drawString(currentMode == FM ? "MHz" : "kHz", 268, 68, FONT_LARGE);

  // Status, station name, or the web address
  spr.setTextDatum(TC_DATUM);
  spr.setTextColor(TH.rds_text);
  const char *station = getStationName();
  if((uint8_t)*station == 0xFF) station++;
  if(statusLines[0][0])
  {
    spr.drawString(statusLines[0], 160, 98, FONT_SMALL);
    spr.drawString(statusLines[1], 160, 114, FONT_SMALL);
  }
  else
  {
    if(*station) strlcpy(text, station, sizeof(text));
    else if(WiFi.status() == WL_CONNECTED) strlcpy(text, WiFi.localIP().toString().c_str(), sizeof(text));
    else if(WiFi.getMode() != WIFI_MODE_NULL) strlcpy(text, WiFi.softAPIP().toString().c_str(), sizeof(text));
    else text[0] = '\0';
    spr.drawString(text, 160, 102, FONT_LARGE);
  }

  // Signal bar
  int strength = getStrength(rssi);
  for(int i = 0; i < 17; i++)
    spr.fillRect(4 + i * 12, 131, 9, 10, i >= strength ? TH.smeter_bar_empty : i < 10 ? TH.smeter_bar : TH.smeter_bar_plus);
  snprintf(text, sizeof(text), "%udB", snr);
  spr.setTextDatum(TR_DATUM);
  spr.setTextColor(TH.scale_text);
  spr.drawString(text, 318, 128, FONT_SMALL);

  // Bottom row
  spr.setTextColor(TH.menu_item);
  spr.setTextDatum(TL_DATUM);
  if(muteOn(MUTE_MAIN)) strlcpy(text, "MUTE", sizeof(text));
  else snprintf(text, sizeof(text), "%s %u", speakerIsOff() ? "SPK OFF" : "VOL", volume);
  spr.drawString(text, 2, 146, FONT_LARGE);
  spr.setTextDatum(TR_DATUM);
  snprintf(text, sizeof(text), "%s  BW %s", getCurrentStep()->desc, getCurrentBandwidth()->desc);
  spr.drawString(text, 318, 146, FONT_LARGE);
}

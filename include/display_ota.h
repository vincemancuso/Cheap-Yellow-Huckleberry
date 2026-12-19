#pragma once
#include <ArduinoOTA.h>
#include <esp_ota_ops.h>
#include <esp_timer.h>
#include "ota_secret.h"

// Keep the previous slot bootable until the new app has actually started.
extern "C" bool verifyRollbackLater() { return true; }

namespace DisplayOTA {
static bool checking;
static uint32_t started;
static const char* version;

static esp_timer_handle_t deadline;

void guardBoot() {
  esp_ota_img_states_t state;
  const auto *running = esp_ota_get_running_partition();
  checking = esp_ota_get_state_partition(running,&state)==ESP_OK &&
             state==ESP_OTA_IMG_PENDING_VERIFY;
  if (!checking) return;
  esp_timer_create_args_t args{};
  // Reset before validation lets the bootloader select the previous slot.
  args.callback = [](void*) { ESP.restart(); };
  args.name = "boot_guard";
  if (esp_timer_create(&args,&deadline)!=ESP_OK ||
      esp_timer_start_once(deadline,90000000ULL)!=ESP_OK) ESP.restart();
}

void begin(TFT_eSPI &panel, const char *build, const char *hostname) {
  version = build;
  const auto *running = esp_ota_get_running_partition();
  Serial.printf("Baby Care %s slot=%s pending=%d\n",build,running->label,checking);
  ArduinoOTA.setHostname(hostname);
  ArduinoOTA.setPasswordHash(otaDigest);
  ArduinoOTA.onStart([&panel] {
    panel.fillScreen(TFT_BLACK);
    panel.setTextDatum(MC_DATUM);
    panel.setTextColor(TFT_WHITE,TFT_BLACK);
    panel.drawString("Updating...",160,200,4);
  });
  ArduinoOTA.onProgress([&panel](unsigned done,unsigned total) {
    panel.fillRect(30,245,260UL*done/total,8,TFT_SKYBLUE);
  });
  ArduinoOTA.onError([](ota_error_t err) {
    Serial.printf("OTA failed %d\n",err);
    if(err!=OTA_AUTH_ERROR) ESP.restart();
  });
  if (!checking) ArduinoOTA.begin();
  started = millis();
}

void startListener() { ArduinoOTA.begin(); }

void service() {
  if (!checking) {
    if (WiFi.isConnected()) ArduinoOTA.handle();
    return;
  }
  if (millis()-started < 12000) return;
  if (esp_ota_mark_app_valid_cancel_rollback()!=ESP_OK) {
    ESP.restart();
    return;
  }
  checking=false;
  esp_timer_stop(deadline);
  esp_timer_delete(deadline);
  Serial.printf("OTA verified %s\n",version);
}
}

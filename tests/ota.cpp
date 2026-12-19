#include <cassert>
#include <cstdint>
constexpr int ESP_OK=0, ESP_OTA_IMG_PENDING_VERIFY=1, OTA_AUTH_ERROR=2;
constexpr int TFT_BLACK=0,TFT_WHITE=1,TFT_SKYBLUE=2,MC_DATUM=0;
constexpr auto otaDigest="test";
using ota_error_t=int;
using esp_ota_img_states_t=int;
using esp_timer_handle_t=void(*)(void*);
struct esp_timer_create_args_t {esp_timer_handle_t callback; const char *name;};
struct {const char *label="test";} slot;
auto esp_ota_get_running_partition(){return &slot;}
int state=0, result=0, validations=0;
uint32_t ticks=0;
uint32_t millis(){return ticks;}
int esp_ota_get_state_partition(const decltype(slot)*,int *out){*out=state;return ESP_OK;}
int esp_ota_mark_app_valid_cancel_rollback(){++validations;return result;}
esp_timer_handle_t armed;
int esp_timer_create(esp_timer_create_args_t *args,esp_timer_handle_t *out){
  *out=args->callback;return ESP_OK;
}
int esp_timer_start_once(esp_timer_handle_t timer,uint64_t us){
  assert(us==90000000);armed=timer;return ESP_OK;
}
void esp_timer_stop(esp_timer_handle_t timer){assert(timer==armed);armed=nullptr;}
void esp_timer_delete(esp_timer_handle_t){assert(!armed);}
struct Restart {};
struct {void restart(){throw Restart{};}} ESP;
struct {bool isConnected(){return false;}} WiFi;
struct {void printf(const char*,...){} } Serial;
struct TFT_eSPI {
  void fillScreen(int){} void setTextDatum(int){} void setTextColor(int,int){}
  void drawString(const char*,int,int,int){} void fillRect(int,int,int,int,int){}
};
struct {
  template<class F> void onStart(F){}
  template<class F> void onProgress(F){}
  template<class F> void onError(F){}
  void setHostname(const char*){} void setPasswordHash(const char*){}
  void begin(){} void handle(){}
} ArduinoOTA;
#include "real_ota.h"

int main(){
  TFT_eSPI panel;
  DisplayOTA::guardBoot();
  assert(!armed && !DisplayOTA::checking);
  state=ESP_OTA_IMG_PENDING_VERIFY;
  DisplayOTA::guardBoot();
  assert(armed && DisplayOTA::checking);
  try {armed(nullptr);assert(false);} catch(Restart&) {}
  assert(!validations);
  DisplayOTA::guardBoot();
  DisplayOTA::begin(panel,"test","baby-care-test");
  ticks=11999;DisplayOTA::service();
  assert(armed && !validations);
  ticks++;DisplayOTA::service();
  assert(!armed && validations==1 && !DisplayOTA::checking);
  DisplayOTA::guardBoot();
  DisplayOTA::begin(panel,"test","baby-care-test");
  result=-1;ticks+=12000;
  try {DisplayOTA::service();assert(false);} catch(Restart&) {}
  assert(DisplayOTA::checking && validations==2);
}

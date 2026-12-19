// Offline peripherals for compiling the actual sketch on a desktop.
#pragma once
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>
using std::min;
using std::max;
using byte = uint8_t;
#define PROGMEM
struct String : std::string {
  using std::string::string;
  String(const std::string &s): std::string(s) {}
  template<class T, std::enable_if_t<std::is_integral_v<T>,int> = 0>
  String(T n): std::string(std::to_string(n)) {}
  String(float v,int precision) {
    char s[40]; snprintf(s,sizeof s,"%.*f",precision,v); assign(s);
  }
  bool isEmpty() const { return empty(); }
  void toLowerCase() { for(auto &c:*this)c=std::tolower(c); }
  void concat(const char *p,size_t n){ append(p,n); }
  void remove(size_t i){ erase(i); }
  void replace(const char*,const char*) {}
  bool endsWith(const char*) const { return false; }
  size_t write(byte c){ push_back(c);return 1; }
  size_t write(const byte *p,size_t n){ append((const char*)p,n);return n; }
};
constexpr int TFT_BLACK=0, MC_DATUM=0, INPUT_PULLUP=0, OUTPUT=0, HIGH=1, WIFI_STA=1, WL_CONNECTED=1;
uint32_t ticks=10000;
uint32_t millis(){return ticks;}
void delay(unsigned ms){ticks+=ms;}
uint32_t esp_random(){return ticks;}
void pinMode(int,int){}
void digitalWrite(int,int){}
void ledcSetup(int,int,int){}
void ledcAttachPin(int,int){}
void ledcWrite(int,int){}
int map(int x,int,int,int,int){return x;}
int constrain(int x,int a,int b){return std::clamp(x,a,b);}
void configTzTime(const char*,const char*,const char*){}
struct { void begin(int){} void println(const char*){} void printf(const char*,...){} } Serial;
struct {uint64_t getEfuseMac(){return 1;} void restart(){assert(false);}} ESP;
struct TFT_eSPI {
  uint16_t x=0,y=0,frame[320*480]={};
  bool pressed=false;
  int font=1, frames=0;
  size_t bytes=0;
  bool getTouch(uint16_t *a,uint16_t *b,int){*a=x;*b=y;return pressed;}
  void pushImage(int left,int top,int w,int h,uint16_t *data){
    assert(!left && w==320 && top>=0 && h>0 && top+h<=480);
    bytes+=w*h*2;
    if(top==0)++frames;
    std::copy_n(data,w*h,frame+top*w);
  }
  void init(){} void writecommand(byte){} void writedata(byte){}
  void setRotation(int){} void setTextColor(int,int){} void setTextFont(int n){font=n;}
  void setTextDatum(int){} void drawString(String,int,int){assert(font==2 || font==4);}
  void fillScreen(int){} void setSwapBytes(bool){} void setTouch(uint16_t*){}
  void calibrateTouch(uint16_t*,int,int,int){}
  void fillRoundRect(int,int,int,int,int,int){} void drawRoundRect(int,int,int,int,int,int){}
};
struct Preferences {
  int amount=0,writes=0;
  bool first=false;
  bool putBool(const char*,bool v){ first=v;return true; }
  void putInt(const char*,int v){amount=v;++writes;}
  bool getBool(const char*,bool){return first;}
  int getInt(const char*,int fallback){return amount?amount:fallback;}
  void begin(const char*,bool){}
  int getBytesLength(const char*){return 0;}
  void getBytes(const char*,void*,size_t){}
  void putBytes(const char*,void*,size_t){}
};
struct IPAddress { operator uint32_t() const{return 1;} String toString(){return "";} };
struct {bool up=true;int retries=0;
  void setAutoReconnect(bool){} void reconnect(){++retries;}
  bool isConnected(){return up;} void begin(){} void setHostname(const char*){} int status(){return up?WL_CONNECTED:0;} void mode(int){} String SSID(){return "";}
  String macAddress(){return "";} IPAddress localIP(){return {};}
  bool hostByName(const char*,IPAddress&){return true;}
} WiFi;
struct {IPAddress queryHost(String,int){return {};}} MDNS;
struct WiFiManager {
  void setConfigPortalTimeout(int){} void setHostname(const char*){} void setConnectTimeout(int){}
  template<class F> void setAPCallback(F){}
  bool autoConnect(const char*,const char*){return true;}
};
struct WiFiClient { void stop(){} };
struct PubSubClient {
  PubSubClient(WiFiClient&){}
  bool online=true,subscribed=true;
  std::vector<std::pair<String,String>> sent;
  bool publish(String topic,String data,bool){sent.emplace_back(topic,data);return online;}
  bool connected(){return online;}
  template<class... Args> bool connect(Args...){return online;}
  bool subscribe(const char*,int=0){return subscribed;} void setServer(IPAddress,int){}
  template<class F> void setCallback(F){}
  bool setBufferSize(int){return true;} void setKeepAlive(int){}
  int state(){return 0;} void setSocketTimeout(int){} bool loop(){return online;}
};
namespace DisplayOTA {
  const char *version="test";
  bool checking=false;
  void begin(TFT_eSPI&,const char *v,const char*){version=v;}
  void guardBoot(){} void startListener(){} void service(){}
}

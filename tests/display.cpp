#include "device_stubs.h"
#include <ArduinoJson.h>
time_t nowForTest = 1799982000;
time_t fixedClock(time_t*) { return nowForTest; }
#define time fixedClock
#include "../src/main.cpp"

// Send a real press/release pair through the firmware's debounce and touch logic.
void tap(int x,int y){
  ticks+=250;
  tft.x=x;tft.y=y;tft.pressed=true;handleTouch();
  tft.pressed=false;handleTouch();
}
void receive(String topic,String data){
  mqttCallback(topic.data(),reinterpret_cast<byte*>(data.data()),data.size());
}
void checkCommand(String expected,String field="",String value=""){
  assert(mqtt.sent.size()==1 && mqtt.sent.back().first==kCareCommand);
  JsonDocument d;
  assert(!deserializeJson(d,mqtt.sent.back().second));
  assert(d["cmd"]==expected.c_str() && d["id"]==request && request);
  if(!field.empty())assert(d[field.c_str()]==value.c_str());
  receive(kCareAck,"0");assert(request);
  receive(kCareAck,String(request));assert(!request);
  mqtt.sent.clear();
}
void frame(){
  transientUntil=0;
  drawStatus();
  assert(fwrite(tft.frame,sizeof tft.frame,1,stdout)==1);
}
// The previous display contents survive partial transfers. Check that they
// match a clean full redraw after each change, including cleared overlays.
void checkUpdate(const char *name, size_t expected) {
  tft.bytes = 0;
  drawStatus();
  fprintf(stderr, "%s: %zu bytes\n", name, tft.bytes);
  assert(tft.bytes == expected);
  std::vector<uint16_t> partial(tft.frame, tft.frame + 320*480);
  forcePaint = true;
  drawStatus();
  assert(std::equal(partial.begin(),partial.end(),tft.frame));
}

void checkTransfers() {
  constexpr size_t strip = 320 * 8 * 2;
  mqttOnline = mqtt.online = true;
  tab = 0;
  panel = Main;
  transientUntil = 0;
  lastChangeEpoch = 0;
  diaperReceived=millis();seenSummary=liveSummary=true;
  forcePaint = true;
  checkUpdate("full", 60*strip);
  checkUpdate("unchanged", 0);
  nowForTest += 60;
  checkUpdate("clock", 4*strip);
  mqttOnline = false;
  checkUpdate("offline indicator and warning", 6*strip);
  mqttOnline = true;
  tab = 1;
  care.ts = nowForTest;
  care.nurse = "none";
  feeding.home();
  checkUpdate("switch tab", 60*strip);
  tap(260,230);
  checkUpdate("bottle amount", 5*strip);
  care.feeds++;
  checkUpdate("totals", 4*strip);
  showTransient("Testing",kWarning);
  checkUpdate("banner",5*strip);
  transientUntil=0;
  checkUpdate("clear banner",5*strip);
  care.last=nowForTest-120;
  drawStatus();
  care.last-=60;
  checkUpdate("elapsed and detail",9*strip);
  sleepDisplay();
  tft.bytes=0;
  drawStatus();
  assert(!tft.bytes);
  wakeDisplay();
  assert(tft.bytes==60*strip);
}

int main(){
  setenv("TZ","UTC0",1);tzset();
  identify(0x123456789abc);
  const auto other=nextRequest();
  const String otherTopic=deviceTopic;
  identify(0x123456789abd);
  assert(String(hostname)=="baby-care-123456789abd" && otherTopic!=deviceTopic);
  assert(other!=nextRequest());
  connectMqtt();
  assert(mqtt.sent[3].first==deviceTopic+"/availability");
  assert(mqtt.sent[0].first=="huckleberry/diaper/command");
  assert(mqtt.sent[1].first=="huckleberry/care/command");
  assert(mqtt.sent[2].first==deviceTopic+"/build");
  mqtt.sent.clear();
  showSetupScreen();
  loadOrCalibrateTouch();
  mqttOnline=true;
  receive(kStatusTopic,R"({"count_today":6})");
  assert(!currentPageFresh());
  receive(kStatusTopic,R"({"count_today":7,"wet_count_today":5,"dirty_count_today":3,"both_count_today":1,"last_type":"pee"})");
  assert(diaperCount==7 && wetCount==5 && dirtyCount==3 && bothCount==1);
  frame();rashActive=true;frame();rashActive=false;
  tap(290,22);assert(screenSleeping);
  tap(55,220);assert(!screenSleeping && mqtt.sent.empty());
  tap(158,235);assert(mqtt.sent.empty());
  for(int i=0;i<4;i++){
    tap(i%2?230:75,i<2?235:310);
    assert(mqtt.sent.size()==1 && mqtt.sent[0].first==kCommandTopic);
    const char *expected[]={"poop","pee","both","dry"};

    tap(235,230);assert(mqtt.sent.size()==1);
    receive(kStatusTopic,String("{\"source\":\"")+expected[i]+"\"}");
    assert(request && mqtt.sent[0].second==expected[i]);
    receive(kStatusTopic,R"({"source":"poll","count_today":7})");
    assert(request);
    receive(kStatusTopic,String("{\"count_today\":7,\"source\":\"")+expected[i]+"\"}");
    assert(!request);mqtt.sent.clear();
    tap(i%2?230:75,i<2?235:310);assert(!request && mqtt.sent.empty());
  }
  tap(140,380);assert(rashMenuOpen);
  tap(160,365);assert(!rashMenuOpen && mqtt.sent.empty());
  // The older bridge used care_alert without an explicit rash_active flag.
  receive(kStatusTopic,R"({"ts":1799982000,"care_alert":"Use cream","count_24h":2})");
  assert(rashActive && diaperCount==2);
  receive(kStatusTopic,R"({"ts":1799982000,"count_today":2,"care_alert":"Use cream","rash_active":false})");
  assert(!rashActive);
  tap(140,380);
  const int before=tft.frames;
  tap(220,290);loop();assert(tft.frames==before+1);
  assert(!rashMenuOpen && request && mqtt.sent.size()==1);
  assert(mqtt.sent[0].second=="rash_on");
  receive(kStatusTopic,R"({"ts":1799982000,"source":"rash_on","count_today":2,"rash_active":true})");
  assert(!request && rashActive);
  mqtt.sent.clear();
  tap(140,380);mqtt.online=false;tap(80,290);
  assert(!rashMenuOpen && !request && mqtt.sent.empty());
  assert(transientMessage=="OFFLINE - NOT CHANGED");
  mqtt.online=true;
  tap(155,440);assert(tab==1);
  String ts=String((long)time(nullptr));
  receive(kCareStatus,String("{\"ts\":")+ts+",\"history\":[],\"feeds\":6,\"oz\":24,\"avg\":4,\"nurse\":\"none\"}");
  assert(care.feeds==6 && care.oz==24 && fresh(care.ts));
  frame();
  tap(100,380);assert(feeding.secondary && feeding.nursing());frame();
  tap(120,160);assert(preferences.first && !feeding.secondary);frame();
  tap(110,380);assert(!feeding.nursing());frame();
  tap(120,160);assert(!preferences.first && mqtt.sent.empty());
  for(int i=0;i<35;++i)tap(260,230);
  assert(halfOz==32);
  for(int i=0;i<35;++i)tap(45,230);
  assert(halfOz==1);
  tap(260,230);tap(115,310);assert(panel==Milk);
  tap(90,145);assert(mqtt.sent[0].second.find("\"half\":2")!=String::npos);
  checkCommand("log_bottle","milk","breast_milk");assert(preferences.amount==2);
  tap(100,380);tap(80,220);checkCommand("start_nursing","side","left");
  care.nurse="active";frame();
  tap(220,220);checkCommand("switch_nursing_side");
  tap(60,220);checkCommand("pause_nursing");
  care.nurse="paused";frame();tap(60,220);checkCommand("resume_nursing");
  tap(140,310);checkCommand("complete_nursing");
  tap(265,445);assert(tab==2);
  care.sleep="none";frame();tap(120,235);checkCommand("start_sleep");
  care.sleep="active";care.start=time(nullptr)-1920;frame();tap(120,310);checkCommand("pause_sleep");
  care.sleep="paused";care.end=time(nullptr)-120;frame();tap(120,310);checkCommand("resume_sleep");
  tap(120,235);checkCommand("complete_sleep");
  // Open a four-row menu before history to catch old labels bleeding through.
  tap(155,440);tap(90,310);assert(panel==Milk);frame();
  tap(265,445);tap(100,380);assert(panel==History);frame();
  assert(shown.menu[0]=="No recent sleep" && shown.menu[1].empty() && shown.menu[3].empty());
  care.history[0][0]=time(nullptr)-5400;
  care.history[0][1]=time(nullptr)-1800;
  frame();assert(shown.menu[0].find("1h 0m")!=String::npos && shown.menu[1].empty());
  tap(90,380);assert(panel==Main);
  care.ts=time(nullptr)-181;tap(120,235);assert(!request && mqtt.sent.empty());
  tap(45,445);mqtt.online=false;tap(75,235);assert(!request && mqtt.sent.empty());
  mqtt.online=true;
  receive(kStatusTopic,R"({"ts":1799981000,"source":"poll"})");
  assert(diaperCount==2);
  nowForTest+=180;ticks+=180000;
  tap(75,235);assert(!request && mqtt.sent.empty());
  receive(kStatusTopic,R"({"ts":1799982180,"count_today":3})");
  tft.x=75;tft.y=235;tft.pressed=true;handleTouch();
  tft.x=155;handleTouch();tft.pressed=false;handleTouch();
  assert(!request && mqtt.sent.empty());
  tap(260,440);assert(tab==2);
  tft.x=150;tft.y=230;tft.pressed=true;handleTouch();
  receive(kCareStatus,R"({"ts":1799982180,"history":[],"sleep":"active"})");
  tft.pressed=false;handleTouch();assert(!request && mqtt.sent.empty());
  tap(150,230);assert(request);
  receive(kCareAck,String(other));assert(request);
  ticks+=16000;loop();assert(!request && mqtt.sent.size()==1);
  mqtt.sent.clear();
  checkTransfers();
  // Router outage and retry throttling across the 32-bit millisecond wrap.
  WiFi.up=false;
  lastWifiAttempt=ticks=UINT32_MAX-100;
  ticks+=kWifiRetryMs;loop();loop();
  assert(WiFi.retries==1 && !mqttOnline);
  WiFi.up=true;mqtt.subscribed=false;
  ticks+=kMaxMqttRetryMs;connectMqtt();
  assert(!mqttOnline && mqtt.sent.empty());
  for(int i=0;i<12;i++){ticks+=mqttRetry;connectMqtt();}
  assert(mqttRetry==kMaxMqttRetryMs && mqtt.sent.empty());
  mqtt.subscribed=true;connectMqtt();assert(!mqttOnline);
  ticks+=mqttRetry;connectMqtt();
  assert(mqttOnline && mqttRetry==kMqttRetryMs && !liveSummary);
  mqtt.sent.clear();
  tab=1;care.ts=nowForTest;
  halfOz=preferences.amount;
  const int writes=preferences.writes;
  ticks=UINT32_MAX-50;
  sendCare("log_bottle","formula");checkCommand("log_bottle");
  assert(preferences.writes==writes);
  ticks+=500;sendCare("log_bottle","formula");assert(!request);
  ticks+=1200;sendCare("log_bottle","formula");assert(request);
  ticks+=kReplyTimeoutMs;loop();assert(!request && mqtt.sent.size()==1);
  for(int i=0;i<10000;i++){
    receive(kCareStatus,R"({"ts":1799982180,"history":[],"sleep":"none"})");
    receive(kStatusTopic,R"({"count_today":4,"source":"poll"})");
  }
  assert(liveSummary && diaperCount==4 && mqtt.sent.size()==1);
}

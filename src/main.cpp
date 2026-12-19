#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <PubSubClient.h>
#include <TFT_eSPI.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <time.h>

#include "secrets.h"
#include "display_config.h"
#include "display_ota.h"
#include "night.h"
#include "feeding.h"

namespace {

char hostname[23];
String deviceTopic;
uint64_t deviceId;
uint16_t sequence;

void identify(uint64_t mac) {
  deviceId=mac & 0xffffffffffffULL;
  snprintf(hostname,sizeof hostname,"baby-care-%012llx",(unsigned long long)deviceId);
  deviceTopic=String("huckleberry/display/")+hostname;
  sequence=esp_random();
}

uint64_t nextRequest(){
  // Keep the full hardware ID and fit the bridge’s signed 64-bit range.
  return (deviceId<<15) | (++sequence & 0x7fff);
}


constexpr int kBacklightPin = 27;
constexpr int kBootButtonPin = 0;
constexpr uint32_t kRashLongPressMs = 900;
constexpr uint32_t kRashPromptMs = 8000;

constexpr uint16_t kBackground = 0x00C7;  // low-glare navy teal
constexpr uint16_t kCard = 0x094A;
constexpr uint16_t kCardEdge = 0x1590;
constexpr uint16_t kText = 0xFFFF;
constexpr uint16_t kMutedText = 0xAD55;
constexpr uint16_t kSuccess = 0x2E8E;
constexpr uint16_t kWarning = 0xFD20;
constexpr uint16_t kOffline = 0xE9E4;
constexpr int kButtonCount = 4;
constexpr int kButtonX[] = {10, 164, 10, 164};
constexpr int kButtonY[] = {198, 198, 277, 277};
constexpr int kButtonWidth = 146;
constexpr int kButtonHeight = 72;
constexpr char const *kButtonPayloads[] = {"poop", "pee", "both", "dry"};
TFT_eSPI tft;
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
Preferences preferences;

int diaperCount = 0;
int wetCount = 0;
int dirtyCount = 0;
int bothCount = 0;
time_t lastChangeEpoch = 0;
time_t lastWetEpoch = 0;
time_t lastDirtyEpoch = 0;
String lastChangeType = "None";
bool mqttOnline = false;
String pendingType;
uint32_t confirmedAt;
uint32_t lastMqttAttempt = 0, mqttRetry = kMqttRetryMs, lastWifiAttempt = 0;
uint32_t lastStatusPaint = 0;
uint32_t diaperReceived;
bool seenSummary=false, liveSummary=false;
uint32_t lastTouchAt = 0;
uint32_t lastInteractionAt = 0;
bool touchWasDown = false;
bool screenSleeping = false;
bool touchConsumed = false;
uint16_t touchStartX = 0;
uint16_t touchStartY = 0;
uint32_t touchStartedAt = 0;
bool rashActive = false;
bool rashMenuOpen = false;
bool forcePaint = true;
uint32_t rashPromptUntil = 0;
String transientMessage;
uint16_t transientColor = kMutedText;
uint32_t transientUntil = 0;

void roundedCard(int x, int y, int w, int h, uint16_t fill, uint16_t edge) {
  tft.fillRoundRect(x, y, w, h, 16, fill);
  tft.drawRoundRect(x, y, w, h, 16, edge);
}

void setPanelBacklight(uint8_t percent) {
  static bool configured = false;
  if (!configured) {
    ledcSetup(0, 12000, 8);
    ledcAttachPin(kBacklightPin, 0);
    configured = true;
  }
  ledcWrite(0, map(percent, 0, 100, 0, 255));
}

void applyManufacturerPanelTuning() {
  // LCDWiki's E32R40T-specific ST7796S sequence. TFT_eSPI performs the
  // reset and baseline init first; these commands apply the panel timings.
  const uint8_t gammaPositive[] = {
      0xD0, 0x08, 0x0F, 0x06, 0x06, 0x33, 0x30,
      0x33, 0x47, 0x17, 0x13, 0x13, 0x2B, 0x31};
  const uint8_t gammaNegative[] = {
      0xD0, 0x0A, 0x11, 0x0B, 0x09, 0x07, 0x2F,
      0x33, 0x47, 0x38, 0x15, 0x16, 0x2C, 0x32};

  auto writeBytes = [](uint8_t command, const uint8_t *data, size_t size) {
    tft.writecommand(command);
    for (size_t i = 0; i < size; ++i) tft.writedata(data[i]);
  };

  tft.writecommand(0xF0); tft.writedata(0xC3);
  tft.writecommand(0xF0); tft.writedata(0x96);
  tft.writecommand(0xB4); tft.writedata(0x01);
  tft.writecommand(0xB7); tft.writedata(0xC6);
  const uint8_t power1[] = {0x80, 0x45};
  writeBytes(0xC0, power1, sizeof(power1));
  tft.writecommand(0xC1); tft.writedata(0x13);
  tft.writecommand(0xC2); tft.writedata(0xA7);
  tft.writecommand(0xC5); tft.writedata(0x20);
  const uint8_t displayOutput[] = {0x40, 0x8A, 0x00, 0x00, 0x29, 0x19, 0xA5, 0x33};
  writeBytes(0xE8, displayOutput, sizeof(displayOutput));
  writeBytes(0xE0, gammaPositive, sizeof(gammaPositive));
  writeBytes(0xE1, gammaNegative, sizeof(gammaNegative));
  tft.writecommand(0xF0); tft.writedata(0x3C);
  tft.writecommand(0xF0); tft.writedata(0x69);
  tft.writecommand(0x29);
}

String formatCompactAge(time_t epoch) {
  if (epoch <= 0) return "No recent entry";
  const time_t current = time(nullptr);
  if (current < 1700000000 || current < epoch) return "Time syncing";
  const uint32_t minutes = static_cast<uint32_t>(current - epoch) / 60;
  if (minutes == 0) return "Just now";
  if (minutes < 60) return String(minutes) + "m ago";
  const uint32_t hours = minutes / 60;
  if (hours < 24) return String(hours) + "h " + String(minutes % 60) + "m ago";
  return String(hours / 24) + "d ago";
}

bool pointInRect(uint16_t x, uint16_t y, int left, int top, int width,
                 int height) {
  return x >= left && x < left + width && y >= top && y < top + height;
}

void openRashMenu() {
  rashPromptUntil = 0;
  transientUntil = 0;
  transientMessage = "";
  if (screenSleeping) return;
  rashMenuOpen = true;
  forcePaint = true;
  tft.fillScreen(kBackground);
  roundedCard(18, 64, 284, 352, kCard, kCardEdge);

  tft.setTextDatum(MC_DATUM);
  tft.setTextFont(4);
  tft.setTextColor(kText, kCard);
  tft.drawString("RASH CARE", 160, 105);

  const uint16_t statusColor = rashActive ? kWarning : kMutedText;
  tft.fillRoundRect(104, 138, 112, 34, 17, kBackground);
  tft.drawRoundRect(104, 138, 112, 34, 17, statusColor);
  tft.setTextFont(2);
  tft.setTextColor(statusColor, kBackground);
  tft.drawString(rashActive ? "CURRENTLY ON" : "CURRENTLY OFF", 160, 155);

  tft.setTextColor(kMutedText, kCard);
  tft.drawString("Marks future diaper entries", 160, 202);
  tft.drawString("and shows the cream reminder.", 160, 225);

  const uint16_t offFill = rashActive ? kBackground : kSuccess;
  const uint16_t onFill = rashActive ? kWarning : kBackground;
  roundedCard(36, 258, 112, 64, offFill, rashActive ? kCardEdge : kSuccess);
  roundedCard(172, 258, 112, 64, onFill, rashActive ? kWarning : kCardEdge);
  tft.setTextFont(4);
  tft.setTextColor(kText, offFill);
  tft.drawString("OFF", 92, 290);
  tft.setTextColor(kText, onFill);
  tft.drawString("ON", 228, 290);

  tft.setTextFont(2);
  tft.setTextColor(kMutedText, kCard);
  tft.drawString("CANCEL", 160, 365);
}

int tab=0, halfOz=8;
FeedingView feeding;
enum Panel { Main, Milk, History, Detail };
Panel panel=Main;
struct Care {
  time_t ts,last,start,end,history[4][2];
  String kind,sleep,nurse,side;
  int feeds,seconds,sessions;
  float oz,avg;
} care;
constexpr uint64_t diaperPending=UINT64_MAX;
uint64_t request=0;
uint32_t sentAt=0;
bool repaint=true;
constexpr uint16_t pale=0xAE5F;
struct View {
  String title, hero, detail, stats[3], clockText, amount, primary, secondary, menu[4];
  String message;
  uint16_t indicator, messageColor;
  int page;
  Panel modal;
  bool rash, nursing, running, paused, alternate;
  void prepare();
  void overlay() const;
  uint64_t changes(const View &old) const;
};
View shown;
bool active(const String &state){return state=="active"||state=="paused";}
String clockAt(time_t t){
  if(t<1700000000)return "--:--";
  tm local{};localtime_r(&t,&local);
  char str[16];strftime(str,sizeof(str),"%I:%M %p",&local);
  return String(str+(str[0]=='0'));
}
String durationText(long seconds){
  if(seconds<0)return "--";
  long m=seconds/60;
  return (m>=60?String(m/60)+"h ":"")+String(m%60)+"m";
}
String volume(float value){
  return value<0?String("--"):String(value,value==int(value)?0:1)+" oz";
}
bool fresh(time_t stamp) {
  const time_t now = time(nullptr);
  return mqttOnline && now > 1700000000 && stamp > now - time_t(kSummaryLifetimeMs/1000) && stamp <= now + 10;
}

bool currentPageFresh(){
  return tab ? fresh(care.ts) : mqttOnline && liveSummary && millis()-diaperReceived<kSummaryLifetimeMs;
}

bool acceptStamp(time_t stamp, time_t previous) {
  const time_t now = time(nullptr);
  return stamp > 1700000000 && (now < 1700000000 || stamp <= now + 10)
      && (stamp >= previous || previous > now + 10);
}
void View::prepare(){
  time_t now=time(nullptr);
  clockText=clockAt(now);
  if(tab==0){
    title="Last change";
    hero=!seenSummary?"Waiting for data":lastChangeEpoch?formatCompactAge(lastChangeEpoch):"No changes";
    String type=lastChangeType;
    type.toLowerCase();
    type=type=="pee"?"Wet":(type=="poo"||type=="poop")?"Dirty":type=="both"?"Both":type=="dry"?"Dry":"Diaper";
    detail=lastChangeEpoch?type+"  /  "+clockAt(lastChangeEpoch):"";
    stats[0]=String(diaperCount);stats[1]=String(wetCount);stats[2]=String(dirtyCount);
  }else if(tab==1){
    title="Last feed";hero=care.last?formatCompactAge(care.last):"No recent feed";
    detail=care.last?care.kind+"  /  "+clockAt(care.last):"";
    if(active(care.nurse))detail="Nursing "+care.nurse+"  "+care.side;
    stats[0]=volume(care.oz);stats[1]=String(care.feeds);stats[2]=volume(care.avg);
    amount=volume(halfOz/2.f);
  }else{
    bool running=active(care.sleep),paused=care.sleep=="paused";
    time_t since=running?care.start:care.history[0][1];
    title=running?(paused?"Sleep paused":"Asleep for"):(since?"Awake for":"Sleep");
    hero=since?durationText((paused?care.end:now)-since):"No timer";
    detail=since?"Since "+clockAt(since):"";
    if(care.sleep=="unknown"||care.sleep=="unavailable"){
      title="Sleep";hero="No timer data";detail="Timer state unknown";
    }
    stats[0]=durationText(care.seconds);stats[1]=String(care.sessions);
    primary=running?"Wake & save":"Start sleep";
    secondary=paused?"Resume timer":running?"Pause timer":"No timer";
  }
  if(tab&&!care.ts){hero="Waiting for data";detail="";primary=secondary="--";}
  if(tab ? !care.ts : !seenSummary)for(auto &s:stats)s="--";
  page = tab;
  modal = panel;
  const bool healthy = currentPageFresh();
  if (!healthy) detail = mqttOnline ? "Stale data - check sync" : "Offline - last known data";
  indicator = !mqttOnline ? kOffline : healthy ? kSuccess : kWarning;
  rash = rashActive;
  nursing = feeding.nursing();
  alternate = feeding.secondary;
  running = active(care.nurse);
  paused = care.nurse == "paused";
  if (transientUntil) message = transientMessage;
  messageColor = transientColor;
  if(panel==Milk){
    menu[0]="Formula";menu[1]="Breast milk";menu[2]="Other";menu[3]="Log "+amount+" - choose milk";
  }else if(panel==History){
    for (int i = 0; i < 4; ++i) {
      const auto &entry = care.history[i];
      menu[i] = "";
      if (entry[0]) {
        char when[12];
        tm local{};
        localtime_r(&entry[0], &local);
        strftime(when, sizeof(when), "%a ", &local);
        menu[i] = String(when) + clockAt(entry[0]) + "  /  " + durationText(entry[1] - entry[0]);
      } else if (i == 0) {
        menu[i] = "No recent sleep";
      }
    }
  }else if(panel==Detail){
    menu[0]="Wet: "+formatCompactAge(lastWetEpoch);
    menu[1]="Dirty: "+formatCompactAge(lastDirtyEpoch);
    menu[2]="Both today: "+String(bothCount);
    menu[3]="HomeView "+String(DisplayOTA::version);
  }
}

uint64_t View::changes(const View &old) const {
  using Night::strips;
  if (page != old.page) return Night::full;
  uint64_t dirty = 0;
  if (clockText != old.clockText) dirty |= strips(9,35);
  if (indicator != old.indicator) dirty |= strips(18,27);
  if (message != old.message || (!message.isEmpty() && messageColor != old.messageColor))
    dirty |= strips(98,134);
  if (modal != old.modal) return dirty | strips(44,411);
  if (modal != Main) {
    for (int i=0; i<4; ++i)
      if (menu[i] != old.menu[i]) dirty |= strips(55+i*70,115+i*70);
    return dirty;
  }
  if (title != old.title) dirty |= strips(42,68);
  if (hero != old.hero) dirty |= strips(64,108);
  if (detail != old.detail) dirty |= strips(105,131);
  if (page == 1 && (nursing != old.nursing || alternate != old.alternate))
    return dirty | strips(135,404);
  if (page != 1 || !alternate)
    for (int i=0; i<3; ++i)
      if (stats[i] != old.stats[i]) dirty |= strips(138,168);
  if (page == 0 && rash != old.rash) dirty |= strips(357,404);
  if (page == 1) {
    if (!nursing && amount != old.amount) dirty |= strips(221,251);
    if (nursing && running != old.running) dirty |= strips(198,349);
    if (nursing && paused != old.paused) dirty |= strips(219,249);
  }
  if (page == 2) {
    if (primary != old.primary) dirty |= strips(221,251);
    if (secondary != old.secondary) dirty |= strips(295,325);
  }
  return dirty;
}

void View::overlay() const {
  using Night::text;
  using Night::fill;
  text(clockText,218,22,0,kText,95,true);
  fill(10,18,9,9,indicator);
  text(title,10,55,0,pale);
  text(hero,10,86,2,kText);
  text(detail,11,118,0,pale);
  int cols=page==2?2:3;
  if(page==1 && alternate)
    text(nursing?"Make nursing primary":"Make bottle primary",160,162,1,0x9e7f,282,true);
  else for(int i=0;i<cols;i++)text(stats[i],10+(2*i+1)*150/cols,153,1,kText,300/cols-6,true);
  if(!page)text(rash?"On":"Off",245,380,0,rash?kWarning:pale);
  if(page==1){
    if(!nursing)text(amount,160,236,1,kText,150,true);
    else if(running){
      text(paused?"Resume":"Pause",83,234,1,kText,135,true);
      text(paused?"Paused":"Switch side",237,234,1,paused?pale:kText,135,true);
    }
  }
  if(page==2){
    text(primary,191,236,1,kText,193,true);
    text(secondary,191,310,1,kText,193,true);
  }
  if(modal!=Main){
    fill(0,44,320,367,0x0863);
    for(int i=0;i<4;i++)if(menu[i].length()){
      fill(10,55+i*70,300,60,0x1927);
      text(menu[i],160,85+i*70,1,kText,286,true);
    }
    fill(10,353,300,50,0x21ca);
    text("Back",160,378,1,kText,275,true);
  }
  if(!message.isEmpty()){
    fill(0,98,320,36,0x0843);
    text(message,160,116,0,messageColor,305,true);
  }
}
void drawStatus(){
  if(screenSleeping||rashMenuOpen)return;
  View next;
  next.prepare();
  const uint64_t dirty = forcePaint ? Night::full : next.changes(shown);
  if (dirty) {
    shown = std::move(next);
    Night::paint(tft, tab, shown.rash, []{ shown.overlay(); }, dirty,
                 shown.nursing, shown.running, shown.alternate);
    forcePaint = false;
  }
  lastStatusPaint=millis();repaint=false;
}
void drawStaticUi(){
  rashMenuOpen=false;
  panel=Main;
  drawStatus();
}
void sleepDisplay() {
  if (screenSleeping) return;
  tab=0; panel=Main; feeding.home();
  screenSleeping = true;
  forcePaint = true;
  tft.fillScreen(TFT_BLACK);
  delay(20);
  setPanelBacklight(0);
}

void wakeDisplay() {
  if (!screenSleeping) return;
  screenSleeping = false;
  lastInteractionAt = millis();
  drawStaticUi();
  setPanelBacklight(kAwakeBacklightPercent);
}

void showTransient(const String &message, uint16_t color, uint32_t durationMs = 2500) {
  transientMessage = message;
  transientColor = color;
  transientUntil = millis() + durationMs;
  repaint = true;
}

void showSetupScreen() {
  tft.fillScreen(kBackground);
  roundedCard(18, 58, 284, 330, kCard, kCardEdge);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(kText, kCard);
  tft.setTextFont(4);
  tft.drawString("WI-FI SETUP", 160, 102);
  tft.setTextFont(2);
  tft.setTextColor(kMutedText, kCard);
  tft.drawString("On your phone, join:", 160, 157);
  tft.setTextColor(kText, kCard);
  tft.setTextFont(4);
  tft.drawString(hostname, 160, 198);
  tft.setTextFont(2);
  tft.setTextColor(kMutedText, kCard);
  tft.drawString(String("Password: ") + WIFI_SETUP_PASSWORD, 160, 240);
  tft.drawString("Then choose your home Wi-Fi", 160, 286);
  tft.drawString("in the page that opens.", 160, 312);
  tft.setTextColor(kWarning, kCard);
  tft.drawString("Keep this screen powered on", 160, 356);
}

void loadOrCalibrateTouch() {
  uint16_t calibration[5] = {0};
  preferences.begin("diaper-ui", false);
  if (preferences.getBytesLength("touch") == sizeof(calibration)) {
    preferences.getBytes("touch", calibration, sizeof(calibration));
    tft.setTouch(calibration);
    return;
  }

  tft.fillScreen(kBackground);
  tft.setTextColor(kText, kBackground);
  tft.setTextDatum(MC_DATUM);
  tft.setTextFont(4);
  tft.drawString("TOUCH SETUP", 160, 180);
  tft.setTextFont(2);
  tft.setTextColor(kMutedText, kBackground);
  tft.drawString("Tap each corner target", 160, 222);
  tft.drawString("with a fingertip or stylus", 160, 246);
  delay(1200);
  tft.calibrateTouch(calibration, kText, kBackground, 15);
  preferences.putBytes("touch", calibration, sizeof(calibration));
}

IPAddress resolveBroker() {
  IPAddress address;
  if (WiFi.hostByName(MQTT_HOST, address) && static_cast<uint32_t>(address) != 0) return address;

  String host(MQTT_HOST);
  if (host.endsWith(".local")) {
    host.remove(host.length() - 6);
    address = MDNS.queryHost(host, 3000);
  }
  return address;
}

void receiveCare(const JsonDocument &d){
  if(!d["ts"].is<long>()||!d["history"].is<JsonArrayConst>())return;
  if(!acceptStamp(d["ts"].as<long>(), care.ts))return;
  if(touchWasDown && ((tab==2 && care.sleep!=(d["sleep"]|"unknown")) ||
      (tab==1 && (care.nurse!=(d["nurse"]|"unknown") || care.side!=(d["side"]|"")))))
    touchConsumed=true;
  if(!care.ts)Serial.println("Care summary received");
  care.ts=d["ts"].as<long>();
  care.kind=d["kind"]|"";
  care.sleep=d["sleep"]|"unknown";
  care.nurse=d["nurse"]|"unknown";
  care.side=d["side"]|"";
  care.start=d["start"]|0L;
  care.end=d["paused"]|0L;
  care.last=d["last"]|0L;
  care.oz=d["oz"]|-1.f;
  care.avg=d["avg"]|-1.f;
  care.feeds=d["feeds"]|0;
  care.seconds=d["seconds"]|0;
  care.sessions=d["sessions"]|0;
  for(int i=0;i<4;i++)for(int j=0;j<2;j++)care.history[i][j]=d["history"][i][j]|0L;
  if(tab)repaint=true;
}
void sendCare(String cmd,String value=""){
  if(request || (cmd==pendingType && confirmedAt && millis()-confirmedAt<1200))return;
  if(!mqtt.connected()){showTransient("OFFLINE - NOT CHANGED",kOffline);return;}
  if(!currentPageFresh()){
    showTransient("Check Home Assistant sync",kWarning);return;
  }
  pendingType=cmd;
  confirmedAt=0;
  request=tab ? nextRequest() : diaperPending;
  String msg=cmd;
  if(tab){
    JsonDocument d;
    d["cmd"]=cmd;
    d["ts"]=long(time(nullptr));
    d["id"]=request;
    if(cmd=="log_bottle"){d["half"]=halfOz;d["milk"]=value;}
    if(cmd=="start_nursing")d["side"]=value;
    msg="";
    serializeJson(d,msg);
  }
  if(!mqtt.publish(tab?kCareCommand:kCommandTopic,msg.c_str(),false)){
    request=0;showTransient("Send failed",kOffline);return;
  }
  sentAt=millis();panel=Main;
  showTransient("Sending...",kWarning,kReplyTimeoutMs);
}

void mqttCallback(char *topic, byte *payload, unsigned int length) {
  if(strcmp(topic,kCareAck)==0){
    String ack;ack.concat((const char*)payload,length);
    if(request && request!=diaperPending && ack==String(request)){
      request=0;
      confirmedAt=millis();
      if(pendingType=="log_bottle" && preferences.getInt("halfOz",8)!=halfOz)
        preferences.putInt("halfOz",halfOz);
      showTransient("Home Assistant confirmed",kSuccess,3000);
    }
    return;
  }
  JsonDocument document;
  DeserializationError error = deserializeJson(document, payload, length);
  if (error) {
    Serial.printf("Status JSON error: %s\n", error.c_str());
    showTransient("Bad status data", kOffline);
    return;
  }

  if(strcmp(topic,kCareStatus)==0){receiveCare(document);return;}
  if(strcmp(topic,kStatusTopic)!=0)return;
  if(!document["count_today"].is<int>() && !document["count_24h"].is<int>())return;
  if(touchWasDown && !tab)touchConsumed=true;

  diaperCount = document["count_today"].isNull()
                    ? (document["count_24h"] | 0)
                    : (document["count_today"] | 0);
  wetCount = document["wet_count_today"] | 0;
  dirtyCount = document["dirty_count_today"] | 0;
  bothCount = document["both_count_today"] | 0;
  lastChangeEpoch = document["last_epoch"] | 0;
  lastWetEpoch = document["last_wet_epoch"] | 0;
  lastDirtyEpoch = document["last_dirty_epoch"] | 0;
  lastChangeType = document["last_type"] | "None";
  rashActive = document["rash_active"].isNull()
                   ? (document["care_alert"] | "")[0] != '\0'
                   : (document["rash_active"] | false);
  // First delivery can be retained. Only subsequent updates prove liveness.
  if(seenSummary && !liveSummary)Serial.println("Diaper summary refreshed");
  liveSummary=seenSummary;
  seenSummary=true;
  diaperReceived=millis();
  if(request==diaperPending && pendingType==(document["source"]|"")){
    request=0;
    confirmedAt=millis();
    rashPromptUntil=0;
    if(!rashActive && (pendingType=="poop" || pendingType=="both")){
      rashPromptUntil=millis()+kRashPromptMs;
      showTransient("UPDATED - RASH?",kSuccess,kRashPromptMs);
    }else showTransient("Diaper status updated",kSuccess,3000);
  }
  repaint = true;
}

void connectMqtt() {
  if (DisplayOTA::checking || WiFi.status() != WL_CONNECTED || millis() - lastMqttAttempt < mqttRetry) return;
  lastMqttAttempt = millis();
  mqttRetry=min(mqttRetry*2,kMaxMqttRetryMs);

  IPAddress broker = resolveBroker();
  if (static_cast<uint32_t>(broker) == 0) {
    Serial.printf("Could not resolve MQTT host %s\n", MQTT_HOST);
    mqttOnline = false;
    repaint = true;
    return;
  }
  mqtt.setServer(broker, MQTT_PORT);

  const String availability=deviceTopic+"/availability";
  mqttOnline = mqtt.connect(hostname, MQTT_USERNAME, MQTT_PASSWORD,
                            availability.c_str(), 1, true, "offline");
  if (!mqttOnline) {
    Serial.printf("MQTT failed, state=%d\n", mqtt.state());
    repaint = true;
    return;
  }

  seenSummary=liveSummary=false;
  const String verified = String(DisplayOTA::version) + " verified";
  if (!mqtt.subscribe(kStatusTopic,1) || !mqtt.subscribe(kCareAck) ||
      !mqtt.subscribe(kCareStatus) ||
      !mqtt.publish(kCommandTopic,"refresh",false) ||
      !mqtt.publish(kCareCommand,R"({"cmd":"refresh"})",false) ||
      !mqtt.publish((deviceTopic+"/build").c_str(),verified.c_str(),true) ||
      !mqtt.publish(availability.c_str(),"online",true)) {
    wifiClient.stop();  // Broker sends the offline will.
    mqttOnline=false;
    return;
  }
  mqttRetry=kMqttRetryMs;
  Serial.println("MQTT connected");
  repaint = true;
}

void setRashCare(bool enabled){
  rashMenuOpen=false;
  panel=Main;
  sendCare(enabled?"rash_on":"rash_off");
}

void handleTouch() {
  uint16_t x = 0, y = 0;
  bool down = tft.getTouch(&x, &y, 600);
  if (down) {
    lastInteractionAt = millis();
    if (!touchWasDown) {
      touchWasDown = true;
      touchConsumed = request != 0;
      touchStartX = x;
      touchStartY = y;
      touchStartedAt = millis();

      // The first tap while asleep is consumed solely to wake the screen.
      if (screenSleeping) {
        wakeDisplay();
        touchConsumed = true;
      }
      return;
    }

    if (abs(int(x)-touchStartX)>16 || abs(int(y)-touchStartY)>16)
      touchConsumed=true;
    if (!touchConsumed && !rashMenuOpen && !tab && panel==Main && touchStartX>=210 && touchStartY>=135 && touchStartY<189 &&
        millis() - touchStartedAt >= kRashLongPressMs) {
      touchConsumed = true;
      openRashMenu();
    }
    return;
  }

  if (!touchWasDown) return;
  touchWasDown = false;
  if (touchConsumed || millis() - lastTouchAt < 180) return;
  lastTouchAt = millis();

  x = touchStartX;
  y = touchStartY;

  if (rashMenuOpen) {
    if (pointInRect(x, y, 36, 258, 112, 64)) {
      setRashCare(false);
    } else if (pointInRect(x, y, 172, 258, 112, 64)) {
      setRashCare(true);
    } else if (pointInRect(x, y, 96, 338, 128, 54)) {
      drawStaticUi();
    }
    return;
  }

  if(x>=264 && y<45){sleepDisplay();return;}
  if(request)return;
  if(y>=414){
    tab=min(int(x)/107,2);panel=Main;feeding.home();transientUntil=0;repaint=true;return;
  }
  if(panel!=Main){
    if(y>=350){panel=Main;repaint=true;return;}
    if(y<55||y>=255||(y-55)%70>=60)return;
    int row=(y-55)/70;
    if(panel==Milk)sendCare("log_bottle",row==0?"formula":row==1?"breast_milk":"other");
    return;
  }
  if(x<10||x>=310)return;
  if(!tab){
    if(y>=135&&y<189){panel=Detail;repaint=true;return;}
    if((y>=357&&y<404)||(y>=98&&y<134&&rashPromptUntil && int32_t(rashPromptUntil-millis())>0)){openRashMenu();return;}
    for(int i=0;i<4;i++)if(pointInRect(x,y,kButtonX[i],kButtonY[i],kButtonWidth,kButtonHeight)){
      sendCare(kButtonPayloads[i]);return;
    }
  }else if(tab==1){
    if(y>=357&&y<404){
      feeding.secondary=!feeding.secondary;
    }else if(feeding.secondary && y>=135 && y<189){
      const bool saved=feeding.promote(preferences);
      showTransient(saved?(feeding.nursing()?"Nursing is primary":"Bottle is primary"):
                    "Preference not saved",saved?kSuccess:kOffline);
      return;
    }else if(feeding.nursing()){
      const bool upper=y>=198&&y<270, lower=y>=277&&y<349;
      if(active(care.nurse)){
        if(upper&&x<156)sendCare(care.nurse=="paused"?"resume_nursing":"pause_nursing");
        if(upper&&x>=164&&care.nurse=="active")sendCare("switch_nursing_side");
        if(lower)sendCare("complete_nursing");
      }else if(upper||lower){
        sendCare("start_nursing",upper?"left":"right");
      }
    }else{
      if(y>=198&&y<270){
        if(x<84)halfOz=max(1,halfOz-1);
        if(x>236)halfOz=min(32,halfOz+1);
      }
      if(y>=277&&y<349)panel=Milk;
    }
    repaint=true;
  }else{
    bool running=active(care.sleep);
    if(y>=198&&y<274)sendCare(running?"complete_sleep":"start_sleep");
    if(y>=281&&y<349&&running)sendCare(care.sleep=="paused"?"resume_sleep":"pause_sleep");
    if(y>=357&&y<404){panel=History;repaint=true;}
  }
}
}  // namespace

void setup() {
  Serial.begin(115200);
  DisplayOTA::guardBoot();
  delay(300);
  pinMode(kBootButtonPin, INPUT_PULLUP);
  pinMode(33, OUTPUT);
  digitalWrite(33, HIGH);

  tft.init();
  applyManufacturerPanelTuning();
  tft.setRotation(0);
  setPanelBacklight(kAwakeBacklightPercent);
  loadOrCalibrateTouch();
  feeding.preferNursing=preferences.getBool("nurseFirst",false);
  halfOz=constrain(preferences.getInt("halfOz",8),1,32);

  identify(ESP.getEfuseMac());
  Serial.printf("Display %s.local\n",hostname);
  WiFi.setHostname(hostname);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFiManager wifiManager;
  // A pending boot must reach local self-checks even during a router outage.

  wifiManager.setHostname(hostname);
  wifiManager.setConnectTimeout(20);
  wifiManager.setConfigPortalTimeout(180);
  wifiManager.setAPCallback([](WiFiManager *) { showSetupScreen(); });

  if (DisplayOTA::checking) {
    WiFi.begin();
  } else if (!wifiManager.autoConnect(hostname, WIFI_SETUP_PASSWORD)) {
    showSetupScreen();
    delay(2000);
    ESP.restart();
  }

  // Configure NTP and the local timezone together. Calling configTime(0, 0)
  // after setting TZ made localtime_r() return UTC.
  configTzTime(kTimezone, "pool.ntp.org", "time.nist.gov");

  DisplayOTA::begin(tft, kBuild,hostname);
  mqtt.setCallback(mqttCallback);
  if (!mqtt.setBufferSize(2048)) ESP.restart();
  mqtt.setKeepAlive(30);
  mqtt.setSocketTimeout(3);
  drawStaticUi();
  lastInteractionAt = millis();
  connectMqtt();
}

void loop() {
  bool verifying=DisplayOTA::checking;
  DisplayOTA::service();
  if (verifying && !DisplayOTA::checking) {
    if (!WiFi.isConnected()) ESP.restart();
    DisplayOTA::startListener();
  }
  bool online=mqttOnline;
  if (WiFi.status() != WL_CONNECTED) {
    if(online)wifiClient.stop();
    mqttOnline = false;
    if(!DisplayOTA::checking && millis()-lastWifiAttempt>=kWifiRetryMs){
      lastWifiAttempt=millis();
      WiFi.reconnect();
    }
  } else if (!mqtt.connected()) {
    mqttOnline = false;
    connectMqtt();
  } else {
    mqttOnline = mqtt.loop();
  }

  if(online!=mqttOnline){repaint=true;if(touchWasDown)touchConsumed=true;}
  if(liveSummary && millis()-diaperReceived>=kSummaryLifetimeMs){liveSummary=false;repaint=true;}
  if(request&&millis()-sentAt>=kReplyTimeoutMs){
    request=0;showTransient("No reply - check journal",kWarning,5000);
  }
  handleTouch();

  if (transientUntil && int32_t(millis()-transientUntil)>=0) {
    transientUntil = 0;
    transientMessage = "";
    rashPromptUntil = 0;
    repaint = true;
  }
  if (!screenSleeping && !rashMenuOpen && (repaint || millis()-lastStatusPaint>15000)) drawStatus();
  if (!screenSleeping && !request &&
      millis() - lastInteractionAt >= kDisplaySleepAfterMs) {
    sleepDisplay();
  }
  delay(8);
}

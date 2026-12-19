#pragma once
#include "night_assets.h"

// Paint in strips so three full-size raster screens fit without a framebuffer.
namespace Night {
using namespace Art;
struct Font { int h; const uint8_t *width; const uint16_t *offset; const uint8_t *pixels; };
const Font fonts[]={{25,width15,pos15,alpha15},{30,width20,pos20,alpha20},{44,width34,pos34,alpha34}};
constexpr int lines=8;
uint16_t buf[lines*320];
int top;
// Bit i represents the full-width strip beginning at row i * lines.
constexpr uint64_t strips(int first, int end) {
  return (1ULL << ((end + lines - 1) / lines)) - (1ULL << (first / lines));
}
constexpr uint64_t full = strips(0,480);
// Each layer has a cursor for the duration of one paint. A run may
// cross any number of rows or strip boundaries (see assets/night/pack.cjs).
class Reader {
  const uint8_t *p;
  int left = 0;
  bool repeat = false;

  void beginRun() {
    const int tag = *p++;
    repeat = tag >= 128;
    left = repeat ? tag - 128 + 3 : tag + 1;
    if (repeat) ++p;
  }

 public:
  explicit Reader(const uint8_t *bytes) : p(bytes) {}

  void skip(int count) {
    while (count) {
      if (!left) beginRun();
      const int n = min(count, left);
      if (!repeat) p += n;
      count -= n;
      left -= n;
    }
  }

  uint8_t next() {
    if (!left) beginRun();
    --left;
    return repeat ? p[-1] : *p++;
  }

  void colors(uint16_t *dst, int count, const uint16_t *palette) {
    while (count) {
      if (!left) beginRun();
      const int n = min(count, left);
      if (repeat) std::fill_n(dst, n, palette[p[-1]]);
      else for (int i = 0; i < n; ++i) dst[i] = palette[*p++];
      dst += n;
      count -= n;
      left -= n;
    }
  }
};

uint16_t mix(uint16_t fg,uint16_t bg,uint8_t a){
  if(a==255)return fg;
  uint32_t f=(fg|((uint32_t)fg<<16))&0x07e0f81f;
  uint32_t b=(bg|((uint32_t)bg<<16))&0x07e0f81f;
  uint32_t v=(b+(((f-b)*(a>>3))>>5))&0x07e0f81f;
  return v|(v>>16);
}
void text(const String &s,int x,int y,int size=0,uint16_t color=0xffff,int limit=300,bool center=false){
  if(y+22<top||y-22>=top+lines)return;
  int w;
  do{
    w=0;
    for(char c:s)if(c>=32&&c<=126)w+=fonts[size].width[c-32];
    if(w<=limit||!size)break;
    --size;
  }while(true);
  const Font &f=fonts[size];
  if(center)x-=min(w,limit)/2;
  int right=min(320,x+limit);
  int y0=y-f.h/2;
  for(char c:s){
    if(c<32||c>126)continue;
    int k=c-32,gw=f.width[k];
    if(x+gw>right)break;
    Reader alpha(f.pixels + f.offset[k]);
    const int first = max(y0, top);
    const int end = min(y0 + f.h, top + lines);
    if (first < end) alpha.skip((first - y0) * gw);
    for (int r = first; r < end; ++r) {
      for (int j = 0; j < gw; ++j) {
        const uint8_t a = alpha.next();
        if (!a || x + j < 0) continue;
        auto &v = buf[(r-top)*320+x+j];
        v = mix(color, v, a);
      }
    }
    x+=gw;
  }
}
void fill(int x,int y,int w,int h,uint16_t color){
  for(int r=max(top,y);r<min(top+lines,y+h);++r)
    std::fill_n(buf+320*(r-top)+x,w,color);
}
void patch(int y, int height, Reader &layer, const uint16_t *palette, bool draw) {
  const int first = max(y, top);
  const int end = min(y + height, top + lines);
  if (first >= end) return;
  const int count = (end - first) * 320;
  if (draw) layer.colors(buf + (first - top) * 320, count, palette);
  else layer.skip(count);
}

void paint(TFT_eSPI &panel,int tab,bool rash,void (*overlay)(),uint64_t dirty,
           bool nurse=false,bool running=false,bool secondary=false){
  if (!dirty) return;
  const uint8_t *pixels[]={diaper,feed,Art::sleep};
  const uint16_t *pal[]={diaperPal,feedPal,sleepPal};
  Reader base(pixels[tab]), reminder(cream), nursingView(nursing);
  Reader timer(timerControls), promote(priority), goBack(Art::back);
  panel.setSwapBytes(true);
  for(top=0;dirty;top+=lines,dirty>>=1){
    // Advance compressed layers together even when no pixels go over SPI.
    const bool draw = dirty & 1;
    if (draw) base.colors(buf, lines * 320, pal[tab]);
    else base.skip(lines * 320);
    if(tab==0 && rash) patch(357,47,reminder,creamPal,draw);
    if(tab==1){
      if(nurse){
        patch(198,206,nursingView,nursingPal,draw);
        if(running)patch(198,151,timer,timerControlsPal,draw);
      }
      if(secondary){
        patch(135,54,promote,priorityPal,draw);
        patch(357,47,goBack,backPal,draw);
      }
    }
    if (!draw) continue;
    overlay();
    panel.pushImage(0,top,320,lines,buf);
  }
  panel.setSwapBytes(false);
}
}

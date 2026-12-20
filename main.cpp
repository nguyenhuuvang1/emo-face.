// Mặt robot kiểu EMO cho ESP32-2432S028R (CYD)
// Chạm màn hình để đổi biểu cảm.
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <SPI.h>
#include <XPT2046_Touchscreen.h>

TFT_eSPI tft;
TFT_eSprite spr(&tft);
SPIClass touchSPI(VSPI);
XPT2046_Touchscreen ts(33, 36);

static const uint16_t BG  = 0x0000;
static const uint16_t EYE = 0x07FF;  // cyan

struct Pose { float w, h, ox, oy, tilt, happy; };

enum Expr { NEUTRAL, HAPPY, SAD, ANGRY, SURPRISED, SLEEPY, EXPR_COUNT };

// w, h, ox, oy, tilt(+giận / -buồn), happy(0..1)
const Pose POSES[EXPR_COUNT] = {
  {80, 100, 0, 0,    0, 0.0f},   // NEUTRAL
  {84,  92, 0, 0,    0, 0.9f},   // HAPPY
  {76,  90, 0, 6,  -30, 0.0f},   // SAD
  {84,  84, 0, 0,   32, 0.0f},   // ANGRY
  {68, 130, 0, 0,    0, 0.0f},   // SURPRISED
  {86,  34, 0, 10,   0, 0.0f},   // SLEEPY
};

Pose cur = POSES[NEUTRAL];
Pose tgt = POSES[NEUTRAL];
int  exprIdx = NEUTRAL;

float lookX = 0, lookY = 0, lookTX = 0, lookTY = 0;
unsigned long nextBlink = 0, nextLook = 0, nextExpr = 0, lastTouch = 0, blinkStart = 0;
bool blinking = false;
int  blinksLeft = 0;

const int CX_L = 90, CX_R = 230, CY = 120;
const unsigned long BLINK_MS = 170;

float lerpf(float a, float b, float t) { return a + (b - a) * t; }

void setExpr(int e, unsigned long holdMs) {
  exprIdx = e;
  tgt = POSES[e];
  nextExpr = millis() + holdMs;
}

void drawEye(int cx, bool isLeft, float blinkScale) {
  float hh = max(6.0f, cur.h * blinkScale);
  float w  = cur.w;
  int ex = cx + (int)(cur.ox + lookX);
  int ey = CY + (int)(cur.oy + lookY);
  int x0 = ex - (int)(w / 2), x1 = ex + (int)(w / 2);
  int top = ey - (int)(hh / 2), bot = ey + (int)(hh / 2);
  int r = (int)min(24.0f, hh / 2);

  spr.fillRoundRect(x0, top, (int)w, (int)hh, r, EYE);

  // mí trên nghiêng (giận / buồn)
  if (fabs(cur.tilt) > 1.0f) {
    float inner = max(cur.tilt, 0.0f);
    float outer = max(-cur.tilt, 0.0f);
    int dl = isLeft ? (int)outer : (int)inner;
    int dr = isLeft ? (int)inner : (int)outer;
    spr.fillTriangle(x0 - 1, top - 2, x1 + 1, top - 2, x1 + 1, top + dr, BG);
    spr.fillTriangle(x0 - 1, top - 2, x1 + 1, top + dr, x0 - 1, top + dl, BG);
  }

  // mắt cười: cắt cung từ dưới lên
  if (cur.happy > 0.02f) {
    int R = (int)(w * 0.85f);
    int cyc = bot + R - (int)(cur.happy * hh * 0.55f);
    spr.fillCircle(ex, cyc, R, BG);
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(21, OUTPUT);
  digitalWrite(21, HIGH);

  tft.init();
  tft.setRotation(1);  // ngang 320x240
  tft.fillScreen(BG);

  spr.setColorDepth(8);  // 8-bit để vừa RAM (~77KB)
  spr.createSprite(320, 240);

  touchSPI.begin(25, 39, 32, 33);
  ts.begin(touchSPI);

  randomSeed(esp_random());
  nextBlink = millis() + 2000;
  nextLook  = millis() + 1500;
  nextExpr  = millis() + 8000;
}

void loop() {
  unsigned long now = millis();

  // chạm để đổi biểu cảm
  if (ts.tirqTouched() && ts.touched() && now - lastTouch > 500) {
    lastTouch = now;
    setExpr((exprIdx + 1) % EXPR_COUNT, 6000);
  }

  // tự đổi biểu cảm
  if (now > nextExpr) {
    int r = random(100);
    int e = r < 55 ? NEUTRAL : r < 75 ? HAPPY : r < 85 ? SURPRISED : r < 92 ? SAD : r < 96 ? SLEEPY : ANGRY;
    setExpr(e, e == NEUTRAL ? random(5000, 10000) : random(2500, 4500));
  }

  // liếc mắt
  if (now > nextLook) {
    lookTX = random(-22, 23);
    lookTY = random(-12, 13);
    if (random(100) < 35) { lookTX = 0; lookTY = 0; }
    nextLook = now + random(1200, 3500);
  }
  lookX = lerpf(lookX, lookTX, 0.18f);
  lookY = lerpf(lookY, lookTY, 0.18f);

  // chớp mắt (đôi khi chớp 2 lần)
  if (!blinking && now > nextBlink) {
    blinking = true;
    blinkStart = now;
    blinksLeft = (random(100) < 20) ? 1 : 0;
  }
  float blinkScale = 1.0f;
  if (blinking) {
    float t = (now - blinkStart) / (float)BLINK_MS;
    if (t >= 1.0f) {
      blinking = false;
      if (blinksLeft-- > 0) { blinking = true; blinkStart = now + 60; }
      else nextBlink = now + random(2500, 6000);
    } else {
      blinkScale = 1.0f - sinf(t * PI);
    }
  }

  // nội suy biểu cảm
  const float k = 0.22f;
  cur.w    = lerpf(cur.w,    tgt.w,    k);
  cur.h    = lerpf(cur.h,    tgt.h,    k);
  cur.ox   = lerpf(cur.ox,   tgt.ox,   k);
  cur.oy   = lerpf(cur.oy,   tgt.oy,   k);
  cur.tilt = lerpf(cur.tilt, tgt.tilt, k);
  cur.happy= lerpf(cur.happy,tgt.happy,k);

  spr.fillSprite(BG);
  drawEye(CX_L, true,  blinkScale);
  drawEye(CX_R, false, blinkScale);
  spr.pushSprite(0, 0);

  delay(16);
}

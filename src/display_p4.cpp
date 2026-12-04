// Native P4 rendering of the owner's approved BambuDroid composition.
// Assets and spool provenance: assets/p4/NOTICE.md.
#include "display_p4.h"
#if defined(BOARD_IS_WS_P4_7B)
#include "fonts.h"
#include "p4_dashboard_text.h"
#include "timezones.h"
#include "hms_lookup.h"
#include "settings.h"    // dispSettings.hmsSeverityAll — the alert-visibility bar
#include "p4_printer_artwork.h"
#include "p4_camera_service.h"
#include <lgfx/utility/lgfx_qrcode.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <ctime>

namespace {
using namespace p4ui;
namespace msg = p4text;
const char* tr(const msg::Message& message) {
  return message.in(dispSettings.dashboardLanguage);
}
const char* dashboardStage(const BambuState& state) {
  return dispSettings.dashboardLanguage == P4Language::SimplifiedChinese
    ? runningStageLabel<true>(state) : runningStageLabel(state);
}
const char* dashboardJobName(const PrinterSlot& printer, char (&cloudName)[128]) {
#if defined(P4_CLOUD_CAMERA_EXPERIMENTAL)
  if (p4CameraJobName(printer, cloudName, sizeof(cloudName))) return cloudName;
#endif
  const char* name = dispSettings.dashboardLanguage == P4Language::SimplifiedChinese
    ? jobDisplayName<true>(printer.state) : jobDisplayName(printer.state);
  return name[0] ? name : tr(msg::WaitingForJob);
}
const char* progressLabel() { return gaugeLabelOr(gaugeLabels.progress, tr(msg::Progress)); }
const char* dashboardNozzle(char side = 0) {
  static char name[GAUGE_LABEL_LEN + 4];
  const auto& fallback = side == 'R' ? msg::RightNozzle : side == 'L' ? msg::LeftNozzle : msg::Nozzle;
  return nozzleGaugeLabel(gaugeLabels, side, tr(fallback), name);
}
constexpr uint16_t rgb(unsigned c) { return ((c >> 8) & 0xf800) | ((c >> 5) & 0x7e0) | ((c >> 3) & 0x1f); }
constexpr uint16_t BG = rgb(0x111416), FG = rgb(0xf3f7f5), MUTED = rgb(0xbec7ce);
constexpr uint16_t GREEN = rgb(0x65d9a8), LINE = rgb(0x3c464e), SURFACE = rgb(0x1e2327);
constexpr uint16_t PAPER = PANEL_BACKGROUND, INK = rgb(0x171b1e), DIM = rgb(0x46515a);
constexpr uint16_t ORANGE = rgb(0xffc17e), RED = rgb(0xf08080);
struct Model { const char* prefix; const char* name; const uint8_t* png; size_t bytes; bool chamber; bool fans; };
#define MODEL(prefix, name, asset, chamber, fans) {prefix, name, p4_art_##asset, sizeof(p4_art_##asset), chamber, fans}
const Model models[] = {
  MODEL("00M", "X1 Carbon", x1c, true, true), MODEL("00W", "X1", x1, true, true),
  MODEL("03W", "X1E", x1e, true, true), MODEL("01S", "P1P", p1p, false, true),
  MODEL("01P", "P1S", p1s, false, true), MODEL("22E", "P2S", p2s, true, true),
  MODEL("20P", "X2D", x2d, true, true), MODEL("030", "A1 mini", a1mini, false, false),
  MODEL("039", "A1", a1, false, false), MODEL("26A", "A2L", a1, false, false),
  MODEL("094", "H2D", h2d, true, true), MODEL("239", "H2D Pro", h2dpro, true, true),
  MODEL("31B", "H2C", h2c, true, true), MODEL("093", "H2S", h2s, true, true),
  {"32X", "H3C", nullptr, 0, true, true}, {"331", "P3C", nullptr, 0, true, true}
};
const Model unknown = {"", "Bambu Lab", nullptr, 0, false, false};
const Model& modelFor(const PrinterConfig& config) {
  for (const auto& m : models) if (strncmp(config.serial, m.prefix, 3) == 0) return m;
  return unknown;
}

// Select parsed fonts directly; never invalidate display_ui's target-agnostic
// setFont cache. The caller resets that cache before returning to legacy views.
class Canvas {
public:
  lgfx::LovyanGFX& g;
  explicit Canvas(lgfx::LovyanGFX& target) : g(target) {}
  int text(const char* value, int x, int y, int width, uint16_t color = FG,
           FontID face = FONT_SMALL_2X, float scale = 1, uint16_t background = BG,
           bool middle = false, bool centered = false) {
    if (width <= 0) return 0;
    const bool cjk = needsCjkFont(value);
    const bool fixedFace = face == FONT_CJK || face == FONT_P4_CN_SMALL || face == FONT_P4_DURATION;
    const bool smallCjk = cjk && !fixedFace && scale < .91f;
    g.setTextSize(smallCjk ? 1 : scale);
    const lgfx::IFont* f = cachedFont(cjk && !fixedFace ? (smallCjk ? FONT_P4_CN_SMALL : FONT_CJK) : face);
    g.setFont(f ? f : &lgfx::fonts::Font2);
    g.setTextDatum(centered ? lgfx::textdatum_t::middle_center :
      middle ? lgfx::textdatum_t::middle_left : lgfx::textdatum_t::top_left);
    g.setTextColor(color, background);
    char fitted[256]; snprintf(fitted, sizeof(fitted), "%s", value);
    // Trim on UTF-8 boundaries; long filenames must never bleed into actions.
    bool clipped = false;
    while (fitted[0] && g.textWidth(fitted) > width - (clipped ? g.textWidth("...") : 0)) {
      size_t n = strlen(fitted) - 1;
      while (n && (static_cast<unsigned char>(fitted[n]) & 0xc0) == 0x80) --n;
      fitted[n] = 0; clipped = true;
    }
    if (clipped) strlcat(fitted, "...", sizeof(fitted));
    g.drawString(fitted, x, y);
    const int result = g.textWidth(fitted);
    g.setTextSize(1);
    return result;
  }
  int textRight(const char* value, int x, int y, int width, uint16_t color,
                FontID face, float scale = 1, uint16_t background = BG) {
    // The title status has a fixed, bounded width, so measure it in one pass.
    g.setTextSize(scale);
    const lgfx::IFont* f = cachedFont(face);
    g.setFont(f ? f : &lgfx::fonts::Font2);
    g.setTextDatum(lgfx::textdatum_t::middle_right);
    g.setTextColor(color, background);
    g.drawString(value, x + width, y);
    const int result = g.textWidth(value);
    g.setTextSize(1);
    return result;
  }
  void pill(const char* value, int x, int y, int w, uint16_t color = GREEN) {
    g.fillRoundRect(x, y, w, 38, 10, SURFACE);
    text(value, x + 12, y + 7, w - 24, color, FONT_SMALL_2X, .88f, SURFACE);
  }
};
const char* stateName(const BambuState& s, bool networkOnline) {
  if (!networkOnline) return tr(msg::ReconnectNetwork);
  if (!s.connected) return tr(msg::ReconnectPrinter);
  if (s.awaitingPrintStatus) return tr(msg::WaitingForData);
  return msg::printState(s, dispSettings.dashboardLanguage, tr(msg::WaitingForData));
}
uint16_t accent(const BambuState& s) {
  if (!s.connected || s.awaitingPrintStatus) return MUTED;
  return s.gcodeStateId == GCODE_FAILED ? RED : s.gcodeStateId == GCODE_PAUSE ? ORANGE : GREEN;
}
} // namespace

uint16_t accentP4(const BambuState& s) { return accent(s); }
uint16_t p4ui::p4ProgressPixel(int x, int width, uint32_t phase, uint16_t accent) {
  const uint32_t denom = width > 1 ? width - 1 : 1;
  const uint8_t gradient = 45 + (width > 0 ? x * 75 / denom : 0);
  auto channel = [&](uint16_t mask, uint8_t shift, int bright) {
    const int base = (accent & mask) >> shift;
    return static_cast<uint16_t>((base + (bright - base) * gradient / 255) << shift);
  };
  uint16_t color = channel(0xf800, 11, 23) | channel(0x07e0, 5, 58) | channel(0x001f, 0, 25);
  if (width < 20) return color;
  const int center = static_cast<int>(phase % (width + 160)) - 80;
  const int distance = std::abs(x - center);
  constexpr int half = 56;
  if (distance >= half) return color;
  const int light = (half - distance) * 235 / half;
  auto shine = [&](uint16_t mask, uint8_t shift, int bright) {
    const int base = (color & mask) >> shift;
    return static_cast<uint16_t>((base + (bright - base) * light / 255) << shift);
  };
  return shine(0xf800, 11, 31) | shine(0x07e0, 5, 63) | shine(0x001f, 0, 31);
}
void drawP4Progress(lgfx::LovyanGFX& g, int x, int y, int width,
                    uint8_t percent, uint32_t phase, uint16_t accent) {
  g.startWrite();
  g.setClipRect(x, y, width, 8);
  g.fillRoundRect(x, y, width, 8, 4, LINE);
  const int filled = width * std::min<unsigned>(100, percent) / 100;
  if (filled) {
    g.fillRoundRect(x, y, filled, 8, 4, accent);
    const int from = std::min(4, filled), to = std::max(from, filled - 4);
    for (int px = from; px < to; ++px)
      g.drawFastVLine(x + px, y, 8, p4ui::p4ProgressPixel(px, filled, phase, accent));
  }
  g.clearClipRect();
  g.endWrite();
}

namespace {
bool known(const BambuState& s, uint32_t flag) { return (s.p4Known & flag) != 0; }
void duration(char* out, size_t n, uint16_t minutes) {
  if (minutes >= 60) snprintf(out, n, tr(msg::HoursMinutes), minutes / 60, minutes % 60);
  else snprintf(out, n, tr(msg::Minutes), minutes);
}
void dashboardTime(char* out, size_t size, time_t stamp, bool seconds = false) {
  struct tm local{};
  if (!stamp || !localtime_r(&stamp, &local)) {
    snprintf(out, size, "--:--");
    return;
  }
  formatLocalClock(out, size, local, netSettings.use24h, seconds);
}
const char* speedName(uint8_t speed) {
  switch (speed) {
    case 1: return tr(msg::Silent); case 2: return tr(msg::Standard);
    case 3: return tr(msg::Sport); case 4: return tr(msg::Ludicrous);
    default: return "—";
  }
}
const char* wifiQuality(int rssi) {
  if (rssi >= 0) return "—";
  return rssi >= -50 ? tr(msg::WifiExcellent) : rssi >= -65 ? tr(msg::WifiGood) : rssi >= -75 ? tr(msg::WifiFair) : tr(msg::WifiWeak);
}

void header(Canvas& cv, const PrinterSlot& p, const P4DashboardView& v, time_t now, const char* deviceIp) {
  char name[100];
  snprintf(name, sizeof(name), "%s · %s", p.config.name[0] ? p.config.name : tr(msg::Printer), modelFor(p.config).name);
  constexpr int headerAxis = 38;
  int end = LEFT + cv.text(name, LEFT, headerAxis, 320, FG, FONT_CJK, 1, BG, true);
  const int clockX = netSettings.use24h ? 754 : 708;
  if (deviceIp && deviceIp[0]) cv.text(deviceIp, end + 28, headerAxis, clockX - end - 40, MUTED, FONT_CJK, 1, BG, true);
  char clock[16] = "--:--";
  if (now > 1700000000) dashboardTime(clock, sizeof(clock), now);
  cv.text(clock, clockX, 22, CLOCK_STANDBY_X - 22 - clockX, FG, FONT_BODY_2X, .85f);
  // Manual clock standby. The 28px hit target matches the other top icons.
  cv.g.drawCircle(CLOCK_STANDBY_X, 38, 12, FG);
  cv.g.drawLine(CLOCK_STANDBY_X, 38, CLOCK_STANDBY_X, 29, FG);
  cv.g.drawLine(CLOCK_STANDBY_X, 38, CLOCK_STANDBY_X + 8, 42, FG);
  cv.g.fillCircle(CLOCK_STANDBY_X, 38, 2, FG);
  // Draw icons with primitives so they remain crisp at the native resolution.
  if (v.page >= 0) {
    cv.g.drawLine(928, 27, 914, 38, FG); cv.g.drawLine(914, 38, 928, 49, FG);
    cv.g.drawLine(914, 38, 941, 38, FG);
  } else {
    cv.g.drawCircle(INFO_X,38,12,FG);
    cv.g.fillCircle(INFO_X,31,1,FG);
    cv.g.fillRect(INFO_X-1,36,3,10,FG);
#if HAS_HMS_UI
    // Alert badge: a dot on the info icon, never text on the print page.
    // Same bar the Bambu app clears (errorBadgeFor): connection-time
    // baselines, self-resolved events and severity-3 advisories never light
    // it — only what a phone would actually notify about.
    if (const ErrorBadge badge = errorBadgeFor(p.state); badge.active) {
      cv.g.fillCircle(INFO_X+10,27,6,BG);        // ring gap against the icon stroke
      cv.g.fillCircle(INFO_X+10,27,5,badge.severity <= 1 ? RED : ORANGE);
    }
#endif
  }
  // A continuous toothed outline shares the info button's 24px envelope and
  // one-pixel stroke. No filled disk or independent outer circle.
  const auto gearPoint = [](float angle, float radius, int& x, int& y) {
    x = SETTINGS_X + lroundf(cosf(angle) * radius);
    y = 38 + lroundf(sinf(angle) * radius);
  };
  int firstX=0,firstY=0,previousX=0,previousY=0;
  for (int i = 0; i < 8; ++i) {
    constexpr float step = 3.14159265f / 4;
    for (int corner = 0; corner < 4; ++corner) {
      const float a = i * step + (corner < 2 ? -.20f : .20f) * step;
      const float radius = corner == 0 || corner == 3 ? 9 : 12;
      int x=0,y=0; gearPoint(a,radius,x,y);
      if (!i && !corner) { firstX=x; firstY=y; }
      else cv.g.drawLine(previousX,previousY,x,y,FG);
      previousX=x; previousY=y;
    }
  }
  cv.g.drawLine(previousX,previousY,firstX,firstY,FG);
  cv.g.drawCircle(SETTINGS_X,38,4,FG);
}

void printerPanel(Canvas& cv, const PrinterSlot& p, const P4DashboardView& view, time_t now) {
  const auto& s = p.state;
  const auto& model = modelFor(p.config);
  cv.g.fillRoundRect(LEFT, TOP, PANEL_W, PANEL_H, 20, PAPER);
  // Decode only when the printer model changes; the thumbnail is static.
  static lgfx::LGFX_Sprite art;
  static const Model* artModel = nullptr;
  if (artModel != &model || !art.getBuffer()) {
    if (!art.getBuffer()) { art.setPsram(true); art.setColorDepth(16); art.createSprite(IMAGE_W, IMAGE_CONTENT_H); }
    if (art.getBuffer()) {
      art.fillSprite(PAPER);
      if (model.png) art.drawPng(model.png, model.bytes, 0, 0, IMAGE_W, IMAGE_CONTENT_H, 0, 0, 0, 0, lgfx::datum_t::middle_center);
      else {
        art.drawRoundRect(82,8,96,130,7,DIM);
        art.drawRect(92,30,76,96,DIM);
      }
      artModel = &model;
    }
  }
  bool showPrinter=true;
#if defined(P4_CLOUD_CAMERA_EXPERIMENTAL)
  if(view.showCamera){
    showPrinter=false;
    if(!drawP4Camera(cv.g,p,IMAGE_X,IMAGE_Y)) {
      cv.text(p4CameraBusy()?tr(msg::FetchingImage):tr(msg::NoImage),LEFT+PANEL_W/2,
              IMAGE_Y+IMAGE_CONTENT_H/2,IMAGE_W,DIM,FONT_P4_CN_SMALL,1,PAPER,true,true);
    }
    P4CameraTiming timing;
    p4CameraTiming(p,timing);
    char captured[24], stamp[24];
    if (timing.capturedAt) dashboardTime(captured, sizeof(captured), timing.capturedAt, true);
    else strlcpy(captured, tr(msg::NoCapture), sizeof(captured));
    const char* next=nullptr;
    if(timing.busy) next=tr(msg::Updating);
    else if(!timing.automatic) next=tr(msg::Off);
    else if(!strcmp(timing.blockedBy,"network")) next=tr(msg::WaitNetwork);
    else if(!strcmp(timing.blockedBy,"mqtt")) next=tr(msg::WaitPrinter);
    else if(timing.blockedBy[0]) next=tr(msg::WaitReady);
    else if(!timing.nextUpdateAt || timing.nextUpdateAt<=now) next=tr(msg::Soon);
    if (!next) { dashboardTime(stamp, sizeof(stamp), timing.nextUpdateAt, true); next = stamp; }
    char lastLine[48], nextLine[48], line[100];
    snprintf(lastLine, sizeof(lastLine), tr(msg::CapturedAt), captured);
    snprintf(nextLine, sizeof(nextLine), tr(msg::NextCapture), next);
    snprintf(line, sizeof(line), "%s  %s", lastLine, nextLine);
    cv.g.setFont(cachedFont(FONT_P4_CN_SMALL));
    const int center = IMAGE_X + IMAGE_W/2;
    if (cv.g.textWidth(line) <= IMAGE_W) {
      cv.text(line,center,IMAGE_META_Y,IMAGE_W,DIM,FONT_P4_CN_SMALL,1,PAPER,true,true);
    } else {
      cv.text(lastLine,center,IMAGE_META_Y,IMAGE_W,DIM,FONT_P4_CN_SMALL,1,PAPER,true,true);
      cv.text(nextLine,center,IMAGE_META_Y+23,IMAGE_W,DIM,FONT_P4_CN_SMALL,1,PAPER,true,true);
    }
  }
#endif
  if(showPrinter&&art.getBuffer())art.pushSprite(&cv.g,IMAGE_X,IMAGE_Y);
  // Contain both sources in a fixed viewport. Neither switching nor the
  // source aspect ratio can move the dots or any of the information rows.
  constexpr int dotsY=IMAGE_DOTS_Y;
  cv.g.fillCircle(LEFT+PANEL_W/2-8,dotsY,4,view.showCamera?rgb(0xb8c2c8):DIM);
  cv.g.fillCircle(LEFT+PANEL_W/2+8,dotsY,4,view.showCamera?DIM:rgb(0xb8c2c8));
  // All product metrics use one 20px face and shared row axes. In particular,
  // Latin values never silently select a larger Inter face than Chinese ones.
  constexpr int networkY=PANEL_NETWORK_Y,speedY=networkY+PANEL_ROW_STEP,
                nozzleY=speedY+PANEL_ROW_STEP,fanY=nozzleY+PANEL_ROW_STEP,fanLabelY=fanY+32;
  auto productText = [&](const char* value,int x,int y,int width,uint16_t color) {
    cv.text(value,x,y,width,color,FONT_P4_CN_SMALL,1,PAPER,true);
  };
  productText(tr(msg::Network),42,networkY,68,DIM);
  productText(wifiQuality(s.wifiSignal),110,networkY,IMAGE_X+IMAGE_W-110,INK);
  productText(tr(msg::Speed),42,speedY,68,DIM);
  productText(speedName(s.speedLevel),110,speedY,IMAGE_X+IMAGE_W-110,INK);
  productText(dashboardNozzle(),42,nozzleY,68,DIM);
  char nozzle[24] = "—";
  const unsigned nozzleId = s.activeNozzle > 1 ? 0 : s.activeNozzle;
  const float diameter = s.nozzleDiameterN[nozzleId] > 0 ? s.nozzleDiameterN[nozzleId] : s.nozzleDiameter;
  if (diameter > 0) snprintf(nozzle, sizeof(nozzle), "%.1f mm", diameter);
  const char* rawType = s.nozzleTypeN[nozzleId][0] ? s.nozzleTypeN[nozzleId] : s.nozzleType;
  const char* type = strcmp(rawType, "hardened_steel") == 0 ? tr(msg::HardenedSteel) : strcmp(rawType, "stainless_steel") == 0 ? tr(msg::StainlessSteel) : rawType;
  if (strlen(rawType) >= 4 && rawType == type) {
    if (rawType[2]=='0' && rawType[3]=='0') type=tr(msg::StainlessSteel);
    else if (rawType[2]=='0' && rawType[3]=='1') type=tr(msg::HardenedSteel);
    else if (rawType[2]=='0' && rawType[3]=='5') type=tr(msg::TungstenCarbide);
  }
  char nozzleLine[96];
  snprintf(nozzleLine, sizeof(nozzleLine), "%s  %s", nozzle, type[0] ? type : tr(msg::NoNozzleType));
  productText(nozzleLine,110,nozzleY,IMAGE_X+IMAGE_W-110,INK);
  productText(tr(msg::Fans),42,fanY,68,DIM);
  const uint8_t values[] = {s.coolingFanPct,s.auxFanPct,s.chamberFanPct};
  const uint32_t flags[] = {P4_PART_FAN,P4_AUX_FAN,P4_CHAMBER_FAN};
  const char* labels[] = {gaugeLabelOr(gaugeLabels.partFan, tr(msg::PartFan)),
                          gaugeLabelOr(gaugeLabels.auxFan, tr(msg::AuxFan)),
                          gaugeLabelOr(gaugeLabels.chamberFan, tr(msg::Chamber))};
  for (int i=0;i<(model.fans?3:1);++i) {
    char b[16];
    if (known(s,flags[i])) snprintf(b,sizeof(b),"%u%%",values[i]); else snprintf(b,sizeof(b),"—");
    productText(b,110+i*65,fanY,65,INK);
    const int labelX = 110 + i*65;
    const int labelWidth = i == 2 || !model.fans ? IMAGE_X + IMAGE_W - labelX : 65;
    cv.text(labels[i],labelX,fanLabelY,labelWidth,DIM,FONT_P4_CN_SMALL,dispSettings.smallLabels ? .8f : 1,PAPER,true);
  }
}

void temperature(Canvas& cv, const char* name, float value, float target, bool hasValue,
                 bool hasTarget, int x, int width, bool active) {
  cv.text(name,x,301,width,active?GREEN:MUTED,FONT_P4_CN_SMALL,dispSettings.smallLabels ? .8f : 1,BG,true);
  char b[48]; if (hasValue) snprintf(b, sizeof(b), "%.0f°", value); else snprintf(b, sizeof(b), "—");
  cv.text(b,x-1,345,width,FG,FONT_P4_VALUE,.85f,BG,true);
  if (!hasTarget) strlcpy(b, tr(msg::LiveTemp), sizeof(b));
  else if (target <= 0) strlcpy(b, tr(msg::Unheated), sizeof(b));
  else snprintf(b, sizeof(b), tr(msg::TargetTemp), target);
  cv.text(b,x,375,width,MUTED,FONT_P4_CN_SMALL,1,BG,true);
}
void job(Canvas& cv, const PrinterSlot& p, time_t now, bool networkOnline, uint32_t progressPhase) {
  const auto& s = p.state;
  char taskName[128];
  const char* stage = dashboardStage(s);
  const char* status = (!networkOnline || !s.connected || s.awaitingPrintStatus) ? stateName(s,networkOnline) :
                       stage ? stage : s.gcodeStateId != GCODE_RUNNING ? stateName(s,networkOnline) : nullptr;
  int titleWidth = RIGHT - CONTENT;
  if (status) {
    constexpr int statusWidth = 200;
    const int used = cv.textRight(status, RIGHT - statusWidth, 96, statusWidth,
                                  accent(s), FONT_P4_CN_SMALL);
    titleWidth = std::max(0, RIGHT - used - 20 - CONTENT);
  }
  cv.text(dashboardJobName(p,taskName),
          CONTENT,96,titleWidth,FG,FONT_CJK,1,BG,true);
#if HAS_HMS_UI
  // No inline alert text on the print page: the header's info-icon dot is the
  // only main-page alert surface (see header()); codes and counts live in the
  // details page behind it.
#endif
  char b[64];
  if (known(s, P4_PROGRESS)) snprintf(b, sizeof(b), "%u", std::min<unsigned>(100, s.progress)); else snprintf(b, sizeof(b), "—");
  int width = cv.text(b,CONTENT-3,176,226,FG,FONT_P4_PROGRESS,.95f,BG,true);
  if (known(s, P4_PROGRESS)) cv.text("%",CONTENT+width,202,45,accent(s),FONT_BODY_2X,1.15f,BG,true);
  cv.text(progressLabel(),CONTENT,238,190,MUTED,FONT_P4_CN_SMALL,dispSettings.smallLabels ? .8f : 1,BG,true);
  cv.text(tr(msg::RemainingTime),608,142,220,MUTED,FONT_P4_CN_SMALL,1,BG,true);
  if (known(s, P4_REMAINING) && s.printing) duration(b, sizeof(b), s.remainingMinutes); else snprintf(b, sizeof(b), "—");
  cv.text(b,605,188,240,FG,FONT_P4_DURATION,1,BG,true);
  if (networkOnline && s.connected && !s.awaitingPrintStatus && s.gcodeStateId == GCODE_RUNNING &&
      known(s, P4_REMAINING) && now > 1700000000) {
    time_t finish = now + s.remainingMinutes * 60;
    char hhmm[16]; dashboardTime(hhmm, sizeof(hhmm), finish);
    snprintf(b, sizeof(b), tr(msg::FinishAt), hhmm); cv.text(b,608,234,230,MUTED,FONT_P4_CN_SMALL,1,BG,true);
  }
  cv.text(gaugeLabelOr(gaugeLabels.layer,tr(msg::CurrentLayer)),850,142,150,MUTED,FONT_P4_CN_SMALL,dispSettings.smallLabels ? .8f : 1,BG,true);
  if (s.totalLayers) snprintf(b, sizeof(b), "%u", s.layerNum); else snprintf(b, sizeof(b), "—");
  cv.text(b,848,188,154,FG,FONT_P4_VALUE,1,BG,true);
  if (s.totalLayers) { snprintf(b, sizeof(b), tr(msg::LayerTotal), s.totalLayers); cv.text(b,850,234,152,MUTED,FONT_P4_CN_SMALL,1,BG,true); }
  drawP4Progress(cv.g,CONTENT,PROGRESS_Y,RIGHT-CONTENT,
                 known(s,P4_PROGRESS)?s.progress:0,progressPhase,accent(s));
  const Model& model = modelFor(p.config);
  const bool chamber = model.chamber || (&model == &unknown && known(s, P4_CHAMBER));
  const int count = (s.dualNozzle ? 3 : 2) + (chamber ? 1 : 0), step = (RIGHT-CONTENT)/count;
  if (s.dualNozzle) {
    const unsigned active = s.activeNozzle > 1 ? 0 : s.activeNozzle;
    temperature(cv, dashboardNozzle(active == 1 ? 'L' : 'R'), s.nozzleTempN[active], s.nozzleTargetN[active], known(s,active ? P4_NOZZLE_L : P4_NOZZLE_R), known(s,active ? P4_NOZZLE_L : P4_NOZZLE_R), CONTENT, step-8, true);
    temperature(cv, dashboardNozzle(active == 1 ? 'R' : 'L'), s.nozzleTempN[1-active], s.nozzleTargetN[1-active], known(s,active ? P4_NOZZLE_R : P4_NOZZLE_L), known(s,active ? P4_NOZZLE_R : P4_NOZZLE_L), CONTENT+step, step-8, false);
  } else temperature(cv, dashboardNozzle(), s.nozzleTemp, s.nozzleTarget, known(s,P4_NOZZLE), known(s,P4_NOZZLE_TARGET), CONTENT, step-8, true);
  temperature(cv, gaugeLabelOr(gaugeLabels.bed,tr(msg::Bed)), s.bedTemp, s.bedTarget, known(s,P4_BED), known(s,P4_BED_TARGET), CONTENT+step*(s.dualNozzle ? 2 : 1), step-8, false);
  if (chamber) temperature(cv, gaugeLabelOr(gaugeLabels.chamberTemp,tr(msg::Chamber)), s.chamberTemp, 0, known(s,P4_CHAMBER), false, CONTENT+step*(count-1), step-8, false);
}

// Unit pages retain physical ids; the fifth/sixth AMS never aliases a stored
// four-tray unit. Their unavailable tray values are explicitly shown unknown.
const AmsUnit* pageUnit(const AmsState& a, uint8_t page, uint8_t& index) {
  for (uint8_t i = 0; i < a.unitCount && i < AMS_MAX_UNITS; ++i) {
    if (!a.units[i].present) continue;
    if (!page--) { index=i; return &a.units[i]; }
  }
  return nullptr; // external spool, or no AMS
}
void spool(Canvas& cv, const AmsTray* t, bool active, const char* label, int x, int y, int width) {
  const bool loaded = t && t->present;
  cv.g.fillRoundRect(x, y, 41, 69, 6, rgb(0x62676c));
  cv.g.fillRoundRect(x+3, y+3, 35, 63, 4, rgb(0xa3a8ac));
  if (loaded) {
    // Unknown remain still draws a full colour block: the colour is known, it
    // is the measurement that is missing. No "?" on the spool — it reads as
    // "unknown filament", and the Bambu app leaves the block clean too.
    const int h = t->remain < 0 ? 35 : 5 + std::min<int>(100,t->remain)*40/100;
    cv.g.fillRect(x+9, y+56-h, 23, h, t->colorRgb565);
    for (int stripe=11; stripe < 32; stripe+=3) cv.g.drawFastVLine(x+stripe,y+56-h,h,LINE);
  }
  cv.g.fillRect(x+5,y+14,3,44,DIM); cv.g.fillRect(x+33,y+14,3,44,DIM);
  if (active) { cv.g.drawRoundRect(x-1,y-1,43,71,7,GREEN); cv.g.drawRoundRect(x-2,y-2,45,73,8,GREEN); }
  cv.text(label,x+52,y+1,48,active?GREEN:MUTED,FONT_SMALL_2X,.95f);
  cv.text(loaded && t->type[0] ? t->type : t ? tr(msg::EmptySlot) : tr(msg::NotReported),x+96,y+1,width-188,FG,FONT_SMALL_2X,.85f);
  char amount[16] = "—";
  if (loaded && t->remain >= 0) {
    const int grams = dispSettings.amsGrams ? filamentGramsLeft(t->remain, t->weightG) : -1;
    if (grams >= 0) snprintf(amount, sizeof(amount), "%dg", grams);
    else snprintf(amount, sizeof(amount), "%d%%", t->remain);
  }
  cv.text(amount,x+width-78,y+1,78,active?GREEN:FG,FONT_BODY_2X,.95f);
  cv.text(active?tr(msg::InUse):loaded?tr(msg::Loaded):t?tr(msg::Unloaded):tr(msg::NoTrayData),x+52,y+40,width-136,active?GREEN:MUTED,FONT_SMALL_2X,.8f);
  cv.text(tr(msg::FilamentLeft),x+width-70,y+41,68,MUTED,FONT_SMALL_2X,.75f);
}
void ams(Canvas& cv, const BambuState& s, uint8_t page, int x, int top, int width, bool detail) {
  const auto& a=s.ams; const uint8_t pages=p4AmsPageCount(a);
  if (!pages) {
    cv.text(tr(msg::ConnectSpool),x+width/2,top+(detail?155:94),width,
            MUTED,FONT_P4_CN_SMALL,1,BG,true,true);
    return;
  }
  page=page%pages;
  uint8_t index=0; const auto* u=pageUnit(a,page,index);
  char title[GAUGE_LABEL_LEN + 20], env[96]="", counter[24];
  if (u) {
    const char* base = gaugeLabelOr(gaugeLabels.amsBase, "AMS");
    if (u->id >= 128) snprintf(title,sizeof(title),"%s HT %u",base,u->id-127);
    else if (amsUnitIsSplit(a, index)) {
      const unsigned first = u->trayBase + 1;
      const unsigned last = u->trayBase + (u->trayCount ? u->trayCount : AMS_TRAYS_PER_UNIT);
      if (last == first) snprintf(title, sizeof(title), "%s %u · %u", base, u->id, first);
      else snprintf(title, sizeof(title), "%s %u · %u-%u", base, u->id, first, last);
    } else if (u->id < 26) snprintf(title,sizeof(title),"%s %c",base,'A'+u->id);
    else snprintf(title,sizeof(title),"%s %u",base,u->id);
    char rh[20]; formatAmsHumidity(rh,sizeof(rh),*u);
    if (u->tempKnown || u->temp != 0) snprintf(env,sizeof(env),"%s RH · %.0f°",rh,u->temp);
    else snprintf(env,sizeof(env),"%s RH",rh);
    const auto model = amsModelForUnitId(a, u->id);
    if (u->dryRemainMin && (model == AMS_MODEL_NONE || amsModelCanDry(model))) { size_t len=strlen(env); snprintf(env+len,sizeof(env)-len,tr(msg::Drying),u->dryRemainMin); }
  } else strlcpy(title, tr(msg::ExternalSpool), sizeof(title));
  // Inter's home title starts 6px below its drawing origin. Lifting the
  // title slightly balances its visible gaps to the temperature and trays.
  const int titleY = detail ? top : top - 3;
  const int end=x+cv.text(title,x,titleY,width-180,FG,FONT_SMALL_2X,1);
  cv.text(env,end+14,titleY+2,std::max(0,x+width-145-end-14),MUTED,FONT_SMALL_2X,.8f);
  snprintf(counter,sizeof(counter),"< %u / %u >",page+1,pages);
  cv.text(counter,x+width-122,titleY,122,pages>1?GREEN:MUTED,FONT_SMALL_2X,.85f);
  const int rowHeight=detail?122:78, colWidth=width/2;
  const int spoolTop = detail ? top + 39 : top + 40;
  const unsigned count = !u || u->id >= 128 ? 1 :
      amsUnitIsSplit(a,index) && u->trayCount ? std::min<unsigned>(u->trayCount, AMS_TRAYS_PER_UNIT) : 4;
  for (unsigned j=0;j<count;++j) {
    const AmsTray* t=nullptr; AmsTray external={}; bool active=false; char label[12];
    if (u) {
      if (u->id >= 26 || amsUnitIsSplit(a,index)) snprintf(label,sizeof(label),"%u",u->trayBase+j+1);
      else snprintf(label,sizeof(label),"%c%u",'A'+u->id,j+1);
      if (index < a.trayUnitCount && index < AMS_TRAY_UNITS) {
        t=&a.trays[index*4+j]; active=a.activeTray==index*4+j;
      } else if (a.activeTray==AMS_TRAY_OVERFLOW && a.ovUnitId==u->id && a.ovTrayId==u->trayBase+j) { t=&a.ovTray; active=true; }
    } else {
      snprintf(label,sizeof(label),"EXT"); external.present=a.vtPresent;
      external.remain=-1; external.colorRgb565=a.vtColorRgb565;
      snprintf(external.type,sizeof(external.type),"%s",a.vtType); t=&external; active=a.activeTray==254;
    }
    // Keep a visible gap between the home's two tray rows and bottom space
    // matching the white printer panel; the detail page retains its full grid.
    const int rowY = spoolTop + (j/2) * rowHeight - (!detail && j >= 2 ? 5 : 0);
    spool(cv,t,active,label,x+(j%2)*colWidth,rowY,colWidth-14);
  }
  if (detail) cv.text(tr(msg::FilamentHint),x,top+310,width,MUTED,FONT_SMALL_2X,.9f);
}
void row(Canvas& cv,const char* label,const char* value,int y,uint16_t color=FG) {
  cv.text(label,48,y,220,MUTED); cv.text(value,286,y,678,color,FONT_BODY_2X,.9f);
}
#if HAS_HMS_UI
// One entry's visibility under the errorBadgeFor bar, itemised so the alert
// list can apply it per record: the dot and the list agree on what counts as
// an alert, and records the Bambu app does not surface stay off the device.
bool alertEntryVisible(const BambuState& s, uint8_t hmsIndex) {
  const HmsEntry& e = s.hms[hmsIndex];
  const uint8_t sev = hmsSeverityOf(e.code);
  if (sev < 1 || sev > 3) return false;                        // info/unknown: never alerts
  if (sev == 3 && !dispSettings.hmsSeverityAll) return false;   // "important only" default
  if (hmsIsBaseline(s, e.attr, e.code)) return false;           // standing before we connected
  if (hmsIsSelfResolved(e.attr, e.code)) return false;          // printer handled it (#181)
  if (hmsIsRejectedCommand(e.attr, e.code) && !s.hmsOwnCmdRejected) return false;  // (#185)
  return true;
}
#endif
void details(Canvas& cv,const PrinterSlot& p,const P4DashboardView& v,time_t now,const char* deviceIp,bool networkOnline) {
  const auto& s=p.state;
  if (v.page==4) {
    cv.text(tr(msg::Settings),40,100,900,FG,FONT_BODY_2X);
    row(cv,tr(msg::DisplayNetwork),tr(msg::OpenSettings),175);
    char url[80]; snprintf(url,sizeof(url),"http://%s",deviceIp && deviceIp[0]?deviceIp:"bambuhelper.local");
    cv.text(url,48,235,920,GREEN,FONT_LARGE_2X);
    cv.text(tr(msg::ScanQr),48,305,610,MUTED);
    // LGFX 1.2.24's C getModule returns an unnormalised byte mask through a
    // C++ bool ABI. Read the documented bit grid directly (also correct on PC).
    QRCode qr; uint8_t modules[137]; // version 4: ceil(33*33/8)
    if (lgfx_qrcode_initText(&qr, modules, 4, ECC_LOW, url) == 0) {
      cv.g.fillRect(748,185,205,205,0xffff);
      for (int y=0;y<qr.size;++y) for (int x=0;x<qr.size;++x) {
        const int bit=y*qr.size+x;
        if (modules[bit/8] & (1u<<(7-bit%8))) cv.g.fillRect(768+x*5,205+y*5,5,5,0x0000);
      }
    }
    row(cv,tr(msg::TouchControls),tr(msg::TouchHint),397);
    row(cv,tr(msg::Printers),tr(msg::SwitchPrinter),453);
    cv.text(tr(msg::SettingsHint),48,539,920,MUTED,FONT_SMALL_2X,.9f);
    return;
  }
  const char* tabs[]={tr(msg::Job),tr(msg::Filament),tr(msg::Device),tr(msg::Alerts)};
  for(int i=0;i<4;++i) {
    int x=40+i*240;
    cv.g.fillRoundRect(x,TAB_Y,224,TAB_H,12,v.page==i?rgb(0x203b33):SURFACE);
    // Middle datum on the pill's centreline — a top-left datum made the
    // label sit visibly low in the 50px button.
    cv.text(tabs[i],x+112,TAB_Y+TAB_H/2,216,v.page==i?GREEN:MUTED,FONT_SMALL_2X,1,v.page==i?rgb(0x203b33):SURFACE,true,true);
  }
  char b[180];
  if(v.page==0) {
    char title[128];
    cv.text(dashboardJobName(p,title),48,161,920,FG,FONT_BODY_2X);
    row(cv,tr(msg::CurrentState),stateName(s,networkOnline),225,accent(s));
    snprintf(b,sizeof(b),"%u / %u",s.layerNum,s.totalLayers); row(cv,gaugeLabelOr(gaugeLabels.layer,tr(msg::Layers)),s.totalLayers?b:"—",284);
    if(known(s,P4_REMAINING)&&s.printing) duration(b,sizeof(b),s.remainingMinutes); else snprintf(b,sizeof(b),"—");
    row(cv,tr(msg::RemainingTime),b,343);
    const char* stage=networkOnline && s.connected && !s.awaitingPrintStatus ? dashboardStage(s) : nullptr;
    row(cv,tr(msg::Stage),stage?stage:stateName(s,networkOnline),402);
    snprintf(b,sizeof(b),"%u",s.plateIdx); row(cv,tr(msg::Plate),s.plateIdx?b:"—",461);
  } else if(v.page==1) {
    ams(cv,s,v.amsPage,48,169,928,true);
  } else if(v.page==2) {
    row(cv,tr(msg::PrinterModel),modelFor(p.config).name,170);
    const char* ip=s.localIp[0]?s.localIp:p.config.ip;
    row(cv,tr(msg::PrinterAddress),ip[0]?ip:tr(msg::NotReported),228);
    row(cv,tr(msg::Connection),isCloudMode(p.config.mode)?tr(msg::Cloud):tr(msg::Lan),286);
    row(cv,tr(msg::WifiSignal),wifiQuality(s.wifiSignal),344);
    // The upstream status bar seeds the literal "Door" and allows an icon-only
    // label. The detail row needs a heading even with that icon-only setting.
    const char* doorLabel = gaugeLabels.door[0] && strcmp(gaugeLabels.door, "Door") != 0 ? gaugeLabels.door : tr(msg::Door);
    row(cv,doorLabel,!s.doorSensorPresent?tr(msg::NotReported):s.doorOpen?tr(msg::DoorOpen):tr(msg::DoorClosed),402);
    row(cv,tr(msg::Firmware),FW_VERSION,460);
  } else {
#if HAS_HMS_UI
    // Visible set only: a stopped-print error first (a cancel is the user's
    // own doing and shows as a state word instead), then the HMS records that
    // clear the alertEntryVisible bar. Filtered records are not listed at
    // all — the Bambu app does not surface them either.
    int8_t visible[1 + HMS_MAX_ENTRIES]; unsigned count = 0;
    if (s.printError && !printErrorIsCancel(s.printError)) visible[count++] = -1;
    for (uint8_t i = 0; i < s.hmsCount; ++i)
      if (alertEntryVisible(s, i)) visible[count++] = (int8_t)i;
    if(!count) {
      cv.text(tr(msg::NoAlerts),48,196,920,GREEN,FONT_BODY_2X);
      cv.text(s.connected?tr(msg::FutureAlerts):tr(msg::OfflineAlerts),48,258,920,MUTED);
    } else {
      const unsigned offset=std::min<unsigned>(v.alertOffset,count-1);
      for(unsigned i=offset;i<std::min<unsigned>(count,offset+2);++i) {
        const int y=166+(i-offset)*175; const char* description=nullptr;
        if(visible[i]<0) { printErrorFormatCode(s.printError,b,sizeof(b)); description=printErrorLookupText(p.config.serial,s.printError); }
        else { const auto& e=s.hms[visible[i]]; hmsFormatCode(e.attr,e.code,b,sizeof(b)); description=hmsLookupText(p.config.serial,e.attr,e.code); }
        cv.text(b,48,y,920,ORANGE,FONT_BODY_2X);
        if(!description) description=tr(msg::AlertDetails);
        // Wrap without breaking UTF-8; English catalogue text uses measured words.
        char wrapped[512]; snprintf(wrapped,sizeof(wrapped),"%s",description);
        char* cursor=wrapped;
        for(int line=0;line<3&&*cursor;++line) {
          char* end=cursor; char* lastSpace=nullptr;
          cv.g.setFont(cachedFont(FONT_SMALL_2X)); cv.g.setTextSize(.9f);
          while(*end) { if(*end==' ')lastSpace=end; char saved=end[1]; end[1]=0; int w=cv.g.textWidth(cursor); end[1]=saved; if(w>900)break; ++end; }
          if(*end&&lastSpace&&lastSpace>cursor)end=lastSpace;
          if(end==cursor)++end;
          char saved=*end; *end=0; cv.text(cursor,48,y+45+line*29,920,MUTED,FONT_SMALL_2X,.9f); *end=saved; cursor=end; while(*cursor==' ')++cursor;
        }
      }
      snprintf(b,sizeof(b),tr(msg::AlertRange),offset+1,std::min<unsigned>(count,offset+2),count);
      cv.text(b,48,539,920,MUTED,FONT_SMALL_2X,.9f);
    }
#endif
  }
  if(v.page!=1 && v.page!=3) cv.text(tr(msg::NavigationHint),48,553,920,MUTED,FONT_SMALL_2X,.85f);
  (void)now;
}
}

uint8_t p4AmsPageCount(const AmsState& a) {
  uint8_t count=a.vtPresent?1:0;
  for(uint8_t i=0;i<a.unitCount&&i<AMS_MAX_UNITS;++i) if(a.units[i].present) ++count;
  return count;
}
void followP4ActiveAms(P4DashboardView& v,const AmsState& a){
  if(v.amsManual)return;
  uint8_t page=0;
  for(uint8_t i=0;i<a.unitCount&&i<AMS_MAX_UNITS;++i){
    if(!a.units[i].present)continue;
    if((a.activeTray<AMS_MAX_TRAYS&&a.activeTray/4==i)||
       (a.activeTray==AMS_TRAY_OVERFLOW&&a.ovUnitId==a.units[i].id &&
        a.ovTrayId / AMS_TRAYS_PER_UNIT == a.units[i].trayBase / AMS_TRAYS_PER_UNIT)){v.amsPage=page;return;}
    ++page;
  }
  if(a.activeTray==254&&a.vtPresent)v.amsPage=page;
}
P4Action p4DashboardGesture(P4DashboardView& v,const BambuState& s,p4ui::Gesture gesture,p4ui::Point p) {
  using namespace p4ui;
  if(gesture==Gesture::None || p.x<0 || p.x>=W || p.y<0 || p.y>=H)return P4Action::None;
  const int pages=p4AmsPageCount(s.ams);
  if(gesture==Gesture::Left||gesture==Gesture::Right) {
    const int step=gesture==Gesture::Left?1:-1;
    if(v.page<0) {
      if(imageContains(p)) {v.showCamera=!v.showCamera;v.cameraChosen=true;}
      else if(homeAmsContains(p)&&pages) {v.amsPage=(v.amsPage+pages+step)%pages;v.amsManual=true;}
    }
    else if(v.page==1&&p.y>=150) { if(pages){v.amsPage=(v.amsPage+pages+step)%pages;v.amsManual=true;} }
    else if(v.page<4) { v.page=(v.page+4+step)%4; v.alertOffset=0; }
    return P4Action::None;
  }
  if(gesture==Gesture::Up||gesture==Gesture::Down) {
#if HAS_HMS_UI
    int count=s.hmsCount+(s.printError?1:0);
    if(v.page==3) v.alertOffset=std::max(0,std::min(std::max(0,count-2),v.alertOffset+(gesture==Gesture::Up?2:-2)));
#endif
    return P4Action::None;
  }
  if(p.y<68) {
    if(clockStandbyContains(p)) return P4Action::ClockStandby;
    if(p.x>=SETTINGS_X-13&&p.x<W) v.page=4;
    else if(p.x>=DETAILS_X&&p.x<DETAILS_X+DETAILS_W&&p.y>=DETAILS_Y&&p.y<DETAILS_Y+DETAILS_H)v.page=v.page>=0?-1:0;
    else if(p.x<790&&v.page<0)return P4Action::NextPrinter;
    return P4Action::None;
  }
  if(v.page>=0) {
    if(v.page<4&&p.y>=TAB_Y&&p.y<TAB_Y+TAB_H&&p.x>=40&&p.x<1000) { v.page=(p.x-40)/240; v.alertOffset=0; }
    else if(v.page==1&&p.y>=155&&p.y<210&&p.x>850&&pages) {v.amsPage=(v.amsPage+pages+(p.x<920?-1:1))%pages;v.amsManual=true;}
  }
  else if(imageContains(p)) {
    v.showCamera=!v.showCamera; v.cameraChosen=true;
  }
  else if(homeAmsContains(p) && pages) {
    if (p.y < AMS_Y+40 && p.x > 870) v.amsPage=(v.amsPage+pages+(p.x<936?-1:1))%pages;
    else v.page=1;
    v.amsManual=true;
  }
  return P4Action::None;
}
void drawP4Dashboard(lgfx::LovyanGFX& g,const PrinterSlot& p,const P4DashboardView& v,time_t now,const char* deviceIp,bool networkOnline,uint32_t progressPhase) {
  Canvas cv(g); g.fillScreen(BG); g.setTextWrap(false);
  header(cv,p,v,now,deviceIp);
  if(v.page<0) { printerPanel(cv,p,v,now); job(cv,p,now,networkOnline,progressPhase); ams(cv,p.state,v.amsPage,CONTENT,AMS_Y,RIGHT-CONTENT,false); }
  else details(cv,p,v,now,deviceIp,networkOnline);
  g.setTextSize(1); g.setFont(nullptr);
}

namespace {
struct ClockPrintStatus {
  bool active = false;
  bool progressKnown = false;
  uint8_t progress = 0;
  bool remainingKnown = false;
  uint16_t remaining = 0;
  int32_t finishMinute = 0;
  int8_t gcodeState = 0;
  bool operator==(const ClockPrintStatus& other) const {
    return active == other.active && progressKnown == other.progressKnown &&
           progress == other.progress && remainingKnown == other.remainingKnown &&
           remaining == other.remaining && finishMinute == other.finishMinute &&
           gcodeState == other.gcodeState;
  }
};
ClockPrintStatus previousClockPrintStatus;
}

void resetP4ClockPrintStatus() {
  previousClockPrintStatus = {};
}

void drawP4ClockPrintStatus(lgfx::LovyanGFX& g,const PrinterSlot& printer,time_t now) {
  const auto& state=printer.state;
  ClockPrintStatus next;
  next.active=state.connected && !state.awaitingPrintStatus && state.printing;
  next.progressKnown=known(state,P4_PROGRESS);
  next.progress=next.progressKnown?std::min<unsigned>(100,state.progress):0;
  next.remainingKnown=known(state,P4_REMAINING);
  next.remaining=state.remainingMinutes;
  next.finishMinute=(next.remainingKnown && now>1700000000)
    ? int32_t((now+state.remainingMinutes*60)/60) : 0;
  next.gcodeState=state.gcodeStateId;
  if(next==previousClockPrintStatus) return;
  const bool hadStatus=previousClockPrintStatus.active;
  previousClockPrintStatus=next;
  if(!hadStatus&&!next.active) return;

  constexpr int cardX=152,cardY=405,cardW=720,cardH=112;
  g.fillRoundRect(cardX,cardY,cardW,cardH,18,BG);
  if(!next.active) return;
  g.fillRoundRect(cardX,cardY,cardW,cardH,18,SURFACE);
  Canvas cv(g);
  char progress[GAUGE_LABEL_LEN + 8];
  if(next.progressKnown) snprintf(progress,sizeof(progress),"%s %u%%",progressLabel(),next.progress);
  else snprintf(progress,sizeof(progress),"%s --",progressLabel());
  char finish[64]={};
  if(next.finishMinute) {
    const time_t stamp=time_t(next.finishMinute)*60;
    char clock[16];
    dashboardTime(clock, sizeof(clock), stamp);
    snprintf(finish, sizeof(finish), tr(msg::ClockFinish), clock);
  } else if(next.remainingKnown) {
    char durationText[32]={};
    duration(durationText,sizeof(durationText),next.remaining);
    snprintf(finish,sizeof(finish),tr(msg::ClockRemaining),durationText);
  } else {
    snprintf(finish,sizeof(finish),tr(msg::ClockFinish),"--:--");
  }
  cv.text(progress,180,437,300,FG,FONT_P4_CN_SMALL,1,SURFACE,true);
  cv.text(finish,500,437,344,FG,FONT_P4_CN_SMALL,1,SURFACE,true);
  const uint16_t color=state.gcodeStateId==GCODE_PAUSE
    ? ORANGE : dispSettings.statusOkColor;
  drawP4Progress(g,182,477,660,next.progress,0,color);
}
#endif

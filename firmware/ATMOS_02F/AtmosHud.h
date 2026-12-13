#pragma once
#include <math.h>
#include <algorithm>
#include <Preferences.h>
#include "EnvironmentSensors.h"
#include "AirFeedback.h"
#include "ChannelOptions.h"
#include "ChannelOptionArt.h"
#include "HudArt.h"
#include "TelemetryArt.h"
#include "VentArt.h"
#include "ShutdownArt.h"

struct HudLight { uint16_t raw; bool valid; };
constexpr uint16_t CO2_GREEN_PPM=1300, CO2_ORANGE_PPM=2000, CO2_ALERT_PPM=3000;
constexpr uint16_t CO2_REARM_PPM=2800;
enum class AirCause : uint8_t { Co2, Voc, Nox };
// Menu order. The previous firmware stored all-on as 0 and all-off as 1.
enum class LedGroup : uint8_t { All, Side, Rear, Off };
constexpr uint8_t ledStorageCode[] = {0, 2, 3, 1};
constexpr LedGroup storedLedGroups[] = {LedGroup::All, LedGroup::Off, LedGroup::Side, LedGroup::Rear};
struct GasIndexAlert {
  int green,orange,red;
  int index=0;
  bool latched=false,timing=false;
  uint32_t since=0,lastSample=0;
  // Returns true once per qualified event. A missing sample breaks continuity.
  bool observe(int value,uint32_t at){
    if(!value){index=0;timing=false;return false;}
    if(index && at==lastSample)return false;
    if(!index || uint32_t(at-lastSample)>2000)timing=false;
    index=value;lastSample=at;
    if(latched ? value>=orange : value<red){timing=false;return false;}
    if(!timing){timing=true;since=at;return false;}
    if(uint32_t(at-since)<30000)return false;
    timing=false;latched=!latched;return latched;
  }
  float severity() const{
    if(!index)return -1;
    if(index<=green)return 0;
    if(index<=orange)return float(index-green)/(orange-green);
    return 1.f+std::min(1.f,float(index-orange)/(red-orange));
  }
};
// The divider approaches full scale in darkness.
inline uint8_t relativeLightPercent(uint16_t raw) {
  return ((4095u - std::min<unsigned>(raw, 4095u)) * 100u + 2047u) / 4095u;
}

struct EnvironmentValues {
  float value[6];
  static EnvironmentValues read(const EnvironmentSensors& e, HudLight light) {
    return {{e.scd.valid ? float(e.scd.co2Ppm) : NAN,
             e.sht.valid ? e.sht.temperatureC : NAN, e.sht.valid ? e.sht.humidityRh : NAN,
             e.sgp.valid && e.sgp.vocIndex ? float(e.sgp.vocIndex) : NAN,
             e.sgp.valid && e.sgp.noxIndex ? float(e.sgp.noxIndex) : NAN,
             light.valid ? float(relativeLightPercent(light.raw)) : NAN}};
  }
};

// Snapshots are aligned to elapsed time, even when a sample or entire interval is missed.
template<unsigned N, uint32_t Interval> struct EnvironmentHistory {
  EnvironmentValues slots[N];
  uint32_t last;
  unsigned head;
  void begin(uint32_t now) {
    last=now-Interval; head=N-1;
    for (auto& s:slots) for(float& v:s.value) v=NAN;
  }
  void record(uint32_t now,const EnvironmentValues& values) {
    uint32_t steps=(now-last)/Interval;
    if(!steps)return;
    last+=steps*Interval;
    if(steps>=N) { for(auto& s:slots) for(float& v:s.value)v=NAN; }
    else for(unsigned i=1;i<steps;++i) for(float& v:slots[(head+i)%N].value)v=NAN;
    head=(head+steps%N)%N;
    slots[head]=values;
  }
  float ago(unsigned steps,unsigned channel) const {return slots[(head+N-steps)%N].value[channel];}
};

class AtmosHud {
 public:
  static constexpr uint8_t pageCount=7;
  uint8_t page=0,language=0,theme=0;
  bool settings=false;
  bool tipsEnabled=true;
  LedGroup ledGroup=LedGroup::All;
  AirTips tips;
  VentComparison comparison;
  ChannelOptions channelOptions[6], draft;
  unsigned optionRow=0;
  bool saveFailed=false;
  unsigned lastAnimationFrames=0;
  EnvironmentHistory<61,60000> minutes;
  EnvironmentHistory<61,5000> fiveSeconds;
  void begin(uint32_t now) {
    page=0; settings=false; lastAnimationFrames=0;
    comparison={};tips={};interactionAt=lastTipUpdate=now;
    ventVisible=ventLatched=false;
    ventPpm=0;
    ventSequence=0; ventSampleAt=now;
    vocAlert={150,250,400};noxAlert={20,150,300};
    pendingAlerts=0;alertNumber=0;popupCause=AirCause::Co2;
    minutes.begin(now); fiveSeconds.begin(now);
    Preferences prefs; uint8_t style=0;
    for(auto& option:channelOptions) option={};
    if(prefs.begin("atmos-ui",true)){
      style=prefs.getUChar("style",0);
      for(unsigned c=0;c<6;++c){
        char key[]="channel0";key[7]+=c;
        ChannelOptions saved;
        const size_t length=prefs.getBytesLength(key);
        // Older profiles end immediately before the chart duration.
        if((length==sizeof(saved) || length==offsetof(ChannelOptions,minutes)) &&
           prefs.getBytes(key,&saved,length)==length && saved.valid(c))
          channelOptions[c]=saved;
      }
      prefs.end();
    }
    restoreStyle(style);
    invalidate();
  }
  void record(uint32_t now,const EnvironmentValues& values) {
    minutes.record(now,values); fiveSeconds.record(now,values);
  }
  bool ventilationPopupVisible() const {return ventVisible;}
  bool ventilationAlertActive() const {return ventLatched || (vocAlert.latched && vocAlert.index) || (noxAlert.latched && noxAlert.index);}
  uint32_t alertNumber=0;
  AirCause popupCause=AirCause::Co2;
  const GasIndexAlert& gasAlert(AirCause cause) const {
    return cause==AirCause::Voc ? vocAlert : noxAlert;
  }
  float severityFor(AirCause cause) const {
    if(cause!=AirCause::Co2)return gasAlert(cause).severity();
    if(!ventPpm)return -1;
    return ventPpm<=CO2_ORANGE_PPM
      ? float(std::max(ventPpm,CO2_GREEN_PPM)-CO2_GREEN_PPM)/(CO2_ORANGE_PPM-CO2_GREEN_PPM)
      : 1.f+std::min(1.f,float(ventPpm-CO2_ORANGE_PPM)/(CO2_ALERT_PPM-CO2_ORANGE_PPM));
  }
  AirCause leadingCause() const {
    AirCause lead=AirCause::Co2;
    for(AirCause candidate : {AirCause::Voc,AirCause::Nox})
      if(severityFor(candidate)>severityFor(lead))lead=candidate;
    return lead;
  }
  float airSeverity() const {
    return severityFor(leadingCause());
  }
  bool airPulsing() const {
    return ventPpm>=CO2_ALERT_PPM || (vocAlert.latched && vocAlert.index>=vocAlert.red) ||
           (noxAlert.latched && noxAlert.index>=noxAlert.red);
  }
  uint32_t ventilationStartedAt() const {return ventShownAt;}
  void updateVentilation(uint32_t now,const Co2Reading& sample,bool measuring,const GasReading& gas) {
    const bool stale=uint32_t(now-ventSampleAt)>12000;
    if(ventVisible && uint32_t(now-ventShownAt)>=8000)dismissVentilation();
    if(!measuring || !sample.valid || stale){ventLatched=false;ventPpm=0;}
    const bool newReading=measuring && sample.valid && sample.sequence!=ventSequence;
    if(newReading){
      ventSequence=sample.sequence;ventSampleAt=now;ventPpm=sample.co2Ppm;
      if(ventPpm<=CO2_REARM_PPM)ventLatched=false;
      if(ventPpm>=CO2_ALERT_PPM && !ventLatched){
        ventLatched=true;pendingAlerts|=1;
        if(ventVisible && popupCause!=AirCause::Co2){
          dismissVentilation();
        }
      }
    }
    comparison.observe(now,newReading,ventPpm);
    bool fresh=measuring && gas.valid && uint32_t(now-gas.sampledAt)<=2000;
    if(vocAlert.observe(fresh?gas.vocIndex:0,gas.sampledAt))pendingAlerts|=2;
    if(noxAlert.observe(fresh && gas.noxValid?gas.noxIndex:0,gas.sampledAt))pendingAlerts|=4;
    if(!measuring){vocAlert.latched=noxAlert.latched=false;}
    unsigned active=(ventLatched?1:0)|(vocAlert.latched && vocAlert.index?2:0)|(noxAlert.latched && noxAlert.index?4:0);
    pendingAlerts&=active;
    if(ventVisible && !(active&(1u<<unsigned(popupCause))))dismissVentilation();
    if(!ventVisible && pendingAlerts){
      popupCause=(pendingAlerts&1)?AirCause::Co2:(pendingAlerts&2)?AirCause::Voc:AirCause::Nox;
      pendingAlerts&=~(1u<<unsigned(popupCause));
      ventVisible=true;ventShownAt=now;++alertNumber;invalidate();
      tips.visible=-1;tips.delivered=unsigned(popupCause);tips.recovering=false;
      tips.cooling=true;tips.shownAt=now;
    }
  }
  void userInput(){interactionAt=millis();tips.visible=-1;}
  void updateAirTips(uint32_t now,bool measuring,bool screenFree){
    const float levels[]={severityFor(AirCause::Co2),vocAlert.severity(),noxAlert.severity()};
    const int lead=int(leadingCause());
    const int elevated=measuring && levels[lead]>=1 && levels[lead]<2 ? lead : -1;
    const int shown=tips.visible;
    if(uint32_t(now-lastTipUpdate)>2000){tips.candidate=-1;tips.recovering=false;}
    lastTipUpdate=now;
    const bool recovered=measuring && tips.delivered>=0 && levels[tips.delivered]==0;
    tips.update(now,elevated,recovered,tipsEnabled && measuring && screenFree && !settings &&
                !moving && !ventVisible && !ventilationAlertActive() &&
                comparison.state!=VentComparison::Running && uint32_t(now-interactionAt)>=15000);
    if(shown!=tips.visible)dirty=true;
  }
  void move(int step) {
    userInput();
    if(ventVisible){dismissVentilation();return;}
    if(settings){
      const int count=exitRow()+2;
      optionRow=(int(optionRow)+count+step)%count;
      invalidate();
      return;
    }
    page=(page+pageCount+step)%pageCount;
    direction=step; moving=true; startPending=true; pendingBand=30;
  }
  bool comparisonRow(unsigned row) const {return page==1 && row==ChannelOptions::Count;}
  unsigned exitRow() const {return page ? ChannelOptions::Count+(page==1) : 4;}
  void leaveSettings(bool save){
    if(!settings)return;
    const bool writeChannel=page && memcmp(&draft,&channelOptions[page-1],sizeof(draft));
    const uint8_t style=styleByte();
    if(save && (writeChannel || (!page && style!=originalStyle))){
      Preferences prefs;
      if(!prefs.begin("atmos-ui",false)){saveFailed=true;invalidate();return;}
      bool ok;
      if(page){
        char key[]="channel0";key[7]+=page-1;
        ok=prefs.putBytes(key,&draft,sizeof(draft))==sizeof(draft);
      }else ok=prefs.putUChar("style",style)==sizeof(style);
      prefs.end();
      if(!ok){saveFailed=true;invalidate();return;}
      if(page)channelOptions[page-1]=draft;
    }
    if(!save && !page)restoreStyle(originalStyle);
    settings=false;saveFailed=false;invalidate();
  }
  void toggleSettings(){
    userInput();
    if(ventVisible){
      dismissVentilation();
      if(settings)return;
    }
    if(settings){leaveSettings(optionRow!=exitRow());return;}
    if(page)draft=channelOptions[page-1];
    originalStyle=styleByte();
    optionRow=0;saveFailed=false;settings=true;invalidate();
  }
  void editOption(int step){
    if(comparisonRow(optionRow)){
      if(step>0 && ventPpm && uint32_t(millis()-ventSampleAt)<=12000){
        comparison.start(millis(),ventPpm);
        if(!memcmp(&draft,&channelOptions[0],sizeof(draft)))leaveSettings(false);
      }
      invalidate();return;
    }
    if(optionRow>=exitRow()){
      if(step>0)leaveSettings(optionRow!=exitRow());
      return;
    }
    if(!page){
      if(optionRow==2)tipsEnabled=!tipsEnabled;
      else if(optionRow==3)ledGroup=LedGroup((int(ledGroup)+step+4)%4);
      else{
        uint8_t& choice=optionRow==0 ? language : theme;
        choice=(choice+step+3)%3;
      }
      saveFailed=false;invalidate();return;
    }
    draft.adjust(page-1,optionRow,step);saveFailed=false;invalidate();
  }
  void resetOption(){
    if(!settings || !page || ventVisible || optionRow>=exitRow())return;
    if(optionRow==ChannelOptions::Offset) draft.offset=0;
    if(optionRow==ChannelOptions::Reference || optionRow==ChannelOptions::Preset) draft.reference=ChannelOptions::noReference;
    if(optionRow==ChannelOptions::Style) draft.bars=0;
    if(optionRow==ChannelOptions::Window) draft.minutes=60;
    saveFailed=false;invalidate();
  }
  void optionText(unsigned row,char* out,size_t n) const {
    const unsigned c=page-1;
    if(row==ChannelOptions::Style){snprintf(out,n,"%s",draft.bars?"BAR":"LINE");return;}
    if(row==ChannelOptions::Window){snprintf(out,n,"%d min",int(draft.minutes));return;}
    if(row!=ChannelOptions::Offset && draft.reference==ChannelOptions::noReference){snprintf(out,n,"OFF");return;}
    if(row==ChannelOptions::Preset){
      const auto& choices=ChannelOptions::presets[c];
      if(std::find(choices,choices+3,draft.reference)==choices+3){snprintf(out,n,"CUSTOM");return;}
    }
    const bool offset=row==ChannelOptions::Offset;
    const float value=offset ? draft.offset*channelSpecs[c].offsetStep : draft.reference*channelSpecs[c].referenceStep;
    snprintf(out,n,offset?"%+.*f %s":"%.*f %s",offset?decimal(c):0,value,
             offset && (c==2 || c==5) ? "pp" : units[c]);
  }
  const uint16_t* colors() const {
    static const uint16_t palettes[][4]={{0,0xf942,0xf79d,0xfe83},{0,0x370b,0xefde,0xafbb},{0,0xffff,0xbebc,0x4f9f},{0,0xb882,0xffff,0xf965}};
    return palettes[ventVisible?3:theme];
  }
  bool motionActive() const {return moving || (lastPose==28 && pendingBand<30);}
  int pageDirection() const { return direction; }
  void invalidate(){moving=false;startPending=false;lastPose=-1;dirty=true;force=true;pendingBand=30;}
  static constexpr int shutterFrames=ShutdownArt::lastPose;
  void beginShutter(const EnvironmentValues& values){
    compose(values);
    memcpy(previous,frame,bytes);
    moving=startPending=false;pendingBand=30;
  }
  template<class Display> void drawStartup(Display& tft,unsigned pose){
    memset(frame,0,bytes);
    unpackShutterBands(pose,7,26);
    stampShutter(12,13,216,36,ShutdownArt::bootWordmark);
    segment(12,213,150,213,1);segment(150,213,157,206,1);segment(157,206,227,206,1);
    text(12,219,"02F",10,3);text(51,223,"ENVIRONMENT MONITOR",6,2);
    if(pose<10){
      // Bring the HUD up through a fine ordered fade after the panels separate.
      static constexpr uint8_t rank[]={0,5,2,7,6,1,8,3,4,9};
      uint8_t masks[10]={};
      for(int i=0;i<10;++i)for(int p=0;p<4;++p)
        if(rank[(i+p)%10]<pose)masks[i]|=0xc0>>(2*p);
      for(int y=0;y<240;++y)for(int x=0;x<60;++x){
        const int i=y*60+x;
        const uint8_t keep=masks[(4*x+3*y)%10];
        frame[i]=(frame[i]&keep)|(previous[i]&~keep);
      }
    }
    for(int band=0;band<30;++band)flushBand(tft,band);
    force=false;
  }
  template<class Display> void drawShutter(Display& tft,unsigned pose,uint16_t remaining,bool closing){
    if(!pose)memcpy(frame,previous,bytes);
    else {
      unpackShutterBands(pose,0,30);
      const uint8_t x[]={14,46,88,103};
      const uint16_t place[]={1000,100,10,1};
      for(int i=0;i<4;++i){
        const int digit=remaining/place[i]%10;
        if(i<2)stampShutter(x[i],19,28,29,ShutdownArt::whole+digit*(28/4)*29);
        else stampShutter(x[i],31,12,17,ShutdownArt::fraction+digit*(12/4)*17);
      }
      stampShutter(180,0,56,56,ShutdownArt::dial+((remaining+24)/25)*(56/4)*56);
      if(!closing){
        memset(frame+218*60,0,22*60);
        text(12,220,"RESUMING",10,2);
      }
      // Dissolve the measurement page only in the unprinted centre as the pieces arrive.
      if(pose<8)for(int y=58;y<206;++y)for(int x=0;x<60;++x){
        const int i=y*60+x;
        if(!frame[i] && ((x+3*y)&7)>=int(pose))frame[i]=previous[i];
      }
    }
    for(int band=0;band<30;++band)flushBand(tft,band);
    force=false;
  }
  template<class Display> bool update(Display& tft,uint32_t now,const EnvironmentValues& values){
    if(startPending && moving){
      memcpy(previous,sent,sizeof(sent));
      compose(values);memcpy(destination,frame,sizeof(frame));
      started=now;lastPose=-1;drawnPoses=0;startPending=false;
    }
    if(pendingBand==30){
      if(moving){
        int pose=int(std::min<uint32_t>(28,uint32_t(now-started)*30/1000));
        if(pose==lastPose)return true;
        lastPose=pose;++drawnPoses;
        if(pose==28){memcpy(frame,destination,sizeof(frame));moving=false;lastAnimationFrames=drawnPoses;lastRefresh=now;}
        else transition(uint32_t(now-started)*.03f);
      }else{
        if(!dirty && uint32_t(now-lastRefresh)<250)return true;
        compose(values);dirty=false;lastRefresh=now;lastPose=-1;
      }
      pendingBand=0;
    }
    uint32_t transferStart=micros();unsigned sentBands=0;
    while(pendingBand<30){
      flushBand(tft,pendingBand++);
      ++sentBands;
      if((!motionActive() && sentBands>=12) || uint32_t(micros()-transferStart)>=7000)break;
    }
    if(pendingBand<30)return false;
    force=false;return true;
  }
 private:
  uint32_t interactionAt=0,lastTipUpdate=0;
  uint8_t styleByte() const {return language*3+theme+(tipsEnabled?0:16)+(ledStorageCode[unsigned(ledGroup)]<<5);}
  void restoreStyle(uint8_t style){
    ledGroup=storedLedGroups[(style>>5)&3];
    tipsEnabled=!(style&16);
    language=(style&15)/3%3;theme=(style&15)%3;
  }
  void unpackShutterBands(unsigned pose,int first,int end){
    const auto* map=ShutdownArt::maps[pose];
    for(int tile=first*15;tile<end*15;++tile){
      const uint8_t* src=ShutdownArt::blocks+32u*map[tile];
      uint8_t* dst=frame+(tile/15)*8*60+(tile%15)*4;
      for(int y=0;y<8;++y)memcpy(dst+y*60,src+y*4,4);
    }
  }
  void stampShutter(int x,int y,int w,int h,const uint8_t* src){
    for(int j=0;j<h;++j){
      uint8_t* row=frame+(y+j)*60;
      if(!(x%4))memcpy(row+x/4,src,w/4);
      else for(int i=0;i<w;++i){
        const unsigned shift=6-2*((x+i)%4);
        const unsigned ink=(src[i/4]>>(6-2*(i%4)))&3;
        auto& b=row[(x+i)/4];b=(b&~(3u<<shift))|(ink<<shift);
      }
      src+=w/4;
    }
  }
  uint8_t originalStyle=0;
  GasIndexAlert vocAlert{150,250,400},noxAlert{20,150,300};
  uint8_t pendingAlerts=0;
  bool ventVisible=false,ventLatched=false;
  uint16_t ventPpm=0;
  uint32_t ventSequence=0,ventSampleAt=0,ventShownAt=0;
  void dismissVentilation(){
    if(ventVisible){ventVisible=false;invalidate();}
  }
  static constexpr size_t bytes=240*240/4;
  uint8_t frame[bytes],sent[bytes]{},previous[bytes],destination[bytes];
  uint16_t block[240*8];
  uint16_t expanded[256][4];
  int expandedTheme=-1;
  bool dirty=true,force=true,moving=false,startPending=false;
  int direction=1,lastPose=-1,pendingBand=30;
  unsigned drawnPoses=0;
  uint32_t started=0,lastRefresh=0;
  static constexpr const char* units[6]={"ppm","\xb0""C","%RH","idx","idx","%"};
  static const uint8_t* maskGlyph(char c,int width){
    static const char chars[]="0123456789.-+ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz%\xb0/";
    const char* at=strchr(chars,c);
    return at?(width==6?TelemetryArt::tiny:TelemetryArt::medium)+(at-chars)*((width+7)/8)*(width==6?10:16):nullptr;
  }
  void pixel(int x,int y,uint8_t color){
    if(unsigned(x)>=240||unsigned(y)>=240)return;
    unsigned shift=6-2*(x&3);uint8_t& dest=frame[y*60+x/4];
    dest=(dest&~(3u<<shift))|(color<<shift);
  }
  void mask(int x,int y,int w,int h,const uint8_t* bits,uint8_t ink){
    if(!bits)return;
    for(int j=0;j<h;++j)for(int i=0;i<w;++i)
      if(bits[j*((w+7)/8)+i/8]&(128>>(i&7)))pixel(x+i,y+j,ink);
  }
  void text(int x,int y,const char* s,int width,uint8_t ink){
    for(;*s;++s,x+=width)mask(x,y,width,width==6?10:16,maskGlyph(*s,width),ink);
  }
  int digits(int x,int y,const char* value,bool big){
    const unsigned w=big?23:13,h=big?31:19,stride=(w+7)/8;
    for(;*value;++value){
      if(*value>='0'&&*value<='9'){
        mask(x,y,w,h,(big?TelemetryArt::big:TelemetryArt::compact)+(*value-'0')*stride*h,2);
        x+=w+(big?3:1);
      }else if(*value=='.'){
        int size=big?5:3;for(int j=0;j<size;++j)for(int i=0;i<size;++i)pixel(x+i,y+h-size+j,2);
        x+=size+2;
      }else{
        for(int i=0;i<int(w)-3;++i){pixel(x+i,y+h/2,2);pixel(x+i,y+h/2+1,2);}
        x+=w;
      }
    }
    return x;
  }
  static void format(char* s,size_t size,float v,int precision,bool sign=false){
    if(!isfinite(v)){snprintf(s,size,"--");return;}
    snprintf(s,size,sign?"%+.*f":"%.*f",precision,v);
  }
  static int decimal(unsigned c){return c==1||c==2?1:0;}
  struct Scale {float low,high;};
  float historyValue(unsigned c,const ChannelOptions& option,int ago) const {
    return option.adjusted(c,option.minutes==5 ? fiveSeconds.ago(ago,c) : minutes.ago(ago,c));
  }
  static int intervals(const ChannelOptions& option){return option.minutes==30 ? 30 : 60;}
  Scale scale(unsigned c,float v,const ChannelOptions& option) const {
    if(c==5)return {0,100};
    if(c==3 || c==4)return {0,500};
    static constexpr float lows[]={600,21,42}, highs[]={1000,25,50};
    static constexpr float steps[]={100,1,2};
    float low=lows[c], high=highs[c];
    if(isfinite(v)){low=fminf(low,v);high=fmaxf(high,v);}
    for(int i=1;i<=intervals(option);++i){float n=historyValue(c,option,i);if(isfinite(n)){low=fminf(low,n);high=fmaxf(high,n);}}
    return {floorf(low/steps[c])*steps[c],ceilf(high/steps[c])*steps[c]};
  }
  static void unpack(uint8_t* target,size_t n,const uint8_t* runs){
    while(n){uint8_t len=*runs++;memset(target,*runs++,len);target+=len;n-=len;}
  }
  void segment(int x,int y,int tx,int ty,uint8_t ink){
    int dx=abs(tx-x),sx=x<tx?1:-1,dy=-abs(ty-y),sy=y<ty?1:-1,err=dx+dy;
    for(;;){pixel(x,y,ink);if(x==tx&&y==ty)return;int e2=2*err;
      if(e2>=dy){err+=dy;x+=sx;}if(e2<=dx){err+=dx;y+=sy;}}
  }
  void summary(const EnvironmentValues& values){
    static const unsigned channels[]={0,5,1,2,3,4};
    for(int cell=0;cell<6;++cell){
      unsigned c=channels[cell];float v=channelOptions[c].adjusted(c,values.value[c]);Scale s=scale(c,v,channelOptions[c]);
      char number[16];format(number,sizeof(number),v,decimal(c));
      int x=12+(cell%2)*117,y=54+(cell/2)*52;
      int end=digits(x,y+17,number,false);
      text(end+2,y+26,units[c],6,3);
      int fill=isfinite(v)?lroundf(16*(v-s.low)/(s.high-s.low)):0;
      for(int i=0;i<16;++i){
        int col=x+i*6;
        if(i>=fill){pixel(col+2,y+41,2);continue;}
        for(int row=0;row<4;++row)for(int j=0;j<5;++j)pixel(col+j+(row<2),y+39+row,i==fill-1?3:1);
      }
    }
  }
  void detail(unsigned c,const EnvironmentValues& values){
    const auto& option=channelOptions[c];
    const float v=option.adjusted(c,values.value[c]);Scale s=scale(c,v,channelOptions[c]);char str[20];
    const float reference=option.reference*channelSpecs[c].referenceStep;
    if(option.reference!=ChannelOptions::noReference){
      s.low=fminf(s.low,reference);s.high=fmaxf(s.high,reference);
    }
    format(str,sizeof(str),v,decimal(c));digits(11,55,str,true);
    format(str,sizeof(str),v-option.adjusted(c,fiveSeconds.ago(60,c)),decimal(c),true);text(157,74,str,10,3);
    for(int j=0;j<3;++j){
      float mark=s.high-(s.high-s.low)*j/2;int y=127+j*29;
      format(str,sizeof(str),mark,mark!=floorf(mark)?1:0);text(38-int(strlen(str))*6,y-5,str,6,2);
      for(int x=43;x<=208;x+=9)pixel(x,y,2);
    }
    if(option.minutes!=60){
      // The default hour labels are part of the static plate.
      for(int y=104;y<118;++y){segment(14,y,84,y,1);segment(177,y,232,y,0);}
      snprintf(str,sizeof(str),"%d MIN",int(option.minutes));text(16,106,str,6,2);
      text(184,106,option.minutes==5?"5 s":"1 min",6,2);
      for(int y=192;y<205;++y){segment(38,y,78,y,0);segment(107,y,148,y,0);}
      snprintf(str,sizeof(str),"-%dm",int(option.minutes));text(43,193,str,6,2);
      text(111,193,option.minutes==5?"-150s":"-15m",6,2);
    }
    plot(c,option,v,s,43,127,165,58,true);
    if(c==0 && comparison.state!=VentComparison::Idle){
      const uint32_t age=millis()-comparison.started,span=uint32_t(option.minutes)*60000;
      if(comparison.markStart && age<=span){
        int x=208-int(uint64_t(age)*165/span);
        for(int y=127;y<=185;y+=5)segment(x,y,x,y+1,3);
      }
      memset(frame+208*60,0,32*60);
      feedback(10,208,comparison.state==VentComparison::Running ? ChannelOptionArt::Running :
               comparison.state==VentComparison::Complete ? ChannelOptionArt::Result : ChannelOptionArt::Missing,2);
      char result[40];
      if(comparison.state==VentComparison::Complete){
        snprintf(result,sizeof(result),"%u / %u ppm   %+d ppm",unsigned(comparison.before),unsigned(comparison.after),
                 int(comparison.after)-int(comparison.before));
      }else{
        const unsigned left=age<VentComparison::duration?(VentComparison::duration-age+999)/1000:0;
        if(comparison.state==VentComparison::Running)
          snprintf(result,sizeof(result),"%u ppm   %u min %02u s",unsigned(comparison.before),left/60,left%60);
        else snprintf(result,sizeof(result),"%u / -- ppm",unsigned(comparison.before));
      }
      text(11,227,result,6,3);
    }
  }
  ChannelOptionArt::Feedback comparisonAction() const {
    if(comparison.state==VentComparison::Running)return ChannelOptionArt::Running;
    if(!ventPpm)return ChannelOptionArt::Waiting;
    return comparison.state==VentComparison::Idle ? ChannelOptionArt::Start : ChannelOptionArt::Again;
  }
  void feedback(int x,int y,ChannelOptionArt::Feedback label,uint8_t ink){
    mask(x,y,216,18,ChannelOptionArt::feedback[language][label],ink);
  }
  void plot(unsigned c,const ChannelOptions& option,float current,Scale range,int x,int y,int width,int height,bool full){
    const int bottom=y+height;
    auto level=[&](float n){return bottom-lroundf((n-range.low)*height/(range.high-range.low));};
    if(option.reference!=ChannelOptions::noReference){
      const int mark=level(option.reference*channelSpecs[c].referenceStep);
      if(mark>=y && mark<=bottom)for(int i=0;i<width;i+=6)segment(x+i,mark,x+i+2,mark,3);
    }
    int prevX=-1,prevY=0;
    const int count=intervals(option);
    for(int i=0;i<=count;++i){
      float n=i==count?current:historyValue(c,option,count-i);
      if(!isfinite(n)){prevX=-1;continue;}
      int px=x+(i*width+count/2)/count,py=level(n);
      if(option.bars)segment(px,py,px,bottom,1);
      else {
        if(full && i%3==0)for(int g=py+5;g<bottom;g+=4)pixel(px,g,1);
        if(prevX>=0){segment(prevX,prevY,px,py,1);if(full)segment(prevX,prevY+1,px,py+1,1);}
      }
      pixel(px,py,1);prevX=px;prevY=py;
      if(i==count){
        for(int j=-1;j<=1;++j)segment(px-1,py+j,px+1,py+j,3);
        if(full)for(int j=0;j<5;++j)for(int k=-j/2;k<=j/2;++k)pixel(216+j,py+k,3);
      }
    }
  }
  void settingsScreen(const EnvironmentValues& values){
    unpack(frame,bytes,TelemetryArt::pages[language][page]);
    memset(frame+45*60,0,bytes-45*60);
    const unsigned c=page ? page-1 : 0;
    char str[32];
    for(int y=0;y<11;++y)segment(60,y,235,y,0);
    text(62,1,"OPTIONS",6,2);
    const unsigned count=exitRow()+2;
    const unsigned first=optionRow>=5 ? optionRow-4 : 0;
    snprintf(str,sizeof(str),"%u/%u",optionRow+1,count);text(177,1,str,6,3);
    for(unsigned row=first;row<std::min(first+5,count);++row){
      const int y=51+(row-first)*22;
      const uint8_t ink=row==optionRow?3:2;
      if(row==optionRow){segment(5,y,5,y+13,1);segment(6,y,6,y+13,1);}
      if(row>=exitRow()){
        mask(12,y,96,18,ChannelOptionArt::actions[language][row-exitRow()],ink);
        segment(216,y+3,221,y+8,ink);segment(221,y+8,216,y+13,ink);
        continue;
      }
      if(comparisonRow(row)){
        feedback(12,y,ChannelOptionArt::Compare,ink);
        feedback(135,y,comparisonAction(),ink);continue;
      }
      if(!page && (row==2 || row==3)){
        if(row==2){
          feedback(12,y,ChannelOptionArt::Tips,ink);
          feedback(135,y,tipsEnabled?ChannelOptionArt::On:ChannelOptionArt::Off,ink);
        }else{
          text(12,y,"WS2812 LED",10,ink);
          mask(135,y,100,18,ChannelOptionArt::ledGroups[language][unsigned(ledGroup)],ink);
        }
        continue;
      }
      const unsigned label=page?(row==0?c:5+row):10+row;
      mask(12,y,120,18,ChannelOptionArt::lines[language][label],ink);
      if(page && row==ChannelOptions::Window){
        snprintf(str,sizeof(str),"%d",int(draft.minutes));
        text(135,y,str,10,ink);
        mask(138+10*strlen(str),y,100,18,ChannelOptionArt::values[language][4],ink);
        continue;
      }
      int translated=-1;
      if(!page)translated=row==0?5+language:8+theme;
      else {
        optionText(row,str,sizeof(str));
        if(!strcmp(str,"OFF"))translated=0;
        if(!strcmp(str,"CUSTOM"))translated=1;
        if(row==ChannelOptions::Preset){
          for(int i=0;i<3;++i)if(draft.reference==ChannelOptions::presets[c][i])
            translated=(c==0 || c==3 || c==4 ? 11 : 14)+i;
        }
        if(row==ChannelOptions::Style)translated=2+draft.bars;
      }
      if(translated>=0)mask(135,y,100,18,ChannelOptionArt::values[language][translated],ink);
      else text(135,y,str,10,ink);
    }
    const int top=163;
    segment(12,top,225,top,1);
    const bool action=optionRow>=exitRow();
    unsigned hint;
    if(action)hint=optionRow==exitRow()?7:8;
    else if(!page)hint=optionRow==0?9:10;
    else if(optionRow==ChannelOptions::Preset)hint=c==0 || c==3 || c==4 ? 2:3;
    else hint=std::min(optionRow,1u);
    const bool chart=page && (optionRow==ChannelOptions::Window || optionRow==ChannelOptions::Style);
    if(chart)hint=4;
    if(comparisonRow(optionRow))feedback(12,171,ChannelOptionArt::CompareHelp,2);
    else if(!page && optionRow==2)feedback(12,171,ChannelOptionArt::TipsHelp,2);
    else if(!page && optionRow==3)feedback(12,171,ChannelOptionArt::LedHelp,2);
    else mask(12,171,216,18,ChannelOptionArt::help[language][hint],2);
    if(comparisonRow(optionRow)){
      if(ventPpm){snprintf(str,sizeof(str),"%u ppm",unsigned(ventPpm));text(13,194,str,10,3);}
    }else if(!action && page){
      const float raw=values.value[c],current=draft.adjusted(c,raw);
      if(chart){
        auto range=scale(c,current,draft);
        if(draft.reference!=ChannelOptions::noReference){
          const float ref=draft.reference*channelSpecs[c].referenceStep;
          range.low=fminf(range.low,ref);range.high=fmaxf(range.high,ref);
        }
        plot(c,draft,current,range,13,191,208,21,false);
      } else if(optionRow==ChannelOptions::Preset){
        const auto& levels=ChannelOptions::presets[c];
        snprintf(str,sizeof(str),"%.0f / %.0f / %.0f %s",levels[0]*channelSpecs[c].referenceStep,
                 levels[1]*channelSpecs[c].referenceStep,levels[2]*channelSpecs[c].referenceStep,units[c]);
        text(13,194,str,10,3);
      } else {
        char first[12],second[16];
        format(first,sizeof(first),optionRow==0?raw:current,decimal(c));
        if(optionRow==0)format(second,sizeof(second),current,decimal(c));
        else if(draft.reference==ChannelOptions::noReference)snprintf(second,sizeof(second),"--");
        else format(second,sizeof(second),draft.reference*channelSpecs[c].referenceStep,0);
        snprintf(str,sizeof(str),"%s / %s %s",first,second,units[c]);text(13,194,str,10,3);
      }
    }else if(!action && !page && optionRow==1){
      for(int i=0;i<4;++i){int x=12+27*i;for(int j=0;j<13;++j)segment(x,193+j,x+22,193+j,i);segment(x,207,x+22,207,2);}
    }
    if(saveFailed)text(12,194,"SAVE FAILED",10,3);
    mask(12,219,216,18,ChannelOptionArt::help[language][action || comparisonRow(optionRow)?6:5],2);
  }
  void compose(const EnvironmentValues& v){
    if(settings)settingsScreen(v);
    else{
      unpack(frame,bytes,TelemetryArt::pages[language][page]);
      if(page==0)summary(v);else detail(page-1,v);
    }
    if(ventVisible)drawVentilation(v.value[popupCause==AirCause::Co2?0:popupCause==AirCause::Voc?3:4]);
    else if(!settings && tips.visible>=0){
      for(int y=207;y<234;++y)segment(4,y,235,y,0);
      segment(5,210,8,207,3);segment(8,207,232,207,3);segment(5,210,5,231,3);
      feedback(12,214,ChannelOptionArt::Feedback(ChannelOptionArt::Co2Tip+tips.visible),2);
    }
  }
  void drawVentilation(float ppm){
    // Leave a faint outline of the current page around the popup on the prism.
    for(int y=0;y<240;++y){
      uint8_t keep=(y&1)?0x0c:0xc0;
      for(int x=0;x<60;++x)frame[y*60+x]&=keep;
    }
    const uint8_t* runs=VentArt::plates[3*unsigned(popupCause)+language];
    int left=0;uint8_t ink=0;
    for(int y=42;y<198;++y){
      uint8_t* row=frame+y*60+2;
      for(int x=0;x<56;){
        if(!left){left=*runs++;ink=*runs++;}
        int n=std::min(left,56-x);
        memset(row+x,ink,n);left-=n;x+=n;
      }
    }
    char reading[10];format(reading,sizeof(reading),ppm,0);
    int end=digits(22,113,reading,true);
    text(end+3,130,popupCause==AirCause::Co2?"ppm":"idx",6,3);
  }
  static float ease(float t){t=fmaxf(0,fminf(1,t));return t*t*(3-2*t);}
  void reveal(const uint8_t* source,int y,int h,float fraction,bool fromRight){
    int w=lroundf(240*fraction);
    if(!w)return;
    const int whole=w/4, remainder=w%4, x=fromRight?60-whole:0;
    for(int j=y;j<y+h;++j){
      int offset=j*60+x;
      if(whole)memcpy(frame+offset,source+offset,whole);
      if(remainder){
        int edge=offset+(fromRight?-1:whole);
        uint8_t mask=fromRight?((1u<<(2*remainder))-1u):(0xffu<<(8-2*remainder));
        frame[edge]=(frame[edge]&~mask)|(source[edge]&mask);
      }
    }
  }
  void illustration(int x,int y,unsigned w,unsigned h,const uint8_t* runs,int limit){
    unsigned left=0,byte=0;
    for(unsigned row=0;row<h;++row)for(unsigned col=0;col<w;col+=4){
      if(!left){left=*runs++;byte=*runs++;}--left;
      if(int(col)>=limit||!byte)continue;
      for(int i=0;i<4;++i){int c=byte>>(6-2*i)&3;if(c)pixel(x+col+i,y+row,c);}
    }
  }
  void transition(float f){
    memset(frame,0,bytes);
    if(f<6)for(int j=0;j<3;++j){
      const int ys[]={0,94,208,240};
      reveal(previous,ys[j],ys[j+1]-ys[j],1-ease((f-j)/4.f),direction<0);
    }
    if(f>0 && f<26){
      float enter=ease(f/11.f),exit=ease((f-16)/10.f),travel=1-enter-exit;
      int dx=lroundf(direction*travel*45),dy=lroundf(15*(1-enter)-22*exit);
      float extent=ease((f-1)/6.f)*(1-exit);
      if(extent>0){
        segment(7+dx,62+dy,7+dx,23+dy,2);segment(7+dx,23+dy,20+dx,10+dy,2);
        segment(20+dx,10+dy,20+dx+int(122*extent),10+dy,2);
        for(int j=0;j<int(39*extent);++j){
          float a=(-190+j*8+f*3.5f)*.017453293f,co=cosf(a),si=sinf(a);int r=j%5?20:16;
          segment(206+dx+int(r*co),40+dy+int(r*si),206+dx+int(24*co),40+dy+int(24*si),j<4?3:1);
        }
        illustration(8+dx,176+dy,96,40,TelemetryArt::signs[page],int(96*extent));
      }
      if(f>=3 && f<23){
        static const char* const chips[]={"ALL","SCD40","SHT41","SHT41","SGP41","SGP41","CdS"};
        int x=15+lroundf(direction*travel*77);
        for(int j=0;j<13;++j)segment(x,36+j,x+40,36+j,1);
        text(x+4,38,chips[page],6,0);char id[14]="6 CHANNELS";
        if(page)snprintf(id,sizeof(id),"%02u / 06",unsigned(page));text(x+48,38,id,6,3);
      }
      float zoom=1+.63f*(1-enter)+.92f*exit;
      const float drift=7*(1-2*ease((f-6)/15.f));
      int w=lroundf(218*zoom),h=lroundf(62*zoom),x=(240-w)/2+lroundf(direction*(210*(1-enter)-192*exit+drift));
      int y=lroundf(81-21*(1-enter)-18*exit);
      const uint8_t* bits=TelemetryArt::words[page];
      uint8_t sourceX[420]; // Widest zoom is 218 * 1.92.
      for(int i=0;i<w;++i)sourceX[i]=i*218/w;
      for(int j=0;j<h;++j){
        int yy=y+j;if(unsigned(yy)>=240)continue;
        int sy=j*65/h,xx=x+lroundf(direction*(sy*3/65-1)*(12*(1-enter)+9*exit));
        for(int screenX=std::max(0,xx);screenX<std::min(240,xx+w);++screenX){
          int sx=sourceX[screenX-xx];
          if(bits[sy*28+sx/8]&(128>>(sx&7)))pixel(screenX,yy,1);
        }
      }
      if(f>=4 && f<23){
        float slide = (1-ease((f-4)/7.f))*112 - ease((f-17)/5.f)*128;
        int x=lroundf(direction*slide);
        illustration(96+x,166,132,38,TelemetryArt::captions[page],132);segment(12+x,155,74+x,155,1);
      }
    }
    if(f>=19)for(int j=0;j<4;++j){
      const int ys[]={0,36,101,207,240};
      reveal(destination,ys[j],ys[j+1]-ys[j],ease((f-19-j)/6.f),direction>0);
    }
  }
  template<class Display> void flushBand(Display& tft,int band){
    int first=60,last=0,base=band*8*60;
    if(force){first=0;last=60;}
    else for(int row=0;row<8;++row){
      int offset=base+row*60;
      if(!memcmp(frame+offset,sent+offset,60))continue;
      int l=0,r=60;
      while(l<first && frame[offset+l]==sent[offset+l])++l;
      while(r>last && frame[offset+r-1]==sent[offset+r-1])--r;
      first=std::min(first,l);last=std::max(last,r);
    }
    if(first>=last)return;
    int paletteIndex=ventVisible?3:theme;
    if(expandedTheme!=paletteIndex){
      const uint16_t* palette=colors();
      for(int v=0;v<256;++v)for(int i=0;i<4;++i)expanded[v][i]=palette[(v>>(6-2*i))&3];
      expandedTheme=paletteIndex;
    }
    unsigned dest=0;
    for(int row=0;row<8;++row){
      int offset=base+row*60+first;
      memcpy(sent+offset,frame+offset,last-first);
      for(int i=0;i<last-first;++i){
        memcpy(block+dest,expanded[frame[offset+i]],4*sizeof(uint16_t));dest+=4;
      }
    }
    tft.startWrite();tft.setAddrWindow(first*4,band*8,(last-first)*4,8);
    tft.writePixels(block,dest);tft.endWrite();
  }
};

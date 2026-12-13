#pragma once
#include <Preferences.h>
#include <algorithm>
#include <cmath>

struct ChannelSpec {
  float offsetStep, referenceStep;
  int offsetLimit, referenceMin, referenceMax, referenceStart;
  float minValue, maxValue;
};

// Input order matches EnvironmentValues. Offsets are local display corrections.
constexpr ChannelSpec channelSpecs[] = {
    {10, 50, 50, 0, 800, 20, 0, 65535},
    {.1f, 1, 100, -40, 125, 25, -40, 125},
    {.1f, 1, 200, 0, 100, 50, 0, 100},
    {1, 5, 100, 1, 100, 20, 1, 500},
    {1, 5, 100, 1, 100, 30, 1, 500},
    {1, 1, 100, 0, 100, 50, 0, 100}};

struct ChannelOptions {
  static constexpr int16_t noReference = -32768;
  int16_t offset=0, reference=noReference, bars=0;
  int16_t minutes=60;
  enum Row { Offset, Reference, Preset, Window, Style, Count };
  // In reference-step units. Air channels follow the device's LED boundaries.
  static constexpr int16_t presets[][3]={{26,40,60},{20,23,26},{40,50,60},
                                         {30,50,80},{4,30,60},{20,50,80}};

  float adjusted(unsigned c,float raw) const {
    if (!std::isfinite(raw)) return raw;
    const auto& s=channelSpecs[c];
    return std::clamp(raw+offset*s.offsetStep,s.minValue,s.maxValue);
  }
  void adjust(unsigned c,int row,int step) {
    const auto& s=channelSpecs[c];
    if (row==Offset) offset=std::clamp(int(offset)+step,-s.offsetLimit,s.offsetLimit);
    else if (row==Style) bars=1-bars;
    else if (row==Window) {
      static constexpr int16_t windows[]={5,30,60};
      minutes=windows[((minutes==5?0:minutes==30?1:2)+3+step)%3];
    } else if (row==Preset) {
      int16_t next=noReference;
      for (auto preset:presets[c]) {
        if(step>0 && preset>reference){next=preset;break;}
        if(step<0 && (reference==noReference || preset<reference))next=preset;
      }
      reference=next;
    } else if (reference==noReference) reference=s.referenceStart;
    else {
      const int next=reference+step;
      reference=next<s.referenceMin || next>s.referenceMax ? noReference : next;
    }
  }
  bool valid(unsigned c) const {
    const auto& s=channelSpecs[c];
    return abs(offset)<=s.offsetLimit && (bars==0 || bars==1) && (minutes==5 || minutes==30 || minutes==60) &&
      (reference==noReference || (reference>=s.referenceMin && reference<=s.referenceMax));
  }
};

#pragma once
#include <stdint.h>

struct VentComparison {
  enum State { Idle, Running, Complete, Missing } state=Idle;
  static constexpr uint32_t duration=300000;
  uint32_t started=0;
  uint16_t before=0,after=0;
  bool markStart=false;

  void start(uint32_t now,uint16_t ppm){
    if(!ppm || state==Running)return;
    state=Running;started=now;before=ppm;after=0;markStart=true;
  }
  void observe(uint32_t now,bool newReading,uint16_t ppm){
    const uint32_t elapsed=now-started;
    if(elapsed>3600000)markStart=false;
    if(state!=Running || elapsed<duration)return;
    if(elapsed>duration+12000)state=Missing;
    else if(newReading && ppm){after=ppm;state=Complete;}
  }
};

// Advisory episodes are independent of the warning LEDs and buzzer.
struct AirTips {
  int visible=-1, candidate=-1, delivered=-1;
  uint32_t since=0,shownAt=0,recoveryAt=0;
  bool recovering=false,cooling=false;
  void update(uint32_t now,int elevated,bool recovered,bool mayShow){
    if(cooling && uint32_t(now-shownAt)>=1800000)cooling=false;
    if(!mayShow || elevated!=visible || uint32_t(now-shownAt)>=4000)visible=-1;
    if(delivered>=0){
      if(elevated<0 && recovered){
        if(!recovering){recoveryAt=now;recovering=true;}
        if(uint32_t(now-recoveryAt)>=120000){delivered=-1;recovering=false;}
      }else recovering=false;
    }
    if(candidate!=elevated){candidate=elevated;since=now;}
    if(candidate>=0 && mayShow && delivered<0 && !cooling && uint32_t(now-since)>=120000){
      visible=delivered=candidate;shownAt=now;cooling=true;
    }
  }
};

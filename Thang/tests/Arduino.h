#pragma once
#include <algorithm>
#include <cstdint>
#include <cmath>
#include <cstring>
using std::min;
using std::max;
constexpr int D2=2,D4=4,D7=7,LED_BUILTIN=13,INPUT_PULLUP=2,OUTPUT=1,HIGH=1,LOW=0;
extern unsigned long ticks;
extern int pins[14];
inline unsigned long millis(){ return ticks; }
inline void pinMode(int,int){}
inline void digitalWrite(int pin,int value){pins[pin]=value;}
inline void analogWrite(int pin,int value){pins[pin]=value;}
inline long map(long v,long a,long b,long c,long d){return c+(v-a)*(d-c)/(b-a);}
inline int constrain(int v,int a,int b){return std::clamp(v,a,b);}
struct SerialMock{
 void begin(int){}
 operator bool(){return false;}
 template<class T> void print(T){}
 template<class T> void println(T){}
};
inline SerialMock Serial;

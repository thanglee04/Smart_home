#pragma once
enum {GESTURE_NONE=-1,GESTURE_UP=0,GESTURE_DOWN,GESTURE_LEFT,GESTURE_RIGHT};
extern int inputGesture;
inline bool colorValid = true;
struct Optics {
    bool begin(){return true;}
    void end(){}
    void setGestureSensitivity(int){}
    bool colorAvailable(){return true;}
    bool readColor(int&,int&,int&,int& c){c=colorValid ? 300 : -1; return colorValid;}
    bool gestureAvailable(){return inputGesture!=-1;}
    int readGesture(){int gesture=inputGesture; inputGesture=-1;return gesture;}
};
inline Optics APDS;

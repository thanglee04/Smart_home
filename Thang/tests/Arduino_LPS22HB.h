#pragma once
constexpr int KILOPASCAL=2,RATE_10_HZ=2;
struct Pressure {
    float p=101.28f;
    bool begin(){return true;}
    void end(){}
    void setOutputRate(int){}
    float readPressure(int){return p;}
};
inline Pressure BARO;

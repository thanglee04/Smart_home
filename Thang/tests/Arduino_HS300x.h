#pragma once
struct Sensor {
    float t=30,h=50;
    bool begin(){return true;}
    void end(){}
    float readTemperature(){return t;}
    float readHumidity(){return h;}
};
inline Sensor HS300x;

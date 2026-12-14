#pragma once
#include "Arduino.h"
#include <vector>
#include <string>
using Bytes=std::vector<uint8_t>;
constexpr int BLERead=1,BLENotify=2,BLEWrite=4,BLEWriteWithoutResponse=8,BLEWritten=1;
inline bool connected=true,advertising=false;
struct BLEDevice { operator bool(){return ::connected;} bool connected(){return ::connected;} };
struct BLECharacteristic {
    unsigned index;
    Bytes data;
    static inline std::vector<Bytes> history[5];
    static inline void (*handler)(BLEDevice,BLECharacteristic);
    BLECharacteristic(const char* id,int,int,bool=false): index(id[7]-'0'){}
    void setEventHandler(int,void (*fn)(BLEDevice,BLECharacteristic)){handler=fn;}
    int valueLength(){return data.size();}
    const uint8_t* value(){return data.data();}
    void writeValue(uint8_t *src,int len){history[index].emplace_back(src,src+len);}
};
struct BLEService {
    BLEService(const char*){}
    void addCharacteristic(BLECharacteristic&){}
};
struct MockBle {
    bool begin(){return true;}
    void setLocalName(const char*){}
    void setDeviceName(const char*){}
    void setAdvertisingInterval(int){}
    void setAdvertisedService(BLEService&){}
    void addService(BLEService&){}
    void advertise(){advertising=true;}
    void stopAdvertise(){advertising=false;}
    void poll(){}
    void disconnect(){connected=false;}
    BLEDevice central(){return {};}
};
inline MockBle BLE;

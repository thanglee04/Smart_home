#include <cassert>
#include <cstdio>
#include "ArduinoBLE.h"
#include "EnvModule.cpp"
#include "audio.cpp"
#include "ble_module.h"
#include "optics_control.h"
#include "room.h"
unsigned long ticks;
int pins[14], inputGesture=-1;
extern bool colorValid;
auto &envPackets=BLECharacteristic::history[1];
auto &optPackets=BLECharacteristic::history[2];
auto &sysPackets=BLECharacteristic::history[3];
void run(unsigned ms) {
    for(unsigned i=0;i<ms;i++){++ticks; roomUpdate();}
}
void cmd(Bytes data){
    BLECharacteristic tx(BLE_CHAR_COMMAND_UUID, BLEWrite,3);
    tx.data=data;
    BLECharacteristic::handler({},tx);
    run(2);
}
void frame(int tone) {
    for(int n=0;n<512;++n){
        float s=0;
        if(tone==1) s=5000*sin(2*PI*1500*n/16000)+1500*sin(2*PI*5000*n/16000);
        if(tone==2) s=5000*sin(2*PI*300*n/16000);
        ringBuffer[writeIndex++ % RING_SIZE]=s;
    }
    run(32);
}
void silence(int count){while(count--)frame(0);}
int main(){
    roomInit();
    run(450);
    assert(envPackets.empty());
    assert(pins[D2]==0);
    assert(optPackets.back().size()==6);
    HS300x.h=0;
    run(100);
    assert(envPackets.empty());
    HS300x.h=50;
    run(500);
    assert(envPackets.back().size()==13);
    auto p=envPackets.back();
    assert((p[4]+256*p[5])==10128);
    assert((p[0]+256*p[1])==3000);
    assert(sysPackets.back().size()==8);
    puts("PASS no invalid first sample, GATT 13/6/8 and kPa -> hPa");
    for(float hi:{30.f,32.f,31.f,29.5f}){
        currentData.heatIndex=hi;
        applyHysteresis();run(2);
        assert(pins[D2]==(hi==32.f||hi==31.f));
        assert(pins[D4]==pins[D2]);
    }
    puts("PASS HI 30, 32, 31, 29.5 -> 0, 1, 1, 0");
    cmd({5,1,0});HS300x.t=22;run(6000);
    assert(pins[D4]==0&&pins[D2]==1);
    cmd({5,2,0});HS300x.t=35;run(6000);
    assert(pins[D4]==1&&pins[D2]==0);
    assert((envPackets.back()[12]&0x70)==0x40);
    cmd({5,0,0});assert(pins[D2]==1);
    cmd({5,2});assert(pins[D2]==1);
    puts("PASS manual fan survives 12 sampling intervals each and Auto restoration");
    inputGesture=3;run(2);
    assert(opticsGetRoomMode()==OPTICS_MODE_SECURITY&&sysPackets.back()[0]==1);
    assert(optPackets.back()[5]==GESTURE_RIGHT);
    cmd({1,2,0});
    assert(opticsGetRoomMode()==OPTICS_MODE_ECO&&sysPackets.back()[0]==2);
    cmd({3,1,100});run(1100);
    assert(pins[3]==127 && pins[5]==76 && pins[6]==12);
    auto count=sysPackets.size();
    run(1800);assert(sysPackets.size()==count);
    run(200);assert(sysPackets.size()==count+1 && optPackets.back()[5]==0);
    inputGesture=3;run(2);
    assert(sysPackets.back()[0]==0);
    cmd({3,0,0});run(1100);assert(pins[3]==0&&pins[5]==0&&pins[6]==0);
    cmd({2,0,0});run(1100);assert(pins[3]==204&&pins[5]==204&&pins[6]==204);
    puts("PASS one gesture, web mode, Eco 3s, 50% cap, PWM off and Auto");
    silence(100);assert(calibrationDone);
    frame(1);frame(1);silence(30);
    assert(!opticsIsLightOn());
    frame(1);frame(1);silence(10);frame(1);frame(1);silence(30);
    assert(!opticsIsLightOn());
    int claps=0;
    for(const auto& bytes:sysPackets)if(bytes[2]==SOUND_CLAP)++claps;
    assert(claps==2);
    cmd({1,1,0});frame(2);silence(5);
    assert(sysPackets.back()[1]==ALARM_ABNORMAL_SOUND);
    run(1500);assert(sysPackets.back()[1]==1&&sysPackets.back()[2]==0);
    cmd({4,0,0});assert(sysPackets.back()[1]==0);
    assert(droppedSamples==0&&droppedAudioEvents==0);
    puts("PASS real FFT with synthetic single/double/impact, latched alarm and reset");
    for(int i=0;i<3;i++){
        cmd({1,2,0});cmd({5,1,0});cmd({3,1,70});run(1000);
        assert(suspendModules());assert(!advertising && !connected);
        run(30000);assert(!pins[D2]&&!pins[3]&&!pins[5]&&!pins[6]);
        assert(resumeModules());assert(advertising);
        connected=true;run(1200);
        assert(pins[D2]&&pins[3]==127&&sysPackets.back()[0]==2);
        assert(envPackets.back().size()==13);
        assert(!calibrationDone);
        cmd({5,2,0});assert(!pins[D2]);
    }
    puts("PASS 3 simulated suspend/resume rounds, advertising, fresh samples and commands");
    // Mất mẫu sáng đầu tiên. Không được gán số đếm giả khi I2C báo lỗi.
    assert(suspendModules());
    colorValid=false;
    assert(resumeModules());
    connected=true;
    run(1200);
    assert(!opticsHasSample() && optPackets.back().empty());
    assert(envPackets.back().size()==13);
    colorValid=true;
    run(2000);
    assert(opticsHasSample() && optPackets.back().size()==6);
    puts("PASS invalid APDS read skipped, environment active, new Clear accepted");

    // Một cử chỉ và một sự kiện âm thanh chờ gửi khi lệnh web đến.
    cmd({1,0,0});
    inputGesture=3;
    pushAudioEvent(EV_DOUBLE_CLAP);
    run(1);
    cmd({5,1,0});
    assert(optPackets.back()[5]==GESTURE_RIGHT);
    assert(sysPackets.back()[0]==MODE_SECURITY && sysPackets.back()[2]==SOUND_CLAP);
    assert(pins[D2]);
    run(1050);
    assert(optPackets.back()[5]==0 && sysPackets.back()[2]==0);
    inputGesture=2;
    run(2);
    assert(sysPackets.back()[0]==MODE_NORMAL);
    cmd({3,1,40});
    inputGesture=0;
    run(1000);
    assert(pins[3]==153);
    inputGesture=1;
    run(1000);
    assert(pins[3]==102);
    puts("PASS simultaneous events, web command, no repeated event, left/up/down");

    BARO.p=100.8f;run(70000);
    BARO.p=100.7f;run(60000);
    assert(envPackets.back()[11]==2);
    puts("PASS falling pressure mapped to BLE code 2");
}

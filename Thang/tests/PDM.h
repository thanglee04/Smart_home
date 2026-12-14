#pragma once
struct MockPDM {
    void onReceive(void(*)()){}
    void setBufferSize(int){}
    bool begin(int,int){return true;}
    int available(){return 0;}
    int read(void*,int){return 0;}
    void end(){}
};
inline MockPDM PDM;

#pragma once

#include <Arduino.h>

enum AudioEvent { EV_NONE, EV_CLAP, EV_DOUBLE_CLAP, EV_IMPACT, EV_OTHER };

bool audioInit();
void audioUpdate();
void audioSuspend();
AudioEvent getAudioEvent();
uint8_t audioLevel();
void printAudioStats();

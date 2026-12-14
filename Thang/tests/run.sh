#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
fft="${FFT_SRC:-$HOME/Arduino/libraries/arduinoFFT/src}"
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
# test.cpp nạp trực tiếp EnvModule.cpp và audio.cpp để đưa dữ liệu thử vào bộ lọc và FFT.
g++ -std=c++17 -O1 -Wall -Wextra -fsanitize=undefined -fno-sanitize-recover=all \
    -I. -I../SmartRoom -I"$fft" test.cpp ../SmartRoom/optics_control.cpp \
    ../SmartRoom/ble_module.cpp ../SmartRoom/room.cpp "$fft/arduinoFFT.cpp" -o "$temp/test"
"$temp/test"

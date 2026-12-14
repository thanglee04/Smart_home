# Thắng — Tích hợp SmartRoom-N1 trên Nano 33 BLE Sense Rev2

**Bản bàn giao ngày 14/12/2026** đã biên dịch được với Arduino CLI và đạt 9/9 nhóm kiểm thử trên Ubuntu. Chưa nạp lên bo. Xem [kịch bản trên kit](#demo) để xác nhận cảm biến, đầu ra và BLE thực tế.

## 1. Chạy từ thư mục gốc dự án

Mở [SmartRoom.ino](SmartRoom/SmartRoom.ino) trong Arduino IDE hoặc dùng các lệnh dưới đây. Arduino CLI biên dịch tất cả tệp `.cpp` bên cạnh `.ino` trong `Thang/SmartRoom/`. Bản tích hợp đã chứa các mô-đun cần thiết. Giữ nguyên bốn sketch và tài liệu tham chiếu của nhóm ở thư mục riêng. Thư mục [tests](tests/) chỉ dùng với g++ trên Ubuntu.

### Biên dịch, nạp và mở Serial

```bash
BUILD_DIR=$(mktemp -d)
arduino-cli compile -j 4 --warnings all --build-path "$BUILD_DIR" \
  -b arduino:mbed_nano:nano33ble Thang/SmartRoom
arduino-cli board list
```

Dùng thư mục tạm để biên dịch khi bộ nhớ đệm Arduino mặc định chỉ cho đọc. Giữ cùng phiên terminal để dùng lại `BUILD_DIR` khi nạp. Đối chiếu nhãn **Nano 33 BLE Sense Rev2** trên bo vì tên USB Nano 33 BLE chưa đủ để xác định phiên bản cảm biến. Khi đã thấy đúng cổng, thay giá trị `PORT` dưới đây theo kết quả trên. Lệnh `arduino-cli upload` ghi firmware mới lên bo.

```bash
PORT=/dev/ttyACM0
arduino-cli upload -b arduino:mbed_nano:nano33ble --input-dir "$BUILD_DIR" -p "$PORT" Thang/SmartRoom
arduino-cli monitor -p "$PORT" --config baudrate=115200
```

Ở terminal khác, chạy dashboard của Hiếu từ thư mục gốc.

```bash
python3 -m http.server 8080 --bind 127.0.0.1 --directory Hieu/web_dashboard
```

Mở [dashboard](http://localhost:8080) trên Chrome có Web Bluetooth, bật Bluetooth, bấm **Kết nối BLE** và chọn **SmartRoom-N1**. Firmware chạy độc lập khi chưa mở Serial hoặc dashboard.

### Môi trường đã dùng

Arduino CLI 1.5.1, Arduino Mbed OS Nano Boards 4.6.0, PDM 1.0 đi kèm core. Trên máy mới có Arduino CLI, cài đúng phiên bản bằng các lệnh sau.

```bash
arduino-cli core update-index
arduino-cli core install arduino:mbed_nano@4.6.0
arduino-cli lib update-index
arduino-cli lib install Arduino_SpiNINA@0.0.2 ArduinoBLE@2.1.1 \
  Arduino_APDS9960@1.0.4 Arduino_HS300x@1.0.1 Arduino_LPS22HB@1.0.3 arduinoFFT@2.0.4
```

## 2. Sơ đồ khối và cách ghép mã

```mermaid
flowchart LR
    WEB[Dashboard của Hiếu] <-->|GATT| BLE[ble_module]
    BLE <-->|Lệnh và trạng thái| CTRL[room.cpp]
    HS[HS300x và LPS22HB] --> ENV[EnvModule]
    ENV -->|HI và coolingActive| CTRL
    ENV --> D4[D4 để trống]
    APDS[APDS9960] --> OPT[optics_control]
    OPT <-->|Clear, cử chỉ và lệnh đèn| CTRL
    OPT --> RGB[RGB D3 D5 D6]
    MIC[Micro PDM] --> FFT[audio.cpp FFT 512]
    FFT -->|Sự kiện và mức âm| CTRL
    CTRL --> D2[D2 quạt]
    CTRL --> D13[D13 kết nối]
    POWER[Phần Duy sẽ gọi] -.->|suspendModules và resumeModules| CTRL
```

[room.cpp](SmartRoom/room.cpp) quản lý quyền điều khiển. Trong RUN, mỗi vòng phục vụ BLE, xử lý tối đa một khung âm thanh và một sự kiện âm thanh, cập nhật quang học, lấy cử chỉ đúng một lần, cập nhật môi trường, rồi ghi đầu ra và bộ đệm BLE. Thiếu 512 mẫu chỉ làm `audioUpdate()` trả về. Lệnh web được xử lý khi phục vụ BLE. Khi có nhiều thao tác cùng lượt, âm thanh được xét trước cử chỉ. Lệnh phòng và vẫy ngang cùng đi qua `applyMode()`.

| Nguồn tham chiếu | Bản dùng trong sketch | Thay đổi phục vụ tích hợp |
|---|---|---|
| [Hiếu](../Hieu/arduino_ble/smart_room_ble_node/) | [ble_module.cpp](SmartRoom/ble_module.cpp) | Giữ UUID và cấu trúc gói, dùng dữ liệu cảm biến, chờ mẫu đầu hợp lệ, giữ sự kiện tới lần gửi và đồng bộ khi kết nối lại. |
| [My](../My/SmartLight_My/) | [optics_control.cpp](SmartRoom/optics_control.cpp) | Quét cử chỉ xen kẽ đo Clear khoảng 3 giây/lần, chờ tối đa 300 ms cho một lượt đo. Lọc Clear, lưu mục tiêu Auto khi chỉnh tay, chuyển sáng dần từng bước 4/255 mỗi 15 ms khi vòng lặp cho phép. |
| [Hân](../Han/EnvModule.cpp) | [EnvModule.cpp](SmartRoom/EnvModule.cpp) | Giữ trung bình trượt 10 mẫu, phép tính HI, điểm sương và vùng trễ. Khởi đầu chu kỳ mỗi 500 ms, tách đọc nhiệt độ và độ ẩm qua hai lượt vì thư viện HS300x có thời gian chờ. LPS22HB chạy 10 Hz, lấy số đo theo lịch môi trường. Cập nhật xu hướng sau mỗi phút kể từ khi có mốc đủ 10 mẫu. |
| [Hải](../Hai/AudioDSP/AudioDSP.ino) | [audio.cpp](SmartRoom/audio.cpp) | PDM mono 16 kHz, vòng đệm 4096 mẫu, FFT 512 mẫu/32 ms. Giữ đặc trưng, ngưỡng phân loại và cửa sổ vỗ đôi. Lấy sự kiện qua `getAudioEvent()`. |

## 3. Bảng chân và tín hiệu

| Chân | Kết nối cho demo | Quyền điều khiển |
|---|---|---|
| D2 | LED mô phỏng quạt qua điện trở 1 kΩ về GND | Chỉ `driveFan()` ghi. HIGH bật, LOW tắt. Giữ LOW khi khởi động và lúc tạm dừng. Quạt thật cần driver phù hợp, đầu vào logic 3,3 V kích cao. Không cấp dòng động cơ trực tiếp từ GPIO. |
| D4 | Để trống, không nối tải | `envInit(D4)` xuất yêu cầu làm mát Auto. D4 có thể khác D2 khi điều khiển tay. |
| D3 / D5 / D6 | Đỏ / lục / lam, LED RGB âm chung về GND, mỗi kênh qua điện trở riêng | PWM của My. Cả ba kênh về 0 khi tạm dừng thành công. |
| D7 | Nút thường hở xuống GND | Đã đặt `INPUT_PULLUP`. Phần Duy sẽ đọc nút và chống dội. |
| D13 / LED_BUILTIN | LED trên bo | Sáng khi có kết nối BLE, tắt khi ngắt hoặc tạm dừng. |
| Wire1 / PDM | Cảm biến tích hợp / micro | INA219 sẽ nối với bộ ghi ngoài ở phần Duy. |

### Dữ liệu gửi tới [dashboard](../Hieu/web_dashboard/app.js)

| Kênh GATT | Ý nghĩa và đơn vị |
|---|---|
| Môi trường · 13 byte | Nhiệt độ, HI, điểm sương theo °C, độ ẩm theo %. Nhân áp suất kPa và độ dốc kPa/giờ với 10 để truyền hPa và hPa/giờ vào hàm đóng gói. Xu hướng −1 / 0 / +1 thành mã 2 / 0 / 1. HI dưới 29,5 °C là dễ chịu, từ 29,5 đến dưới 32 °C là hơi nóng, từ 32 °C là nóng bức. Gửi trạng thái D2 và chính sách quạt. |
| Quang học · 6 byte | **Ô lux hiển thị số đếm Clear đã lọc**, chưa hiệu chuẩn ra lux. PWM lấy từ kênh RGB đang sáng nhất, quy đổi số nguyên về %. Cờ bật, Auto/Manual và cử chỉ được gửi riêng. Mục tiêu 50% cho giá trị 127/255, dashboard có thể hiện 49%. |
| Hệ thống · 8 byte | Chế độ phòng, cảnh báo, sự kiện âm thanh, đỉnh PCM so với toàn thang theo % giảm dần theo khung, uptime theo giây. Mức âm chưa hiệu chuẩn dB. |
| Lệnh · 3 byte | Mã lệnh, tham số 1, tham số 2. Các mã 0x01–0x05 lần lượt chọn phòng, chọn chế độ đèn, chỉnh đèn, xóa cảnh báo, chọn quạt. 0xFF đồng bộ lại. |

Trước mẫu hợp lệ đầu tiên, kênh môi trường hoặc quang học tương ứng để rỗng. Sau đó, nếu một lần đọc lỗi, bản hiện tại giữ mẫu hợp lệ gần nhất. Giao thức chưa có cờ tuổi mẫu. Thông báo sự kiện và phản hồi lệnh có thể đến sớm hơn chu kỳ định kỳ.

## 4. Bảng chuyển trạng thái

| Trạng thái hoặc thao tác | Kết quả |
|---|---|
| Khởi động | Bình thường (0), đèn Auto bật, quạt Auto chờ HI hợp lệ, cảnh báo tắt. Micro hiệu chuẩn 100 khung, khoảng 3,2 giây. |
| Vẫy phải / trái | Phải đi theo vòng Bình thường → An ninh → Eco → Bình thường, trái đi ngược. My bật đèn và đổi chế độ một lần. Bộ điều phối lấy kết quả đó. |
| Chọn chế độ từ dashboard | Đặt trực tiếp chế độ, giữ cờ bật đèn. Bình thường trắng, An ninh (1) xanh dương, cả hai gửi mỗi giây. Eco (2) vàng dịu, giới hạn mục tiêu 50%, gửi mỗi 3 giây. Eco vẫn chạy cảm biến, âm thanh và BLE. |
| Vẫy lên / xuống | Lên bật đèn và tăng mức tay 20 điểm %, tối đa 100%. Xuống khi Auto đảo bật/tắt. Xuống khi Manual giảm 20 điểm %, tắt ở 0. |
| Web điều khiển đèn | Manual nhận bật/tắt và PWM 0–100%. Auto bật lại điều khiển theo Clear. Khi chuyển màu hoặc độ sáng, PWM thực tế tiến dần đến mục tiêu. |
| Quạt Auto (0) | HI ≥ 32 °C bật, HI ≤ 29,5 °C tắt, giữa hai ngưỡng giữ quyết định Auto trước đó. |
| Quạt bật tay (1) / tắt tay (2) | Giữ D2 theo lệnh qua các lần lấy mẫu. Hân vẫn tính Auto trên D4 để dùng ngay khi trở lại Auto. |
| Vỗ đơn `EV_CLAP` | Đợi hết cửa sổ vỗ đôi. Ở Bình thường đảo đèn một lần, khi bật lại ở Manual 0% dùng 75%. Các chế độ còn lại chỉ báo sự kiện. |
| Vỗ đôi `EV_DOUBLE_CLAP` | Khoảng cách hai lúc bắt đầu từ 200 đến 900 ms. Gửi một `SOUND_CLAP`, giữ nguyên đèn. Serial phân biệt đơn và đôi. |
| Va đập `EV_IMPACT` | Báo mã va đập chung. Ở An ninh, chốt cảnh báo lần đầu bằng `bleTriggerUrgentAlert()`. Cảnh báo vẫn giữ khi đổi chế độ, xóa bằng lệnh 0x04. Nhãn web có chữ “kính vỡ”, bộ phân loại chỉ nhận biết va đập chung. |
| `EV_OTHER` hoặc phân loại chưa chắc chắn | Ghi kết quả phân loại trên Serial, giữ nguyên tải và cảnh báo. |

**Giao tiếp với phần Duy.** Trạng thái nguồn độc lập với chế độ phòng. [room.h](SmartRoom/room.h) cung cấp `suspendModules()` để chặn lịch RUN, tắt quạt và LED kết nối, dừng quảng bá, ngắt BLE, dừng PDM, tắt RGB, dừng APDS và môi trường. Nếu sau 2 giây vẫn còn kết nối, hàm trả về false và quay lại RUN. Chỉ sau khi hàm thành công mới được ngắt nguồn cảm biến. Sau khi cấp lại nguồn và pull-up Wire1, gọi `resumeModules()` để khởi tạo lại cảm biến, bắt đầu hiệu chuẩn âm thanh, áp dụng chế độ cũ và quảng bá lại. Kiểm tra giá trị trả về và log lỗi từng mô-đun.

Ở bản Thắng, `SLEEP` chỉ biểu diễn trạng thái đã dừng mô-đun. [Phần Duy](../Duy/AGENTS.md) sẽ bổ sung xử lý nút D7, đóng/cắt nguồn, chờ System ON 30 giây, đếm lượt thức, khôi phục khi lỗi và đo dòng INA219.

## 5. Kết quả kiểm thử tại terminal

- Build thành công với FQBN `arduino:mbed_nano:nano33ble`. Flash 361.432 / 983.040 byte (36%). Biến toàn cục 86.704 / 262.144 byte RAM (33%). Còn 175.440 byte. Khi bật toàn bộ cảnh báo, lần build đầu có cảnh báo từ Mbed, PDM và ArduinoBLE.
- Đã so sánh SHA-256 trước và sau trên 22 tệp trong Hieu, My, Han, Hai và Duy. Tất cả trùng khớp.
- Phiên terminal thấy tên USB Nano 33 BLE qua sysfs. `arduino-cli board list` bị từ chối quyền khám phá cổng và mở libusb, không có thiết bị `/dev/ttyACM*` trong phiên. Chưa xác nhận bản bo, nạp firmware hay đo trên kit.

### Chạy lại kiểm thử trên Ubuntu

```bash
bash Thang/tests/run.sh
```

Cần g++ hỗ trợ C++17 và arduinoFFT 2.0.4. Nếu thư viện nằm ngoài vị trí mặc định, đặt biến `FFT_SRC` tới thư mục `arduinoFFT/src`. [Bộ thử](tests/test.cpp) dùng mã điều phối và FFT thật, thay thiết bị ngoại vi, đồng hồ và BLE bằng mô phỏng. Các khung PCM được đưa trực tiếp vào vòng đệm. Chưa kiểm tra được ngắt PDM, thời gian thực, sóng BLE hoặc dòng điện bằng cách này.

| Nhóm thử | Kết quả đã quan sát trên máy |
|---|---|
| 1. Mẫu đầu và GATT | Đạt. Bỏ mẫu độ ẩm 0%, gói hợp lệ dài 13/6/8 byte, 101,28 kPa thành 1012,8 hPa. |
| 2. HI thử đưa vào hàm vùng trễ | Đạt. 30 → 32 → 31 → 29,5 °C cho D2 tắt → bật → bật → tắt. |
| 3. Quạt cưỡng bức | Đạt. Mỗi lệnh giữ qua 12 chu kỳ 500 ms dù Auto yêu cầu ngược lại. Trở lại Auto đúng, lệnh thiếu byte bị bỏ qua. |
| 4. Cử chỉ và Eco | Đạt. Một lần vẫy chỉ chuyển một chế độ. Đặt tay 100% trong Eco cho RGB 127/76/12, chu kỳ 3 giây. Tắt và về Auto đúng. |
| 5. FFT với PCM tổng hợp | Đạt. Tổ hợp 1.500 và 5.000 Hz thử vỗ đơn/đôi, 300 Hz thử va đập. Đèn đảo đúng một lần, cảnh báo giữ rồi xóa được. Hai bộ đếm mất mẫu và mất sự kiện đều bằng 0 trong thử nghiệm mô phỏng. |
| 6. Tạm dừng và khôi phục | Đạt 3 lượt gọi trực tiếp hai hàm, mỗi lượt tăng đồng hồ giả 30 giây. Tải tắt, quảng bá lại, có mẫu mới, nhận lệnh. Chưa kiểm tra đánh thức MCU. |
| 7. Lỗi đọc Clear | Đạt. Bỏ mẫu lỗi, môi trường vẫn chạy, lần đo sáng hợp lệ sau được gửi. |
| 8. Sự kiện đồng thời | Đạt. Cử chỉ và âm thanh đều qua được lần cập nhật có lệnh quạt, không lặp ở gói kế. Kiểm tra thêm vẫy trái, lên và xuống. |
| 9. Áp suất giảm | Đạt. Xu hướng giảm được truyền bằng mã 2. |

<a id="demo"></a>

## 6. Kịch bản demo trên kit

Tất cả các bước dưới đây **chờ kiểm tra phần cứng**. Dùng cùng một bản firmware cho các bước 1–6. Serial 115200 in trạng thái mỗi 5 giây. Ghi kết quả quan sát, thời điểm và log khi chạy.

| Bước | Thao tác | Điều kiện đạt |
|---|---|---|
| 1 | Nạp, mở Serial, giữ yên phòng, kết nối dashboard | Có thông số môi trường, Clear và `calibrated=1`. D13 sáng khi kết nối. |
| 2 | Vẫy phải một lần, chọn Eco từ web, sau đó vẫy phải | Trắng → xanh → vàng → trắng khi đèn bật. Mỗi thao tác đổi một lần. Khi không có sự kiện, kiểm tra nhịp 1 giây và 3 giây. |
| 3 | Chỉnh PWM 80%, tắt/bật, chuyển Auto rồi che và chiếu sáng APDS | LED và PWM trên web đổi tương ứng sau khi ổn định. Giới thiệu rõ giá trị Clear tương đối. |
| 4 | Bật tay rồi tắt tay quạt, giữ mỗi trạng thái 6 giây, trở lại Auto | D2 theo từng lệnh qua nhiều lượt đo. Đối chiếu HI và trạng thái quạt trên Serial và web. |
| 5 | Ghi hai bộ đếm, vừa thao tác BLE vừa thử vỗ đơn, vỗ đôi, chuyển An ninh, gõ nhẹ lên bàn rồi xóa cảnh báo | Phản hồi đúng bảng trạng thái. So sánh `droppedSamples` và `droppedAudioEvents` trước/sau, ghi cả hai giá trị và mức tăng. |
| 6 | Ngắt kết nối, bấm Kết nối BLE và chọn lại SmartRoom-N1 | D13 tắt rồi sáng. Ba kênh dữ liệu trở lại, trạng thái khớp, lệnh mới đổi được LED. |
| 7. Sau khi ghép Duy | Chạy ba lượt D7, gồm một lượt từ Eco | Mỗi lượt thức sau khoảng 30 giây, bộ đếm thức tăng một, uptime tiếp tục. Kết nối lại từ web, kiểm tra mẫu mới và lệnh LED, ghi thời gian từng lượt. |

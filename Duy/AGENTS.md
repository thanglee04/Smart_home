# Duy — Quản lý nguồn, đo dòng và ước lượng thời lượng pin

## Phạm vi và đầu ra

Khi thực hiện phần Duy, hãy triển khai trong `Duy/` phần quản lý nguồn dùng được với firmware tích hợp của Thắng. Bàn giao mã, sơ đồ đấu đo, dữ liệu thô, bảng và biểu đồ so sánh dòng tiêu thụ, cùng phép ước lượng thời lượng pin. Dùng kết quả thực đo cho phần năng lượng trong báo cáo kỹ thuật và slide bảo vệ.

Bốn thư mục `Hieu/`, `My/`, `Han/` và `Hai/` là mã tham chiếu đã chốt, chỉ dùng để đọc. Đặt mã nguồn, công cụ ghi dữ liệu và tài liệu đo của Duy trong `Duy/`. Phần gọi từ sketch chính thuộc [nhiệm vụ tích hợp của Thắng](../Thang/AGENTS.md). Thắng thực hiện phần này sau khi hoàn thành firmware tích hợp. Hai phần dùng cùng bảng chân, cùng ba chế độ phòng và cùng phiên bản firmware khi chốt số liệu.

## 1. Triển khai Eco và chu trình ngủ/thức

| Trạng thái | Hành vi cần triển khai |
|---|---|
| Bình thường | Dùng làm mốc so sánh. BLE gửi dữ liệu định kỳ mỗi 1 giây. Mã của Hân cho phép lấy mẫu môi trường mỗi 500 ms. Giữ micro hoạt động khi cần nhận vỗ tay. |
| An ninh | Duy trì PDM và xử lý FFT để nhận va đập. Cảnh báo phải có thể lên dashboard sớm qua cơ chế gửi sự kiện của Hiếu. |
| Eco dùng khi demo | Giữ môi trường 500 ms, micro, quét cử chỉ và kết nối BLE. Đặt chu kỳ gửi định kỳ 3 giây, giới hạn PWM 50%. Web và vẫy tay đều có thể thoát Eco. |
| Sleep dùng khi đo | Nút D7 kéo xuống GND khởi phát một lượt ngủ 30 giây. MCU dùng System ON, giữ RAM. Mbed đánh thức luồng điều phối bằng bộ định thời công suất thấp. |

### Trình tự đã chốt

Dùng bảng chân của Thắng: D2 kích quạt mức cao, D4 để trống dành cho `envInit(D4)`, D3/D5/D6 điều khiển RGB, D7 là nút đo. Thực hiện chuyển trạng thái trong luồng chính. Chống dội nút và chờ nhả trước khi nhận lần nhấn mới.

1. **SUSPENDING.** Chặn lịch cập nhật và lệnh mới. Lưu vào RAM chế độ phòng, cảnh báo đang chốt, Auto/Manual của quạt và đèn, mức PWM đặt tay và cờ bật đèn. Tắt D2, PWM RGB và LED trạng thái. Gọi `bleSetAdvertisingEnabled(false)`, ngắt central hiện tại nếu có và phục vụ BLE tới khi xác nhận đã ngắt với thời hạn hữu hạn. Sau khi ngắt, gọi trực tiếp `BLE.stopAdvertise()` ở lớp tích hợp để chặn cả trường hợp thư viện tự quảng bá lại trong lúc cờ của Hiếu đã là false. Nếu hết thời hạn mà liên kết vẫn còn, hủy lượt đo, phục hồi RUN và ghi lỗi. Giữ dịch vụ GATT đã đăng ký trong RAM.
2. **Dừng cảm biến.** Dừng thu bằng `PDM.end()` trước khi xóa khung và sự kiện đang chờ. Khi bus nội bộ còn hoạt động, gọi `APDS.end()` trước rồi mới `envSleep()`; trình điều khiển APDS và HS300x đều có thể kết thúc `Wire1`. Hoàn tất giao dịch và nhả bus trước khi hạ lần lượt `PIN_ENABLE_I2C_PULLUP` và `PIN_ENABLE_SENSORS_3V3`. Mục đích là ngắt nguồn cụm cảm biến nội bộ ngay cả khi hàm `end()` của thư viện chỉ đóng giao tiếp.
3. **SLEEP.** Xóa cờ thức cũ, đặt `mbed::LowPowerTimeout` một lần cho 30 giây. Callback chỉ đặt bit trong `rtos::EventFlags`. Luồng chính chờ bit bằng `wait_any()` để Mbed đi vào idle giữa các ngắt. Giữ RAM và ngữ cảnh ngăn xếp BLE trong System ON, dừng polling ứng dụng suốt cửa sổ đo. Ghi dòng thực tế vì mức tiết kiệm cuối cùng còn phụ thuộc các khóa ngủ của driver.
4. **RESUMING.** Ghi nhận thời điểm thức và tăng bộ đếm lượt thức giữ trong RAM. Bật `PIN_ENABLE_SENSORS_3V3`, chờ ít nhất 10 ms theo trình tự khởi động của core, rồi bật `PIN_ENABLE_I2C_PULLUP`. Khởi động lại môi trường và APDS tuần tự, kiểm tra kết quả và chờ mẫu mới. Bắt đầu cửa sổ lọc và mốc áp suất mới sau khi cấp nguồn lại. Đặt lại lịch quét, cờ mẫu sáng và cử chỉ đang chờ của phần quang học trong lớp tích hợp. Xóa bộ đệm âm thanh, trạng thái vỗ đôi và phổ cũ, đăng ký lại callback, khởi động PDM ở 16 kHz mono và hiệu chuẩn lại nền 100 khung (3,2 giây). Phục vụ BLE và quang học trong thời gian hiệu chuẩn.
5. **Trở về RUN.** Khôi phục chế độ phòng, cảnh báo, chính sách đèn/quạt và chu kỳ BLE. Ở Auto, giữ D2 thấp đến khi có HI hợp lệ để áp dụng hai ngưỡng với trạng thái Auto đã lưu. Ở chế độ tay, khôi phục lệnh đã lưu sau khi xác nhận các đầu ra sẵn sàng. Bật lại quảng bá bằng `bleSetAdvertisingEnabled(true)` và dùng các đặc tính GATT hiện hữu. Khi central kết nối, nạp các giá trị mới vào bộ đệm và yêu cầu `bleForceSyncNow()`. Nếu khởi tạo ngoại vi lỗi, ghi rõ mô-đun, giữ tải liên quan ở trạng thái tắt và giới hạn số lần thử lại.

### Kiểm tra thức và kết nối lại

- **Trước khi ngủ**, kết nối dashboard, ghi uptime, bộ đếm thức, chế độ, quạt và đèn. Nhấn D7, xác nhận dashboard báo ngắt. Trong lượt kiểm thử chức năng có thể dùng USB Serial để ghi thời gian. Trong lượt đo dòng dùng nguồn qua shunt và ghi độc lập.
- **Sau khoảng 30 giây**, kiểm tra bộ đếm tăng đúng một và uptime tiếp tục qua mốc cũ. Ghi thời gian thực từ lúc vào Sleep tới lúc callback đánh thức. Dòng giảm rồi tăng là một bằng chứng bổ sung; cần kiểm tra cả trạng thái phần mềm để phân biệt thức với reset.
- **Kết nối lại từ web** bằng nút “Kết nối BLE”, chọn `SmartRoom-N1`. Dashboard hiện tại cần thao tác này sau khi ngắt. Kiểm tra đăng ký lại ba kênh thông báo, nhận mẫu môi trường mới và gửi một lệnh đèn quan sát được trên LED. Vẫy tay, tạo tiếng vỗ sau hiệu chuẩn và xác nhận sự kiện xuất hiện đúng một lần. Lặp ba lượt liên tiếp, bao gồm một lượt bắt đầu ở Eco. Ghi đạt/trượt và thời gian kết nối lại từng lượt.

Đối chiếu các hàm sẵn có trong [mô-đun môi trường](../Han/EnvModule.cpp), [quang học](../My/SmartLight_My/optics_control.cpp), [âm thanh](../Hai/AudioDSP/AudioDSP.ino) và [BLE](../Hieu/arduino_ble/smart_room_ble_node/ble_module.cpp).

## 2. Đo trên bo thật

Dùng **INA219 đo phía dương** và một bộ ghi I²C độc lập (bo thứ hai hoặc bộ chuyển USB–I²C tương thích 3,3 V trên Ubuntu). Bộ ghi tiếp tục lấy mẫu khi Nano ngủ. Dùng cùng sơ đồ cho cả bốn phép đo.

- **Đường tải:** cực dương nguồn DC ổn áp → VIN+ của INA219 → shunt → VIN− của INA219 → chân VIN của Nano Sense Rev2. Chọn nguồn phù hợp để điện áp **tại VIN của Nano** nằm trong dải 5–21 V của bo. Nối cực âm nguồn về GND Nano và GND bộ ghi. LED mô phỏng quạt trên D2 và RGB thuộc tải đo. Nếu dùng quạt với nguồn riêng, ghi rõ phần công suất quạt nằm ngoài phép đo này. [Pinout và dải VIN](https://docs.arduino.cc/resources/pinouts/ABX00069-full-pinout.pdf)
- **Đường ghi:** cấp VCC logic INA219 từ 3,3 V của bộ ghi, nối GND chung, SDA/SCL về bộ ghi với pull-up 3,3 V. Rút USB cấp nguồn của Nano trong lượt đo dòng. Máy tính có thể dùng USB cấp cho bộ ghi và kết nối BLE tới Nano. [Sơ đồ đấu INA219](https://learn.adafruit.com/adafruit-ina219-current-sensor-breakout/wiring)
- **Thu dữ liệu:** đọc giá trị điện trở shunt thực trên module, cấu hình hiệu chuẩn phù hợp và ghi chu kỳ chuyển đổi/lấy mẫu. Ghi timestamp, điện áp bus phía tải, dòng mA, mã lượt và pha đo. Với Sleep, lấy trung bình đoạn ổn định giữa cửa sổ 30 giây, tách hai đoạn chuyển tiếp. Ghi độ phân giải và sai lệch zero nếu dòng gần giới hạn đo của module. [Thông số INA219](https://www.ti.com/product/INA219)

| Phép đo | Điều kiện thực hiện và thông tin cần ghi |
|---|---|
| Sleep | MCU đã ngủ, ngoại vi và kết nối ở cấu hình đã công bố. Ghi riêng khoảng dòng ổn định và thời điểm thức. |
| Active | Bo đọc cảm biến, thu PDM và chạy FFT. Ngắt kết nối, dừng quảng bá BLE. Ghi điện áp, mức PWM, trạng thái quạt và thời gian đo. |
| Active có truyền BLE | Giữ cùng tải cảm biến và đầu ra như Active. Kết nối dashboard, bật nhận thông báo mỗi giây và đo qua nhiều chu kỳ. Kết quả là dòng trung bình khi có kết nối và truyền dữ liệu. Chỉ báo cáo đỉnh dòng phát nếu thiết bị đo có đủ độ phân giải thời gian. |
| Bình thường và Eco | Đo hai chế độ vận hành trên cùng bo, cùng nguồn, ánh sáng đầu vào, trạng thái quạt và điều kiện kết nối. Ghi độ sáng LED đầu ra thực tế vì Eco có giới hạn PWM. |

Lưu dữ liệu gốc với thời gian, trạng thái hoặc mã lượt đo, điện áp và dòng điện kèm đơn vị. Ghi thêm phiên bản firmware, dụng cụ, thang đo, thời gian lấy mẫu của INA219, độ dài mỗi lượt và các tải đang bật. Với tín hiệu biến thiên, công bố khoảng lấy trung bình để thành viên khác có thể tính lại từ dữ liệu gốc.

## 3. Tính toán và nghiệm thu

- Tính công suất từ điện áp và dòng cùng thời điểm. Với dữ liệu V và mA, tích có đơn vị mW. Tổng hợp dòng trung bình theo từng cấu hình. Nếu khoảng lấy mẫu khác nhau, dùng trung bình có trọng số thời gian.
- Tính mức giảm dòng khi vào Eco bằng `100 × (I_bình_thường − I_eco) / I_bình_thường`. Ghi điều kiện so sánh ngay cạnh kết quả và vẽ biểu đồ từ bảng số đo.
- Chọn một kịch bản sử dụng và ghi thời gian ở từng trạng thái. Các khoảng thời gian phải tách biệt, tổng bằng thời gian của kịch bản. Tính `I_tb = Σ(I_i × t_i) / Σt_i`. Khi đo ở phía pin, thời lượng ước tính theo giờ bằng dung lượng pin khả dụng (mAh) chia cho `I_tb` (mA). Nếu đo phía tải sau bộ chuyển đổi, quy về công suất phía pin với điện áp và hiệu suất đã ghi.
- Đưa vào báo cáo chung của Thắng kết quả kiểm tra hai đường thoát Eco, số liệu qua nhiều lần ngủ/thức và cấu hình đo có thể tái lập. Dùng đúng bản firmware tích hợp đã ghi phiên bản để chốt số và chuẩn bị slide.
- Khi chưa có bo, pin hoặc thiết bị đo, vẫn chuẩn bị được mã, biểu mẫu dữ liệu và công thức xử lý. Đánh dấu kết quả phần cứng là **chờ đo**. Chỉ điền số liệu thực nghiệm và thời lượng pin khi có dữ liệu cùng giả định pin được ghi rõ.

Yêu cầu đo ba trạng thái ở [báo cáo, trang 1–2](../TONG_QUAN_NHOM1.pdf#page=1), phân công năng lượng ở trang 4–5 và giao tiếp phục vụ đo ở trang 38.

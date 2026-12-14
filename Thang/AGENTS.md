# Thắng — Tích hợp firmware và điều khiển phòng

## Phạm vi và đầu ra

Khi thực hiện phần Thắng, hãy tạo trong `Thang/` một sketch Arduino có thể biên dịch và nạp cho Nano 33 BLE Sense của nhóm. Dùng một cặp `setup()` và `loop()` để xử lý cảm biến thật, điều khiển đèn/quạt và đồng bộ với dashboard của Hiếu. Bàn giao cả sơ đồ khối, bảng phân bổ chân, bảng chuyển trạng thái và kịch bản demo có kết quả kiểm thử.

Bốn thư mục `Hieu/`, `My/`, `Han/` và `Hai/` là bản mã đã chốt dùng để học. Chỉ đọc các thư mục này. Đặt mã điều phối, phần chuyển đổi dữ liệu và mọi điều chỉnh phục vụ tích hợp trong `Thang/`. Ghi rõ cách đưa các mô-đun vào bản build để một thành viên khác có thể biên dịch lại từ thư mục dự án. Thắng đảm nhiệm cả hai phần. Hoàn thành firmware tích hợp trước, sau đó triển khai phần năng lượng trong [hướng dẫn quản lý nguồn](../Duy/AGENTS.md).

## 1. Ghép các mô-đun vào một vòng lặp

| Mô-đun tham chiếu | Việc phải thực hiện |
|---|---|
| [BLE của Hiếu](../Hieu/arduino_ble/smart_room_ble_node/smart_room_ble_node.ino) | Dùng cấu trúc sketch làm điểm xuất phát. Trong bản tích hợp, thay nhánh dữ liệu mô phỏng bằng số đo thật. Khởi tạo `SmartRoom-N1`, đăng ký hàm xử lý lệnh và gọi `blePoll()` thường xuyên. Giữ đặc tả GATT tương thích với dashboard đã chốt. |
| [Quang học của My](../My/SmartLight_My/optics_control.cpp) | Khởi tạo bằng `opticsInit()`, gọi `opticsUpdate()` thường xuyên và đọc `opticsPopGesture()` một lần cho mỗi lần xử lý. Lấy trạng thái đèn, mức PWM thực tế và chế độ phòng từ mô-đun. |
| [Môi trường của Hân](../Han/EnvModule.cpp) | Khởi tạo bằng `envInit(pin)`, cập nhật qua `envUpdate()`, lấy bản ghi bằng `envGetData()`. Giữ bộ lọc và hai ngưỡng làm mát của Hân. Chỉ xuất bản số đo khi đã có mẫu hợp lệ. |
| [Âm thanh của Hải](../Hai/AudioDSP/AudioDSP.ino) | Đưa phần khởi tạo PDM và xử lý khung vào các hàm mà sketch chính có thể gọi. Giữ nguyên các đặc trưng FFT, ngưỡng phân loại và cửa sổ vỗ đôi. Đặt nhánh thoát khi chưa đủ 512 mẫu trong hàm xử lý âm thanh để BLE, quạt và đèn vẫn được phục vụ. Lấy sự kiện qua `getAudioEvent()`. |

### Bảng chân đã chốt cho Nano 33 BLE Sense Rev2

| Chân | Nối với | Hành vi |
|---|---|---|
| D2 | LED mô phỏng quạt qua điện trở 1 kΩ về GND, hoặc ngõ vào driver tương thích logic 3,3 V và kích mức cao | Bộ điều phối là nơi duy nhất ghi chân. HIGH bật, LOW tắt. Đặt LOW khi khởi động, khi ngủ và khi khôi phục chưa xong. Với quạt thật dùng tầng công suất phù hợp với tải. |
| D4 | Để trống trên breadboard | Truyền `envInit(D4)` để mã Hân tiếp tục xuất yêu cầu làm mát theo thuật toán gốc. Đọc `coolingActive` để quyết định D2. |
| D3 / D5 / D6 | R / G / B của LED âm chung, mỗi kênh có điện trở riêng | My sở hữu PWM khi chạy. Bộ quản lý nguồn được đưa cả ba kênh về 0 sau khi dừng lịch cập nhật. |
| D7 | Nút nhấn thường hở nối xuống GND, dùng `INPUT_PULLUP` | Trong bản đo, cạnh nhấn có chống dội yêu cầu một lượt Sleep 30 giây. Chỉ nhận lượt tiếp sau khi đã nhả. Đây là ngõ yêu cầu ngủ, nguồn đánh thức là bộ định thời. |
| D13 / LED_BUILTIN | LED báo kết nối trên bo | Dành cho chỉ báo kết nối, tắt khi đo Sleep. |

Cảm biến tích hợp dùng bus nội bộ `Wire1`. INA219 dùng bus của bộ ghi ngoài, vì vậy Nano không cần dành chân I²C cho phép đo. Mục tiêu build là `arduino:mbed_nano:nano33ble`; đối chiếu nhãn Sense Rev2 trên bo trước khi đấu. [Pinout Arduino Sense Rev2](https://docs.arduino.cc/resources/pinouts/ABX00069-full-pinout.pdf)

## 2. Thống nhất trạng thái phòng và quyền điều khiển

- **Chuyển chế độ.** Dùng chung một hàm áp dụng Bình thường, An ninh hoặc Eco cho cả lệnh web và cử chỉ. Khi vẫy ngang, My đã đổi chế độ bên trong mô-đun. Đọc `opticsGetRoomMode()` rồi áp dụng đúng kết quả ấy. Với lệnh từ web, đặt chế độ quang học qua `opticsSetRoomMode()`. Cả hai đường đều cập nhật BLE và chính sách nguồn của Duy.
- **Đèn.** Chuyển các lệnh Auto/Manual, bật/tắt và chỉnh PWM từ web sang các hàm của My. Giữ hành vi vẫy lên/xuống đã chốt. Gửi phản hồi từ trạng thái đèn sau xử lý. `opticsGetLux()` trả số đếm Clear đã lọc, trong khi dashboard ghi lux. Nêu rõ đơn vị tương đối này trong bảng tín hiệu và khi demo.
- **Quạt.** Chỉ một nơi được ghi chân quạt vật lý. Auto dùng quyết định của Hân dựa trên chỉ số nóng bức (HI), bật ở HI ≥ 32 °C và tắt ở HI ≤ 29,5 °C. Hai lệnh cưỡng bức phải tiếp tục có hiệu lực qua các lượt lấy mẫu. Dùng D4 làm đầu ra nội bộ của mô-đun Hân và D2 làm đầu ra vật lý theo bảng chân trên.
- **Âm thanh và cảnh báo.** Quy ước demo đề xuất là một `EV_CLAP` đảo đèn một lần ở Bình thường, một `EV_IMPACT` ở An ninh chốt cảnh báo và gọi `bleTriggerUrgentAlert()`. Lệnh xóa cảnh báo phải được phản ánh trên dashboard. Ghi rõ cách xử lý `EV_DOUBLE_CLAP` và `EV_OTHER`. GATT hiện có một mã vỗ tay, còn bộ phân loại trả về va đập chung. Chỉ gán những nhãn có dữ liệu nhận diện tương ứng.
- **Dữ liệu BLE.** Nhân áp suất (kPa) và độ dốc (kPa/giờ) với 10 trước khi gọi `bleSetEnvironment()`. Ánh xạ xu hướng −1/0/+1 lần lượt thành `WEATHER_FALLING_RAIN`, `WEATHER_STABLE`, `WEATHER_RISING_CLEAR`. Truyền trạng thái quạt thực, chế độ quạt và mức tiện nghi. Bảo đảm sự kiện cử chỉ hoặc âm thanh chờ gửi không bị bản cập nhật định kỳ ghi đè.
- **Giao tiếp giữa hai giai đoạn.** Ngay trong phần Thắng, gom việc phục vụ môi trường, quang học, âm thanh, BLE và ghi đầu ra vào một vòng điều phối. Dùng trạng thái nguồn riêng với chế độ phòng. Chỉ chạy các hàm cập nhật thông thường ở trạng thái RUN. Chuẩn bị hai điểm gọi `suspendModules()` và `resumeModules()` trong lớp tích hợp để giai đoạn Duy dùng lại. Giai đoạn Thắng phải build và chạy độc lập khi phần đo chưa được triển khai.
- **Eco và Sleep.** Eco giữ lịch môi trường 500 ms, quét cử chỉ và BLE hoạt động, giới hạn LED ở 50% và gửi định kỳ mỗi 3 giây. Giai đoạn Duy bổ sung đường RUN → SUSPENDING → SLEEP → RESUMING → RUN, do nút đo D7 khởi phát. Sleep giữ RAM ở System ON, thức sau 30 giây, khôi phục chế độ phòng cũ và quảng bá lại `SmartRoom-N1`. Thứ tự dừng, phục hồi và tiêu chí đạt nằm trong [quy trình của Duy](../Duy/AGENTS.md).

## 3. Kiểm thử và bàn giao

| Phép thử trên cùng một bản firmware | Kết quả cần quan sát |
|---|---|
| Chuyển chế độ bằng một lần vẫy ngang, rồi đổi lại từ web | Mỗi thao tác chỉ đổi một lần. Màu đèn, chế độ trên web và chu kỳ cập nhật BLE khớp nhau. |
| Đổi độ sáng, bật/tắt đèn rồi trở về Auto | LED vật lý phản hồi, dữ liệu PWM và trạng thái trên web theo kịp quá trình đổi sáng. |
| Giữ quạt ở Bật tay/Tắt tay qua nhiều chu kỳ 500 ms rồi trả về Auto | Chân quạt giữ đúng lệnh. Kiểm tra riêng chuỗi HI 30 → 32 → 31 → 29,5 °C với quạt ban đầu tắt, kỳ vọng tắt → bật → bật → tắt. Nếu dùng dữ liệu thử cho chuỗi này, ghi rõ trong kết quả. |
| Vỗ tay khi Bình thường, tạo va đập khi An ninh rồi xóa cảnh báo | Mỗi sự kiện chỉ gây một phản hồi theo bảng trạng thái. Ghi `droppedSamples` và `droppedAudioEvents` trước/sau khi vừa thu âm vừa thao tác BLE. |
| Ngắt/kết nối lại dashboard và thực hiện ba lượt ngủ/thức sau khi ghép phần Duy | Dashboard đọc lại đúng trạng thái. Sau khi thức, nhận được mẫu mới và thực hiện được một lệnh web. |

Ghi lệnh build, phiên bản bo/thư viện và kết quả thực tế. Tách các phép đã chạy trên bo khỏi các phép mới kiểm tra bằng dữ liệu thử. Đánh dấu bước cần phần cứng nếu buổi chạy hiện tại chưa có bo.

Phân công ở [báo cáo, trang 3–5](../TONG_QUAN_NHOM1.pdf#page=3). Đối chiếu giao tiếp BLE ở trang 33–39 và sơ đồ âm thanh ở trang 117–118.

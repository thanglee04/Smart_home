# My — Ánh sáng và điều khiển bằng cử chỉ

Mô-đun dùng APDS9960 tích hợp trên bo để đọc mức sáng và nhận diện bốn hướng vẫy tay. Ở chế độ tự động, phòng càng tối thì LED càng sáng. Giá trị `opticsGetLux()` trong phiên bản này là số đếm kênh Clear đã lọc, dùng làm mức sáng tương đối.

| Tệp | Chức năng |
|---|---|
| [optics_control.h](SmartLight_My/optics_control.h) | Khai báo chế độ phòng, sự kiện cử chỉ, các hàm đọc trạng thái và điều khiển đèn. |
| [optics_control.cpp](SmartLight_My/optics_control.cpp) | Đọc cảm biến, lọc ánh sáng, xử lý cử chỉ và thay đổi dần độ sáng bằng PWM. |
| [SmartLight_My.ino](SmartLight_My/SmartLight_My.ino) | Sketch thử độc lập, in cử chỉ, chế độ và độ sáng qua Serial ở 115200 baud. |

## Chạy thử độc lập

Mở sketch trong Arduino IDE với thư viện `Arduino_APDS9960`. Theo sơ đồ trang 10, nối LED RGB âm chung về GND, ba kênh đỏ, lục và lam lần lượt nối D3, D5 và D6 qua một điện trở 150–220 Ω cho mỗi kênh.

- Vẫy phải hoặc trái để chuyển lần lượt qua các chế độ Bình thường, An ninh và Tiết kiệm điện theo hai chiều.
- Vẫy lên để chuyển sang chỉnh tay và tăng độ sáng thêm 20 điểm phần trăm.
- Vẫy xuống để bật/tắt đèn khi đang ở Auto, hoặc giảm 20 điểm phần trăm khi đang chỉnh tay.

Sơ đồ, thuật toán và mã nguồn nằm ở trang 6–19 của [báo cáo nhóm](../TONG_QUAN_NHOM1.pdf).

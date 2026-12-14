# Hân — Cảm biến môi trường và điều khiển làm mát

Mô-đun đọc nhiệt độ, độ ẩm và áp suất mỗi 500 ms. Bộ lọc trung bình trượt dùng tối đa 10 mẫu. Từ kết quả đã lọc, mô-đun tính chỉ số nóng bức, điểm sương và xu hướng áp suất.

| Tệp | Chức năng |
|---|---|
| [EnvModule.h](EnvModule.h) | Khai báo cấu trúc `EnvData`, hàm khởi tạo, đọc dữ liệu và ngủ/thức cảm biến. Bản trong báo cáo chọn `BOARD_REV2`. |
| [EnvModule.cpp](EnvModule.cpp) | Đọc cảm biến, lọc dữ liệu, tính các chỉ số và điều khiển chân mô phỏng quạt. |

## Giao tiếp với sketch chính

Gọi `envInit(relayPin)` trong `setup()`, gọi `envUpdate()` thường xuyên trong `loop()` và lấy bản ghi mới nhất bằng `envGetData()`. Sketch chọn chân quạt qua tham số `relayPin`, mặc định là `LED_BUILTIN`. Hai hàm `envSleep()` và `envWake()` điều khiển cụm cảm biến môi trường.

- Quạt bật khi chỉ số nóng bức đạt 32 °C và tắt khi chỉ số giảm đến 29,5 °C.
- `EnvData.pressure` dùng kPa và `pressureSlope` dùng kPa/giờ. Khi chuyển cho mô-đun BLE của Hiếu, nhân hai giá trị với 10 để đổi sang hPa và hPa/giờ.
- Rev2 dùng thư viện `Arduino_HS300x` cho nhiệt độ và độ ẩm. Nhánh Rev1 dùng `Arduino_HTS221`. Cả hai nhánh dùng `Arduino_LPS22HB` cho áp suất.

Phần lý thuyết ở trang 20–25 và hai tệp mô-đun ở trang 26–29 của [báo cáo nhóm](../TONG_QUAN_NHOM1.pdf).

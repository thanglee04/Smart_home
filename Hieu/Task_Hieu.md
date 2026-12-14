# Hiếu — Truyền thông BLE và giao diện web

Mô-đun của Nguyễn Trung Hiếu kết nối bo Arduino Nano 33 BLE Sense với trình duyệt. Ba kênh GATT gửi dữ liệu môi trường, ánh sáng và trạng thái hệ thống. Kênh thứ tư nhận lệnh đổi chế độ phòng, điều khiển đèn, quạt và xóa cảnh báo.

| Tệp | Chức năng |
|---|---|
| [ble_module.h](arduino_ble/smart_room_ble_node/ble_module.h) | Khai báo các kiểu dữ liệu, mã lệnh và hàm giao tiếp BLE. |
| [ble_module.cpp](arduino_ble/smart_room_ble_node/ble_module.cpp) | Đóng gói dữ liệu, xử lý kết nối và gửi thông báo định kỳ hoặc khẩn cấp. |
| [smart_room_ble_node.ino](arduino_ble/smart_room_ble_node/smart_room_ble_node.ino) | Sketch chạy thử với BLE thật và dữ liệu cảm biến mô phỏng. Bản trong báo cáo đặt `ENABLE_STANDALONE_TEST = 1`. |
| [index.html](web_dashboard/index.html), [style.css](web_dashboard/style.css), [app.js](web_dashboard/app.js) | Hai màn hình giám sát và điều khiển, biểu đồ, nhật ký và xuất CSV. |
| [chay_web_local.bat](chay_web_local.bat) | Mở dashboard trên Windows bằng máy chủ Python tại cổng 8080. |

## Chạy thử độc lập

1. Mở sketch trong Arduino IDE, chọn bo Nano 33 BLE, cài thư viện `ArduinoBLE` và nạp chương trình.
2. Trên Windows có Python, chạy `chay_web_local.bat`. Trên Linux, chạy `python3 -m http.server 8080 --directory web_dashboard` từ thư mục `Hieu`, rồi mở `http://localhost:8080`.
3. Trong Chrome hoặc Edge, bấm **Kết nối BLE** và chọn **SmartRoom-N1**. Mở Serial Monitor ở 115200 baud để gửi `c` (vỗ tay), `a` (báo động) hoặc `g` (cử chỉ) và quan sát phản hồi trên web.

Đặc tả và hướng dẫn nằm ở trang 30–39, mã nguồn ở trang 40–116 của [báo cáo nhóm](../TONG_QUAN_NHOM1.pdf).

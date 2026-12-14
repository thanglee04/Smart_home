# Nguyên lý hoạt động của kết nối BLE và dashboard — Hiếu

Bo Nano 33 BLE Sense giữ trạng thái của phòng và cung cấp dữ liệu qua một dịch vụ GATT. Trình duyệt kết nối với thiết bị có tên `SmartRoom-N1`, đọc trạng thái ban đầu, đăng ký nhận thay đổi và gửi lệnh điều khiển về bo. Hai chiều dùng các kênh riêng trong cùng dịch vụ.

```mermaid
flowchart LR
    A["Số đo và trạng thái trên bo"] --> B["Bộ đệm GATT"]
    B -->|"Read / Notify"| C["Dashboard"]
    C -->|"Write · 3 byte"| D["Bộ xử lý lệnh trên bo"]
    D --> A
```

## Từ số đo đến biểu đồ

Các hàm `bleSetEnvironment()`, `bleSetOptical()` và `bleSetSystemStatus()` đóng gói giá trị vào ba bộ đệm. Trường nhiều byte dùng thứ tự little-endian, tức byte thấp đi trước. Hai đầu thống nhất hệ số để truyền số thập phân dưới dạng số nguyên. Ví dụ, 28,50 °C được mã hóa thành 2850 và trình duyệt chia lại cho 100.

| Kênh | Chiều và kích thước | Nội dung theo thứ tự truyền |
|---|---|---|
| Môi trường | Bo → web, 13 byte | Nhiệt độ, độ ẩm, áp suất, chỉ số nóng bức và điểm sương chiếm hai byte mỗi trường. Ba byte cuối chứa độ dốc áp suất, xu hướng thời tiết và các bit trạng thái tiện nghi/quạt. Đầu vào áp suất dùng hPa, độ dốc dùng hPa/giờ. |
| Quang học | Bo → web, 6 byte | Hai byte mức sáng, sau đó mỗi trường một byte cho PWM, chế độ đèn, trạng thái bật/tắt và cử chỉ. Dashboard ghi đơn vị lux, còn mô-đun của My xuất mức sáng tương đối từ kênh Clear. |
| Hệ thống | Bo → web, 8 byte | Chế độ phòng, cảnh báo, sự kiện âm thanh và mức âm thanh chiếm bốn byte đầu. Bốn byte cuối biểu diễn thời gian chạy theo giây. |
| Điều khiển | Web → bo, 3 byte | Mã lệnh, tham số thứ nhất và tham số thứ hai. Ý nghĩa của hai tham số phụ thuộc lệnh. |

Trong vòng lặp, `blePoll()` phục vụ kết nối và cập nhật các kênh đến hạn. Chu kỳ mặc định là 1 giây. Trong sketch thử, lệnh từ web chuyển sang Eco đặt chu kỳ thành 3 giây. Cử chỉ, âm thanh và cảnh báo có thể đánh dấu gửi sớm để lần gọi `blePoll()` kế tiếp xử lý ngay. Sau khi gửi, firmware xóa mã sự kiện tức thời trong bộ đệm. Trạng thái cảnh báo có trường riêng, nên dashboard vẫn có thể hiển thị cảnh báo ở lần cập nhật sau.

## Từ thao tác trên web đến phản hồi của bo

Khi kết nối, dashboard đăng ký thông báo trên ba kênh, đọc giá trị ban đầu và yêu cầu đồng bộ bằng lệnh `0xFF`. JavaScript giải mã từng gói để cập nhật thẻ số đo, biểu đồ và nhật ký. Khi người dùng thao tác, web xếp các lần ghi lệnh theo thứ tự. Với thanh trượt PWM, web chờ 120 ms sau lần thay đổi gần nhất để gộp các thao tác kéo liên tiếp.

Ví dụ, khi chọn điều khiển tay và bật đèn ở 75%, web gửi ba byte `03 01 4B` ở hệ thập lục phân. Bo đọc mã `03` là lệnh đặt đèn thủ công, `01` là bật và `4B` là 75. Hàm xử lý lệnh cập nhật trạng thái rồi yêu cầu đồng bộ để trình duyệt hiển thị phản hồi từ bo. Trong sketch bàn giao, `ENABLE_STANDALONE_TEST = 1` dùng kết nối BLE thật với dữ liệu môi trường mô phỏng.

Đối chiếu đặc tả ở [báo cáo, trang 33–39](../TONG_QUAN_NHOM1.pdf#page=33), phần đóng gói trong [ble_module.cpp](arduino_ble/smart_room_ble_node/ble_module.cpp) và phần giải mã trong [app.js](web_dashboard/app.js).

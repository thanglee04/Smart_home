# Nguyên lý hoạt động của cảm biến ánh sáng, cử chỉ và đèn RGB — My

APDS9960 trên bo đảm nhiệm hai việc. Ánh sáng phòng quyết định độ sáng tự động của LED. Hướng di chuyển của bàn tay quyết định chế độ phòng hoặc mức sáng thủ công. Vi điều khiển đọc cả hai qua bus I²C nội bộ `Wire1`, địa chỉ cảm biến `0x39`.

```mermaid
flowchart LR
    A["Ánh sáng phòng"] --> B["Kênh Clear và bộ lọc EMA"]
    B --> C["Mức sáng tự động"]
    G["Tia hồng ngoại phản xạ từ tay"] --> H["Nhận diện hướng vẫy"]
    H --> D["Chế độ phòng và lệnh đèn"]
    C --> E["Tính PWM mục tiêu cho R, G, B"]
    D --> E
    E --> F["Đổi dần PWM trên D3, D5, D6"]
```

## Vì sao phòng tối thì đèn sáng hơn?

Các photodiode của cảm biến biến ánh sáng thành dòng điện. Mạch tích phân và bộ chuyển đổi số tạo ra bốn giá trị đỏ, lục, lam và Clear. Firmware dùng **Clear** làm thước đo ánh sáng tổng. Hàm `opticsGetLux()` trả về số đếm Clear đã lọc theo thang tương đối.

1. **Lọc dao động.** Mẫu đầu khởi tạo bộ lọc. Với các mẫu sau, giá trị mới bằng 0,6 lần kết quả trước cộng 0,4 lần mẫu Clear mới. Nhờ vậy, một bóng tay lướt qua chỉ tác động một phần lên mức sáng mục tiêu.
2. **Đổi mức sáng thành PWM.** Ở Auto, chương trình giới hạn kết quả lọc trong khoảng 0–1500 rồi ánh xạ ngược sang 100–0%. Khi đèn đang bật ở chế độ Bình thường, mức Clear đã lọc bằng 750 cho mục tiêu khoảng 50%.
3. **Điều khiển LED.** PWM thay đổi tỷ lệ thời gian mỗi kênh màu được cấp dòng trong một chu kỳ. Mỗi lần cập nhật cách nhau ít nhất 15 ms, giá trị PWM của từng kênh tiến tối đa 4 đơn vị trên thang 0–255 về phía mục tiêu. Vì thế đèn sáng hoặc tối dần. LED RGB âm chung nối về GND, ba kênh R/G/B nối D3/D5/D6 qua điện trở riêng 150–220 Ω.

## Cách một lần vẫy tay trở thành lệnh

LED hồng ngoại phát sáng về phía bàn tay. Bốn photodiode định hướng nhận ánh sáng phản xạ với cường độ và thời điểm khác nhau. Dữ liệu theo hai trục trái–phải và lên–xuống cho biết hướng di chuyển. `opticsUpdate()` thường xuyên kiểm tra cử chỉ. Sau mỗi khoảng 3 giây, hàm tạm chuyển sang đọc màu và quay lại quét cử chỉ khi có mẫu hoặc sau thời hạn 300 ms. Cử chỉ xảy ra trong cửa sổ đọc màu có thể bị bỏ lỡ.

| Cử chỉ | Tác động trong firmware |
|---|---|
| Phải / trái | Bật đèn và chuyển sang chế độ kế tiếp / trước đó trong vòng Bình thường → An ninh → Tiết kiệm → Bình thường. |
| Lên | Bật đèn, chuyển sang chỉnh tay và tăng mức sáng thủ công thêm 20 điểm phần trăm, tối đa 100%. |
| Xuống | Ở Auto, đảo trạng thái bật/tắt. Ở chỉnh tay, giảm 20 điểm phần trăm và tắt khi về 0%. |

Chế độ phòng quyết định màu của LED. Bình thường dùng ba kênh bằng nhau để tạo màu trắng. An ninh ưu tiên xanh dương. Eco tạo màu vàng ấm và giới hạn độ sáng mục tiêu ở 50%. Khi đọc phản hồi, `opticsGetPwmPercent()` lấy kênh PWM hiện tại lớn nhất, nên giá trị có thể đang tăng hoặc giảm dần. `opticsPopGesture()` trả về cử chỉ đang chờ rồi xóa cờ.

Đối chiếu [nguyên lý và sơ đồ đấu nối, trang 6–10](../TONG_QUAN_NHOM1.pdf#page=6) với [optics_control.cpp](SmartLight_My/optics_control.cpp).

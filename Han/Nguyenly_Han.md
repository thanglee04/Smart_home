# Nguyên lý đo môi trường và điều khiển làm mát — Hân

Mô-đun chuyển nhiệt độ, độ ẩm và áp suất thành ba kết quả có ý nghĩa trong phòng. Chỉ số nóng bức điều khiển quạt mô phỏng, điểm sương cho biết nhiệt độ có thể bắt đầu ngưng tụ và độ dốc áp suất mô tả xu hướng khí áp theo thời gian.

```mermaid
flowchart LR
    A["Nhiệt độ và độ ẩm"] --> B["Trung bình trượt từng kênh"]
    P["Áp suất"] --> B
    B --> H["Chỉ số nóng bức"]
    B --> D["Điểm sương"]
    B --> S["Độ dốc áp suất"]
    H --> F["Hai ngưỡng bật và tắt quạt"]
```

## Từ cảm biến đến giá trị đã lọc

Bản Rev2 trong mã dùng HS3003. Độ ẩm làm thay đổi điện dung của phần tử polymer, còn phần tử bán dẫn tích hợp đo nhiệt độ. Nhánh Rev1 dùng HTS221. Ở cả hai nhánh, LPS22HB đo áp suất thông qua biến dạng của màng silicon làm thay đổi điện trở của các phần tử đo. Vi điều khiển đọc kết quả số qua I²C.

`envUpdate()` cho phép lấy một bộ mẫu mới khi đã qua ít nhất 500 ms từ lần trước. Mỗi kênh có một bộ đệm vòng 10 mẫu. Khi có mẫu mới, chương trình trừ mẫu sắp bị thay rồi cộng mẫu mới vào tổng. Trung bình bằng tổng chia cho số mẫu thực có, nên kết quả ngay khi khởi động cũng dùng đúng mẫu số. Sau khi đầy, cửa sổ bao phủ khoảng 5 giây lấy mẫu.

## Ba đại lượng được tính từ số đo

| Đại lượng | Phép tính trong firmware | Cách đọc kết quả |
|---|---|---|
| Chỉ số nóng bức (HI) | Dùng nhiệt độ và độ ẩm đã lọc. Khi nhiệt độ dưới 26,7 °C hoặc độ ẩm dưới 40%, lấy HI bằng nhiệt độ. Ở vùng nóng ẩm còn lại, đổi sang °F, áp dụng hồi quy Rothfusz rồi đổi về °C. | Hai phòng có cùng nhiệt độ có thể cho HI khác nhau do độ ẩm. Bộ điều khiển quạt dùng HI này. |
| Điểm sương | Dùng công thức Magnus với `γ = ln(RH/100) + 17,625 × T/(243,04 + T)`, rồi tính `Td = 243,04 × γ/(17,625 − γ)`. T tính bằng °C, RH theo phần trăm và phải lớn hơn 0 để tính logarit. | Khi một bề mặt lạnh đến gần hoặc dưới Td, hơi nước trong phòng có thể ngưng tụ trên đó. |
| Độ dốc áp suất | Sau khi có đủ 10 mẫu, lưu áp suất lọc làm mốc. Mỗi khi qua ít nhất 60 giây, tính chênh lệch áp suất chia cho thời gian thực đã trôi qua theo giờ, rồi cập nhật mốc. | Từ +0,15 kPa/giờ trở lên trả mã +1 (tăng), từ −0,15 trở xuống trả −1 (giảm), ở giữa trả 0 (ổn định). |

## Vì sao quạt vẫn chạy khi HI giảm xuống 31 °C?

Quạt dùng hai ngưỡng để tránh đóng ngắt liên tục. Khi HI đạt **32 °C**, mô-đun bật quạt. Khi HI giảm đến **29,5 °C**, mô-đun tắt quạt. Trong khoảng giữa, kết quả phụ thuộc vào trạng thái trước đó. Chẳng hạn, với chuỗi HI **30 → 32 → 31 → 29,5 °C** và quạt ban đầu tắt, trạng thái lần lượt là **tắt → bật → bật → tắt**. `applyHysteresis()` ghi kết quả lên chân được chọn qua `envInit(relayPin)`.

`envGetData()` trả các chỉ số và cờ `coolingActive` cho chương trình chính. Áp suất và độ dốc dùng kPa và kPa/giờ. Giao diện BLE của Hiếu dùng hPa và hPa/giờ, tương ứng với giá trị môi trường nhân 10. Mã xu hướng giảm −1 của Hân tương ứng với mã BLE 2.

Đối chiếu [nguyên lý và thuật toán, trang 20–29](../TONG_QUAN_NHOM1.pdf#page=20) với [EnvModule.cpp](EnvModule.cpp).

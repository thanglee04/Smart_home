# Nguyên lý nhận diện vỗ tay và va đập — Hải

Mô-đun thu âm liên tục, tìm đoạn âm thanh nổi lên khỏi nền ồn rồi phân loại đoạn đó theo thời lượng và phân bố năng lượng trong phổ. Khi hai đoạn đều được phân loại là tiếng vỗ, khoảng cách giữa thời điểm bắt đầu của chúng quyết định có phát sự kiện vỗ đôi hay không.

```mermaid
flowchart LR
    A["Micro PDM 16 kHz"] --> B["Bộ đệm vòng"]
    B --> C["Khung 512 mẫu"]
    C --> D["RMS và phổ FFT"]
    D --> E["Gom các khung thành sự kiện"]
    E --> F["Phân loại theo luật"]
    F --> G["Ghép vỗ đôi và đưa vào hàng đợi"]
```

## Từ mẫu âm thanh đến một sự kiện

1. **Thu và chia khung.** Hàm nhận dữ liệu PDM ghi mẫu mono vào bộ đệm vòng 4.096 mẫu. Vòng lặp lấy từng khung 512 mẫu liên tiếp, tương đương 32 ms ở 16 kHz. Cách này cho phép micro tiếp tục thu trong khi chương trình xử lý khung trước. Khi bộ đệm đầy, bộ đếm `droppedSamples` ghi nhận số mẫu bị bỏ.
2. **Đo độ mạnh và phân tích phổ.** Chương trình trừ trung bình của khung để bỏ thành phần một chiều, rồi tính RMS (căn trung bình bình phương biên độ). Mẫu qua cửa sổ Hamming và FFT 512 điểm. Mỗi ô phổ cách nhau 31,25 Hz. Mã cộng năng lượng ở các ô 8–15, 16–127 và 128–256 để tính tỷ lệ dải thấp, trung và cao. Trọng tâm phổ là trung bình tần số có trọng số theo năng lượng.
3. **Đo nền ồn.** Trung bình RMS của 100 khung đầu, khoảng 3,2 giây, tạo thành nền tham chiếu. Ngưỡng mở sự kiện bằng giá trị lớn hơn giữa 100 và 2,5 lần nền. Ngưỡng duy trì bằng giá trị lớn hơn giữa 65 và 1,6 lần nền. Bản Stage 8.3 giữ các ngưỡng này sau hiệu chuẩn.
4. **Gom khung.** Một khung có RMS đạt ngưỡng mở bắt đầu sự kiện. Mã tích lũy các khung còn đạt ngưỡng duy trì và chốt sự kiện sau 4 khung liên tiếp dưới ngưỡng hoặc khi đã tích lũy 31 khung. Khi đó, thời lượng và các đặc trưng phổ trung bình của sự kiện mới được đưa vào bộ phân loại.

## Luật phân loại theo thứ tự ưu tiên

Trong bảng, “dải cao” và “dải trung” là phần trăm năng lượng, “trọng tâm” đo bằng Hz. Chương trình chọn hàng đầu tiên thỏa điều kiện.

| Điều kiện của sự kiện | Kết quả |
|---|---|
| Dài từ 320 ms trở lên | Âm khác (`OTHER`) |
| Dài hơn 160 ms và ngắn hơn 320 ms | Chưa chắc chắn (`UNCERTAIN`) |
| Dải cao ≥ 45% và trọng tâm ≥ 3.870 Hz | Va đập có nhiều năng lượng tần cao (`IMPACT`) |
| Dải cao ≤ 1% và trọng tâm ≤ 1.300 Hz | Va đập trầm (`IMPACT`) |
| Dài ≤ 32 ms, dải trung ≥ 90%, dải cao ≤ 5,5%, trọng tâm 1.100–1.600 Hz | Gõ bề mặt (`IMPACT`) |
| Dài từ 64 đến 160 ms, dải cao ≥ 1,4%, trọng tâm 880–3.870 Hz | Vỗ tay (`CLAP`) |
| Các trường hợp còn lại | Chưa chắc chắn (`UNCERTAIN`) |

Các ngưỡng trên xuất phát từ các mẫu nhóm đã thu. Phần ghi chú trong mã cho biết nhóm chưa kiểm chứng chúng trên một tập thử độc lập. `IMPACT` biểu diễn tiếng va đập chung.

## Vì sao báo vỗ đơn có độ trễ?

Sau lần vỗ thứ nhất, firmware giữ lại sự kiện để chờ tiếng thứ hai. Khoảng cách được tính theo **thời điểm bắt đầu hai tiếng** bằng số khung đã xử lý. Dưới 200 ms, tiếng thứ hai được bỏ qua như tiếng dội. Từ 200 đến 900 ms, cặp tiếng tạo một `EV_DOUBLE_CLAP`. Khi cửa sổ kết thúc, firmware phát `EV_CLAP` nếu không còn sự kiện bắt đầu trong cửa sổ đang chờ phân loại. Một tiếng va đập hoặc âm khác cũng có thể chốt sớm lần vỗ đơn đang chờ.

Ví dụ, hai tiếng đều được phân loại `CLAP` và bắt đầu cách nhau 12 khung (384 ms) tạo **một sự kiện vỗ đôi**. Chương trình chính đọc sự kiện qua `getAudioEvent()` từ hàng đợi 8 vị trí. Kết quả `UNCERTAIN` xuất hiện trong dữ liệu chẩn đoán qua Serial và không tạo lệnh điều khiển.

Đối chiếu [sơ đồ xử lý và phân loại, trang 117–118](../TONG_QUAN_NHOM1.pdf#page=117) với [AudioDSP.ino](AudioDSP/AudioDSP.ino).

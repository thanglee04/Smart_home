# Hải — Nhận diện âm thanh bằng PDM và FFT

[AudioDSP.ino](AudioDSP/AudioDSP.ino) chứa sketch DSP Stage 8.3 cho Nano 33 BLE Sense Rev2. Tên tệp được đặt theo chức năng vì báo cáo chỉ ghi tiêu đề “Code”. Micro thu ở 16 kHz. Mỗi khung 512 mẫu tương ứng 32 ms. Sketch tính đặc trưng năng lượng và phổ để phân loại vỗ tay, va đập, âm thanh khác hoặc trường hợp chưa chắc chắn.

## Chạy thử độc lập

1. Mở sketch trong Arduino IDE với thư viện `PDM` của gói bo mạch và `arduinoFFT` có API `ArduinoFFT<float>`.
2. Mở Serial Monitor ở 115200 baud. Giữ yên lặng trong 3,2 giây đầu để hiệu chuẩn nền ồn, rồi chờ thông báo `READY_FOR_AUDIO_EVENTS`.
3. Thử một tiếng vỗ, hai tiếng vỗ cách nhau 200–900 ms và một tiếng gõ. Theo dõi các dòng sự kiện, bộ đếm mẫu bị bỏ và bộ đếm sự kiện bị mất. Có thể gửi nhãn như `clap-1m-A-train` trước khi thu để đối chiếu các dòng CSV.

Trong vòng lặp tích hợp, `getAudioEvent()` lấy lần lượt các sự kiện `EV_CLAP`, `EV_DOUBLE_CLAP`, `EV_IMPACT` hoặc `EV_OTHER`. Hàng đợi có 8 vị trí và trả `EV_NONE` khi đã đọc hết. Mã phân loại giữ riêng kết quả chưa chắc chắn và chỉ đưa các sự kiện đã xác định vào hàng đợi.

Sơ đồ xử lý, luật phân loại và mã nguồn nằm ở trang 117–128 của [báo cáo nhóm](../TONG_QUAN_NHOM1.pdf).

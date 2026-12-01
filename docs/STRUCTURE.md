# Hai ESP32 và vị trí debug

```mermaid
flowchart LR
    Sensors["DHT22 GPIO15 · đất GPIO34"] --> Dev["ESP32 Dev"]
    Dev -->|"ESP-NOW v2 · số đo"| S3["ESP32-S3"]
    S3 -->|"ESP-NOW v2 · lệnh tưới"| Dev
    Dev -->|"GPIO4"| Pump["Mạch công suất · bơm"]
    Dev -->|"ESP-NOW v2 · trạng thái thực tế"| S3
    S3 <-->|"MQTT"| Dashboard["Broker · dashboard"]
```

Dev đọc cảm biến mỗi 10 giây và gửi gói đo đến S3. S3 lọc số đo, chạy fuzzy và chính sách tưới rồi trả lệnh có cùng bộ đếm khởi động và số thứ tự của gói đo. Lệnh này xác nhận S3 đã nhận gói. Dev chỉ chạy một lệnh cho mỗi lần đo. Một lệnh có thời gian dương hết hiệu lực sau 3 giây. Dev trả trạng thái GPIO4 và số lần tưới về S3 để phát lên MQTT. Dashboard gửi cấu hình luật tới S3 qua `config/set`.

## Module

| Module | Chạy trên bo | Trách nhiệm |
| --- | --- | --- |
| `src/sensor/SensorApp.cpp` | Dev | Đọc cảm biến, gửi tối đa 6 lần, nhận lệnh và báo trạng thái bơm. |
| `src/SensorService.cpp` | Dev | Đọc DHT22 và ADC độ ẩm đất, đặt cờ hợp lệ. |
| `src/PumpController.cpp` | Dev | Giới hạn xung và điều khiển GPIO4. |
| `src/RadioLink.cpp` | Cả hai | Kiểm tra MAC, phiên bản và loại gói trước khi đưa vào queue. |
| `src/WateringDecision.cpp` | S3 | Bỏ gói cũ/trùng, lọc EMA, chạy fuzzy, gửi lệnh, nhận trạng thái bơm và giám sát timeout. |
| `src/WateringApp.cpp` | S3 | Chuyển số đo và trạng thái bơm sang BLE/MQTT. |
| `src/MqttService.cpp` | S3 | Kết nối broker, phát telemetry và trạng thái bơm, nhận cấu hình luật. |

Gói ESP-NOW v2 dài 40 byte. Loại `Measurement` mang số đo. Loại `Command` mang thời gian bơm 0–1500 ms và đồng thời xác nhận số đo. Loại `PumpState` mang trạng thái thực tế của Dev. Cờ `Simulated` chỉ được đặt khi Dev nhận số đo giả qua USB Serial. Trong phép thử này S3 gửi xung 1000 ms cho đất ≤ 10% và 0 ms cho đất ướt. Gói cũ v1 không được firmware v2 chấp nhận nên phải nạp lại cả hai bo.

## Kiểm tra

Xem [README](../README.md) để lấy lệnh build và nạp. Dev dùng `esp32_sensor`, S3 dùng `esp32_motor_s3`. Sau khi nạp, mở Serial Monitor 9600 baud.

| Quan sát | Ý nghĩa |
| --- | --- |
| Dev in `seq=... flags=... send=1` | Dev đã gửi số đo. |
| S3 in `seq=... command=... ms` | S3 đã tính lệnh cho số đo đó. |
| Dev in `seq=... command=... ms` | Dev đã nhận lệnh. GPIO4 chỉ bật khi lệnh hợp lệ và thời gian đủ ngưỡng. |
| Dashboard hiện `pump/state` | Trạng thái GPIO4 do Dev gửi về qua ESP-NOW. |
| S3 in `sensor_timeout` | Không có số đo mới trong 30 giây. Dev không nhận lệnh mới nên không tạo xung bơm mới. |

Khi chưa gắn cảm biến, Dev có thể in `flags=0` và `command=0 ms`. Đây là phép thử đường truyền hai chiều với bơm tắt. Nếu Dev chỉ in `send=1..6` mà không có `command=...`, kiểm tra MAC, kênh Wi-Fi và phiên bản firmware trên hai bo. Hotspot đã thử dùng kênh 11. Nếu xóa NVS của Dev, khởi động lại S3 để đồng bộ bộ đếm khởi động.

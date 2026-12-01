# Hệ thống tưới tự động với hai ESP32

ESP32 Dev đọc nhiệt độ, độ ẩm không khí và độ ẩm đất mỗi 10 giây, rồi gửi số đo đến ESP32-S3 bằng ESP-NOW. S3 tính thời gian tưới bằng luật fuzzy và gửi lệnh về Dev. Dev điều khiển bơm ở GPIO4 và báo trạng thái thực tế về S3. Dashboard nhận dữ liệu và gửi cấu hình luật qua MQTT.

```mermaid
flowchart LR
    Dev["ESP32 Dev · cảm biến"] -->|"ESP-NOW · số đo"| S3["ESP32-S3 · điều khiển"]
    S3 -->|"ESP-NOW · lệnh tưới / xác nhận số đo"| Dev
    Dev -->|"ESP-NOW · trạng thái bơm"| S3
    Dev -->|"GPIO4"| Pump["Mạch công suất và bơm"]
    S3 <-->|"Wi-Fi hotspot · MQTT/TCP"| Broker["MQTT broker"]
    Broker <-->|"MQTT/WebSocket"| UI["Dashboard trên laptop"]
```

## Chạy lại khi hai bo đã nạp firmware

1. Bật hotspot **2,4 GHz** trên laptop và cấp nguồn cho cả hai bo. Bộ đã thử dùng **kênh 11**. Hai bo tự khởi động và trao đổi ESP-NOW trực tiếp.
2. Mở PowerShell tại thư mục chứa `index.html` và chạy `python -m http.server 8000 --bind 127.0.0.1`. Giữ terminal này mở trong khi dùng dashboard.
3. Mở [dashboard cục bộ](http://localhost:8000), điền URL WebSocket của broker và Device ID đã cấu hình trên S3. Bấm **Kết nối MQTT → Giám Sát Live**. Với broker thử nghiệm đã dùng trong dự án, URL là `ws://test.mosquitto.org:8080/mqtt`.

Khi thấy **Broker OK · ESP32 online**, dashboard đã nhận trạng thái của S3. Để xác nhận đường truyền hai chiều, xem dòng `command=... ms` trên Serial của Dev và dòng `seq=... command=... ms` trên S3. Nạp lại **cả hai firmware** sau thay đổi giao thức ESP-NOW này.

**Phân biệt đường điều khiển và đường hiển thị:** S3 nhận số đo từ Dev qua ESP-NOW, quyết định thời gian tưới rồi gửi lệnh bơm về Dev qua ESP-NOW. Dev bật/tắt GPIO4 và đèn GPIO2 theo lệnh đó, sau đó báo trạng thái thực tế về S3. S3 mới phát trạng thái lên broker MQTT để dashboard hiển thị. Đèn sáng/tắt chứng minh Dev đã điều khiển ngõ ra; chỉ khi trạng thái bơm trên dashboard cũng đổi tương ứng thì mới xác nhận thêm đường **Dev → S3 → MQTT → dashboard**. Dashboard hiện gửi cấu hình luật tưới qua MQTT, **chưa có nút bật/tắt bơm thủ công qua MQTT**.

## Cài đặt và nạp lần đầu trên Windows

### 1. Xác định phần cứng và cổng USB

| Bo đã thử | Vai trò và chân | Môi trường PlatformIO | Cổng đã dùng |
| --- | --- | --- | --- |
| ESP32 Dev | DHT22 DATA ở GPIO15, ngõ analog cảm biến đất ở GPIO34, GPIO4 đến mạch công suất bơm, đèn tích hợp GPIO2 | `esp32_sensor` | COM8 |
| ESP32-S3 | Tính lệnh tưới, kết nối MQTT và BLE | `esp32_motor_s3` | COM22 |

Cần VS Code với PlatformIO và Python 3 để chạy web. Có thể kiểm tra liên lạc chỉ với hai bo có nguồn, trước khi gắn cảm biến và bơm. Mở thư mục dự án trong VS Code, chạy trong PowerShell:

```powershell
$pio = "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe"
& $pio device list
```

Cắm từng bo để nhận ra cổng USB tương ứng. Nếu Windows cấp số COM khác, thay số đó trong các lệnh bên dưới. Biến `$pio` chỉ có hiệu lực trong terminal vừa khai báo.

### 2. Cấu hình MAC, kênh và MQTT

Khi clone dự án lần đầu, tạo hai file cấu hình cục bộ bằng các lệnh sau. Lệnh giữ nguyên file đã có, kể cả mật khẩu và MAC đã điền.

```powershell
if (!(Test-Path include/RadioSettings.h)) {
    Copy-Item include/RadioSettings.example.h include/RadioSettings.h
}
if (!(Test-Path include/MqttSettings.h)) {
    Copy-Item include/MqttSettings.example.h include/MqttSettings.h
}
```

Trong `include/RadioSettings.h`, đặt ba giá trị trong namespace `RadioSettings`. Đây là cặp **MAC Wi-Fi STA** và kênh đã chạy thử:

```cpp
constexpr uint8_t sensorMac[6] = {0xB4, 0xBF, 0xE9, 0x0D, 0xFD, 0x8C};
constexpr uint8_t motorMac[6]  = {0xE8, 0x3D, 0xC1, 0xFA, 0x62, 0xF8};
constexpr uint8_t channel = 11;
```

Nếu dùng bo khác, có thể nạp lần đầu với MAC trống để đọc dòng `[Radio] ... STA MAC=...` của từng bo ở Serial Monitor 9600 baud. Trên S3, sau khi kết nối hotspot, dòng `[Wi-Fi] Hotspot channel=...` cho biết kênh thực tế. Điền hai MAC và kênh, rồi nạp lại.

Trong `include/MqttSettings.h`, điền cấu hình mà **S3** dùng để lên dashboard:

| Trường | Giá trị cần điền |
| --- | --- |
| `kWifiSsid`, `kWifiPassword` | Tên và mật khẩu hotspot 2,4 GHz của bạn. Laptop có thể chia sẻ Internet từ Ethernet. |
| `kBrokerHost`, `kBrokerPort` | Với broker thử nghiệm ở trên, dùng `test.mosquitto.org` và `1883`. Host chỉ chứa tên miền hoặc IP. |
| `kBrokerUser`, `kBrokerPassword` | Để trống cho kết nối thử nghiệm ẩn danh, hoặc điền tài khoản broker riêng. |
| `kDeviceId` | Chọn ID riêng và nhập **đúng cùng ID** trên dashboard. ID xác định topic và không phải mật khẩu. |

Hai file cấu hình cục bộ đã có trong `.gitignore`. Broker công cộng chỉ phù hợp để thử; dùng broker có xác thực và quyền truy cập riêng khi vận hành bơm. Xem [cấu hình Mosquitto và danh sách topic](docs/MQTT.md).

### 3. Build và nạp đúng firmware

Đóng Serial Monitor đang giữ cổng bằng **Ctrl+C**. Trong PowerShell đã khai báo `$pio`, chạy:

```powershell
# Kiểm tra biên dịch cả hai firmware
& $pio run -e esp32_sensor -e esp32_motor_s3

# Nạp bo điều khiển S3
& $pio run -e esp32_motor_s3 -t upload --upload-port COM22

# Nạp bo cảm biến Dev
& $pio run -e esp32_sensor -t upload --upload-port COM8
```

Chờ `SUCCESS` sau mỗi lần nạp. Sau đó cấp nguồn cho cả hai bo cùng lúc.

### 4. Kiểm tra ESP-NOW trước khi mở dashboard

Mở Serial của **Dev** để xem kết quả gửi. Nếu cần đối chiếu phía nhận, mở terminal thứ hai cho **S3**. Nhấn EN/RESET trên bo cần xem log khởi động.

```powershell
# Terminal cho Dev
& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" device monitor -p COM8 -b 9600
```

```powershell
# Terminal cho S3
& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" device monitor -p COM22 -b 9600
```

Ví dụ log đã thấy trên Dev khi chưa gắn cảm biến:

```text
[Radio] sensor STA MAC=B4:BF:E9:0D:FD:8C configured channel=11
[Sensor] seq=1 flags=0 send=1
[Sensor] seq=1 command=0 ms
[Sensor] seq=2 flags=0 send=1
[Sensor] seq=2 command=0 ms
```

Mỗi `seq` là **một lần đo**. S3 trả một lệnh mang cùng `seq` để xác nhận số đo. `command=0 ms` nghĩa là không tưới. `flags=0` nghĩa là cả hai phép đọc chưa hợp lệ. Khi cả hai phép đọc hợp lệ, Dev báo `flags=3`; trong chế độ mô phỏng hợp lệ, cờ bổ sung làm `flags=7`. Lệnh dương chỉ được Dev chấp nhận một lần trong 3 giây kể từ lúc đo. Các mốc ADC ướt/khô cần hiệu chuẩn trên cảm biến thực tế.

### 5. Xem dữ liệu trên laptop

Chạy web và kết nối dashboard theo phần **Chạy lại** ở đầu trang. `localhost:8000` phục vụ giao diện trên laptop. URL `ws://...` trong giao diện kết nối đến broker. Trên tab **Giám Sát Live**, kiểm tra nhiệt độ, độ ẩm không khí, độ ẩm đất và trạng thái bơm từ Dev. Nếu đang thử hai bo trần, các ô số đo hiển thị `--`; log có thể hiện `Cảm biến lỗi: soil` hoặc `dht`.

## Thử lệnh bơm khi chưa gắn cảm biến

Script [simulate_sensor.py](scripts/simulate_sensor.py) gửi nhiệt độ, độ ẩm không khí và độ ẩm đất giả vào **Dev qua USB Serial**. Dev chuyển số đo qua ESP-NOW với cờ `Simulated`. Chỉ trong chế độ thử này, S3 gửi xung bơm **1000 ms khi độ ẩm đất ≤ 10%** và gửi **0 ms khi đất ướt**, không phụ thuộc luật fuzzy đã lưu. Dev điều khiển GPIO4 và gửi trạng thái bơm về dashboard. Script chờ nhận được lệnh bật (tối đa 60 giây), gửi `SIM STOP` để tắt bơm, rồi mô phỏng đất ướt.

Chế độ thử mới cần **nạp lại cả Dev và S3**. Mở hotspot và cấp nguồn cho cả hai bo. Đóng Serial Monitor đang giữ COM8/COM22 bằng Ctrl+C trước khi nạp. Trong PowerShell tại thư mục dự án:

```powershell
$pio = "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe"
& $pio run -e esp32_sensor -t upload --upload-port COM8
& $pio run -e esp32_motor_s3 -t upload --upload-port COM22
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" scripts/simulate_sensor.py --port COM8
```

Theo dõi log `[Sensor] seq=... command=... ms` và `[Pump] Bat ... ms` trên Dev. Lệnh dương xác nhận đường **Dev → S3 → Dev** đã chạy. Trên dashboard, `pump/state` cho biết GPIO4 thực tế đã bật/tắt. `SIM STOP` yêu cầu Dev tắt bơm ngay và báo mẫu cảm biến lỗi cho S3. Script giữ chế độ mô phỏng bằng cách gửi lại giá trị mỗi 5 giây. Nếu mất Serial hoặc script dừng đột ngột, Dev tự thoát mô phỏng sau 15 giây. Mỗi xung bơm được giới hạn tối đa 1500 ms.

Để xem đồng thời kết quả trên web, giữ một terminal chạy `python -m http.server 8000 --bind 127.0.0.1`, mở `http://localhost:8000`, nhập URL WebSocket và Device ID trùng cấu hình S3, bấm **Kết nối MQTT** rồi chọn **Giám Sát Live**. Trong lúc script chạy, đối chiếu `[Pump] Bat ... ms` / `[Pump] Tat` và đèn GPIO2 trên Dev với mục **Bơm** trên dashboard. Nếu có lệnh và đèn đổi nhưng mục Bơm không đổi, kiểm tra kết nối MQTT của S3, broker và Device ID. Script chiếm COM8 nên không mở Serial Monitor COM8 cùng lúc.

Đèn tích hợp GPIO2 trên Dev sáng đúng lúc GPIO4 ra lệnh bơm chạy và tắt cùng GPIO4. Đèn nguồn cố định trên một số bo vẫn sáng khi bo có điện. Nếu đèn GPIO2 sáng nhưng bơm im lặng, kiểm tra mạch công suất và nguồn cấp riêng của bơm. Nếu Dev chỉ in `send=1..6` mà không in `command=... ms`, kiểm tra S3 đã được cấp nguồn, địa chỉ MAC và kênh Wi-Fi trước.

Bạn có thể đổi thời gian chờ tối đa bằng `--dry-seconds 60` và thời gian thử đất ướt bằng `--wet-seconds 22`. Script tự gửi `SIM STOP` khi kết thúc hoặc khi nhấn Ctrl+C. Sau đó Dev quay về đọc cảm biến thật ở chu kỳ tiếp theo. Kết nối bơm qua mạch công suất phù hợp với nguồn cấp riêng, không nối bơm trực tiếp vào GPIO4.

## Mất kết nối và xử lý lỗi

| Hiện tượng | Cách kiểm tra |
| --- | --- |
| `pio is not recognized` | Dùng biến `$pio` và toán tử `&` như bước 1. |
| `This chip is ESP32-S3, not ESP32` | Chọn `-e esp32_motor_s3` cho S3 ở COM22. Môi trường `esp32_motor` dành cho bo motor dùng chip ESP32 thường. |
| Upload báo lỗi serial hoặc cổng đang bận | Đóng monitor của cổng đó, kiểm tra cáp USB dữ liệu và chạy lại `device list`. |
| Dev chỉ hiện `send=1..6`, không có `command=... ms` | Kiểm tra nguồn S3, hai MAC, firmware **v2** trên cả hai bo và kênh hotspot thực tế. Nếu hotspot đổi kênh, cập nhật `channel` và nạp lại Dev. |
| Tắt Dev nhưng S3 vẫn online | Sau 30 giây kể từ gói mới cuối cùng, S3 báo `sensor_timeout`. Dev không nhận lệnh mới nên không tạo thêm xung bơm. |
| Mất Internet, hotspot vẫn hoạt động | ESP-NOW tiếp tục khi hai bo cùng kênh. S3 vẫn tính lệnh tưới và Dev vẫn điều khiển bơm. Dashboard dùng broker công cộng sẽ ngừng cập nhật đến khi kết nối lại. |
| Tắt hẳn hotspot | S3 thử nối lại Wi-Fi; lúc quét kênh, Dev có thể không nhận lệnh tưới. Khi bật lại hotspot, kiểm tra kênh thực tế trên S3. |
| `localhost:8000` báo `ERR_CONNECTION_REFUSED` | Chạy lại lệnh `python -m http.server` ở đầu trang trong thư mục có `index.html` và giữ terminal mở. |
| Web mở được nhưng thiếu dữ liệu mới | Kiểm tra log MQTT của S3, URL WebSocket, Device ID và dòng lệnh trên Dev. Khi MQTT nối lại, S3 gửi mẫu mới nhất; các mẫu trong thời gian mất mạng không được lưu thành lịch sử. |

Để theo dõi từng bước trong mã nguồn, xem [cấu trúc firmware và vị trí debug](docs/STRUCTURE.md). Cấu hình từng môi trường build nằm trong [platformio.ini](platformio.ini).

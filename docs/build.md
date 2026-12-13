# 펌웨어 설치 · Firmware setup

[한국어](#한국어) · [English](#english) · [README](../README.md)

## 한국어

1. 저장소를 통째로 내려받아 압축을 풉니다. [ATMOS_02F.ino](../firmware/ATMOS_02F/ATMOS_02F.ino)와 헤더 11개가 같은 폴더에 있어야 합니다. 화면 그래픽은 이미 포함돼 있습니다.
2. Arduino IDE의 보드 매니저에서 Espressif Systems의 **esp32 3.3.12**를 설치합니다. 라이브러리 매니저에서 [아래 버전](#dependencies)을 설치합니다.
3. `firmware/ATMOS_02F/ATMOS_02F.ino`를 열고 **ESP32C3 Dev Module**을 선택합니다. **USB CDC On Boot**는 **Enabled**로 설정합니다.
4. 먼저 **확인**으로 컴파일합니다. 실물에 설치할 때는 USB-C 데이터 케이블로 ATMOS-02F를 연결하고 해당 포트를 선택한 다음 **업로드**를 누릅니다.
5. 시리얼 모니터를 **115200**으로 엽니다. `ATMOS subhud`로 시작하는 진단 메시지에서 `oled`, `tft`, `CO2`, `VOCidx`, `NOxidx`, `CDS`를 확인할 수 있습니다.

**조립 후 확인** · 정면에서 숫자가 바로 읽히는지 확인합니다. 프리즘을 거치기 전의 TFT 영상은 좌우가 반전되어 있습니다. OLED가 꺼져 있다면 GND와 3.3 V 순서, SCL과 SDA, 풀업을 확인하세요. 조도 센서를 잠시 가려 자동 조명을 확인하고, 오른쪽 위 버튼을 길게 눌러 수동 켜짐과 꺼짐도 확인합니다.

**Windows 빌드 오류** · 링커가 `.elf` 파일 경로를 읽지 못할 때는 별도 빌드 경로 설정을 지우고 기본 경로를 사용하거나 영문 경로로 지정하세요.

## English

1. Download and extract the entire repository. Keep the [sketch](../firmware/ATMOS_02F/ATMOS_02F.ino) and all 11 headers together. The graphics are already compiled into the header data.
2. In Arduino IDE, install **esp32 3.3.12 by Espressif Systems** in Boards Manager. Use Library Manager for the [dependencies](#dependencies) below.
3. Open `firmware/ATMOS_02F/ATMOS_02F.ino`. Select **ESP32C3 Dev Module** and set **USB CDC On Boot** to **Enabled**.
4. Click **Verify** to compile. To install on an assembled ATMOS-02F, connect a USB-C data cable, choose the device port and click **Upload**.
5. Set Serial Monitor to **115200**. Look for messages starting with `ATMOS subhud`. The fields include `oled`, `tft`, `CO2`, `VOCidx`, `NOxidx` and `CDS`.

**First checks** · The mirrored TFT should read correctly through the prism. If the OLED stays blank, check the order of GND and 3.3 V, SCL and SDA, and the I²C pull-ups. Shade the light sensor briefly to check the automatic light. Hold the upper-right button to try manual On and Off.

**Windows builds** · If the linker cannot open the output `.elf` file, try the default Arduino build directory or an ASCII-only build path.

## Dependencies

| Arduino Library Manager | Version |
| --- | --- |
| U8g2 | 2.36.19 |
| Sensirion Gas Index Algorithm | 3.2.3 |
| Adafruit GFX Library | 1.13.0 |
| Adafruit BusIO | 1.17.4 |
| Adafruit ST7735 and ST7789 Library | 1.12.0 |

## Arduino CLI

Run from the repository root with the Espressif board package index configured. The last command compiles without uploading.

```sh
arduino-cli core install esp32:esp32@3.3.12
arduino-cli lib install "U8g2@2.36.19" "Sensirion Gas Index Algorithm@3.2.3"
arduino-cli lib install "Adafruit BusIO@1.17.4" "Adafruit GFX Library@1.13.0" "Adafruit ST7735 and ST7789 Library@1.12.0"
arduino-cli compile --fqbn esp32:esp32:esp32c3:CDCOnBoot=cdc firmware/ATMOS_02F
```

## Firmware map

| File | 역할 / Responsibility |
| --- | --- |
| ATMOS_02F.ino | 전원, OLED, 버튼, 조명, 주기 제어 / power, OLED, buttons, lighting and main loop |
| AtmosHud.h | HUD 화면과 그래프 / HUD pages, navigation and history |
| PrismDisplay.h | ST7789 좌우 반전 및 상단 버튼 / reflected display and upper keys |
| EnvironmentSensors.h | SCD40, SHT41, SGP41 / I²C sampling and gas indices |
| AirFeedback.h | 환기 전후 비교와 안내 타이머 / ventilation comparison and air tips |
| ChannelOptions.h | 채널별 표시 설정 / per-channel display options |
| WS2812V6.h | 상태 표시등 / RGB status LEDs via RMT |
| *Art.h | 화면 그래픽 데이터 5개 / five pre-rendered graphics headers |

## Pin map

| Signal | ESP32-C3 or TCA9534 |
| --- | --- |
| I²C SDA / SCL | GPIO4 / GPIO5 |
| TFT SCLK / MOSI / DC | GPIO6 / GPIO7 / GPIO10 |
| TFT reset / backlight | TCA9534 P3 / GPIO21 (active low backlight) |
| Upper keys / lower keys | TCA9534 P0, P1 / P4, P5 |
| Buzzer | TCA9534 P2 |
| CdS / front LED PWM / RGB data | GPIO1 / GPIO20 / GPIO2 |
| Power hold / switch sense | GPIO0 / GPIO3 |

## Host tests

These tests exercise the actual comparison and reminder timers without an ESP32. Run from the repository root with a C++17 compiler. Hardware checks still require the assembled unit.

```sh
g++ -std=c++17 -Wall -Wextra -pedantic tests/air_feedback.cpp -o air_feedback_test
./air_feedback_test
```

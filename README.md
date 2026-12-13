# ATMOS-02F · 투명 HUD 공기질 측정기

[한국어](#한국어) · [English](#english) · [펌웨어 다운로드 / Firmware v1.0.0](https://github.com/Airmodeling/ATMOS-02F/releases/tag/v1.0.0) · [제작 영상 / Build video](https://www.youtube.com/watch?v=G6x7YI29kGI) · [회로 및 PCB / OSHWLab](https://oshwlab.com/kimgx05/project_nxrcvrlf)

![ATMOS-02F를 손에 들고 본 정면 HUD와 옆에 세워 둔 기기의 상단 OLED / The front HUD and top OLED on two working units](docs/atmos-02f.jpg)

## 한국어

### 투명한 창에 측정값을 띄워 봤습니다

사진 왼쪽 기기의 노란 프레임 안을 보면 온도와 습도, 이산화탄소 수치가 보입니다. 이 숫자를 표시하는 컬러 디스플레이는 기기 **윗부분**에 달려 있습니다. 1.3인치 ST7789에 화면을 좌우로 뒤집어 그린 뒤 프리즘의 45° 반사면을 이용해 정면에서 글자가 바르게 보이도록 만들었습니다.

책상 위에 세워 두면 정면의 투명창으로 여섯 가지 측정값을 한눈에 볼 수 있습니다. 위에서 내려다볼 때는 작은 OLED로 배터리와 주변 밝기를 확인합니다. 두 화면을 따로 둔 덕분에 조명을 수동으로 켤 때도 정면에 띄워 둔 그래프를 계속 볼 수 있습니다.

공기질 측정기를 만들면서 궁금했던 건 **“지금 창문을 열면 5분 뒤에 이산화탄소가 얼마나 줄어들까?”**였습니다. 그래서 처음 수치를 따로 적어 두지 않아도 시작값과 종료값을 비교할 수 있는 기능을 넣었습니다.

[바로 설치하기](#펌웨어-설치) · [PCB 외 준비물](docs/hardware.md#한국어) · [핀 배치](docs/build.md#pin-map) · [소스 코드](firmware/ATMOS_02F/ATMOS_02F.ino)

### 처음 켰을 때 보이는 화면

전원을 켜면 **환경 한눈에** 화면으로 시작합니다. 하단 버튼을 누르면 여섯 항목을 하나씩 크게 볼 수 있습니다. 개별 화면에는 현재 값과 시간에 따른 변화가 함께 표시됩니다.

| 화면 | 센서 | 표시값을 읽는 방법 |
| --- | --- | --- |
| 01 이산화탄소 | SCD40 | CO₂ 농도(ppm). 환기하기 전과 후의 차이를 비교할 수 있습니다. |
| 02 온도 | SHT41 | 주변 온도(°C) |
| 03 상대습도 | SHT41 | 상대습도(%RH) |
| 04 유기화합물 | SGP41 | VOC 지수. 같은 장소에서 평소와 비교해 어떻게 변하는지 봅니다. |
| 05 질소산화물 | SGP41 | NOx 지수. VOC와 별도로 계산해 표시합니다. |
| 06 주변 밝기 | 상단 CdS | 광저항의 입력값을 0~100%로 환산한 상대 밝기 |

SGP41의 두 값은 Sensirion Gas Index Algorithm으로 계산합니다. 센서가 준비되는 동안에는 값이 비어 있을 수 있습니다. VOC와 NOx의 단위는 지수이며, 특정 기체의 농도(ppb)로 환산할 수 없습니다. 밝기 50%는 조도 50 lx를 뜻하지 않습니다.

### 버튼 네 개로 조작하기

기기를 정면에서 바라본 방향을 기준으로 합니다. 설정을 열 때 **어떤 화면을 보고 있었는지**에 따라 메뉴가 달라집니다.

| 하고 싶은 일 | 조작 |
| --- | --- |
| 측정 화면 넘기기 | 하단 왼쪽 또는 오른쪽 버튼을 짧게 누릅니다. |
| 언어, 테마, 안내 문구, 상태등 바꾸기 | **환경 한눈에**에서 상단 왼쪽을 0.8초간 누릅니다. |
| 특정 항목의 그래프와 기준선 바꾸기 | 해당 측정 화면에서 상단 왼쪽을 0.8초간 누릅니다. |
| 설정 항목 이동 및 값 변경 | 하단 두 버튼으로 줄을 옮기고 상단 두 버튼으로 값을 바꿉니다. |
| 저장하거나 취소하기 | 하단 버튼으로 **저장** 또는 **나가기**를 선택하고 상단 오른쪽을 누릅니다. 나가기를 선택하면 변경을 취소합니다. |
| 전방 조명 조절하기 | 측정 화면에서 상단 오른쪽을 0.8초간 누른 뒤 위쪽 OLED를 봅니다. |
| 전원 끄기 | 스위치를 끄면 두 화면에서 10초 카운트다운이 시작됩니다. 그 안에 다시 켜면 종료가 취소됩니다. |

### 창문을 열고 5분 동안 비교하기

![왼쪽은 환기 비교 설정, 가운데는 환경 한눈에의 안내 문구, 오른쪽은 5분 비교 결과](docs/air-feedback.png)

*화면 디자인 예시입니다. 왼쪽과 오른쪽은 비교 시작과 결과를 보여 줍니다. 가운데는 별도의 환기 안내 예시입니다.*

1. 하단 버튼으로 **이산화탄소** 화면을 열고 ppm 값이 표시될 때까지 기다립니다.
2. 상단 왼쪽을 길게 눌러 설정을 엽니다. 하단 버튼으로 **환기 전후 비교**에 맞춥니다.
3. 상단 오른쪽을 눌러 **5분 측정 시작**을 실행합니다. 기기를 같은 자리에 두고 창문을 엽니다.
4. 5분 뒤 화면 아래 **5분 비교 결과**에서 시작값, 종료값, 차이를 차례로 확인합니다.

그림에서는 1,820 ppm에서 1,240 ppm으로 바뀌었습니다. 종료값에서 시작값을 빼면 **−580 ppm**입니다. 음수는 감소, 양수는 증가를 뜻합니다. 비교에는 화면에서 설정한 보정값을 더하기 전의 CO₂ 측정값을 사용합니다.

오른쪽 위 **5분 변화**는 현재를 기준으로 최근 5분을 계속 비교합니다. 화면 아래 **5분 비교 결과**는 버튼을 누른 시점부터 계산합니다. 시간이 더 지나면 두 값이 달라질 수 있습니다.

### 그래프와 표시 설정

예를 들어 환기 직후의 변화를 자세히 보고 싶다면 CO₂ 화면에서 **그래프 구간을 5분**, **그래프 모양을 꺾은선**으로 저장해 보세요. 온도 화면은 60분으로 두고 같은 시간대의 실내 온도가 어떻게 달라졌는지 살펴볼 수 있습니다.

| 개별 화면 설정 | 동작 |
| --- | --- |
| 표시 보정 | 해당 화면에 표시할 값에 오프셋을 더합니다. 센서 자체의 교정값은 그대로 유지됩니다. |
| 비교 기준선 | 그래프에 원하는 값의 수평선을 그립니다. 기준선을 옮겨도 경고 조건은 바뀌지 않습니다. |
| 기준선 프리셋 | 항목마다 준비된 기준값 세 가지 중에서 고르거나 끌 수 있습니다. |
| 그래프 구간 | 5분은 5초 간격으로, 30분과 60분은 1분 간격으로 기록합니다. |
| 그래프 모양 | 꺾은선과 막대 중에서 선택합니다. |

저장한 설정은 전원을 다시 켜도 유지됩니다. 그래프 기록은 메모리에만 보관하므로 전원을 켤 때마다 오른쪽의 최신 값부터 다시 채워집니다.

### 상태 표시등과 전방 조명

- **옆면과 뒷면**에 있는 WS2812 RGB LED 7개는 CO₂, VOC, NOx 중 각 기준에 비춰 가장 높은 단계에 도달한 항목을 따라 색이 바뀝니다. 전체 설정에서 전체·측면·후면·꺼짐을 선택합니다. 같은 메뉴에서 화면 언어(한국어·영어·일본어), 색상 테마 3종, 환경 안내 문구도 설정합니다.
- **전방 LED 바**는 상단 OLED의 `LAMP MODE` 메뉴에서 상단 두 버튼으로 `AUTO`, `ON`, `OFF`를 선택합니다. 자동 모드에서는 CdS 센서가 약 2.5초 동안 계속 어둠을 감지하면 조명이 서서히 켜집니다. 약 5초간 조작하지 않으면 메뉴가 닫히고, 기기를 재시작하면 자동 모드로 돌아옵니다.

### 펌웨어 설치

**완성된 기기에 설치하려면** [v1.0.0 릴리스](https://github.com/Airmodeling/ATMOS-02F/releases/tag/v1.0.0)에서 [ATMOS-02F-ESP32C3.zip](https://github.com/Airmodeling/ATMOS-02F/releases/download/v1.0.0/ATMOS-02F-ESP32C3.zip)을 받으세요. 압축을 풀고 `README.txt`에서 설치 절차를 확인합니다. 대상은 4 MiB 플래시를 사용하는 ESP32-C3-WROOM-02-N4입니다.

> **아래 두 파일 중 하나만 사용하세요.** 처음 설치할 때 쓰는 전체 이미지는 저장된 설정과 데이터를 포함해 플래시 전체를 덮어씁니다. 이 빌드는 컴파일과 이미지 검증을 마쳤으며 실물 기기에 다시 설치해 확인하지는 않았습니다.

| 용도 | 파일 | 시작 주소 |
| --- | --- | --- |
| 새 보드에 처음 설치 | `ATMOS-02F-ESP32C3-full-0x0000.bin` | `0x0000` |
| 부트로더와 파티션 구성이 동일하고 활성 앱이 `app0`인 기기 업데이트 | `ATMOS-02F-ESP32C3-app-0x10000.bin` | `0x10000` |

**코드를 수정해서 빌드하려면** 저장소 전체를 내려받고 [ATMOS_02F.ino](firmware/ATMOS_02F/ATMOS_02F.ino)와 헤더 11개를 같은 폴더에 둡니다. 화면 그래픽은 헤더에 포함되어 있습니다.

1. Arduino IDE에서 Espressif의 **esp32 3.3.12**와 [라이브러리 5개](docs/build.md#dependencies)를 설치합니다.
2. 스케치를 열고 **ESP32C3 Dev Module**, **USB CDC On Boot → Enabled**를 선택합니다.
3. **확인**으로 컴파일한 뒤 USB-C 데이터 케이블을 연결하고 포트를 선택해 **업로드**합니다.
4. 시리얼 모니터를 **115200**으로 열고 `ATMOS subhud` 메시지에서 `oled`, `tft`, `CO2`, `VOCidx`, `NOxidx`, `CDS`를 확인합니다.

[Arduino IDE 설치 순서](docs/build.md#한국어) · [Arduino CLI 명령](docs/build.md#arduino-cli) · [환기 비교 로직 테스트](docs/build.md#host-tests)

### 펌웨어를 수정할 때 열어 볼 파일

| 수정할 부분 | 소스 |
| --- | --- |
| 전원 종료 순서, 상단 OLED, 전방 LED, 메인 루프 | [ATMOS_02F.ino](firmware/ATMOS_02F/ATMOS_02F.ino) |
| 센서 읽기와 VOC·NOx 지수 계산 | [EnvironmentSensors.h](firmware/ATMOS_02F/EnvironmentSensors.h) |
| 프리즘용 좌우 반전, 상단 버튼 입력 | [PrismDisplay.h](firmware/ATMOS_02F/PrismDisplay.h) |
| 정면 HUD, 그래프 기록, 화면 전환 | [AtmosHud.h](firmware/ATMOS_02F/AtmosHud.h) |
| 항목별 보정 간격, 기준선 프리셋 | [ChannelOptions.h](firmware/ATMOS_02F/ChannelOptions.h) |
| 환기 비교 타이머와 환경 안내 | [AirFeedback.h](firmware/ATMOS_02F/AirFeedback.h) · [테스트 코드](tests/air_feedback.cpp) |
| RGB 상태 표시등 구동 | [WS2812V6.h](firmware/ATMOS_02F/WS2812V6.h) |

### 조립 후 자주 확인하는 부분

**디스플레이를 직접 보니 글자가 반대로 보입니다.**  
ST7789를 바로 보면 좌우가 뒤집혀 있는 것이 정상입니다. 프리즘을 장착하고 정면 투명창에서 확인하세요.

**상단 OLED만 켜지지 않습니다.**  
SSD1315 모듈의 GND와 3.3 V 핀 순서, SCL·SDA 연결, 풀업과 I²C 주소(`0x3C` 또는 `0x3D`)를 [배선 안내](docs/hardware.md#한국어)와 대조하세요.

**환기 비교 결과에 `-- ppm`이 표시됩니다.**  
5분이 지난 뒤 최대 12초 동안 새 CO₂ 측정값을 받지 못한 경우입니다. 시리얼 모니터에서 CO₂ 값이 다시 갱신되는지 확인한 뒤 비교를 시작하세요.

### 제작 영상과 하드웨어 자료

[PCB 분리](https://www.youtube.com/watch?v=G6x7YI29kGI&t=21s) · [프리즘 장착](https://www.youtube.com/watch?v=G6x7YI29kGI&t=81s) · [상단 ST7789와 CdS](https://www.youtube.com/watch?v=G6x7YI29kGI&t=114s) · [보조 OLED](https://www.youtube.com/watch?v=G6x7YI29kGI&t=127s) · [그래프 조작](https://www.youtube.com/watch?v=G6x7YI29kGI&t=169s) · [전방 LED 제어](https://www.youtube.com/watch?v=G6x7YI29kGI&t=186s)

회로도와 PCB는 [OSHWLab 프로젝트](https://oshwlab.com/kimgx05/project_nxrcvrlf)에 정리했습니다. 프리즘과 디스플레이 규격, 배터리, 케이스 고정 나사는 [PCB 외 준비물](docs/hardware.md#한국어)에서 확인할 수 있습니다. 케이스 출력 파일은 이 저장소에 포함되어 있지 않습니다. 제작 영상은 EasyEDA의 지원을 받았습니다.

### 사용 및 배포 조건

© 2026 **Airmodeling**. 개인 학습, 취미 제작 등 비상업·비영리 목적으로 사용할 수 있습니다. 재배포할 때는 원저작자를 표시해 주세요. 상업적 판매와 영리 목적의 수정본 재배포는 금지합니다. [전체 사용 조건](LICENSE.md)을 확인해 주세요. 외부 라이브러리와 OSHWLab의 하드웨어 자료에는 각각의 이용 조건이 적용됩니다.

---

## English

### Building a portable air quality monitor with a transparent HUD

Look through the yellow frame of the unit on the left in the [photo above](docs/atmos-02f.jpg). The numbers appear to float in the window. The 1.3-inch, 240 × 240 ST7789 display sits in the **upper housing**. The ESP32-C3 draws the image in reverse so the text reads correctly after it reflects off the 45° face of the prism.

I wanted to see all six readings from across my desk and still be able to check the battery from above. A second screen, a 128 × 64 SSD1315 OLED, shows battery status, ambient light and the front light menu. I can adjust the light while keeping a graph on the front display.

One question shaped the firmware. **How much does CO₂ change if I open a window for five minutes?** The monitor saves the starting value and calculates the difference, so there’s no need to write anything down.

[Install firmware](#installing-the-firmware) · [Additional parts](docs/hardware.md#english) · [Pin map](docs/build.md#pin-map) · [Arduino sketch](firmware/ATMOS_02F/ATMOS_02F.ino)

### Reading the displays

The monitor starts on the overview. Press either lower button to cycle through six individual pages. Each page pairs a current reading with a history graph.

| Page | Sensor | Reading |
| --- | --- | --- |
| 01 Carbon dioxide | SCD40 | CO₂ in ppm, with a timed ventilation comparison |
| 02 Temperature | SHT41 | Ambient temperature in °C |
| 03 Relative humidity | SHT41 | Relative humidity in %RH |
| 04 VOC | SGP41 | VOC Index, useful for tracking changes relative to the usual conditions in the room |
| 05 NOx | SGP41 | NOx Index, calculated separately from the VOC Index |
| 06 Ambient light | CdS photoresistor on the upper board | Relative brightness from 0 to 100% |

The Sensirion Gas Index Algorithm processes the SGP41 readings. The indices may be blank during startup. They describe relative changes and cannot be read as concentrations of specific gases in ppb. The light percentage is also relative and has no direct conversion to lux.

### Using the four buttons

Left and right refer to the assembled device facing you. The page you start on determines which settings open.

| Task | Controls |
| --- | --- |
| Browse readings | Tap the lower-left or lower-right button. |
| Set language, theme, air tips or RGB lights | Hold upper left for 0.8 seconds on the overview. |
| Change a graph or reference line | Hold upper left for 0.8 seconds on the individual measurement page. |
| Edit a setting | Use the lower buttons to move between rows and the upper buttons to change the value. |
| Finish editing | Select **Save** or **Exit** with the lower buttons and press upper right. Exit discards changes. |
| Control the front light | Hold upper right for 0.8 seconds on a measurement page and look at the top OLED. |
| Shut down | Switch off to start a 10-second countdown on both displays. Switch back on during the countdown to cancel. |

### Comparing CO₂ before and after opening a window

![Korean UI previews showing the comparison menu, an air tip and a completed CO₂ comparison](docs/air-feedback.png)

*The left and right panels illustrate the start and result of a comparison. The center panel shows a separate air tip. The numbers are examples.*

1. Open the **CO₂** page and wait for a valid reading in ppm.
2. Hold upper left to open settings. Use the lower buttons to select the ventilation comparison.
3. Press upper right to start the five-minute timer. Open a window and leave the monitor in place.
4. Read the starting value, final value and difference at the bottom of the CO₂ page.

In the example, CO₂ fell from 1,820 to 1,240 ppm. The monitor subtracts the starting value from the final value, giving **−580 ppm**. A positive result means CO₂ rose. The comparison uses sensor readings before any display offset is applied.

The **five-minute change** in the upper right compares the current value with the reading from five minutes ago. The **comparison result** at the bottom stays tied to the moment you pressed the button. The two values can diverge as time passes.

### Choosing the graph and reference line

For a close look at what happens when you open a window, try a five-minute line graph on the CO₂ page. Keep the temperature page at 60 minutes to see how the room changes over the hour. Each page remembers its own settings.

| Option | What it changes |
| --- | --- |
| Display offset | Shifts the displayed value while leaving sensor calibration intact. |
| Reference line | Draws a horizontal guide at the selected value. Alert thresholds stay the same. |
| Preset | Cycles through three reference values for that channel and an Off position. |
| Time window | The 5-minute view records every 5 seconds. The 30- and 60-minute views record once per minute. |
| Chart style | Select a line or bar graph. |

Saved preferences survive a restart. Graph history lives in RAM, so a fresh graph fills in from the right as samples arrive.

### Status lights and front light

- **Side and rear lights.** Seven WS2812 RGB LEDs follow whichever of CO₂, VOC or NOx is most elevated relative to its own thresholds. The overview settings let you select All, Side, Rear or Off. The same menu offers Korean, English or Japanese, three color themes and optional air tips.
- **Front light bar.** In `LAMP MODE` on the OLED, use the upper buttons to choose `AUTO`, `ON` or `OFF`. In Auto, the light fades in after the CdS sensor registers continuous darkness for about 2.5 seconds. The menu closes after five seconds of inactivity. The device starts in Auto each time it powers up.

### Installing the firmware

**For an assembled unit**, download [ATMOS-02F-ESP32C3.zip](https://github.com/Airmodeling/ATMOS-02F/releases/download/v1.0.0/ATMOS-02F-ESP32C3.zip) from [release v1.0.0](https://github.com/Airmodeling/ATMOS-02F/releases/tag/v1.0.0). Extract it and read `README.txt`. These images target the ESP32-C3-WROOM-02-N4 with 4 MiB of flash.

> **Choose one image.** The full image overwrites the entire flash, including saved settings and data. This build passed compilation and image checks. Installation on a physical unit remains unverified.

| Use | File | Offset |
| --- | --- | --- |
| First installation on a blank board | `ATMOS-02F-ESP32C3-full-0x0000.bin` | `0x0000` |
| Update only with a matching bootloader, matching partitions and `app0` active | `ATMOS-02F-ESP32C3-app-0x10000.bin` | `0x10000` |

**To build from source**, download the repository and keep [ATMOS_02F.ino](firmware/ATMOS_02F/ATMOS_02F.ino) together with its 11 headers. Five of the headers contain the pre-rendered graphics.

1. Install Espressif **esp32 3.3.12** and the [five Arduino libraries](docs/build.md#dependencies).
2. Open the sketch in Arduino IDE. Select **ESP32C3 Dev Module** and set **USB CDC On Boot → Enabled**.
3. Click **Verify**. Connect the device with a USB-C data cable, choose its port and click **Upload**.
4. Open Serial Monitor at **115200**. Look for `ATMOS subhud` and check `oled`, `tft`, `CO2`, `VOCidx`, `NOxidx` and `CDS`.

[IDE setup](docs/build.md#english) · [Arduino CLI commands](docs/build.md#arduino-cli) · [Host tests](docs/build.md#host-tests)

### Where to make changes

| Feature | Source |
| --- | --- |
| Power sequence, OLED, front light and main loop | [ATMOS_02F.ino](firmware/ATMOS_02F/ATMOS_02F.ino) |
| Sensor sampling and gas indices | [EnvironmentSensors.h](firmware/ATMOS_02F/EnvironmentSensors.h) |
| Mirrored TFT output and upper buttons | [PrismDisplay.h](firmware/ATMOS_02F/PrismDisplay.h) |
| HUD pages, graph history and navigation | [AtmosHud.h](firmware/ATMOS_02F/AtmosHud.h) |
| Offset increments and reference presets | [ChannelOptions.h](firmware/ATMOS_02F/ChannelOptions.h) |
| Ventilation timer and air tips | [AirFeedback.h](firmware/ATMOS_02F/AirFeedback.h) · [Tests](tests/air_feedback.cpp) |
| RGB status LEDs | [WS2812V6.h](firmware/ATMOS_02F/WS2812V6.h) |

### First checks after assembly

**The text on the TFT looks backwards.**  
The firmware mirrors the image for the prism. Check that the text reads correctly through the front window once the prism is in place.

**The top OLED stays blank.**  
Check the order of GND and 3.3 V, the SCL and SDA connections, the pull-ups and the I²C address (`0x3C` or `0x3D`) against the [wiring guide](docs/hardware.md#english).

**The comparison ends with `-- ppm`.**  
The monitor waited up to 12 seconds after the five-minute timer expired without receiving a fresh CO₂ reading. Check that the CO₂ field is updating in Serial Monitor before starting another comparison.

### Build video and hardware files

[Separate the boards](https://www.youtube.com/watch?v=G6x7YI29kGI&t=21s) · [Install the prism](https://www.youtube.com/watch?v=G6x7YI29kGI&t=81s) · [Fit the ST7789 and CdS sensor](https://www.youtube.com/watch?v=G6x7YI29kGI&t=114s) · [Add the OLED](https://www.youtube.com/watch?v=G6x7YI29kGI&t=127s) · [Browse graphs](https://www.youtube.com/watch?v=G6x7YI29kGI&t=169s) · [Control the front light](https://www.youtube.com/watch?v=G6x7YI29kGI&t=186s)

The [OSHWLab project](https://oshwlab.com/kimgx05/project_nxrcvrlf) hosts the schematics and PCB design. See [additional hardware](docs/hardware.md#english) for the prism, displays, battery and fasteners. Enclosure print files are outside the scope of this repository. EasyEDA sponsored the build video.

### Use and distribution

© 2026 **Airmodeling**. For non-commercial, non-profit use, including personal study and hobby builds. Credit Airmodeling when redistributing the work. Commercial sales and redistribution of modified versions for profit are prohibited. See the [full terms](LICENSE.md). External libraries and the hardware published on OSHWLab have their own terms.

# ATMOS-02F Firmware

[한국어](#한국어) · [English](#english) · [제작 영상 / Build video](https://www.youtube.com/watch?v=G6x7YI29kGI) · [회로 및 PCB / OSHWLab](https://oshwlab.com/kimgx05/project_nxrcvrlf)

**[Arduino sketch](firmware/ATMOS_02F/ATMOS_02F.ino)** · **[설치 방법](docs/build.md#한국어)** · **[Build guide](docs/build.md#english)** · [Code map](docs/build.md#firmware-map)

`ESP32C3 Dev Module` · `Arduino-ESP32 3.3.12` · `USB CDC On Boot = Enabled`

![ATMOS-02F 공기질 측정기의 전면 HUD와 상단 OLED / Front HUD and top OLED](docs/atmos-02f.jpg)

## 한국어

**ATMOS-02F**는 ESP32-C3로 만든 휴대용 공기질 측정기입니다. 상단 디스플레이의 영상을 좌우 반전해 프리즘에 비추면, 정면의 투명한 창 안에 측정값이 떠 보입니다. 위에서 내려다보면 작은 OLED로 배터리와 주변 밝기를 확인할 수 있습니다.

[추가 부품과 연결 순서](docs/hardware.md#한국어) · [펌웨어 파일 구성](docs/build.md#firmware-map) · [핀 배치](docs/build.md#pin-map)

### 측정과 조작

환경 한눈에 화면에서 이산화탄소, 온도, 상대습도, VOC 지수, NOx 지수, 주변 밝기를 함께 확인합니다. 항목별 화면에서는 지난 5분, 30분 또는 60분의 변화를 꺾은선이나 막대그래프로 볼 수 있습니다.

| 조작 | 동작 |
| --- | --- |
| 아래쪽 두 버튼 | 측정 화면 전환 또는 설정 항목 이동 |
| 왼쪽 위 버튼을 0.8초간 누르기 | 현재 화면의 설정 열기 |
| 설정에서 위쪽 두 버튼 | 선택한 값 변경 |
| 측정 중 오른쪽 위 버튼을 0.8초간 누르기 | OLED에 전방 LED 메뉴 표시. 위쪽 버튼으로 자동, 켜짐, 꺼짐 선택 |
| 전원 스위치 끄기 | 10초 후 전원 종료. 카운트다운 중 다시 켜면 취소 |

**환기 전후 비교**를 하려면 CO₂ 화면에 측정값이 표시된 뒤 설정을 여세요. 아래쪽 버튼으로 환기 비교를 선택하고 오른쪽 위 버튼을 눌러 시작합니다. 기기를 같은 자리에 두고 창문을 열면 5분 뒤 처음 값과 새 측정값을 비교할 수 있습니다.

전체 화면 설정에서 한국어·영어·일본어와 색상 테마를 선택할 수 있습니다. 옆면과 뒷면의 RGB LED 7개는 공기 상태를 표시합니다. 전방 조명은 별도로 제어합니다.

### 제작 자료

- [기판 분리](https://www.youtube.com/watch?v=G6x7YI29kGI&t=21s) · [프리즘 장착](https://www.youtube.com/watch?v=G6x7YI29kGI&t=81s) · [상단 디스플레이와 CdS](https://www.youtube.com/watch?v=G6x7YI29kGI&t=114s) · [전방 LED](https://www.youtube.com/watch?v=G6x7YI29kGI&t=186s)
- 이 저장소에는 펌웨어, 화면 그래픽 데이터, 부품 및 설치 안내가 들어 있습니다. 회로와 PCB는 위 OSHWLab 링크를 참고하세요. 케이스 출력 파일은 포함되어 있지 않습니다.
- VOC와 NOx는 상대 지수이며 주변 밝기는 백분율입니다. 실내 환경 변화를 관찰하는 용도로 제작했습니다.

**[사용 조건](LICENSE.md)** · Airmodeling의 펌웨어는 비상업·비영리 목적으로 사용할 수 있습니다. 재배포할 때 원저작자를 표시해 주세요.

---

## English

**ATMOS-02F** is a portable ESP32-C3 air quality monitor. A prism reflects the mirrored image from a 1.3-inch color display, making the readings appear to float in the front window. A second display on top shows battery status and ambient light.

[Parts and pin order](docs/hardware.md#english) · [Pin map](docs/build.md#pin-map) · [Host tests](docs/build.md#host-tests)

### Measurements and controls

The overview shows CO₂, temperature, relative humidity, VOC Index, NOx Index and ambient light. Individual pages show line or bar charts over 5, 30 or 60 minutes.

| Action | Result |
| --- | --- |
| Press either lower button | Change pages or move between settings |
| Hold the upper-left button for 0.8 s | Open settings for the current page |
| Press an upper button in settings | Adjust the selected value |
| Hold the upper-right button for 0.8 s on a measurement page | Open the front light menu on the OLED. Use the upper buttons to choose Auto, On or Off. |
| Switch off | Start a 10-second countdown. Switch back on to cancel. |

**Compare CO₂ before and after ventilation.** Wait for a valid CO₂ reading, open the page settings, select the ventilation comparison with the lower buttons and press the upper-right button. Open a window and leave the device in place. After five minutes it compares the initial value with a fresh reading.

Overview settings include Korean, English, Japanese and a choice of color themes. Seven side and rear RGB LEDs indicate air conditions independently of the front light.

### Build resources

- [Separate the PCBs](https://www.youtube.com/watch?v=G6x7YI29kGI&t=21s) · [Install the prism](https://www.youtube.com/watch?v=G6x7YI29kGI&t=81s) · [Fit the TFT and CdS sensor](https://www.youtube.com/watch?v=G6x7YI29kGI&t=114s) · [Front LED](https://www.youtube.com/watch?v=G6x7YI29kGI&t=186s)
- This repository includes firmware, pre-rendered graphics, a parts list and build instructions. See OSHWLab above for the circuit and PCB design. Enclosure print files are not included.
- VOC and NOx are relative indices. Ambient light is a percentage. The monitor is intended for observing indoor trends.

**[Use and distribution](LICENSE.md)** · Airmodeling’s firmware is available for non-commercial, non-profit use. Credit Airmodeling when redistributing it.

EasyEDA sponsored the build video.

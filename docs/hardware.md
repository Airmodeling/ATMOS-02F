# PCB 외 준비물 · Additional hardware

[한국어](#한국어) · [English](#english) · [README](../README.md)

## 한국어

기판 4장에 부품 실장을 마친 **1대 기준**입니다. SCD40, SHT41, SGP41과 상태 표시용 WS2812 7개는 PCB 실장 부품입니다. 커넥터가 미실장 상태라면 PCB 부품표와 대조해 별도로 준비하세요.

| 품목 | 수량 | 사양 및 확인 사항 |
| --- | --- | --- |
| ST7789 메인 화면 | 1개 | 1.3인치, 240 × 240, 3.3 V SPI, CS 없는 7핀 모듈 |
| 45° 반사면이 있는 프리즘 | 1개 | 약 25 × 25 × 25 mm. 주문 전에 출력한 프레임의 안쪽 치수와 비교하세요. |
| SSD1315 보조 OLED | 1개 | 128 × 64, I²C 4핀, 3.3 V 풀업, 주소 0x3C 또는 0x3D |
| CdS 조도 센서 | 1개 | 상단 CN3-CDS에 장착하는 2핀 광저항. 빛을 받는 면이 케이스에 가리지 않아야 합니다. |
| 전방 LED 바 | 1개 | 전면 홈에 맞는 3.3 V 조명용 LED 바. 보드에서 PWM으로 밝기 제어 |
| 보호회로 내장 리튬폴리머 배터리 | 1개 | 1,500 mAh, JST-PH 2핀 연결선. 셀 충전 사양과 커넥터 극성을 확인하세요. |
| 3D 프린팅 케이스 | 1세트 | 하단 베이스, 중간 프레임, 상단 하우징, 버튼 캡, 뒤 덮개, 받침대 |
| M2 × 8 mm 스크류 | 필요 수량 | 케이스 고정용 |
| M3 × 15 mm 육각렌치 볼트 | 필요 수량 | 스위치 쪽 조립용 |
| 기타 부자재 | 1세트 | 지지대, 연결선, 미실장된 경우 맞물리는 커넥터 |
| USB-C 데이터 케이블 | 1개 | 펌웨어 업로드 및 USB 5 V 전원 |

### 기판 핀 번호 순서

| 연결부 | 1번부터 순서대로 |
| --- | --- |
| CN2-ST7789 | BLK · DC · RST · MOSI · SCLK · 3.3 V · GND |
| SSD1315 | GND · 3.3 V · SCL · SDA |
| CN3-CDS | GND · CDS ADC |
| 배터리 CN1 / CN2 | BAT+ · GND |

모듈 핀의 인쇄와 기판의 1번 핀을 함께 확인하세요. 전원 보드와 메인 보드 사이의 2 × 3 헤더 두 쌍은 결합 방향에 따라 바깥쪽 행이 뒤집힙니다. 헤더 1~6번은 상대편 5, 6, 3, 4, 1, 2번과 각각 대응합니다. [회로와 기판 확인](https://oshwlab.com/kimgx05/project_nxrcvrlf)

[프리즘 조립](https://www.youtube.com/watch?v=G6x7YI29kGI&t=81s) · [전방 LED 바](https://www.youtube.com/watch?v=G6x7YI29kGI&t=99s) · [상단 화면과 센서](https://www.youtube.com/watch?v=G6x7YI29kGI&t=114s) · [보조 OLED](https://www.youtube.com/watch?v=G6x7YI29kGI&t=127s)

## English

This list covers one monitor with the four PCBs already populated. The SCD40, SHT41, SGP41 and seven RGB status LEDs are on the boards.

| Part | Qty | What to look for |
| --- | --- | --- |
| ST7789 color TFT | 1 | 1.3-inch, 240 × 240, 3.3 V SPI module with seven pins and no CS pin |
| Prism | 1 | Approximately 25 × 25 × 25 mm, with a 45° reflecting surface. Check the actual size against the printed frame before ordering. |
| SSD1315 status OLED | 1 | 128 × 64, four-pin I²C module with pull-ups to 3.3 V. The firmware checks addresses 0x3C and 0x3D. |
| CdS photoresistor | 1 | Two leads, fitted at CN3-CDS on the upper board. Leave its sensing face exposed. |
| Front LED bar | 1 | A 3.3 V light bar that fits the front slot. The board controls its brightness by PWM. |
| Battery | 1 | Protected 1,500 mAh LiPo with a matching two-pin JST-PH lead. Check connector polarity and the cell's charging specification. |
| Printed enclosure | 1 set | Base, middle frame, top housing, button caps, rear cover and feet |
| M2 × 8 mm screws | As needed | Fasten the enclosure parts. |
| M3 × 15 mm hex socket bolts | As needed | Fit at the switch assembly. |
| Other assembly hardware | 1 set | Supports, hookup wire and any mating connectors missing from the PCB assembly |
| USB-C data cable | 1 | For firmware upload and 5 V USB power |

### PCB pin order

| Connector | Starting at pin 1 |
| --- | --- |
| CN2-ST7789 | BLK · DC · RST · MOSI · SCLK · 3.3 V · GND |
| SSD1315 | GND · 3.3 V · SCL · SDA |
| CN3-CDS | GND · CDS ADC |
| Battery CN1 / CN2 | BAT+ · GND |

Check the labels on each display against the PCB pin numbers. Both 2 × 3 connector pairs between the power and main boards reverse the outer rows when mated. Header pins 1 through 6 correspond to pins 5, 6, 3, 4, 1 and 2 on the opposite side. [Schematic and PCB](https://oshwlab.com/kimgx05/project_nxrcvrlf)

[Prism](https://www.youtube.com/watch?v=G6x7YI29kGI&t=81s) · [Front LED bar](https://www.youtube.com/watch?v=G6x7YI29kGI&t=99s) · [Upper display and sensor](https://www.youtube.com/watch?v=G6x7YI29kGI&t=114s) · [Status OLED](https://www.youtube.com/watch?v=G6x7YI29kGI&t=127s)

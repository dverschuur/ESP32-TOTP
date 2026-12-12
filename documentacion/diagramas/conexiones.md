# Diagrama de conexiones

Referencia de montaje de Fase 6. Los nombres de puerto y niveles corresponden al [mapa congelado](../../plan.md#14-hardware-y-mapa-de-pines-congelado). El montaje y la validación de los módulos corresponden al laboratorio.

```mermaid
flowchart LR
    PC["PC · cliente Python"] <-->|"USB · UART0 · 115200 8N1"| ESP["ESP32-WROOM-DA"]
    ESP <-->|"GPIO21 SDA · GPIO22 SCL"| RTC["DS3231 · 3,3 V · 0x68"]
    ENC["Encoder · 3,3 V"] -->|"A GPIO25 · B GPIO26 · SW GPIO32"| ESP
    BTN["Confirmar y cancelar"] -->|"GPIO13 y GPIO14 · activos en bajo"| ESP
    ESP -->|"GPIO16 rojo · GPIO19 verde · GPIO23 azul"| RGB["RGB · resistencia por canal"]
    ESP -->|"GPIO17 TX2 · 9600 8N1"| BUF["Adaptación 3,3 V → 5 V"]
    BUF -->|"D19 RX1"| MEGA["Arduino Mega 2560"]
    MEGA <-->|"D20 SDA · D21 SCL"| LCD["LCD1602 · I²C · 5 V"]
    MEGA -->|"D51 MOSI · D52 SCK · D53 CS"| MATRIX["MAX7219 · SPI · 5 V"]
```

| Origen | Destino | Comprobación del montaje |
|---|---|---|
| USB de datos de la PC | USB del ESP32 | Seleccionar el puerto detectado y cerrar el monitor serie al usar Python. |
| GPIO21, GPIO22 | SDA, SCL del DS3231 | Pull-ups del lado ESP32 a 3,3 V. SQW y 32K quedan sin cable. |
| GPIO25, GPIO26, GPIO32 | A, B y SW del encoder | Verificar secuencia y alimentación del módulo. |
| GPIO13, GPIO14 | Confirmar, cancelar | Cada pulsador cierra a GND. |
| GPIO16, GPIO19, GPIO23 | R, G, B | Una resistencia en serie por color y común según tipo de LED. |
| GPIO17 TX2 | D19 RX1 del Mega | Preferir 74HCT125/74AHCT125 según el [esquema eléctrico](esquema_electrico.md). |
| D20, D21 | SDA, SCL del LCD1602 | Bus I²C del Mega y alimentación LCD a 5 V. |
| D51, D52, D53 | DIN, CLK, CS/LOAD del MAX7219 | Conectar al lado de entrada del módulo. D50 MISO queda sin cable. |
| GND de cada dominio | Tierra común | Incluir ESP32, Mega, fuente de matriz y periféricos. |

GPIO34 es el RX2 interno del firmware y queda sin cable. GPIO33 queda libre. D18 TX1 del Mega queda sin cable. El mapa de conectores del Mega se puede revisar en el pinout oficial. [Pinout Arduino Mega 2560 Rev3](https://docs.arduino.cc/static/edb006e0a180e80b9ea9cf8b4859dcd4/A000067-full-pinout.pdf).

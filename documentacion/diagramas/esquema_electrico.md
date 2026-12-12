# Esquema eléctrico de montaje

Este esquema indica las redes de alimentación, masa y señales. Los números de pines y el sentido de las señales están en el [diagrama de conexiones](conexiones.md). Cablear con las fuentes desconectadas y comprobar polaridad, continuidad y tensión de cada riel antes de instalar los módulos.

```mermaid
flowchart TB
    EU["USB ESP32"] --> E["ESP32"]
    MU["USB Mega"] --> M["Mega"]
    MF["Fuente regulada de 5 V para matriz"] --> X5["+5V_MATRIZ"]
    E --> E3["+3V3_ESP"]
    M --> M5["+5V_MEGA"]
    E3 --> RTC["VCC DS3231"]
    E3 --> ENC["VCC encoder"]
    M5 --> LCD["VCC LCD1602"]
    M5 --> HCT["VCC buffer UART opcional"]
    X5 --> MX["VCC MAX7219"]
    X5 --> CM["100 nF y 10 µF en paralelo"]
    CH["100 nF cerca del buffer"] --- M5
    E --- G["GND común"]
    M --- G
    MF --- G
    RTC --- G
    ENC --- G
    LCD --- G
    HCT --- G
    MX --- G
    CM --- G
    CH --- G
```

| Red o tramo | Conexiones y criterio |
|---|---|
| `+3V3_ESP` | Alimenta RTC y encoder. Verificar que los pull-ups del RTC terminan en este riel. Confirmar química y circuito de carga del módulo antes de colocar batería. El DS3231 conmuta a la entrada de respaldo cuando cae VCC. [DS3231 de Analog Devices](https://www.analog.com/en/products/ds3231.html). |
| `+5V_MEGA` | Alimenta el backpack LCD y, si se instala, el buffer UART. Usar el ajuste de contraste del backpack. |
| `+5V_MATRIZ` | Alimenta VCC del MAX7219 desde la fuente regulada independiente. Colocar 100 nF cerámico y 10 µF cerca de VCC/GND respetando polaridad. Confirmar capacidad con la carga real y usar intensidad inicial 0. [Hoja de datos MAX7219/MAX7221](https://www.analog.com/media/en/technical-documentation/data-sheets/MAX7219-MAX7221.pdf). |
| GND | Une retornos de ambos USB, módulos y fuente de matriz. Mantener separados los rieles positivos, incluso los dos de 5 V. |
| Entradas | Cada pulsador de confirmar y cancelar va entre GPIO y GND. El SW del encoder usa el mismo esquema. El firmware habilita `INPUT_PULLUP`. |
| LED RGB | GPIO16 → 220 Ω → R, GPIO19 → 220 Ω → G y GPIO23 → 220 Ω → B. Con cátodo común, unir el común a GND y usar `RGB_ACTIVE_LOW=false`. Con ánodo común, unir el común a `+3V3_ESP` y ajustar la inversión en el firmware autorizado. Verificar corriente y polaridad. |
| UART con adaptación | GPIO17 → A del canal del 74HCT125/74AHCT125, Y → D19, `/OE` a GND para habilitar y VCC a `+5V_MEGA`. Fijar las entradas de canales libres y deshabilitarlos según la hoja del encapsulado usado. Los modelos HCT/AHCT indicados tienen umbrales de entrada compatibles con TTL. [CD74HCT125 de TI](https://www.ti.com/product/CD74HCT125) · [SN74AHCT125 de TI](https://www.ti.com/product/SN74AHCT125). |

La conexión UART directa funcionó en el prototipo y queda sujeta a la comprobación de margen del montaje final. Instalar una sola ruta para la señal. Mantener TX1 del Mega desconectado y evitar señales hacia placas apagadas. Ningún GPIO del ESP32 debe recibir 5 V.

La MB102 solo es candidata si su entrada coincide con el marcado del módulo y su salida de 5 V mantiene tensión, corriente y temperatura adecuadas con la matriz. Si no cumple, usar la fuente regulada de 5 V aprobada para el laboratorio. Anotar referencia de la fuente, tensión en bornes, corriente y ajuste de intensidad usado en la prueba.

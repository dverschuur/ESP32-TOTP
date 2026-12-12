# Entorno de compilación e inventario del laboratorio

Inspección del 10 de diciembre de 2026 en la PC de desarrollo Windows. Esta máquina se utiliza para compilar y ejecutar pruebas de host. La captura del laboratorio del 9 de diciembre muestra Arduino IDE 2.3.8 y la selección ESP32-WROOM-DA. El equipo indica que allí ya dispone de bibliotecas de Adafruit para RTC e I2C. Las versiones de sus bibliotecas y cores y la identificación de las unidades físicas finales quedan por registrar allí.

## Código y material disponible al inicio de la Fase 0

| Componente | Comportamiento presente en el repositorio | Pendiente |
|---|---|---|
| ESP32 | I2C nativo a 100 kHz, escaneo de DS3231, lectura UTC y OSF, ajuste por `T timestamp`, TOTP SHA1/6/30 con clave pública RFC y autoprueba a 59 s. Publica por USB y por TX2 la salida del diagnóstico. | Validación estricta de fecha y escritura, RTC con Wire/RTClib, claves en NVS, PIN, penalización, entradas, RGB, tareas de aplicación y protocolo autorizado v1. |
| Mega | TWI por registros, detección de backpack PCF8574, LCD1602, recepción UART1 con búfer acotado, trama antigua de código y segundos, errores y aviso tras más de 3 s sin comunicación. | Parser v1, estados de pantalla, caducidad local del código, recuperación del LCD y matriz MAX7219. |
| PC | Requisitos de Python y prueba de integridad de los dos respaldos. | Cliente `status`/`auth`, aprovisionamiento, sincronización y pruebas funcionales en sus fases. |
| Laboratorio previo | El plan informa de HMAC, seis vectores TOTP, NVS, tareas en ambos núcleos, RNG, benchmark, UART y una prueba física RTC → ESP32 → Mega → LCD. El equipo aportó fotografías de resultados anteriores. | En el árbol inicial y en el historial local (commit `934a156`) solo se encontraron los dos sketches de ese último flujo y el PDF del enunciado. Falta el código fuente del diagnóstico extendido. |

Los respaldos son copias directas de los dos `.ino` iniciales. Se comparó el SHA-256 de cada par en Windows. Pytest fija el SHA-256 del contenido con finales de línea LF para que Git pueda extraerlo también en Linux. La única clave literal localizada en los firmwares versionados es la fixture pública RFC. El historial local inspeccionado carece de archivos de aprovisionamiento. Guardar cualquier material privado fuera del repositorio y de Drive.

### Fotografías del laboratorio previo

En la [carpeta aportada por el equipo](../evidencias/laboratorio_previo/drive-download-20261210T233902Z-1-001/) hay ocho JPG originales. Siete muestran pantallas de diagnóstico. La toma `151939247` permite leer la versión del IDE, la placa seleccionada y resultados de HMAC/TOTP. Las tomas `152116569`, `152120544`, `152244233` y `152327560` muestran otras secciones del monitor serie. La toma `153018729` muestra un resumen de terminal con 100/100 y `PASS GLOBAL`; la `162933306` muestra otra sesión de monitor serie. La octava, `183039667`, corresponde a una hoja de ejercicios de inglés y se excluye del conteo de evidencias técnicas. Los archivos originales se conservaron en la ubicación indicada.

## Herramientas locales

| Herramienta | Versión |
|---|---|
| Arduino CLI | 1.6.0, commit `50a0e80da`, distribución oficial Windows 64 bits. SHA-256 del ZIP verificado contra el digest del release: `2769b9b282ce597db9679d8ec14d726d57004ca4205ef4d7a795bf36b6cdc9d8`. |
| Python / pip de la venv | 3.13.5 / 25.1.1 |
| g++ nativo | 14.2.0, MSYS2 UCRT64 Rev2. Se compiló y ejecutó un programa mínimo C++17 con `std::optional`. |
| OpenSSL de host | 3.4.0 de MSYS2 UCRT64. El harness de Fase 1 requiere las cabeceras OpenSSL y `libcrypto` del mismo compilador. Se usa exclusivamente en las pruebas de host. |
| Paquetes Python directos | pyserial 3.5 y pytest 8.4.2 |
| Dependencias instaladas con pytest | colorama 0.4.6, iniconfig 2.3.1, packaging 26.4, pluggy 1.7.0 y Pygments 2.21.0. `pip check` sin conflictos. |

### Placas y bibliotecas instaladas

`core list` y `board listall` confirmaron **ESP32-WROOM-DA Module** (`esp32:esp32:esp32da`, core 3.3.0) y **Arduino Mega or Mega 2560** (`arduino:avr:mega`, core 1.8.8). `board details` confirmó la opción `cpu=atmega2560`. Los índices y el sketchbook aislados estaban vacíos antes de la instalación.

Inventario según `arduino-cli lib list` y los archivos `library.properties` instalados:

| Biblioteca | Autor | Versión instalada | Uso |
|---|---|---|---|
| Adafruit BusIO | Adafruit | 1.17.4 | Dependencia declarada de RTClib; usa Wire/SPI del core. |
| RTClib | Adafruit | 2.1.4 | DS3231 en ESP32. |
| RotaryEncoder | Matthias Hertel | 1.6.0 | Encoder en ESP32. |
| Bounce2 | Thomas O Fredericks y colaboradores | 2.71 | Pulsadores en ESP32. El índice usa `2.71.0` para instalar; el manifiesto declara `2.71`. |
| hd44780 | Bill Perry | 1.3.2 | `hd44780_I2Cexp` en Mega. |
| MD_MAX72XX | majicDesigns | 3.5.1 | Matriz por SPI físico en Mega. |
| Wire / SPI, ESP32 | Hristo Gochkov | 3.3.0 | Incluidas en Arduino-ESP32. |
| Wire / SPI, AVR | Arduino | 1.0 | Incluidas en Arduino AVR Boards 1.8.8. |

### Repetición del entorno Arduino

En esta máquina se extrajo la [CLI oficial 1.6.0](https://github.com/arduino/arduino-cli/releases/tag/v1.6.0) en `.tools/cli/`. La siguiente instrucción de PowerShell selecciona esa copia. Las descargas, bibliotecas y caché están en `.tools/`. Los índices, cores y compiladores se guardan en `%USERPROFILE%\.arduino-token\data`, una ruta corta independiente del IDE. En la ruta larga del proyecto, el GCC del ESP32 falló al buscar `bits/c++config.h` aunque la cabecera estaba instalada. En otra máquina, el verificador utiliza la CLI del PATH cuando falta la copia local.

```powershell
. .\scripts\arduino-local.ps1
arduino-cli version
arduino-cli core list
arduino-cli board listall "ESP32-WROOM-DA Module"
arduino-cli board listall "Arduino Mega"
arduino-cli lib list
```

En una **instalación nueva** de compilación, con acceso de red para descargar las dependencias, se pueden reproducir las versiones seleccionadas con los comandos siguientes. En el laboratorio, inventariar primero los paquetes existentes. Arduino-ESP32 3.3.0 es la referencia de placa del plan y fue la versión elegida para esta PC.

```powershell
$index = 'https://espressif.github.io/arduino-esp32/package_esp32_index.json'
arduino-cli core update-index --additional-urls $index
arduino-cli core install arduino:avr@1.8.8 esp32:esp32@3.3.0 --additional-urls $index
arduino-cli lib update-index
arduino-cli lib install "Adafruit BusIO@1.17.4" "RTClib@2.1.4" "RotaryEncoder@1.6.0" "Bounce2@2.71.0" "hd44780@1.3.2" "MD_MAX72XX@3.5.1"
```

## Resultados locales

### Fase 0

`powershell -NoProfile -File scripts/verify.ps1 -Fase0` terminó con código **0**. Se ejecutaron seis compilaciones y dos pruebas de pytest. Los tamaños son los comunicados por Arduino CLI para esta configuración.

| Sketch | Placa | Programa (bytes) | Variables globales (bytes) |
|---|---|---:|---:|
| `firmware_esp32` | ESP32-WROOM-DA | 336579 | 21172 |
| Respaldo `totp_uart` | ESP32-WROOM-DA | 336579 | 21172 |
| Sonda `perifericos_esp32` | ESP32-WROOM-DA | 327183 | 22280 |
| `firmware_mega` | Mega ATmega2560 | 7280 | 700 |
| Respaldo `lcd_uart` | Mega ATmega2560 | 7280 | 700 |
| Sonda `perifericos_mega` | Mega ATmega2560 | 10382 | 370 |

Pytest informó `2 passed` para la integridad de los respaldos. Las sondas verifican que compilan y enlazan las llamadas al RTC, encoder y pulsadores en ESP32 y al LCD y matriz SPI en Mega. La prueba física de esos periféricos, la orientación de la matriz y las pruebas funcionales del firmware integrado corresponden a las etapas posteriores.

### Fase 1

`powershell -NoProfile -File scripts/verify.ps1 -Fase0 -Fase1` terminó con código **0**. Pasaron siete pruebas de pytest y siete compilaciones. En el ESP32, el firmware de Fase 1 ocupó 325727 bytes de programa y 22312 bytes de variables globales. El diagnóstico de mbedTLS compiló y enlazó con 308399 bytes de programa y 20704 bytes de variables globales. También compilaron el Mega, ambos respaldos y ambas sondas de periféricos.

El harness ejecuta los módulos C++ de TOTP, persistencia y RTC, además del adaptador Wire con una HAL falsa. Verifica HMAC, TOTP y PBKDF2 con OpenSSL y comprueba interoperabilidad contra Python. También compara el blob de 108 bytes y su CRC con `struct` y `zlib`. Las conversiones UTC de host usan el calendario de la biblioteca estándar de C. El build de placa usa mbedTLS, NVS y RTClib del entorno registrado.

La reserva de intento se confirma en NVS antes de evaluar el PIN. Si hay un corte, un arranque nuevo conserva el contador o la penalización reservada. Para devolver `VERIFIED`, la confirmación de la escritura que restablece contador y nivel es obligatoria. `TaskState` recuperará el estado y medirá el período completo desde el reinicio cuando se integre la máquina de estados. Un error de escritura deja la instancia en `ERROR` durante ese arranque.

El RTC mantiene su lectura inválida durante el arranque actual después de un ajuste parcial o sin verificar, hasta recibir un ajuste verificado. Al reiniciar, vuelve a evaluar los registros del DS3231 y el OSF. La comprobación de placa, los fallos físicos pendientes y el inventario restante están en [laboratorio.md](laboratorio.md).

### Refactorización de los sketches activos

Pasaron siete compilaciones y ocho pruebas de pytest. El ESP32 activo, con las llamadas a Wire y RTClib reunidas en `rtc_wire.cpp`, ocupó 325699 bytes de programa y 22312 bytes de variables globales. El Mega activo quedó en 140 líneas y en su compilación final ocupó 11520 bytes de programa y 807 bytes de variables globales con Wire y `hd44780_I2Cexp`. La prueba de host ejecuta el sketch del Mega con un LCD simulado y verifica recepción CRLF, tramas incompletas e inválidas, timeout UART, rollover y recuperación del LCD. Los dos respaldos coinciden con sus archivos versionados de origen.

### Fase 2

`powershell -NoProfile -File scripts/verify.ps1 -Fase0 -Fase1` terminó con código 0. Se ejecutaron siete compilaciones y trece pruebas. Las pruebas vuelven a cubrir los vectores TOTP, el backend de host y la interoperabilidad de Fase 1. El diagnóstico para ejecutar mbedTLS en la placa compiló y enlazó.

El loop del ESP32 es el único dueño del estado y de NVS en esta fase. Un sondeo de entradas entrega eventos físicos por una cola acotada y un trabajador de PBKDF2 entrega solo coincidencia, rechazo o error. El PIN se borra de los búferes de aplicación al entregar o cancelar el trabajo. La máquina de estados descarta resultados de generaciones anteriores y pasa a error ante pérdida de eventos. El muestreo RTC y la indicación RGB siguen activos durante la verificación de un PIN.

El harness de Fase 2 ejecuta los módulos C++ reales con almacenamiento e interfaces de GPIO simulados. La compilación para ESP32 usa RotaryEncoder y Bounce2 reales. El resultado de los casos de rebote y giro en placa queda pendiente de la visita al laboratorio.

### Fase 3

Antes de implementar se repitió el verificador de Fase 2. Pasaron siete compilaciones y trece pruebas. El harness de Fase 3 añade seis escenarios de protocolo. Ejecuta el parser, el controlador, la autorización física, la criptografía basada en OpenSSL y el formato de ambas UART con almacenamiento y colas simulados. Comprueba la trama PROVISION de 206 bytes sin LF, PENDING antes de la confirmación, rechazo y expiración, comparación del MAC con un fixture calculado en Python, gestión del resultado de TIME, vistas TOTP y heartbeat a través del rollover.

El verificador con `-Fase0 -Fase1 -Fase3` compiló los dos firmwares, los dos respaldos, las dos sondas de periféricos y los diagnósticos de mbedTLS y núcleos. Tras el ajuste final de TIME, el verificador con `-Fase3` terminó con código 0 y pytest informó `19 passed`. El build operativo ESP32 ocupó 366995 bytes de programa y 25592 bytes de variables globales. El diagnóstico de núcleos ocupó 367475 y 25600 bytes, respectivamente.

En el ESP32, TaskCrypto y TaskRTC se fijan al núcleo 0. TaskInput, TaskState y TaskUART se fijan al núcleo 1. TaskState es el único dueño del estado y NVS, y TaskRTC el único dueño de Wire. UART2 usa TX17 y RX34 interno sin conexión. TaskUART entrega la última vista y vuelve a comprobar generación y plazo de un MAC antes de copiarlo al periférico. La compensación TIME suma los segundos monotónicos que pasan desde que el ESP32 recibe la línea hasta que TaskRTC inicia el ajuste.

La compilación de diagnóstico de núcleos se genera en `build/fase3_cores/`. El [checklist de laboratorio](laboratorio.md#comprobaciones-físicas-de-fase-3) distingue este build del operativo y deja pendientes la ejecución física, la captura UART2, las mediciones de tiempo y las pruebas con placas y periféricos.

### Fase 4

El verificador con `-Fase0 -Fase1 -Fase3` terminó con código 0 y 19 pruebas antes del cambio del Mega. Después de integrar la interfaz, el mismo comando terminó con código 0, ocho compilaciones y 22 pruebas aprobadas. El Mega compiló para ATmega2560 con Arduino AVR 1.8.8, Wire y SPI 1.0, hd44780 1.3.2 y MD_MAX72XX 3.5.1. Ocupó 17840 bytes de programa y 1121 bytes de variables globales.

El harness usa el sketch real y sustitutos de UART, Wire, LCD y matriz. Comprueba cada vista de §4.2, fragmentación y CRLF, límite de 64 bytes, descarte y resincronización, expiración de TOTP y watchdog de 3 s con rollover. En una secuencia continua de tramas TOTP con el mismo código, el heartbeat puede acortar el plazo local y solo lo reinicia si ya expiró y el tiempo anunciado aumenta. También verifica fallos y recuperación del LCD, así como máscaras de 8/4/1 columnas, reloj de arena, marca, X y rotaciones de matriz.

La detección del LCD sondea los rangos de direcciones que admite la biblioteca y entrega una dirección explícita a hd44780_I2Cexp. Esto evita el índice de autodetección que la versión 1.3.2 incrementa al reintentar. Los reintentos se espacian 1 s y Wire limita cada operación I²C a 25 ms. La recuperación comprueba la última vista vigente antes de escribir al LCD. El montaje y el resultado visible cuando el LCD pierde I²C quedan pendientes. La matriz se configura inicialmente como FC16 con rotación de 0° e intensidad 0. [Checklist de laboratorio](laboratorio.md#comprobaciones-físicas-de-fase-4).

### Fase 5

El verificador de partida con `-Fase0 -Fase1 -Fase3` terminó con código 0 y 22 pruebas. Tras integrar el cliente, el mismo comando terminó con código 0, ocho compilaciones y 57 pruebas aprobadas. El cliente usa pyserial 3.5. `pip check` informó que las dependencias estaban satisfechas. Las tres CLI muestran ayuda sin abrir el puerto.

Las pruebas de Python simulan el transporte y el reloj monotónico. Verifican correlación por id, el plazo fijo de 20 s, errores del token, `PENDING` previo a la respuesta positiva y rechazo de MAC incorrecto o anterior. Las pruebas comparan el MAC y el verificador PBKDF2 con los resultados del firmware C++ ejecutado en host. Ambas fuentes TOTP generan una trama de 206 bytes antes de LF.

El respaldo contiene la semilla Base32 y la clave de verificación HMAC. Se guarda de forma exclusiva antes de transmitir `PROVISION`. En Windows se crea con una DACL protegida para el usuario y la prueba lee la ACL real del SO. En POSIX la creación solicita modo 0600. Las tramas de aprovisionamiento de las pruebas usan fixtures públicas o claves efímeras. Quedan pendientes la apertura del puerto en placa, las pruebas de presencia física y las demostraciones TOTP del [checklist de laboratorio](laboratorio.md#comprobaciones-físicas-de-fase-5).

### Fase 6

El verificador de partida con `-Fase0 -Fase1 -Fase3` repitió la comprobación de Fase 5 con código 0, ocho compilaciones y 57 pruebas. La revisión de contratos añadió siete casos de rechazo sin cambios de firmware ni protocolo. Las pruebas dirigidas al cliente informaron 42 casos correctos. La [matriz de casos negativos](preparacion_laboratorio.md#cobertura-local-de-comportamientos-sensibles) indica las pruebas de cada contrato y la cobertura de estados.

`powershell -NoProfile -File scripts/prepare_lab.ps1` terminó con código 0. Pasaron ocho compilaciones y 64 pruebas. El ESP32 operativo ocupó 366995 bytes de programa y 25592 bytes de variables globales. El Mega operativo ocupó 17840 y 1121 bytes, respectivamente.

El ZIP local `build/fase6/laboratorio-20261212-180343700.zip` contiene ambos firmwares, seis builds de diagnóstico, fuentes, documentación y el log de verificación. Se comprobó el CRC del ZIP, las sumas SHA-256 de 133 archivos y la igualdad de los sketches de respaldo con el repositorio.

El procedimiento de Fase 6 usa compilación cruzada y pruebas nativas con HAL falsas. La simulación de Wokwi era opcional. El comportamiento eléctrico, el enlace real entre placas, las mediciones y las pruebas con autenticadores permanecen en el [checklist de laboratorio](laboratorio.md).

## Revisión del mapa y del montaje

Se extrajeron los números de cada tabla de §1.4 y se comprobó su unicidad por placa. ESP32 tiene once GPIO asignados y GPIO33 libre. Mega usa D19, D20, D21, D51, D52 y D53. La sonda compila la opción prevista en el plan de usar RX2 interno en GPIO34 sin cable y TX2 en GPIO17, dejando GPIO16 para rojo. En el core 3.3.0, `HardwareSerial::begin` pasa los pines explícitos a `uartBegin` y la HAL los asigna por `uartSetPins`. El respaldo conserva la llamada histórica con RX en `-1`. Verificar el pinmux y el RGB durante el montaje.

El montaje previo identifica ESP32-WROOM-DA y Mega 2560, DS3231 y LCD con backpack. El plan reporta resistencias de 220 Ω; falta comprobar existencias y valores, tipo de RGB, encoder y botones, matriz y orientación, batería compatible del RTC, desacoplos, disponibilidad de buffer HCT/AHCT y corriente de la fuente de 5 V/MB102 bajo carga. El 10 de diciembre el equipo confirmó en este chat el acuerdo de ambos integrantes sobre el pinmap y los contratos v1, y la autorización docente para usar las dos MCU.

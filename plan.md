# Plan maestro — Token criptográfico ESP32 + Arduino Mega

- Fecha de consolidación: 2026-12-10.
- Estado: diseño objetivo para el montaje definitivo; implementación integrada pendiente.
- Equipo: dos integrantes, asignatura Arquitectura del computador.
- Raíz prevista: `C:\Users\danie\Documents\6to-7mo sem - 202715\Arquitectura del computador\Proyecto`.
- Este documento es la fuente de verdad de arquitectura, datos, pines, contratos y aceptación. Las decisiones nuevas de diseño aquí fijadas son propuestas de implementación, no resultados de laboratorio.

## 1. Resumen de arquitectura

### 1.1 Problema, alcance y objetivos

Construir un token físico de autenticación que genere códigos TOTP offline y autentique retos de una aplicación externa mediante HMAC, con PIN local y confirmación física. Reducir la dependencia de un teléfono para generar códigos y evitar entregar la clave TOTP al cliente de PC. El prototipo permitirá estudiar procesamiento de 8 y 32 bits, memoria, E/S, comunicaciones y multitarea.

- TOTP: RFC 6238, HMAC-SHA1, seis dígitos, período de 30 segundos, tiempo Unix UTC suministrado por el DS3231. No necesita PC ni Internet para operar, una vez aprovisionado y alimentado. Permitir generar una semilla aleatoria de 20 bytes en Python y exportarla en Base32 para Google Authenticator, o importar una semilla Base32 existente compatible con el contrato v1 (por ejemplo, la setup key de una cuenta de prueba de GitHub).
- HSM educativo: reto-respuesta HMAC-SHA1, con clave distinta de la TOTP, PIN correcto y una confirmación física nueva por solicitud. La PC genera el reto y verifica el MAC mediante el cliente Python de terminal existente como objetivo de implementación; la demostración HSM se limita a este flujo, sin aplicación adicional ni integración HSM con servicios externos.
- Seguridad local: arranque bloqueado, PIN de cuatro dígitos, tres fallos por penalización, bloqueos progresivos persistentes, cancelación, inactividad, alertas.
- Interfaz: LCD1602 I2C, matriz MAX7219, encoder, dos botones, RGB; las alertas son exclusivamente visuales mediante LCD, RGB y matriz.
- Fuera de alcance: HSM certificado, firma asimétrica, resistencia física a extracción, integración bancaria o de producción, nube, buzzer y etapa de control acústica, aplicaciones adicionales o integración externa del modo HSM. El sistema es offline, no air-gapped en sentido estricto cuando existe enlace USB. HMAC es autenticación simétrica, no firma digital.

### 1.2 Arquitectura funcional

```mermaid
flowchart TD
    PC[PC: cliente Python y verificador] <-->|USB UART0 115200| ESP[ESP32: seguridad y control]
    RTC[DS3231 UTC] <-->|I2C 100 kHz| ESP
    IN[Encoder y botones] -->|GPIO| ESP
    ESP --> RGB[LED RGB]
    ESP <--> NVS[(NVS)]
    ESP -->|UART2 TX17 a RX1 D19 / 9600| MEGA[Arduino Mega: visualización]
    MEGA -->|TWI I2C| LCD[LCD1602 5 V]
    MEGA -->|SPI| MAX[MAX7219 5 V]
```

| Elemento | Responsabilidad |
|---|---|
| ESP32 clásico Xtensa LX6, 32 bits, dos núcleos, 240 MHz | Única autoridad de seguridad; RTC, TOTP, HMAC, NVS, máquina de estados, PIN, entradas, alertas, UART y FreeRTOS. |
| Mega 2560 ATmega2560, AVR 8 bits, 16 MHz | Presentación LCD y matriz; parser de mensajes; timeout local. No recibe claves ni decide autorizaciones. |
| PC, Python 3 | Cliente HMAC, verificador, aprovisionamiento, sincronización de hora y pruebas; no es necesario para el modo TOTP autónomo. |
| DS3231 | Referencia UTC y respaldo mediante batería compatible. |

Se mantiene Arduino IDE / Arduino CLI, C++, mbedTLS, Preferences/NVS y FreeRTOS. **Enfoque C aprobado: máximo aprovechamiento de bibliotecas para periféricos**, priorizando legibilidad, mantenimiento y reducción de errores. No reimplementar drivers comunes salvo necesidad técnica comprobada; conservar los sketches de bajo nivel ya validados como respaldo y evidencia académica, no como requisito del firmware final. No migrar a ESP-IDF puro ni PlatformIO antes de la entrega. Registrar versiones reales de cores y bibliotecas; no se conoce aún el número de versión del core utilizado en laboratorio.

| Periférico / placa | Biblioteca seleccionada | Función y criterio |
|---|---|---|
| I2C ESP32 y Mega | `Wire.h` (incluida en cada core) | I2C físico a 100 kHz; errores y timeout acotado. No mezclar Wire y el driver I2C/TWI anterior sobre el mismo bus. |
| DS3231 / ESP32 | `RTClib.h` (Adafruit) + `Adafruit BusIO` | `RTC_DS3231` para detección y `DateTime` para calendario/UTC; conservar operaciones críticas verificables mediante Wire. |
| LCD1602 / Mega | `hd44780` (Bill Perry), clase `hd44780_I2Cexp` | Adaptador PCF8574, detección de dirección/mapeo y estado de inicialización; LCD 16×2. |
| MAX7219 / Mega | `MD_MAX72XX` (MajicDesigns) + `SPI.h` del core | Usar constructor de SPI físico (MOSI D51, SCK D52, CS D53), un módulo, tipo/orientación configurable; brillo mínimo inicial. |
| Encoder / ESP32 | `RotaryEncoder` (Matthias Hertel) | Decodificación en cuadratura mediante `tick()` y lectura de posición; dirección y modo de enclavamiento configurables. |
| SW del encoder y dos pulsadores / ESP32 | `Bounce2` (Thomas Ouellet Fredericks) | Antirrebote y eventos `pressed()`/`released()` activos en bajo, `INPUT_PULLUP`. |
| RGB / ESP32 | GPIO Arduino (`pinMode`, `digitalWrite`) | Control no bloqueante de estados visuales, sin dependencia adicional. |

Las bibliotecas externas anteriores son la selección inicial del enfoque C; fijar versiones compatibles después de compilar ambos sketches, registrar autor/nombre/versión en `documentacion/entorno.md` e incluir dependencias transitivas (en especial Adafruit BusIO). `Wire.h` y `SPI.h` se versionan con sus cores. No se han probado aún las versiones de estas bibliotecas en el montaje definitivo. Se permiten bibliotecas adicionales mantenidas si reducen complejidad y están justificadas, versionadas y verificadas; no delegarles la política de seguridad ni alterar pines, datos o contratos sin acuerdo. Los módulos `rtc`, `input`, `lcd_driver` y `matrix_driver` serán adaptadores delgados sobre estas APIs; separar lógica portable de hardware para pruebas con HAL falsas.

**RTC crítico:** `RTC_DS3231::now()` y `adjust()` no garantizan comunicar todos los errores I2C al llamador. Usar RTClib para detección y `DateTime`, pero para la adquisición y sincronización autorizadas conservar pequeñas operaciones Wire con resultado comprobable: verificar ACK (`endTransmission`), longitud exacta (`requestFrom`), bytes BCD, OSF y fecha real antes de convertir; en escritura verificar ACK de cada operación, limpiar OSF solo después de escribir la hora correctamente y comprobar lectura posterior, OSF y desviación. No aceptar una lectura fallida simplemente porque `DateTime` parece válido, ni sustituir hora fallida por hora de compilación. Usar timeout del bus según core (ESP32 `setTimeOut`, AVR `setWireTimeout` si disponible) y recuperación acotada. `TaskRTC` sigue siendo único dueño del bus; ante fallo invalidar snapshot, suprimir TOTP y publicar error según máquina de estados. Esta excepción mínima de bajo nivel se justifica por integridad temporal, no por una prohibición de RTClib.

### 1.3 Evidencias y brechas

| Resultado | Estado informado |
|---|---|
| Carga USB ESP32 con board ESP32-WROOM-DA Module, COM12 | Correcto; confirmar placa y puerto finales. |
| HMAC RFC 2202, 6 vectores TOTP, NVS persistente, FreeRTOS en ambos cores/cola, RNG básico, benchmark, UART Python y reto-respuesta automático | Pruebas internas reportadas correctas; conservar logs reales. No hay cifras de benchmark disponibles en este plan. |
| DS3231, driver I2C nativo y TOTP en tiempo real | Correcto en el prototipo. |
| ESP32 -> Mega, LCD I2C a 5 V mostrando TOTP | Correcto físicamente en la sesión de laboratorio. |
| Coincidencia con Google Authenticator, importación de semilla externa y persistencia del RTC sin USB | No confirmadas todavía. |
| Firmware integrado, PIN, bloqueo progresivo, autorización física, cliente definitivo, matriz, RGB y montaje con unidades finales | Pendientes. |

Los sketches que se probaron en la Fase 0 se conservan íntegros bajo `tests/diagnostics/`. El ESP32 en desarrollo integra los módulos de seguridad local, tareas en ambos núcleos y publicación serial v1. El Mega integra el parser v1, el LCD mediante Wire y `hd44780_I2Cexp`, y la matriz MD_MAX72XX mediante SPI físico. Sus resultados de ejecución conjunta en placa están pendientes.

### 1.4 Hardware y mapa de pines congelado

| ESP32 GPIO | Señal / conexión |
|---|---|
| 21 | SDA del DS3231 |
| 22 | SCL del DS3231 |
| 17 (TX2) | Mega D19 RX1, unidireccional |
| 25 | Encoder CLK/A |
| 26 | Encoder DT/B |
| 32 | Encoder SW |
| 13 | Pulsador confirmar a GND |
| 14 | Pulsador cancelar a GND |
| 16 | RGB rojo, resistencia individual |
| 19 | RGB verde, resistencia individual |
| 23 | RGB azul, resistencia individual |
| 33 | Libre; sin conexión ni función asignada |

Encoder y botones `INPUT_PULLUP`, activos en bajo; encoder alimentado a 3,3 V. Usar RotaryEncoder para A/B y Bounce2 para los tres pulsadores, con polaridad explícita y eventos independientes; no configurar bibliotecas para pines distintos del mapa. Verificar polaridad y secuencia de encoder y tipo de RGB (ánodo/cátodo común); parametrizar inversión. RGB con tres resistencias limitadoras (220 Ω disponibles, verificar corriente por canal). GPIO17 reservado a UART; GPIO32 reservado a SW. No utilizar pines flash ni strapping si se puede evitar. No cablear RX2, aunque el core lo configure internamente; asegurar que no interfiera con GPIO16 del RGB (inicializar UART con RX explícitamente deshabilitado si la API lo permite o asignar RX sin conexión a un GPIO libre, p. ej. GPIO34 sin pull-up; verificar compilación y pinmux).

| Mega pin | Señal / conexión |
|---|---|
| D19 RX1 | ESP32 GPIO17 TX2; entrada sin pull-up a 5 V |
| D20 SDA / D21 SCL | LCD I2C (dirección detectada, típicamente 0x27/0x3F) |
| D51 MOSI / D52 SCK / D53 SS | MAX7219 DIN / CLK / CS(LOAD) |
| GND | Tierra común |

Alimentación:

- ESP32 por USB o fuente USB apropiada; RTC y encoder a 3,3 V de la placa. DS3231 en 0x68, SQW/32K sin conexión; verificar batería apropiada y circuito de carga del módulo.
- Mega por su propio USB; LCD a 5 V del Mega, con GND común. Potenciómetro de contraste integrado en backpack; B10K externo no se utiliza.
- MB102 propuesta para MAX7219 a 5 V; comprobar orientación de rieles, selectores, fuente DC compatible (según marcado 7–12 V), capacidad de corriente y disipación. Iniciar matriz con intensidad mínima; desacoplar con 100 nF y 10 µF cerca del módulo si está disponible. Si la fuente no soporta carga, usar fuente de 5 V regulada adecuada, aprobada por profesora.
- Unir GND de los dominios, nunca unir salidas positivas de distintas fuentes. No conectar TX del Mega al ESP32. Cablear sin alimentación. Evitar enviar señal a una placa apagada; encender ambos dominios antes de operar y desconectar la señal si se alimenta una sola placa. Si se desea TOTP sin PC, alimentar ambas placas con fuentes USB apropiadas, sin enlace de datos a una PC.
- UART directa 3,3 V -> Mega 5 V funcionó en laboratorio, pero el margen lógico no está garantizado por los límites de datasheet. Revalidar con placas finales. Preferir buffer 74HCT125/74AHCT125 si se consigue; si el enlace falla y no se dispone de buffer, documentar bloqueo y priorizar solución segura. No improvisar conexión 5 V -> ESP32.
- Alertas exclusivamente visuales: no montar actuador acústico ni su etapa de control. GPIO33 queda libre.

## 2. Estructura de carpetas objetivo

```text
Proyecto/
├── plan.md
├── AGENTS.md
├── README.md
├── .gitignore
├── firmware_esp32/
│   ├── firmware_esp32.ino
│   ├── config.h
│   ├── crypto.h / crypto.cpp
│   ├── rtc.h / rtc.cpp
│   ├── storage.h / storage.cpp
│   ├── input.h / input.cpp
│   ├── state_machine.h / state_machine.cpp
│   ├── protocol.h / protocol.cpp
│   └── tasks.h / tasks.cpp
├── firmware_mega/
│   ├── firmware_mega.ino
│   ├── config.h
│   ├── lcd_driver.h / lcd_driver.cpp
│   ├── matrix_driver.h / matrix_driver.cpp
│   └── display_protocol.h / display_protocol.cpp
├── cliente_python/
│   ├── __init__.py
│   ├── client.py
│   ├── protocol.py
│   ├── provision.py
│   ├── sync_rtc.py
│   ├── requirements.txt
│   └── requirements-dev.txt
├── tests/
│   ├── diagnostics/esp32/diagnostico_esp32/diagnostico_esp32.ino
│   ├── diagnostics/esp32/totp_uart/totp_uart.ino
│   ├── diagnostics/mega/lcd_uart/lcd_uart.ino
│   ├── native/                 # harness C++ y HAL falsos
│   ├── fixtures/               # vectores y claves exclusivamente públicas
│   ├── test_crypto.py
│   ├── test_protocol.py
│   ├── test_firmware_native.py
│   └── test_client.py
├── scripts/verify.ps1
├── documentacion/
│   ├── arquitectura.md
│   ├── diagramas/
│   ├── informe.md
│   ├── manual_usuario.md
│   └── entorno.md
└── evidencias/
    ├── laboratorio_previo/
    ├── laboratorio_final/
    └── benchmarks.csv
```

Los archivos indicados con `/` entre `.h` y `.cpp` son dos archivos separados. Esta estructura es objetivo, no inventario verificado. Antes de crear o mover archivos, inspeccionar el repositorio y conservar implementaciones existentes. Los directorios de sketch deben coincidir con el nombre de su `.ino` principal. Las versiones de herramientas se registrarán en `documentacion/entorno.md`. Ignorar `.venv/`, `__pycache__/`, `.pytest_cache/`, `build/`, credenciales locales, binarios y archivos de aprovisionamiento privados. Nunca incluir claves de demostración no públicas en Git ni Drive.

## 3. Modelo de datos y reglas del dominio

### 3.1 Configuración constante v1

| Constante | Valor |
|---|---|
| TOTP_DIGITS / TOTP_PERIOD_S | 6 / 30 |
| PIN_LENGTH / FAILS_PER_BLOCK | 4 / 3 |
| LOCKOUT_INITIAL_S / LOCKOUT_MAX_S | 30 / 300 |
| SESSION_IDLE_MS / CONFIRM_TIMEOUT_MS | 60000 / 15000 |
| DISPLAY_HEARTBEAT_MS / DISPLAY_TIMEOUT_MS | 1000 / 3000 |
| RTC_POLL_MS / INPUT_POLL_MS | 200 / 5 |
| PC_BAUD / DISPLAY_BAUD | 115200 / 9600, ambos 8N1 |
| PIN_KDF_ITERATIONS | 10000 (PBKDF2-HMAC-SHA256, parámetro académico inicial; medir) |
| MAX_PC_LINE / MAX_DISPLAY_LINE | 224 / 64 bytes, sin terminador |

Los parámetros de tiempos, KDF y umbrales son decisiones propuestas para el prototipo. Ajustar solo mediante modificación explícita del plan y de pruebas. No bajar el KDF silenciosamente si el tiempo de verificación supera el objetivo de usabilidad.

### 3.2 Datos persistentes (solo ESP32)

Namespace NVS `token`. Una única clave `record` con blob binario versionado; serialización explícita, no `memcpy` de un struct con padding. Enteros little-endian, tamaños exactos. `record` v1 tiene 108 bytes; offsets abajo. Un registro con tamaño, versión, CRC o rangos inválidos se considera corrupto y no autoriza operaciones. CRC32 detecta corrupción accidental, no aporta autenticación criptográfica.

| Campo | Tipo / offset | Restricción |
|---|---|---|
| magic | uint32 / 0 | 0x544F4B4E |
| version | uint16 / 4 | 1 |
| flags | uint16 / 6 | bit0 aprovisionado; otros bits cero |
| totp_key | bytes[20] / 8 | 160 bits, generada o importada desde Base32; distinta de hmac_key |
| hmac_key | bytes[20] / 28 | 160 bits, compartida con verificador |
| pin_salt | bytes[16] / 48 | generado por PC mediante `secrets` |
| pin_verifier | bytes[32] / 64 | PBKDF2-HMAC-SHA256 de PIN ASCII, salt, 10000 iteraciones, dkLen 32 |
| failed_attempts | uint16 / 96 | 0..2 (fallos desde última penalización) |
| penalty_level | uint16 / 98 | 0..5, 0 sin penalizaciones; saturado |
| lockout_seconds | uint32 / 100 | 0, 30, 60, 120, 240 o 300 |
| crc32 | uint32 / 104 | IEEE/zlib CRC32 sobre bytes 0..103 |

Guardar el registro en una operación NVS y comprobar resultado; ante fallo de escritura entrar en ERROR, no desbloquear. El contador se persiste en cada fallo, y se registra el bloqueo antes de mostrarlo. Cada tercer fallo inicia una penalización: `level=min(level+1,5)`, duración `min(30*2^(level-1),300)`, contador a 0. Cuando expire, persistir `lockout_seconds=0` pero conservar el nivel; PIN correcto restablece contador y nivel, antes de desbloquear. Si se reinicia mientras hay bloqueo persistente, aplicar otra vez el período completo con reloj monotónico; no depender de UTC para expirar penalización. No escribir NVS cada segundo. Para proteger ante cortes durante validación, contabilizar de forma conservadora el intento antes de evaluar el PIN y revertir/resetear si es correcto, sin iniciar bloqueo para PIN correcto; definir y probar el punto de persistencia y recuperación. Si se alcanza el umbral, registrar penalización conservadora como parte de esa reserva de intento; PIN correcto la limpia únicamente tras verificación y escritura satisfactoria.

Sin registro (namespace vacío) -> UNPROVISIONED, registro corrupto -> ERROR; no crear una clave por defecto. Aprovisionamiento inicial solo en modo físico de configuración. Sin reaprovisionamiento remoto en v1: cualquier recuperación destructiva requiere consentimiento docente y procedimiento local documentado. No activar eFuses/secure boot/cifrado irreversible en placas prestadas. NVS sin cifrar no garantiza confidencialidad ante extracción física. Un PIN de 4 dígitos es de baja entropía incluso con KDF; bloqueo online es esencial.

### 3.3 Datos en RAM

| Entidad | Campos |
|---|---|
| `SecurityState` | `state` enum, `last_activity_ms` uint32 monotónico, `generation` uint32 para invalidar trabajos, `rtc_valid` bool |
| `PinEntry` | buffer de 4 caracteres + terminador, `entered_count` 0..4, `selected_digit` 0..9 |
| `RtcSnapshot` | `epoch_s` uint64 UTC, `valid` bool, `sample_ms` uint32 |
| `TotpResult` | `code` char[7] (seis ASCII + NUL), `step` uint64, `remaining_s` 1..30, `generation` |
| `AuthRequest` | `request_id` bytes[8], `nonce` bytes[16], `received_ms`, `generation`, `status` |
| `CryptoJob/Result` | tipo TOTP/HMAC/PIN, id/step y generación, buffers acotados, resultado/estado |
| `DisplaySnapshot` | estado visual, contador o código según estado, sin claves ni PIN completo |

Borrar PIN y datos transitorios sensibles al terminar o bloquear; no enviarlos a logs. Un trabajo crypto tardío se descarta si su generación, id, estado o paso no coincide con el actual. `millis()` se compara por resta unsigned para soportar rollover. TOTP: counter de 64 bits big-endian, truncamiento dinámico RFC 4226, módulo 10^6, ceros iniciales conservados. Leer RTC con estado OSF y validar BCD, calendario y rango 2000–2099; no generar códigos si la hora no es válida. Validar fecha real y usar conversión UTC, no zona local. Para sincronización, no depender de `time_t` de 32 bits: verificar core o implementar conversión de 64 bits compatible.

### 3.4 Máquina de estados (ESP32)

| Estado | Evento y transición |
|---|---|
| BOOT | Cargar NVS y HAL; sin registro -> UNPROVISIONED; corrupción/fallo crítico -> ERROR; penalización persistente -> BLOCKED; de otro modo -> LOCKED. |
| UNPROVISIONED | Sin TOTP/HMAC. Solo admite entrada física a CONFIG. |
| LOCKED | Pulsar encoder -> PIN_ENTRY; AUTH se rechaza. |
| PIN_ENTRY | Giro selecciona dígito, SW añade; 4 dígitos -> verificar; PIN correcto -> UNLOCKED/SHOW_TOTP; fallo -> LOCKED o BLOCKED. Cancelar borra entrada y vuelve a LOCKED. |
| UNLOCKED / SHOW_TOTP | UNLOCKED es sesión autorizada; SHOW_TOTP es su vista por defecto. TOTP visible solo si RTC válido. AUTH válido -> WAIT_CONFIRMATION. Cancelar o 60 s de inactividad -> LOCKED. |
| WAIT_CONFIRMATION | Una sola solicitud; confirmación física nueva (flanco tras liberar botón) -> HMAC_PROCESSING; cancelación/timeout/bloqueo -> rechazar y volver a sesión o LOCKED. AUTH adicional -> BUSY. |
| HMAC_PROCESSING | Solo devolver MAC si la autorización sigue vigente y no venció el plazo de reto; un resultado tardío se descarta. Volver a SHOW_TOTP al concluir. |
| BLOCKED | No aceptar PIN ni AUTH hasta que venza bloqueo monotónico y se persista su fin; luego LOCKED. |
| CONFIG | Solo por gesto local (confirmar + cancelar durante 3 s al arrancar sin aprovisionar, o durante sesión autenticada sin reto pendiente). Solo aprovisionar si no existe registro; ajustar RTC requiere pulsación nueva para cada operación sensible; salir por cancelación/timeout 60 s. No TOTP/HMAC. |
| ERROR | Ante corrupción, fallo de NVS o inicialización crítica: cerrar acceso, ocultar TOTP, rechazar AUTH. Si solo falla RTC, mostrar ERR,RTC y bloquear TOTP; se permite recuperar reloj mediante CONFIG autenticado. |

Solo eventos físicos aceptados, no consultas PC ni refrescos, renuevan inactividad. Confirmar HMAC no puede provenir de UART. Al cerrar sesión, limpiar pendientes y publicar vista bloqueada inmediatamente. RGB: rojo bloqueado/penalizado, verde sesión, amarillo PIN/confirmación/configuración, parpadeo rojo error. Indicar PIN inválido con parpadeo rojo temporal del RGB antes de volver a la vista de bloqueo o penalización; durante penalización, LCD con tiempo restante y matriz con X. Todas las alertas son visuales y no bloqueantes.

### 3.5 Concurrencia

- Core 0: `TaskCrypto` (HMAC/TOTP/KDF, recibe jobs acotados) y `TaskRTC` (I2C cada 200 ms; único dueño del bus y ajustes RTC mediante cola).
- Core 1: `TaskInput` (objetivo 5 ms para botones con Bounce2, `update()` en cada pasada; RotaryEncoder `tick()` con frecuencia suficiente para no perder transiciones, medir y ajustar sondeo del encoder si es necesario sin cambiar GPIO ni temporizadores de seguridad), `TaskState` (único escritor de estado y NVS), `TaskUART` (único escritor de UART0 y UART2, parser y publicación). Inicializar colas antes de iniciar tareas, verificar creación y usar esperas con timeout. `loop()` ocioso con delay; sin busy-wait ni `readStringUntil()` bloqueante en ruta operativa.
- Colas FreeRTOS de tamaño definido (propuesta: entradas 32, comandos 8, trabajos/resultados 4 cada una, snapshots longitud 1 con overwrite). Ante saturación que pueda perder evento de seguridad, cerrar sesión y reportar error. No transmitir un snapshot de TOTP obsoleto tras bloqueo: invalidar por generación y publicar estado bloqueado con prioridad. Tareas y colas no son aún implementación validada.

## 4. Endpoints y contratos de comunicación v1

No hay servidor HTTP ni endpoints web. Los endpoints son comandos seriales. Protocolo ASCII delimitado por comas y LF (`\n`); receptor tolera CRLF. Mayúsculas en verbos, hex minúsculo de longitud exacta. Sin espacios, comas en campos ni caracteres de control. Rechazar líneas demasiado largas y descartar hasta LF. No usar logs libres mezclados con UART0 en modo operativo; mensajes de arranque del ROM deben ignorarse hasta recibir respuesta válida. Serializar una trama completa por vez. No agregar campos sin actualizar ambos firmwares, cliente y pruebas.

### 4.1 PC -> ESP32 (UART0 por USB, 115200 8N1)

`id` = 16 caracteres hex (8 bytes), generado por Python y único por solicitud; `nonce` = 32 caracteres hex (16 bytes) generado por `secrets.token_hex(16)`. El identificador es correlación, no secreto. Una solicitud HMAC pendiente máxima. Respuestas siempre referencian el id; para un mensaje sin id recuperable, usar `0000000000000000` solo en errores de parser.

| Solicitud | Respuesta | Precondición |
|---|---|---|
| `HELLO,<id>` | `HELLO,<id>,1` | Cualquier estado operativo |
| `STATUS,<id>` | `STATUS,<id>,<state>,<rtc_valid>` | `rtc_valid` 0/1; sin claves ni OTP |
| `AUTH,<id>,<nonce>` | `PENDING,<id>` y después `MAC,<id>,<mac>` o `ERR,<id>,<reason>` | Sesión desbloqueada, confirmación física individual |
| `TIME,<id>,<epoch_s>` | `PENDING,<id>` y `OK,<id>,TIME` o error | CONFIG, RTC 2000–2099, confirmación física nueva |
| `PROVISION,<id>,<totp_hex>,<hmac_hex>,<salt_hex>,<pin_verifier_hex>` | `PENDING,<id>` y `OK,<id>,PROVISION` o error | CONFIG inicial, sin registro existente, confirmación física nueva |

Campos de aprovisionamiento hex de 40, 40, 32 y 64 caracteres respectivamente. Esta línea mide 206 bytes sin LF; el límite de 224 bytes deja margen (comprobar fixture). Las dos claves deben ser distintas y no triviales. PIN original no viaja en el protocolo: Python lo recibe localmente y deriva verificador. Tras aprovisionar con éxito volver a LOCKED; entrar otra vez en CONFIG tras PIN correcto para sincronizar UTC. No exponer comandos de lectura de claves, PIN, TOTP, reset de intentos, desbloqueo remoto ni `AUTH mensaje` del diagnóstico. Los errores de v1 incluyen `BAD_FRAME`, `BAD_ARG`, `UNKNOWN_CMD`, `LOCKED`, `BLOCKED`, `BUSY`, `DENIED`, `TIMEOUT`, `CANCELLED`, `NOT_CONFIG`, `ALREADY_PROVISIONED`, `RTC`, `STORAGE`, `CRYPTO`, `INTERNAL`. Una solicitud produce como máximo una respuesta final; PENDING no es final. TIME/PROVISION tienen confirmación máxima de 15 s y cancelación física igual que AUTH, sin devolver MAC. No procesar dos solicitudes sensibles a la vez.

**Cálculo exacto de MAC:** HMAC-SHA1 con `hmac_key` sobre `b"TOKEN-HSM:v1:" + bytes.fromhex(id) + bytes.fromhex(nonce)`. Los 20 bytes del resultado se transmiten en 40 hex minúsculos. Python usa `hmac.compare_digest` sobre valores validados. La PC verifica id y plazo, y descarta respuestas no asociadas al reto actual. Un MAC viejo no debe validar un nonce nuevo. El usuario autoriza el reto pendiente, no una firma de contenido de transacción. Si se repite un id pendiente, responder BUSY; para reintento generar id y nonce nuevos. No prometer protección frente a repetición de una solicitud idéntica a través de reinicios: no se persiste historial de nonces, pero cada solicitud vuelve a requerir presencia física.

### 4.2 ESP32 -> Mega (UART2 TX17 -> RX1 D19, 9600 8N1)

| Trama exacta | LCD línea 1 / línea 2 | Matriz |
|---|---|---|
| `STATE,LOCKED` | TOKEN BLOQUEADO / Pulse encoder | Apagada |
| `STATE,UNPROVISIONED` | SIN CONFIGURAR / Modo config | Apagada |
| `PIN,<count>,<digit>` | Ingrese PIN / prefijo de asteriscos + dígito actual + guiones bajos (count 0..3, digit 0..9) | Apagada |
| `TOTP,<code>,<remaining>` | TOTP: 123456 / Expira: 29 s | Barra |
| `STATE,CONFIRM` | Confirmar HMAC? / Pulse confirmar | Espera |
| `STATE,PROCESSING` | Procesando / Espere | Espera |
| `STATE,SUCCESS` | Autenticado / Operacion OK | Marca opcional |
| `STATE,CONFIG` | CONFIGURACION / Esperando PC | Apagada |
| `STATE,CONFIRM_CONFIG` | Confirmar config / Pulse confirmar | Espera |
| `BLOCK,<seconds>` | BLOQUEADO / Espere: N s | X |
| `ERR,<reason>` | ERROR / causa acotada (p. ej. RTC) | Apagada |

`code` seis dígitos ASCII, `remaining` decimal 1..30, `seconds` 1..300. Todos los textos se truncan/rellenan a 16 caracteres; ASCII. No enviar PIN completo ni claves. El usuario ve el dígito activo, por lo que la interfaz Mega es confiable en el prototipo. El Mega no necesita UART TX. Cada cambio de estado se transmite inmediatamente y cada segundo se reenvía la vista vigente, incluidos bloqueados y error. Los mensajes no válidos no refrescan el watchdog. El Mega arranca sin TOTP visible; borra LCD y apaga matriz tras 3 s sin trama válida o al expirar el código según su contador monotónico local (lo que ocurra primero). Un fallo I2C obliga a intentar recuperación del display y no se considera prueba de ocultación exitosa hasta que se vea físicamente. Mega muestra solo la última trama válida recibida y no conserva secretos en EEPROM. No implementar el antiguo formato `123456,29` en producción; mantenerlo solo en el sketch de respaldo.

Barra: `columns = (8 * remaining + 29) / 30` con división entera. Para cada fila de matriz, construir máscara de columnas según orientación física, configurable. 30 s -> 8 columnas; 15 -> 4; 3 -> 1. Inicializar MAX7219 mediante MD_MAX72XX con SPI físico, un dispositivo y tipo de módulo configurable; verificar que quede sin decode, scan limit 7, intensidad mínima, display test apagado, filas limpias y fuera de shutdown. Usar su API de píxeles/filas/columnas para aplicar las máscaras; mantener CS alto en reposo y comprobar configuración SPI de la biblioteca. No usar el constructor de SPI por software. No mostrar TOTP durante PIN, bloqueo o confirmación HMAC.

### 4.3 Cliente Python y aprovisionamiento

CLI en PC, no MicroPython. `python -m cliente_python.client --port COM12 status` / `auth`; `python -m cliente_python.provision --port COM12 --output <ruta-local-privada> --totp-source generate` (o `--totp-source import`); `python -m cliente_python.sync_rtc --port COM12`. Puerto configurable, COM12 solo referencia del laboratorio. Proveer `--help`, error de puerto ocupado y timeout. El argumento `--totp-source` admite `generate` (por defecto, compatible con la invocación anterior) e `import`; no recibe secretos como argumentos.

**Dos modos de aprovisionamiento TOTP (solo inicial, en CONFIG):**

| Modo | Entrada y comportamiento | Uso |
|---|---|---|
| `generate` | Generar 20 bytes con `secrets.token_bytes(20)` y codificar con `base64.b32encode` (32 caracteres Base32). | Introducir esa semilla manualmente en Google Authenticator como cuenta basada en tiempo. |
| `import` | Solicitar la semilla Base32 mediante `getpass`; aceptar minúsculas y espacios de agrupación, normalizar a mayúsculas sin espacios, comprobar alfabeto A–Z/2–7 y longitud de 32 caracteres, decodificar estrictamente y exigir 20 bytes. Rechazar entrada inválida antes de enviar cualquier PROVISION. | Importar una semilla suministrada por un servicio compatible, como la setup key de GitHub. |

En ambos modos generar una clave HMAC independiente de 20 bytes (regenerar si coincide con la TOTP) y salt mediante `secrets`; solicitar PIN con `getpass`, derivar PBKDF2 y guardar el material de recuperación/verificación en un fichero privado de acceso restringido antes de transmitir. Guardar la semilla TOTP en Base32 en ese fichero para su introducción manual en Authenticator, sin imprimirla en logs ni incluirla en capturas. La clave HMAC se conserva en fichero privado fuera de Git/Drive. No imprimir HMAC key, PIN ni verificador, ni pasar secretos como argumentos. Confirmar que el usuario conoce cómo recuperar el material privado. El enlace USB de aprovisionamiento transmite claves en claro a un entorno físicamente controlado; documentar límite.

**Compatibilidad v1:** conservar el registro NVS de 108 bytes y la trama PROVISION existente, con `totp_hex` de 40 hex. El origen de la semilla solo afecta a Python, no al protocolo ni al motor TOTP. Si una semilla externa no decodifica exactamente a 20 bytes o utiliza parámetros distintos de SHA1/6 dígitos/30 s, informar incompatibilidad y no truncar, rellenar, regenerar ni transmitirla. La documentación de GitHub confirma sus parámetros TOTP, pero no fija la longitud de la semilla; comprobarla antes de comprometer la demostración. Ampliar longitudes requeriría una decisión explícita y versionada del modelo y contratos, fuera de este cambio.

**Demostración TOTP:** en `generate`, configurar Google Authenticator con la semilla exportada, sincronizar RTC y comparar al menos tres intervalos consecutivos. En `import`, usar una cuenta de prueba autorizada de GitHub, obtener la setup key durante la configuración TOTP, verificar compatibilidad, aprovisionar, sincronizar y escribir manualmente en GitHub el código del LCD; conservar códigos de recuperación y retirar la credencial de prueba al finalizar. No realizar login automatizado, usar cuentas personales ni exponer semillas/códigos de recuperación en evidencias. No se necesita conexión de red del ESP32; GitHub solo se usa desde el navegador. El token almacena una única semilla TOTP: para probar ambos modos en hardware, usar dos aprovisionamientos iniciales en placas autorizadas distintas o un procedimiento local de reinicialización autorizado entre pruebas (no habilitar reaprovisionamiento remoto, ni reset de seguridad por UART). Si la cuenta o longitud no es compatible, registrar impedimento; no afirmar aceptación por GitHub sin evidencia.

**Alcance HSM:** conservar únicamente el cliente Python de terminal `status`/`auth`, los retos aleatorios y la verificación HMAC tras PIN y confirmación física; no crear GUI, aplicación de acceso ni integración HSM externa.

El cliente auth genera id/nonce, espera PENDING y una sola respuesta final; plazo máximo de PC propuesto 20 s tras envío, sin prolongarlo por datos irrelevantes. No acepta éxito sin MAC exacto. Estados terminales de error, código de salida distinto de cero. `sync_rtc` usa `int(time.time())` y obtiene confirmación física: preparar el envío con la menor demora posible; registrar desviación real frente a PC, compensar el retardo de autorización mediante reintento coordinado si es necesario. Propuesta preferida: informar que el timestamp corresponde al envío, aplicar al confirmar sumando segundos monotónicos transcurridos en ESP32, y probar diferencia máxima 2 s. No confiar en el reloj de PC si está desajustado.

## 5. Fases numeradas y criterios de aceptación

Marcar una tarea solo cuando exista evidencia. `[x]` indica resultado reportado del laboratorio anterior, no una prueba final repetida. Cada fase tiene criterios verificables. No se garantiza que el próximo laboratorio tenga dos horas; el cronograma de montaje es una propuesta basada en la sesión previa.

### Fase 0 — Preservar diagnóstico y congelar diseño (ambos)

- [x] Validar plataforma ESP32, algoritmos, NVS, ambos cores, UART PC, RTC y LCD por Mega (resultados reportados).
- [x] Copiar los dos sketches funcionales disponibles a `tests/diagnostics` y verificar la integridad de ambos respaldos.
- [x] Conservar las capturas reales del laboratorio previo en `evidencias/laboratorio_previo`. Siete de los ocho JPG aportados documentan diagnósticos.
- [ ] Recuperar el fuente del diagnóstico ESP32 extendido y los logs originales si se conservan por separado.
- [x] Inventariar el repositorio y el entorno de compilación local; registrar versiones de herramientas, cores y bibliotecas en [documentacion/entorno.md](documentacion/entorno.md).
- [x] Compilar los dos respaldos y las sondas de bibliotecas con sus respectivos FQBN. El verificador de Fase 0 terminó con código 0 en esta PC; resultados en [el registro de compilación](documentacion/entorno.md#resultados-locales).
- [ ] Completar el inventario de placas finales, versiones de cores y bibliotecas del laboratorio, materiales de protección y fuente. Arduino IDE 2.3.8 es visible en las capturas.
- [x] Registrar la autorización docente para las dos MCU y el acuerdo de ambos integrantes sobre el pinmap y los contratos v1, según confirmación del equipo el 10 de diciembre. Se comprobó la unicidad de los pines por placa; la sonda usa la opción de §1.4 con RX2 interno en GPIO34 sin cable y GPIO16 para RGB.
- [x] Crear estructura de carpetas, README, .gitignore y comandos de verificación descritos en AGENTS.md.

Los puntos para completar en la PC y con las placas del laboratorio están en [documentacion/laboratorio.md](documentacion/laboratorio.md).

**Aceptación:** ambos sketches de respaldo compilan con sus placas respectivas; documentación de versiones de cores y bibliotecas (incluidas transitivas), compilación de sketches mínimos de bibliotecas en sus placas y pinmap sin duplicados; no hay secretos reales en Git; contratos aprobados por el equipo. Diagnósticos conservados y resultados no inventados.

### Fase 1 — Motor criptográfico, RTC y persistencia (integrante 1)

- [x] Extraer el cálculo TOTP del diagnóstico disponible, implementar `storage` según §3.2 y adaptar `rtc` a Wire/RTClib con las verificaciones de §1.2. Los sketches respaldados se conservan íntegros.
- [x] Implementar clave parametrizada, PBKDF2 y comparación constante. Validar localmente los vectores RFC, TOTP de 64 bits y ceros iniciales. Compilar y enlazar el diagnóstico de mbedTLS para ESP32.
- [x] Implementar registro NVS v1, validaciones y recuperación segura. Simular corte/reset con contador y penalización activos y errores de escritura.
- [x] Implementar RTC UTC con OSF, BCD/calendario válido, timeout, ACK, lecturas completas y verificación posterior al ajuste. El sketch de Fase 1 accede al bus desde un solo contexto mediante Wire y RTClib/DateTime.
- [ ] Ejecutar en el laboratorio el diagnóstico mbedTLS y las comprobaciones físicas de RTC/NVS descritas en [documentacion/laboratorio.md](documentacion/laboratorio.md). Resultados de compilación y host en [documentacion/entorno.md](documentacion/entorno.md#fase-1).

**Aceptación:** RFC2202 HMAC caso `Hi There` con 20 bytes 0x0B -> `b617318655057264e28bc0b6fb378c8ef146be00`; TOTP con clave pública ASCII `12345678901234567890`: 59 -> 287082, 1111111109 -> 081804, 1111111111 -> 050471, 1234567890 -> 005924, 2000000000 -> 279037, 20000000000 -> 353130. Verificar PBKDF2 y CRC contra Python; blob exacto 108 bytes y roundtrip; registro alterado/ausente y fallo escritura no desbloquean; RTC inválido no emite OTP; simular NACK, lectura corta, timeout, OSF activo, BCD/fecha inválidos y ajuste sin confirmación de escritura/lectura; ninguno produce snapshot válido ni éxito de sincronización. Pruebas nativas usan código C++ real, no solo reimplementaciones Python.

### Fase 2 — Seguridad local y máquina de estados (integrante 1)

- [x] Integrar RotaryEncoder y Bounce2 en `input`, con giro y flancos de los tres pulsadores, y RGB parametrizable. Compilar con las bibliotecas reales y probar el adaptador con entradas simuladas.
- [x] Implementar y probar localmente los estados, penalización progresiva con reinicio, expiración, inactividad y gesto físico de CONFIG.
- [x] Integrar NVS, sesión, confirmación física e invalidación de resultados tardíos en la máquina de estados. Borrar los búferes de PIN y verificar que la vista de TOTP se habilita solo durante una sesión autorizada con RTC válido.
- [ ] Ejecutar [las comprobaciones físicas de Fase 2](documentacion/laboratorio.md#comprobaciones-físicas-de-fase-2). Probar la confirmación de extremo a extremo cuando exista el enlace de la Fase 3.

**Aceptación:** arranque bloqueado o penalizado; PIN correcto accede, incorrecto no; tres fallos activan 30 s, tres adicionales 60 s, luego 120/240/300 s; reinicio no elimina penalización; PIN correcto restablece nivel; cancelar e inactividad de 60 s bloquean según estado; rebotes no duplican dígitos ni eventos; giro en ambos sentidos y pulsación/liberación funcionan; botón mantenido antes de un reto no confirma (requiere liberación y nuevo flanco válido); comandos seriales no simulan presencia; ningún TOTP visible en estados no autorizados.

### Fase 3 — Multitarea ESP32 y protocolo de seguridad (integrante 1)

- [x] Implementar tareas y colas en ambos cores, snapshots, generación y timeouts. Registrar la compilación local del firmware y verificar cierre seguro ante saturación en host.
- [x] Implementar el parser UART0 y HELLO/STATUS, AUTH/PENDING/MAC, TIME/PROVISION y errores. Verificar en host la confirmación física, cancelación, correlación y descarte de resultados tardíos. Conservar los comandos antiguos solo en los diagnósticos originales.
- [x] Publicar v1 por UART2. Verificar localmente el formato y la planificación del heartbeat de 1 s con cambios inmediatos de vista.
- [ ] Ejecutar la [verificación física de Fase 3](documentacion/laboratorio.md#comprobaciones-físicas-de-fase-3), incluido el build diagnóstico de núcleos y la captura UART2. El receptor v1 del Mega se mantiene pendiente para Fase 4.

**Aceptación:** compila sketch ESP32; pruebas de transición y parsers pasan; HMAC solo tras confirmación física; rechazo por LOCKED/BLOCKED/BUSY/cancelación/15 s; resultado tardío no sale; ids correlacionados; mensajes truncados, malformados o demasiado largos no alteran estado; tareas de ambos cores comprobables mediante logs de diagnóstico separados. Sin radio Wi-Fi/Bluetooth operativa ni emisión de claves por puerto.

### Fase 4 — Firmware Mega e interfaz (integrante 2; en paralelo con 1–3)

- [x] Conservar los diagnósticos TWI/LCD e integrar Wire y hd44780_I2Cexp. Probar en host dirección explícita y detección, fallo de `begin(16,2)`, errores de escritura y recuperación con reintento acotado.
- [x] Implementar y verificar localmente el parser v1 y todas las vistas, caducidad de TOTP, timeout de 3 s y rechazo de tramas inválidas sin renovar el watchdog.
- [x] Compilar MD_MAX72XX con SPI físico y probar en host el brillo inicial configurado, las máscaras, la orientación y los patrones.
- [ ] Ejecutar las [comprobaciones físicas de Fase 4](documentacion/laboratorio.md#comprobaciones-físicas-de-fase-4), incluido el enlace entre ESP32 y Mega y el comportamiento del LCD ante una pérdida real de I²C.

**Aceptación:** compila sketch Mega con bibliotecas fijadas; el adaptador LCD maneja fallo de inicialización/escritura y recuperación sin bloquear indefinidamente; selección SPI físico comprobable en código; harness alimenta todas las tramas y verifica vistas/máscaras; 30/15/3 s -> 8/4/1 columnas; formato incorrecto no refresca watchdog; sin mensajes durante 3 s o vencimiento local se elimina código; al bloquear/cancelar no queda OTP en interfaz; no almacena claves.

### Fase 5 — Cliente Python (integrante 2; paralelo)

- [x] Implementar y verificar localmente las CLI de terminal `status` y `auth`, el aprovisionador con `--totp-source generate|import` y el ajuste UTC en CONFIG según §4.3.
- [x] Probar transporte simulado, plazos, id y MAC incorrectos, cancelación y falta de confirmación. Verificar ambas fuentes TOTP con fixtures públicas, el respaldo Base32 y el rechazo de entradas inválidas antes de `PROVISION`.
- [x] Verificar las dependencias pip e incluir instrucciones para crear y recuperar el respaldo privado. Comprobar la ACL con una fixture en Windows.
- [ ] Ejecutar las [pruebas físicas de Fase 5](documentacion/laboratorio.md#comprobaciones-físicas-de-fase-5) con unidades y credenciales de prueba autorizadas, incluidas la desviación UTC y las demostraciones TOTP externas.

**Aceptación:** CLI `--help` funciona; `pytest` comprueba éxito, falta de confirmación, cancelación, timeout, id/MAC incorrecto y repetición de MAC antiguo con nonce nuevo; claves distintas y verificador PBKDF2 interoperables; ambos modos producen `totp_hex` de 40 caracteres que representa exactamente los bytes de la semilla y preservan el contrato v1; exportación Base32 recuperable en fichero privado; fixtures inválidas no envían PROVISION; ninguna clave real en archivos versionados ni logs. HMAC cross-language sobre exactamente los mismos bytes.

### Fase 6 — Verificación en casa y preparación del montaje (ambos)

- [x] Compilar ambos firmwares y los diagnósticos con versiones fijadas. Ejecutar `pytest` y los tests nativos con HAL falsas. Registrar los [resultados locales](documentacion/entorno.md#fase-6).
- [x] Preparar el [diagrama de conexiones](documentacion/diagramas/conexiones.md), el [esquema eléctrico](documentacion/diagramas/esquema_electrico.md) y la [lista de materiales](documentacion/preparacion_laboratorio.md#materiales-y-herramientas). La disponibilidad y las mediciones de fuente se comprobarán en laboratorio.
- [x] Guardar los ocho builds y las fuentes de respaldo en un ZIP local. Verificar integridad del ZIP y sumas SHA-256.
- [x] Preparar [cronograma, guion y matriz de casos negativos](documentacion/preparacion_laboratorio.md), [informe preliminar](documentacion/informe.md) y [checklist físico](documentacion/laboratorio.md).

**Aceptación:** comandos de AGENTS.md exitosos, sin hardware requerido; al menos un test negativo por contrato/estado sensible; ningún blocker ocultado; documentación incluye límites físicos de simulación y lista de pruebas por ejecutar. Si no se pueden instalar toolchains, declarar verificación bloqueada y resolver antes del montaje, no afirmar que compiló.

### Fase 7 — Montaje físico definitivo y aceptación (ambos)

| Minutos (propuesta 120 min) | Trabajo |
|---|---|
| 0–10 | Identificar placas y materiales, cargar firmwares. |
| 10–25 | Alimentación, RTC, UART y LCD; recuperar flujo validado. |
| 25–40 | Matriz, intensidad y orientación. |
| 40–55 | Encoder y botones. |
| 55–65 | RGB y alertas visuales. |
| 65–80 | Aprovisionar, sincronizar, PIN y penalizaciones. |
| 80–95 | Reto HMAC, confirmación, rechazo y cancelación. |
| 95–110 | Authenticator, reinicios, pérdidas de comunicación y funcionamiento sin PC. |
| 110–120 | Evidencias, resultados y respaldo. |

Checklist físico (todos pendientes para unidades finales):

- [ ] TOTP con semilla generada y exportada en Base32 coincide con Google Authenticator en 3 intervalos consecutivos; cambia a los 30 s y matriz representa tiempo; hora UTC de PC y RTC difieren ≤2 s tras sincronizar.
- [ ] Importar una semilla Base32 compatible de una cuenta de prueba de GitHub y comprobar aceptación de un TOTP del LCD en la configuración o inicio de sesión manual, según sección 4.3. Registrar resultado o impedimento explícito; no utilizar cuentas personales ni afirmar éxito sin evidencia.
- [ ] RTC mantiene referencia tras 60 s sin alimentación principal; sin PC, ambas placas con alimentación USB independiente del enlace de datos, sigue generando TOTP tras PIN.
- [ ] Arranque bloqueado, PIN correcto/incorrecto, 3 fallos, penalización creciente, reset durante penalización e inactividad probados.
- [ ] HMAC: rechazar bloqueado; esperar presencia física; MAC válido al confirmar; rechazar cancelado/timeout; clave incorrecta en PC falla; MAC viejo no valida reto nuevo; no se reutiliza un botón ya presionado.
- [ ] LCD refleja estados; MAX7219 correcto; RGB correcto y alertas exclusivamente visuales; Mega borra OTP al perder UART.
- [ ] NVS sobrevive reinicio; se comprueban ambos cores/colas; operación continua ≥5 min sin reinicios inesperados ni fallos de visualización.
- [ ] Verificar alimentación, compatibilidad UART y temperatura de fuente bajo carga de matriz con ayuda de laboratorio; no poner en riesgo placas. Si no hay margen lógico garantizado documentar incertidumbre aun si funciona.
- [ ] Capturar evidencia de cada resultado (log/foto/video), registrar placas y configuraciones reales. No incluir secretos.

**Aceptación:** checklist aprobado para alcance acordado y desviaciones registradas. Priorizar PIN + TOTP + HMAC con presencia física + LCD; matriz y alertas son objetivos del alcance, no omitirlos silenciosamente. Si falta una fuente segura para la matriz, conservar LCD/RGB y declarar la matriz pendiente. Conservar evidencias de fallos y correcciones.

### Fase 8 — Informe y entrega (ambos)

El enunciado `PROYECTO_ENUNCIADO.pdf` (página 1) exige investigación/definición, hardware, firmware, interfaz, pruebas/evaluación y documentación técnica; entrega mediante enlace único de Google Drive. No se conoce rúbrica numérica adicional. Confirmar con profesora el uso de dos placas y cualquier reducción de alcance.

- [ ] Introducción, problema, objetivos, requerimientos funcionales/no funcionales, fundamentos HMAC/TOTP, justificación de componentes.
- [ ] Arquitectura, mapa de pines, esquema eléctrico, máquina de estados, modelo de datos, protocolos, implementación de ambos firmwares y cliente.
- [ ] Tabla de resultados reales de pruebas internas y finales; benchmark HMAC por tamaño (8, 64, 256, 1024 bytes, 1000 repeticiones según diagnóstico), tiempo medio/mín/máx y ciclos; comparar 80/160/240 MHz solo si hay datos reales de esas frecuencias. Explicar T=ciclos/frecuencia y limitaciones de medir con interrupciones. Configuración SHA hardware no demuestra por sí sola aceleración integral de HMAC; no afirmar comparación HW/SW si no se hicieron dos builds controlados.
- [ ] Análisis de Arquitectura del computador: 8 vs 32 bits, FreeRTOS y colas, jerarquía de memoria/NVS, UART/TWI/SPI, BCD, temporización y aceleración SHA. Explicar cómo Wire/SPI y bibliotecas de periféricos abstraen los controladores físicos; utilizar diagnósticos de bajo nivel preservados como evidencia, sin atribuir su implementación directa al firmware final.
- [ ] Conclusiones, limitaciones (NVS no cifrada, PIN corto, USB no air-gap estricto, UART sin margen garantizado, batería/fuente) y mejoras (adaptación de niveles, protección de claves, firmas asimétricas y hardware certificado).
- [ ] Preparar manual de compilación, montaje, aprovisionamiento, uso y recuperación segura. Subir código, informe, diagramas y evidencias saneadas a una carpeta Drive y comprobar enlace de lectura para docente.

**Aceptación:** seis apartados cubiertos y trazables, evidencia real sin inventar métricas, código que corresponde a la versión demostrada, instrucciones reproducibles, no hay secretos ni datos sensibles en entrega, enlace único accesible. Presentación preparada: PIN/TOTP autónomo, interoperabilidad con Google Authenticator y prueba de importación (GitHub si semilla compatible y cuenta autorizada), reto de PC rechazado sin presencia, reto confirmado y verificado por terminal Python, bloqueo persistente y explicación arquitectónica.

## 6. Reparto y prioridades

Integrante 1: fases 1–3, ESP32 y seguridad. Integrante 2: fases 4–5, Mega, Python, diagramas y evaluación. Ambos: 0, 6–8. Congelar contratos primero; desarrollar en paralelo después. Orden de integración: crypto/RTC/NVS -> máquina de estados -> UART/FreeRTOS -> Mega/Python -> verificación -> montaje -> informe. Estimación previa orientativa de esfuerzo del equipo: 0,5 h diseño; 3 h estados/PIN; 2 h NVS; 2 h FreeRTOS; 2 h Mega; 2 h Python; 3 h pruebas; 3 h informe preliminar. No representa plazo ni progreso medido.

## 7. Referencias técnicas

- Enunciado docente `PROYECTO_ENUNCIADO.pdf`, página 1.
- RFC 2202: https://www.rfc-editor.org/rfc/rfc2202
- RFC 4226: https://www.rfc-editor.org/rfc/rfc4226
- RFC 6238: https://www.rfc-editor.org/rfc/rfc6238
- GitHub Docs, configuración TOTP manual y setup key: https://docs.github.com/es/authentication/securing-your-account-with-two-factor-authentication-2fa/configuring-two-factor-authentication
- Arduino CLI: https://docs.arduino.cc/arduino-cli/commands-reference/arduino-cli_compile
- Arduino-ESP32 board ID de referencia (3.3.0, no versión instalada confirmada): https://github.com/espressif/arduino-esp32/blob/3.3.0/boards.txt
- Consultar datasheets de DS3231, MAX7219, PCF8574, HD44780, ESP32 y ATmega2560 según variantes físicas; usar documentación ESP-IDF compatible con el core instalado.

- Wire ESP32: https://docs.espressif.com/projects/arduino-esp32/en/latest/api/i2c.html
- Wire AVR (implementación y timeout): https://github.com/arduino/ArduinoCore-avr/tree/master/libraries/Wire
- RTClib y driver DS3231: https://github.com/adafruit/RTClib ; https://github.com/adafruit/RTClib/blob/master/src/RTC_DS3231.cpp
- Adafruit BusIO: https://github.com/adafruit/Adafruit_BusIO
- hd44780: https://github.com/duinoWitchery/hd44780
- MD_MAX72XX (SPI físico): https://majicdesigns.github.io/MD_MAX72XX/page_connect.html
- RotaryEncoder: https://github.com/mathertel/RotaryEncoder
- Bounce2: https://github.com/thomasfredericks/Bounce2

# Preparación para el laboratorio

Paquete de Fase 6 para el token ESP32 y Arduino Mega. La compilación, las pruebas de host y la preparación del montaje se realizan en esta fase. Las casillas físicas se completan en el [checklist de laboratorio](laboratorio.md).

## Materiales y herramientas

| Cantidad | Elemento | Comprobación pendiente antes del montaje |
|---:|---|---|
| 1 | ESP32-WROOM-DA | Modelo, revisión, USB de datos y puerto detectado. |
| 1 | Arduino Mega 2560 | ATmega2560, cable USB de datos y puerto detectado. |
| 1 | DS3231 y batería compatible | Etiqueta del módulo, circuito de carga, polaridad y pull-ups a 3,3 V. |
| 1 | LCD1602 con backpack I²C | Dirección, alimentación a 5 V y contraste. |
| 1 | Módulo MAX7219 8×8 | Entrada DIN, orientación, consumo y selección FC16 inicial. |
| 1 | Encoder con SW a 3,3 V | Secuencia A/B y flancos de pulsación y liberación. |
| 2 | Pulsadores | Contactos confirmar y cancelar a GND. |
| 1 + 3 | LED RGB y resistencias de 220 Ω | Tipo de común y corriente por canal. El plan registra las resistencias como disponibles. |
| 1 | 74HCT125 o 74AHCT125, preferido | Confirmar disponibilidad y patillaje del encapsulado. |
| 1 + 1, si se usa buffer | Capacitores cerámicos de 100 nF | Uno para el MAX7219 y otro cerca del buffer. |
| 1 | Capacitor de 10 µF para la matriz | Capacidad y polaridad. |
| 1 | Fuente regulada de 5 V para matriz | Confirmar tensión y capacidad bajo carga. La MB102 es una candidata condicionada. |
| 2 | Cables USB compatibles con las placas | Usar cables de datos para comunicación con la PC. |
| 2 para el ensayo autónomo | Alimentadores USB adecuados | Alimentar ambas placas sin el enlace de datos de la PC. |
| 1 juego | Protoboard, jumpers y multímetro | Tierra común, continuidad y medición de los rieles. |
| 1, opcional | Receptor UART de 3,3 V o analizador lógico | Captura de TX17 con datos sintéticos y tierra común. |

Revisar [conexiones](diagramas/conexiones.md) y [esquema eléctrico](diagramas/esquema_electrico.md). Las cantidades son las del diseño. La disponibilidad, la revisión del hardware y el margen de corriente se anotan en el laboratorio.

## Paquete de compilación

En la raíz del repositorio y con el entorno fijado en [entorno.md](entorno.md), ejecutar:

```powershell
powershell -NoProfile -File scripts/prepare_lab.ps1
```

El script ejecuta las pruebas y las ocho compilaciones. Si todas pasan, genera `build/fase6/laboratorio-<fecha-UTC>.zip` con:

- `binarios/esp32/` y `binarios/mega/` para los firmwares operativos. Los demás subdirectorios contienen los diagnósticos de respaldo.
- `fuentes/` con ambos sketches completos, cliente Python, pruebas, documentación y diagnósticos. `fuentes/crypto_fase1/` es el sketch autónomo de mbedTLS.
- `COMPILACION.txt` con la revisión base, el estado del árbol al empezar y los FQBN. `VERIFICACION.txt` recoge la salida del verificador. `SHA256SUMS.txt` identifica cada archivo empacado.

El paquete se genera localmente y cada ejecución crea una carpeta nueva. La selección de archivos excluye credenciales, entornos virtuales y capturas. Para una compilación en Arduino IDE, abrir el `.ino` de la placa desde su carpeta completa, con el FQBN y las dependencias registradas. Revisar la placa, el puerto y la autorización antes de cualquier carga física.

## Cobertura local de comportamientos sensibles

| Contrato o transición | Caso negativo ejecutado en host | Prueba |
|---|---|---|
| `HELLO` v1 | Versión incompatible, id o delimitación inválidos. | `test_client.py` · `test_hello_rejects_incompatible_version`; `phase3.cpp` · `parser`. |
| `STATUS` | Estado desconocido o bit RTC fuera de 0/1. Se ignoran respuestas de otro id. | `test_client.py` · `test_status_rejects_invalid_fields` y `test_status_ignores_boot_lines_oversize_and_wrong_id`. |
| `AUTH` y confirmación física | Bloqueo y penalización, botón ya mantenido, ocupado, cancelación, plazo vencido, id incorrecto, MAC incorrecto o anterior. | `phase2.cpp` · `presence_and_totp`; `phase3.cpp` · `auth`, `stale_auth`, `saturated`; `test_client.py` · casos de auth. |
| `TIME` | Fuera de CONFIG, época inválida, fallo RTC, generación antigua, OK fuera de orden o de otra operación. | `phase3.cpp` · `parser` y `configuration`; `test_client.py` · casos TIME y ACK de CONFIG. |
| `PROVISION` | Semilla inválida, claves iguales, fuera de CONFIG, repetición tras aprovisionar, fallo NVS, OK fuera de orden o de otra operación. | `test_client.py` · semilla inválida, perfil y ACK; `phase3.cpp` · `parser` y `configuration`. |
| PIN, penalización y sesión | PIN incorrecto, fallo de escritura, reinicio con intento o penalización reservados e inactividad. | `phase1.cpp` · almacenamiento; `phase2.cpp` · `penalties` y `persistence_failure_and_cancel`. |
| RTC y TOTP | NACK, timeout, OSF, BCD inválido o ajuste sin verificar. Se oculta TOTP con RTC inválido o sesión cerrada. | `phase1.cpp` · `rtc` y `wire`; `phase3.cpp` · `display`. |
| UART2, LCD y matriz | Trama inválida sin renovar watchdog, expiración, rollover y fallo I²C con recuperación. | `mega_lcd.cpp` · `parser_views`, `timeout_and_cancellation` y `lcd_recovery`. |

La lógica se ejecuta con HAL falsas y se contrasta con compilaciones para los dos microcontroladores. La medición de latencia, rebotes, niveles eléctricos, orientación, contraste, corriente y retención de batería requiere montaje. También queda pendiente observar una pantalla con I²C interrumpido y validar FreeRTOS, mbedTLS y ambos UART en las placas.

## Cronograma de referencia

La duración total de 120 minutos es una reserva de referencia. Si la sesión real es más corta, conservar el orden de alimentación y priorizar PIN, TOTP, HMAC con presencia física y LCD.

| Minutos | Trabajo previsto | Responsable propuesto |
|---:|---|---|
| 0–10 | Inventario, inspección de rieles y selección de la compilación. | Ambos |
| 10–25 | RTC, LCD, alimentación USB y UART unidireccional. | Integrante 1 en ESP32, integrante 2 en Mega |
| 25–40 | Alimentación de la matriz, barra, intensidad y orientación. | Integrante 2 |
| 40–65 | Encoder, pulsadores, RGB y señales de estado. | Integrante 1 |
| 65–80 | Aprovisionamiento, UTC, PIN y penalización persistente. | Integrante 1 y operador de PC |
| 80–95 | HMAC válido, ausencia de confirmación, cancelación y timeout. | Ambos |
| 95–110 | TOTP con autenticador, autonomía, pérdida UART y reinicio. | Integrante 2 registra resultados |
| 110–120 | Guardar evidencias con datos de prueba, fallos y pendientes. | Ambos |

## Guion breve de exposición

| Tiempo | Mostrar | Resultado que se debe poder explicar |
|---:|---|---|
| 0–1 min | Diagrama y reparto ESP32/Mega. | El ESP32 mantiene el estado y las claves. El Mega presenta vistas por UART2. |
| 1–3 min | Arranque bloqueado, PIN y TOTP en LCD. | El RTC aporta UTC. La matriz representa segundos restantes. Comparar con el autenticador solo si se verificó en laboratorio. |
| 3–5 min | Dos retos desde terminal. Dejar vencer o cancelar el primero y confirmar el segundo. | El MAC se calcula para el id y nonce actuales tras una pulsación nueva. |
| 5–6 min | Penalización por PIN y reinicio. | El contador y la penalización se conservan en NVS. |
| 6–7 min | Pérdida UART con código activo y resultados. | El Mega retira el código al vencer el plazo. Señalar qué se comprobó físicamente y qué falta. |

Si una comprobación física sigue pendiente, presentar el caso con datos sintéticos y su resultado de host. Mantener semillas, claves y códigos de recuperación fuera de la proyección y de las evidencias.

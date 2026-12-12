# Checklist para la próxima visita al laboratorio

La compilación local y las pruebas de host están registradas en [entorno.md](entorno.md). Usar esta lista para anotar fecha, unidad, herramienta, resultado y evidencia de cada comprobación física.

## Antes del montaje

- [ ] Copiar el ZIP generado por `scripts/prepare_lab.ps1` a un medio local y cotejar los archivos con `SHA256SUMS.txt`. Confirmar que el IDE, las bibliotecas fijadas y el entorno Python están disponibles en la PC del laboratorio.
- [ ] Revisar el [plan de preparación](preparacion_laboratorio.md), el [esquema eléctrico](diagramas/esquema_electrico.md) y la lista de materiales. Anotar qué fuente, adaptación UART y batería se usarán.
- [ ] Confirmar unidades autorizadas para carga y aprovisionamiento de prueba. Identificar el firmware operativo y reservar los diagnósticos para los ensayos que los requieren.

## Inventario de Fase 0

- [ ] Registrar modelo y revisión de cada placa final, opción ESP32-WROOM-DA, procesador ATmega2560 y puerto COM detectado en la PC del laboratorio.
- [ ] En Arduino IDE 2.3.8, anotar las versiones reales de los cores ESP32 y AVR y de las bibliotecas del Gestor, incluidas RTClib y Adafruit BusIO. Compararlas con el inventario de esta PC antes de actualizar paquetes.
- [ ] Buscar el archivo fuente del diagnóstico ESP32 extendido y los logs originales, si todavía existen. Guardar copias en `tests/diagnostics/` y `evidencias/laboratorio_previo/`, respectivamente, junto a las fotos ya registradas.
- [ ] Confirmar disponibilidad de DS3231, batería apropiada para el módulo, LCD y backpack, matriz MAX7219, encoder, botones, RGB y sus tres resistencias. Revisar buffer 74HCT125/74AHCT125, desacoplos, fuente de 5 V y margen de corriente para la matriz según §1.4.
- [ ] Para reproducir el flujo previo con una fuente de tramas conocida, usar juntos los respaldos `totp_uart` y `lcd_uart` con datos públicos de diagnóstico.

## Comprobaciones físicas de Fase 1

- [ ] Verificar DS3231 a 3,3 V en la dirección 0x68, detección en SDA 21/SCL 22 y retorno de la lectura tras desconectar y reconectar el módulo con la alimentación apagada.
- [ ] En un diagnóstico autorizado del RTC, comprobar rechazo ante OSF activo, reloj desconectado y fallo de verificación. Confirmar que un ajuste UTC correcto se lee de vuelta y que la diferencia con la PC queda dentro de 2 s. Verificar retención con batería tras 60 s sin alimentación principal.
- [ ] Preparar el diagnóstico con `powershell -NoProfile -File scripts/verify.ps1 -Fase1`. Llevar la carpeta completa `build/crypto_fase1/` al laboratorio, abrir `crypto_fase1.ino` en Arduino IDE y, cuando se autorice cargarlo en la placa de prueba, comprobar `PASS HMAC`, `PASS TOTP` y `PASS PBKDF2` en el monitor serie a 115200 al reiniciar. El diagnóstico usa los módulos de Fase 1 y los vectores públicos. Registrar resultados y, si se mide, el tiempo de PBKDF2. El firmware principal de Fase 1 carece de una interfaz de pruebas por serie.
- [ ] En una placa de pruebas autorizada, verificar NVS con datos sintéticos. Comprobar lectura tras reiniciar con un intento reservado y al alcanzar el tercer fallo, así como conservación de la penalización tras un corte. Verificar que un error de escritura impide confirmar un PIN. La prueba de tiempos de bloqueo y del estado visible corresponde a la Fase 2.
- [ ] Registrar por separado la versión de Arduino-ESP32 usada en hardware. El core 3.3.0 local puede reinicializar la partición NVS predeterminada en su arranque ante `NO_FREE_PAGES` o `NEW_VERSION_FOUND`. Tener en cuenta ese comportamiento al planificar inyección de fallos. Cualquier carga, aprovisionamiento o ensayo destructivo requiere una unidad y un procedimiento autorizados.

Para el montaje integrado, continuar con el [checklist físico de Fase 7](../plan.md#fase-7--montaje-físico-definitivo-y-aceptación-ambos) cuando estén disponibles los módulos correspondientes.

## Comprobaciones físicas de Fase 2

- [ ] Confirmar que cada paso del encoder cambia un dígito y que el sentido es el esperado. Si hace falta ajustar el módulo, revisar `ENCODER_LATCH` en `input.h` y `ENCODER_REVERSED` en `config.h`. Comprobar flancos únicos con rebote en los tres pulsadores activos en bajo.
- [ ] Identificar si el RGB es de ánodo o cátodo común y verificar polaridad, resistencias y colores. El valor inicial de `RGB_ACTIVE_LOW` corresponde a cátodo común. Comprobar rojo de bloqueo, amarillo de entrada/configuración, verde de sesión con RTC válido y parpadeo rojo de error.
- [ ] Con NVS vacía, mantener confirmar y cancelar desde el arranque durante 3 s para entrar a CONFIG. Con una sesión autorizada de prueba, mantener confirmar y añadir cancelar durante 3 s. Soltar antes de tiempo cancela el gesto de sesión y bloquea. En CONFIG, cancelar o esperar 60 s para salir.
- [ ] Con un registro sintético preparado mediante un procedimiento autorizado, validar PIN correcto, tres fallos, bloqueo de 30 s, reinicio durante penalización, escalado hasta 300 s, cancelación y cierre tras 60 s sin actividad física. En la Fase 2, una placa con NVS vacía carece de aprovisionamiento por puerto serie y el estado se muestra solo por RGB.
- [ ] Cuando se integre la comunicación de la Fase 3, repetir la prueba de presencia física con un reto. Mantener confirmar antes de enviar el reto, comprobar que permanece pendiente y luego liberar y pulsar de nuevo dentro de los 15 s. Verificar que cancelar y el vencimiento rechazan cualquier resultado tardío.

## Comprobaciones físicas de Fase 3

- [ ] Con la unidad de prueba autorizada, verificar por USB UART0 a 115200 8N1 `HELLO,<id>,1` y `STATUS,<id>,<state>,<rtc_valid>` en respuesta a sus solicitudes. Comprobar el mismo identificador y un solo resultado final. En el build normal el firmware de aplicación emite solo tramas v1. El ROM puede emitir mensajes al arrancar.
- [ ] Usar material sintético en una unidad autorizada. Verificar que `PROVISION` solo escribe al confirmar físicamente en CONFIG inicial y que el siguiente intento devuelve `ALREADY_PROVISIONED`. Verificar `TIME` en CONFIG autenticado con confirmación nueva, lectura posterior y desviación UTC ≤2 s frente a la PC. Registrar errores de RTC y cancelación antes de que la operación se despache. Una transacción física ya iniciada puede completar una escritura aunque su resultado se descarte por cancelación o timeout.
- [ ] Probar `AUTH` bloqueado, penalizado, duplicado mientras hay una solicitud, con el botón mantenido antes del reto, con pulsación nueva, cancelado y vencido. Correlacionar id, comprobar el MAC con la fórmula de §4.1 y verificar que un MAC previo falla con un nonce nuevo. Enviar también tramas parciales, exceso de longitud y tráfico en ráfaga para observar descarte y cierre seguro ante saturación. Registrar solo el resultado con material de prueba.
- [ ] Observar TX17 desde un receptor UART de 3,3 V con tierra común y solo recepción, a 9600 8N1. Verificar cambios de vista inmediatos, heartbeat de 1 s y ausencia de TOTP al bloquear o al invalidar el RTC. Comprobar el cambio de código en el límite de 30 s y que GPIO16 continúa disponible para el RGB. Para la prueba integrada con el Mega v1, seguir la Fase 4 de este checklist.
- [ ] Preparar `powershell -NoProfile -File scripts/verify.ps1 -Fase3`. Con autorización, ejecutar en ESP32 el build diagnóstico de `build/fase3_cores/` y anotar el mensaje `# CORE0 mask=6 CORE1 mask=25` por USB. Los bits 2 y 4 corresponden a Crypto y RTC. Los bits 1, 8 y 16 corresponden a Input, State y UART. Volver al build normal para medir y documentar el protocolo.

## Comprobaciones físicas de Fase 4

- [ ] Verificar el enlace unidireccional del ESP32 TX17 hacia RX1 D19 del Mega a 9600 8N1, con masa común y la adaptación de niveles que corresponda según §1.4. El TX del Mega se deja sin cable. Con ambos firmwares v1, comprobar todas las vistas de §4.2 con datos sintéticos.
- [ ] Comprobar dirección, contraste y las dos líneas del LCD1602 en SDA D20/SCL D21. Arrancar con el LCD ausente o con un fallo I²C reproducible mediante un montaje autorizado y comprobar la recuperación. Al restablecer el enlace I²C, confirmar que se presenta la última vista vigente. Observar cuánto tiempo permanece visible un código anterior cuando la pantalla deja de aceptar escrituras.
- [ ] Conectar la matriz mediante SPI físico (D51 DIN, D52 CLK, D53 CS/LOAD). Verificar configuración de fuente, corriente y desacoplo según §1.4, y comprobar brillo mínimo, orientación inicial FC16/0°, barra de 8/4/1 columnas para 30/15/3 s, reloj de arena, marca y X. Si hace falta, ajustar `MATRIX_TYPE` y `MATRIX_ROTATION` y anotar la variante del módulo.
- [ ] Mientras se muestra un TOTP sintético, probar bloqueo, cancelación, error de RTC y pérdida de UART. Verificar que el LCD oculta el código y la matriz se apaga tras 3 s sin trama válida o al vencer el tiempo del código, lo que ocurra primero. Simular tramas parciales, inválidas y antiguas durante una pérdida del enlace. Probar también el reinicio del Mega y la recuperación del LCD durante una de esas transiciones.

## Comprobaciones físicas de Fase 5

- [ ] Con Arduino Serial Monitor cerrado, probar `status` por el puerto correcto y repetir con el puerto ocupado. Comprobar si abrir o cerrar USB conserva CONFIG y la sesión. El cliente configura DTR y RTS inactivos antes de abrir el puerto. Verificarlo con el adaptador y controlador del laboratorio.
- [ ] Con una unidad autorizada y sin registro, preparar el archivo privado en una carpeta local fuera de Git y Drive y ejecutar `provision`. Confirmar que el archivo existe antes de pulsar confirmar y que el token vuelve a LOCKED. Comprobar el caso de cancelación o desconexión con material de prueba. Si se pierde el OK, conservar el respaldo y consultar `status` antes de repetir una operación.
- [ ] Con la PC en hora, ejecutar `sync_rtc` en CONFIG autenticado y confirmar físicamente. Medir la diferencia RTC–PC con el procedimiento de la Fase 3 y registrar si queda dentro de 2 s.
- [ ] Ejecutar `client auth --key-file <archivo-privado>` tras desbloquear el token. Probar una confirmación nueva, cancelación, falta de confirmación, clave incorrecta y puerto desconectado. Registrar solo el resultado y el código de salida.
- [ ] En modo `generate`, introducir manualmente `totp_base32` en Google Authenticator y comparar el LCD durante tres intervalos consecutivos tras sincronizar. Mantener semilla, códigos y credenciales de recuperación fuera de las evidencias.
- [ ] En modo `import`, con autorización y una cuenta de prueba de GitHub, comprobar el perfil y que la setup key se decodifica a 20 bytes. Si es compatible, importarla en una unidad autorizada que admita aprovisionamiento inicial y probar manualmente el TOTP con el flujo de la cuenta. Registrar la incompatibilidad si no cumple v1. Probar ambos modos con dos unidades iniciales autorizadas o mediante un procedimiento local de reinicialización autorizado.

# Informe preliminar del token

**Estado de Fase 6.** Se documenta la implementación y la evidencia local disponible antes de la sesión de montaje. Los resultados de placa se registrarán con el [checklist de laboratorio](laboratorio.md).

## Problema y objetivo

El proyecto desarrolla un token de autenticación con dos funciones. TOTP genera un código de seis dígitos que cambia cada 30 s. El modo HSM educativo autentica un reto de la PC mediante HMAC tras una autorización física individual. El PIN habilita una sesión local con penalización persistente. El LCD y la matriz muestran el estado y el RGB ofrece alertas visuales.

## Diseño e implementación

| Subsistema | Implementación |
|---|---|
| ESP32 | Tareas FreeRTOS para crypto, RTC, entradas, estado y UART. Una tarea controla NVS y otra posee el bus I²C del RTC. |
| Tiempo y criptografía | DS3231 en UTC, HMAC-SHA1 para TOTP y reto-respuesta, claves independientes y verificador PIN PBKDF2-HMAC-SHA256. |
| Persistencia y presencia | Registro v1 en NVS de 108 bytes, validación y CRC, reserva del intento de PIN, penalización tras reinicio y confirmación nueva filtrada por generación y plazo. |
| Mega | Receptor v1 de UART1, LCD I²C y matriz por SPI físico. El supervisor local retira el código al vencer el mensaje o su cuenta regresiva. |
| PC | Cliente Python de terminal para consulta, verificación HMAC y configuración inicial. El archivo privado conserva el respaldo de las claves. |

El diseño separa procesamiento de seguridad de las tareas de visualización. El ESP32 aprovecha el reparto de trabajo en dos núcleos. En el AVR de 8 bits, el parser y los adaptadores usan búferes acotados. En el [plan](../plan.md) constan las tramas y precondiciones de v1. Los [diagramas](diagramas/conexiones.md) registran los enlaces y el [esquema eléctrico](diagramas/esquema_electrico.md) separa los rieles de las dos placas y la matriz.

## Evidencia y próximos ensayos

| Verificación | Evidencia disponible | Pendiente físico |
|---|---|---|
| Construcción | Compilaciones cruzadas de ambos firmwares, respaldos y diagnósticos con versiones fijadas. | Identificar las placas, puertos y bibliotecas de la PC del laboratorio. |
| Crypto y RTC | Vectores de referencia y comparación C++/Python, simulación de fallos de RTC, NVS y PIN. | Ejecutar mbedTLS en ESP32, medir desviación RTC y confirmar retención de batería y penalización. |
| Protocolos | Rechazo de tramas inválidas, confirmaciones antiguas y resultados tardíos. Transportes y eventos simulados. | Verificar niveles UART, temporización, rebote, confirmación física y comunicación entre las dos placas. |
| Vista | Máscaras de matriz, watchdog del Mega, expiración de TOTP y recuperación del LCD con HAL falsas. | Medir consumo, ajustar orientación y contraste y comprobar el estado visible al fallar I²C. |
| Interoperabilidad | Generación e importación de semillas en pruebas con fixtures, y verificación HMAC local. | Comparar con Authenticator y comprobar la importación externa solo en una cuenta de prueba compatible y autorizada. |

Los [resultados locales](entorno.md#fase-6) y la [matriz de casos negativos](preparacion_laboratorio.md#cobertura-local-de-comportamientos-sensibles) respaldan el estado de la implementación. Quedan pendientes las mediciones de rendimiento y las conclusiones del montaje. El acceso USB de aprovisionamiento opera en un entorno controlado y el proyecto es un prototipo académico.

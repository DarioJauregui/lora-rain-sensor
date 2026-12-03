# Validación del prototipo

## Comprobaciones automáticas

El workflow ejecuta lógica con sanitizadores, JavaScript del portal, funciones reales extraídas de ambos sketches, serialización/HMAC y registros. Los adaptadores de pruebas simulan radio, GPIO, NVS y LittleFS: no simulan propagación ni tensión real.

- Arranque, HELLO/CHALLENGE y primer estado; bobina desenergizada hasta recibir estado válido.
- MOJADO → GPIO5 HIGH → bobina energizada → NC abierto esperado; SECO → LOW → desenergizada → NC cerrado.
- Cambios aceptados en FIFO, repetición, ACK tardío entre timeout y reintento, pérdida temporal y recuperación con el estado pendiente.
- Reinicio de RX y resincronización rápida sin reiniciar TX; dos horas virtuales de tráfico sin agotar colas o secuencias.
- Modo manual local y remoto, confirmación por el gestor real; configuración y modo persistentes; fallo NVS conserva la configuración previa.
- Prueba local independiente de LoRa y vuelta al automático.
- Todos los tipos de paquete, enteros máximos, tramas truncadas, varints inválidos y alteración de HMAC; AES-GCM/HKDF por separado.
- Montaje fallido en ambos roles, inicialización, rotación, descarga CSV real del handler, UTC/monotónico, recuperación de errores de apertura/escritura/formato y partición ausente.
- Interfaz TX/RX, feedback de HTTP 202 sin falso éxito, respuestas HTTP fuera de orden y consultas lentas.

Las pruebas C++ se ejecutan en Linux CI. En Windows, `tools/test_firmware.py` evita generar y ejecutar nuevos binarios. Prueba local disponible: `node tests/portal_test.mjs`.

## Prueba física breve, pendiente de ejecutar con las placas

1. Actualizar ambas imágenes por sus portales, conectar antenas y comprobar la misma huella de clave. Confirmar versión 1.3.0 y 869,525 MHz.
2. Sin entrada válida, GPIO5 debe permanecer LOW, bobina desenergizada y NC cerrado. Usar las dos pruebas locales de dos segundos sin LoRa y comprobar GPIO, bobina y NC por separado.
3. Conectar el par. Enviar MOJADO y esperar ACK: GPIO5 HIGH y NC abierto; enviar SECO: LOW y NC cerrado. Repetir al menos veinte veces, sin códigos ni rearme. Probar también el sensor físico y su retorno desde manual.
4. Repetir las órdenes desde el Wi-Fi de RX seleccionando Emisor. Ver pendiente y confirmación junto al control; HTTP 202 no debe mostrarse como éxito final.
5. Interrumpir temporalmente un equipo o alejarlo hasta perder enlace. Cambiar el estado, recuperar cobertura y comprobar convergencia sin reiniciar el otro. Reiniciar RX y comprobar resincronización y estado correcto.
6. Cambiar seguimiento/pulso y un ajuste del sensor local/remoto, reiniciar y comprobar persistencia. En pulso verificar duración, cero y políticas. Cambiar la política de pérdida y comprobarla con el intervalo elegido.
7. Inicializar registros con el diálogo, descargar CSV de ambas placas, forzar rotación con uso prolongado y comprobar archivos tras reiniciar. Sin sincronización UTC debe seguir existiendo uptime. Verificar que grabar en TX continúa sin Wi-Fi.
8. Recorrido de cobertura: observar RSSI/SNR, antigüedad y motivos de espera. Revisar móvil y ordenador, ayudas táctiles y selector fijo. Verificar OTA, sueño/DO en Producción y consumo por separado antes de utilizar ese modo.

Pendiente de hardware: radio y alcance reales, tensiones, contacto físico, tiempos mecánicos, cortes de alimentación, almacenamiento flash real, OTA, consumo y suspensión. La compilación no valida estas magnitudes.

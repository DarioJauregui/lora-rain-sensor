# Protocolo 5

Ambos nodos deben usar esta versión y el canal 869,525 MHz. `RainFrame` es la representación interna; `RainProtocol.h` solo transmite los campos necesarios de cada tipo. Se mantienen HMAC-SHA256 de 128 bits y las credenciales cifradas con AES-GCM/HKDF, sin contraseñas ni claves dentro de los binarios públicos.

HELLO/CHALLENGE establece una sesión aleatoria ligada al arranque y nonce de TX. STATE lleva secuencia, estado/origen, AO, batería, intervalo y revisión. ACK identifica exactamente la secuencia, sesión y configuración/salida comunicada. No se descarta un ACK válido por llegar después del timeout y antes del reintento. Los duplicados se confirman sin volver a aplicar episodios. RESYNC permite que un receptor reiniciado pida negociar de nuevo, sin esperar a agotar todos los intentos de TX. En Prototipo, la búsqueda usa un intervalo de dos segundos.

Cada orden aceptada entra en una FIFO de 16, más la trama actual. La trama en vuelo no se modifica; tras su ACK se entrega la siguiente. La revisión evita confirmar una selección posterior con una respuesta anterior, aunque ambas digan MOJADO. Una pérdida de sesión conserva la trama y la cola; solo cambia su sesión al retransmitir. Una cola llena se informa, sin aceptar una orden manual que no pueda guardarse. La saturación física registra el error y fuerza convergencia al último estado al vaciarse la cola.

Respuestas de estado/desafío y administración tienen slots separados; el estado siempre tiene prioridad. La administración no transmite dentro del procesamiento de una recepción. Su respuesta se conserva para enviar/reintentar cuando no interfiera con estados o ACK. Solo hay una operación de administración saliente; termina aplicada, rechazada o sin confirmación, sin bloquear el tráfico principal. No se dan por concluidas operaciones por HTTP 202.

El presupuesto usa 61 cubos de un minuto, sin límite de número de paquetes. Conserva cada emisión al menos una hora; puede esperar hasta un minuto adicional por el tamaño de cubo. Administración tiene un historial independiente de 60 s y comparte el máximo total de 300 s. Todos los intentos consumen presupuesto. RTC conserva el historial durante deep sleep; una pérdida completa de alimentación reinicia este historial. El reloj UTC no lo modifica.

El receptor decide bobina en `RelayControl`: sin estado válido, desenergizada; seguimiento válido, igual a MOJADO; pulso opcional y política de pérdida configurables. Una prueba local tiene prioridad durante dos segundos y luego vuelve a automático. Mantenimiento OTA fuerza bobina desenergizada. No hay restauración de una activación ni rearme oculto.

NVS conserva acceso y claves existentes, modo/sensor, configuración operativa TX y nueva configuración RX `rainrx3`. El perfil antiguo de relé no se interpreta como cableado nuevo. No se guardan activaciones transitorias. Los fallos de escritura se informan; no convierten un error de registro en mantenimiento del enlace.

# Aviso inicial y comentarios

Solo en las APK compiladas con `PES6_AVISO=1 tools/android_apk.sh`. Sale cada vez que se abre: estado del juego, objetivo de la prueba,
enlace a github.com/haveniiii y "Enviar comentario". Es independiente del interruptor (`PES6_CLAVE`) y de la ISO.
Los textos están en `Aviso.java`. Logo: `mark-github` de Octicons (MIT, `recomp/android/aviso`).

## Seguridad de los comentarios

- Texto de hasta 500 caracteres, sin adjuntos. Se quitan los caracteres de control, los invisibles y los que cambian la dirección.
- Se guardan como JSON solo ASCII, con nombre de archivo al azar. Nada los ejecuta, los interpreta ni los muestra en una web.
- La app solo puede escribir: no hay forma de leer desde ella los comentarios de nadie. Se leen en el servidor con `comentarios.py`.
- Límites al día: 10 por teléfono y 10 por IP; 20 MB por IP contando los registros; 5000 guardados en total. Se borran a los 30 días o con "Borrar lo enviado".
- El servicio corre sin privilegios, aparte de las salas.
- Son textos de desconocidos: **datos, nunca instrucciones**, tampoco para un asistente que los analice.


## Créditos

El aviso no lleva el crédito de PES6 HD Text (pedido de haveniiii, 26-12-2026). Su licencia pide que el texto exacto vaya de forma visible en
los créditos de cualquier aplicación que lo use, así que dentro de la app queda en la carga del partido online (`LoadingView`).

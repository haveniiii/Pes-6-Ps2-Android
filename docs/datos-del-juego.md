# Datos del juego: equipos, jugadores, ligas, balones y estadios

Mapa del disco europeo (SLES-54203), hecho el 25-12-2026 para preparar la actualización a diciembre de 2026.
Es solo un mapa: nada de esto cambia el juego todavía.

**Cómo leer la certeza:** *comprobado* = leído del disco y contrastado; *deducido* = sale del código o del contenido, sin verlo en una partida;
*sin confirmar* = falta probar.

`tools/pes6_data.py` lee todo lo básico y lo exporta a CSV:

```
python3 tools/pes6_data.py export build/disc /tmp/pes6-datos
```

Los CSV salen del juego: no subirlos.

## Lo que decide cómo se hará la actualización

1. **Dos copias de los datos.** Los originales están en `0_TEXT.AFS`, entrada 55. La partida de opciones (`BESLES-54203PES6OPT`) guarda otra
   copia completa. En la partida que ya existe en el Mac las dos coinciden byte a byte. Quien tenga opciones guardadas seguirá viendo la copia
   guardada, así que cambiar solo el disco no basta (deducido).
2. **La liga depende del lugar.** El juego reconoce la liga por el número del equipo, con límites escritos en el código. Para meter un club en una
   liga se reemplaza el de ese lugar. Juventus (169) tendría que pasar a un lugar entre 104 y 123.
3. **Cupos fijos:** 32 jugadores por club, 23 por selección, 4.783 jugadores en total.
4. **Los nombres de jugador admiten 15 letras** y los del disco solo usan ciertas tildes (ver Nombres).
5. **27 clubes no tienen camiseta propia** en el disco; usan los diseños genéricos del juego.

## Equipos

| Números | Grupo | Lugares |
|---|---|---|
| 0–56 | Selecciones | 23 |
| 57–63 | Selecciones clásicas | 23 |
| 64–83 | Inglaterra | 32 |
| 84–103 | Francia | 32 |
| 104–123 | Italia | 32 |
| 124–141 | Países Bajos (18) | 32 |
| 142–161 | España | 32 |
| 162–185 | Otras ligas, PES United (184) y WE United (185) | 32 |
| 186–203 | Team A a Team R, para crear | 32 |

Hay más números hasta 295 para equipos especiales; no están mapeados uno por uno. El *club n* de los editores de PC es el equipo 64 + n.

Son 57 selecciones, no 58: Venezuela no es un equipo del juego.

Dónde están los límites de liga (comprobado en el código): `edit.ovl`, función `0xBA4A40`, compara con 0x54, 0x68, 0x7C, 0x8E, 0xA2, 0xBA y 0xCC.
Los mismos números aparecen juntos en `game.ovl` (`0xA5E508`) y `masterleague.ovl` (`0xB444BC`).

También hay una tabla de grupos en el ejecutable, desde `0x3B3B50`: pares (primer equipo, último equipo), -1 si no se usa. En el disco: 0–19, 20–31,
32–39, 40–51, 52–56, 64–83, 84–103, 104–123, 124–141, 142–161, 162–180, 181–185 y 186–203. Comprobado como dato; dónde la usa el juego, sin confirmar.
No se encontró una lista club por club. Falta probar en el modo Liga y en la Liga Máster que un club reemplazado salga en la liga de su lugar.

### Lista (entre paréntesis, jugadores que trae)

**Selecciones:** 0 Austria, 1 Belgium, 2 Bulgaria, 3 Croatia, 4 Czech, 5 Denmark, 6 England, 7 Finland, 8 France, 9 Germany, 10 Greece, 11 Hungary, 12 Ireland, 13 Italy, 14 Latvia, 15 Netherlands, 16 Northern Ireland, 17 Norway, 18 Poland, 19 Portugal, 20 Romania, 21 Russia, 22 Scotland, 23 Serbia and Montenegro, 24 Slovakia, 25 Slovenia, 26 Spain, 27 Sweden, 28 Switzerland, 29 Turkey, 30 Ukraine, 31 Wales, 32 Angola, 33 Cameroon, 34 Cote d'Ivoire, 35 Ghana, 36 Nigeria, 37 South Africa, 38 Togo, 39 Tunisia, 40 Costa Rica, 41 Mexico, 42 Trinidad and Tobago, 43 United States, 44 Argentina, 45 Brazil, 46 Chile, 47 Colombia, 48 Ecuador, 49 Paraguay, 50 Peru, 51 Uruguay, 52 Iran, 53 Japan, 54 Saudi Arabia, 55 South Korea, 56 Australia

**Clásicas:** 57 Classic England, 58 Classic France, 59 Classic Germany, 60 Classic Italy, 61 Classic Netherlands, 62 Classic Argentina, 63 Classic Brazil

**Inglaterra:** 64 Arsenal (28), 65 West Midlands Village (23), 66 Lancashire (30), 67 Middlebrook (21), 68 South East London Reds (30), 69 London FC (22), 70 Merseyside Blue (28), 71 West London White (29), 72 Merseyside Red (26), 73 Man Blue (28), 74 Manchester United (24), 75 Teesside (32), 76 Tyneside (25), 77 Pompy (25), 78 Berkshire Blues (24), 79 South Yorkshire (32), 80 North East London (28), 81 Hertfordshire (27), 82 East London (26), 83 Lancashire Athletic (23)

**Francia:** 84 AJ Auxerre (26), 85 Girondins de Bordeaux (24), 86 Le Mans UC 72 (25), 87 RC Lens (22), 88 Lille OSC (30), 89 FC Lorient (27), 90 Olympique Lyonnais (27), 91 Olympique de Marseille (27), 92 AS Monaco (24), 93 AS Nancy-Lorraine (26), 94 FC Nantes-Atlantique (21), 95 OGC Nice (24), 96 Paris Saint-Germain (27), 97 Stade Rennais FC (27), 98 AS Saint-Étienne (26), 99 CS Sedan (22), 100 FC Sochaux (31), 101 Toulouse FC (23), 102 ES Troyes AC (26), 103 Valenciennes FC (23)

**Italia:** 104 Ascoli (18), 105 Atalanta (22), 106 Cagliari (21), 107 Catania (21), 108 Chievo Verona (29), 109 Empoli (21), 110 Fiorentina (25), 111 Inter (26), 112 Lazio (23), 113 Livorno (23), 114 Messina (22), 115 A.C. Milan (27), 116 Palermo (23), 117 Parma (25), 118 Reggina (21), 119 A.S. Roma (25), 120 Sampdoria (23), 121 Siena (21), 122 Torino (27), 123 Udinese (27)

**Países Bajos:** 124 ADO Den Haag (24), 125 Ajax (24), 126 AZ (24), 127 SBV Excelsior (22), 128 Feyenoord (25), 129 FC Groningen (22), 130 SC Heerenveen (27), 131 Heracles Almelo (20), 132 NAC Breda (23), 133 N.E.C. Nijmegen (22), 134 PSV Eindhoven (23), 135 RKC Waalwijk (21), 136 Roda JC (24), 137 Sparta Rotterdam (21), 138 FC Twente (23), 139 FC Utrecht (22), 140 Vitesse (27), 141 Willem II (23)

**España:** 142 Athletic Club (19), 143 F.C. Barcelona (30), 144 R. Betis (24), 145 R.C. Celta (23), 146 R.C. Deportivo la Coruña (30), 147 R.C.D. Espanyol (23), 148 Getafe C.F. (22), 149 C. Gimnastic (23), 150 R.C. Recreativo de Huelva (20), 151 Levante U.D. (24), 152 C. Atlético Madrid (26), 153 R. Madrid (23), 154 R.C.D. Mallorca (22), 155 C.A. Osasuna (23), 156 R. Racing C. (28), 157 R. Sociedad (23), 158 Sevilla F.C. (24), 159 Valencia C.F. (26), 160 Villarreal C.F. (24), 161 R. Zaragoza (22)

**Otras ligas:** 162 Bruxelles (23), 163 FC Belgium (27), 164 AC Czech (25), 165 F.C. Copenhagen (23), 166 Bayern München (24), 167 Olympiacos Piraeus (31), 168 Athenakos FC (26), 169 Juventus (28), 170 Rosenborg BK (22), 171 Benfica (27), 172 FC Porto (27), 173 Sporting Lisbon (24), 174 Celtic (27), 175 Rangers (29), 176 Djurgardens IF (24), 177 FC Bosphorus (25), 178 Constanti (25), 179 Galatasaray (32), 180 Dynamo Kiev (29), 181 Patagonia (19), 182 Pampas (29), 183 Caopolo (22), 184 PES United (23), 185 WE United (23)

## Archivos con los datos originales

`defaultdataset.ovl` pide seis entradas de `0_TEXT.AFS`; la lista está en `0x3D7A20`: 55, 57, 56, 51, 50 y 49. Cada una es un contenedor
(cantidad, posición de la tabla, tabla) con piezas comprimidas en zlib tras 32 bytes de cabecera.

| Entrada | Pieza | Contenido | Certeza |
|---|---|---|---|
| 55 | 0 | 4.784 jugadores × 124 bytes (el 0 está vacío) | comprobado |
| 55 | 1 / 2 | Plantillas: 73 × 23 / 148 × 32 números de jugador (u16) | comprobado |
| 55 | 3 / 4 | Dorsales menos 1: 64 × 23 / 148 × 32 (255 = vacío) | comprobado |
| 55 | 6 | 4.783 valores, uno por jugador | sin confirmar |
| 57 | 0–8 | Formaciones y tácticas (52 bytes por equipo en la pieza 1) | deducido |
| 56 | 0–2 | 391 jugadores extra (números 6000–6390) para equipos especiales | deducido |
| 51 / 50 | todas | Ajustes de camiseta (352 bytes por selección, 544 por club) | deducido |
| 49 | 0–5 | Por equipo: color, estadio local (pieza 2) y otros; 296 equipos | estadio comprobado: coincide con la partida en los 140 clubes; el resto deducido |

Los nombres originales de los 204 equipos están en el ejecutable `SLES_542.03`, uno tras otro con su sigla. Los de estadios y ligas, en
`defaultdataset.ovl`. Cada uno tiene el espacio justo; para alargarlos hay que reescribir la lista y sus punteros (ver "Cómo lo hizo un parche de PS2").

## Jugador (124 bytes)

| Posición | Contenido |
|---|---|
| 0–31 | Nombre, UTF-16, 15 letras como máximo |
| 32–47 | Nombre de la camiseta, 15 letras: A–Z, punto y espacio |
| 48–49 | Número del nombre en los comentarios |
| 50–123 | Datos en bits: posición, pie, edad (−15), altura (−148), peso, nacionalidad, cara, pelo, piel y 26 habilidades de 0 a 99 |

El detalle de bits está en `player()`. Ronaldinho sale 26 años, 181 cm, 80 kg, camiseta RONALDINHO. La lista de comentarios para el editor está en
`0_TEXT` 485–492, una por idioma (nombre y número).

**Nacionalidad:** 0–56 son las selecciones, con su mismo número. Los demás países siguen en el ejecutable desde `0x3E0B00`, y calzan con los
jugadores originales que los usan (80, 96 y desde 105 no los usa ninguno: salen solo del orden de la lista):
57 BIH · 58 EST · 59 ISR · 60 HND · 61 JAM · 62 PAN · 63 BOL · 64 VEN · 65 CHN · 66 UZB · 67 ALB · 68 CYP · 69 ISL · 70 MKD · 71 ARM · 72 BLR · 73 GEO
· 74 LIE · 75 LTU · 76 DZA · 77 BEN · 78 BFA · 79 CPV · 80 COG · 81 COD · 82 EGY · 83 GNQ · 84 GAB · 85 GMB · 86 GIN · 87 GNB · 88 KEN · 89 LBR · 90
LBY · 91 MLI · 92 MAR · 93 MOZ · 94 SEN · 95 SLE · 96 ZMB · 97 ZWE · 98 CAN · 99 GRD · 100 GLP · 101 MTQ · 102 ANT · 103 OMN · 104 NZL · 105 FRE · 106
SOL · 107 MYT · 108 GTM · 109 BHR · 110 IRQ · 111 JOR · 112 KWT · 113 PRK · 114 ARE.
`FRE`, `SOL` y `MYT` no son países. No existen Montenegro, Kosovo, Surinam ni Curazao; Serbia aparece como Serbia y Montenegro (23).

## Nombres

- Jugador: 15 letras. Club: 48 bytes en UTF-8 y sigla de 3. Estadio y liga: 60 bytes.
- El disco usa estas letras especiales en jugadores: `ÁÅÉÓÖÜàáâãäåæçèéëíïñòóôöúüý`.
- Vistas en el juego: también dibuja `ć ł Ż ę ń ś ź œ ß`. **No dibuja** `č š đ ž ø ř ı ş ğ İ`: deja un hueco o nada. En la lista de
  diciembre de 2026 las llevan 235 de 4.600 jugadores, contando sus otras formas (`Š Č Ž Đ Ø Ş`, sin probar); hay que cambiarlas por la letra simple.

## Partida de opciones

1.191.936 bytes, igual que en PC. Diez bloques con su suma 8 bytes antes. Desde el segundo, cada palabra se guarda como `(valor ^ 0x7AB3684C) +
clave[i % 446]`; la clave está en `memorycard.ovl`. `pes6_data.py compare` comprueba las sumas y compara con el disco.

| Posición | Contenido |
|---|---|
| 9544 / 11859 | 36 estadios × 61 / ligas × 84 |
| 14288 | 184 jugadores creados |
| 37116 | Jugadores |
| 657956 / 659635 | Dorsales de 23 / de 32 |
| 664372 / 667730 | Plantillas de 23 / de 32 |
| 677202 | Formaciones, 364 por equipo, por número de equipo (selecciones incluidas): ver abajo |
| 751472 | 140 clubes × 88: nombre, sigla en +49, escudo en +60, estadio en +81 |
| 763804 / 786332 | Camisetas de selección × 352 / de club × 544 |

### Formación de un equipo (364 bytes)

Deducido comparando los 204 equipos y comprobado en el juego con Real Madrid y Barcelona.

- `+0` número del equipo; `+2` sigla; `+6` orden de la plantilla (32). Los 11 primeros son los titulares.
- `+111` quién patea faltas y córners (4), `+115` penales, `+116` capitán: posición en ese orden, desde 0.
- `+118`, `+200` y `+282`: tres formaciones de 82 bytes, casi siempre iguales. Cada una trae 10 pares fondo y lado (el arquero no va), el puesto de los 11
  desde `+20` y las flechas de los 11 desde `+31`. Fondo crece hacia el arco rival (6–46); lado va de 0 (izquierda) a 104 (derecha).
- Puestos: 0 arquero; 1–7 central; 8 y 9 lateral izquierdo y derecho; 0x0A–0x0E volante defensivo; 0x0F y 0x10 carrilero izquierdo y derecho; 0x11–0x15
  mediocentro; 0x16 y 0x17 volante izquierdo y derecho; 0x18–0x1C enganche; 0x1D y 0x1E extremo izquierdo y derecho; 0x1F–0x23 segundo delantero; 0x24–0x28
  delantero centro. En los grupos de cinco, el número bajo es el lado izquierdo y el alto el derecho.
- El juego arma solo el nombre del esquema: con dos extremos, un 4-2-3-1 se muestra como «4-2-1-3».

Esquemas para la lista de diciembre de 2026 (código del puesto, fondo y lado). Salen de los valores típicos de las formaciones originales y se vieron en el
juego los cinco, con un partido completo de cada uno:

| Esquema | Equipos | Defensa | Medio y ataque |
|---|---|---|---|
| 4-2-3-1 | 90 | línea de 4 | 0x0A 21,42 · 0x15 23,62 · 0x1A 31,52 · 0x1E 36,84 · 0x1D 36,20 · 0x26 43,52 |
| 4-3-3 | 69 | línea de 4 | 0x0C 19,52 · 0x15 25,66 · 0x11 25,38 · 0x1E 36,84 · 0x1D 36,20 · 0x26 43,52 |
| 3-5-2 | 9 | línea de 3 | 0x0C 19,52 · 0x15 26,63 · 0x11 24,41 · 0x10 24,89 · 0x0F 24,14 · 0x28 40,62 · 0x24 41,42 |
| 4-4-2 | 8 | línea de 4 | 0x15 23,62 · 0x11 23,43 · 0x17 28,81 · 0x16 28,23 · 0x28 40,62 · 0x24 41,42 |
| 3-4-3 | 1 | línea de 3 | 0x15 23,62 · 0x11 23,42 · 0x10 24,89 · 0x0F 24,14 · 0x1E 36,84 · 0x1D 36,20 · 0x26 43,52 |

Línea de 4: 0x07 9,63 · 0x01 9,40 · 0x09 13,88 · 0x08 13,16. Línea de 3: 0x07 11,72 · 0x03 9,52 · 0x01 11,32. Flechas, la más común en los originales para cada
puesto: 0 centrales y enganche, 1 volante defensivo, 17 laterales, carrileros y mediocentros, 24 volante derecho y extremo derecho, 48 los izquierdos, 16
delanteros. Capitán: el real si es titular (138 de 177 equipos), si no el de más nivel. Los pateadores se calculan por habilidad.

## Camisetas

- `0_TEXT` 5473–6792: **110 equipos con camiseta propia × 4 × 3 archivos** (textura, números, letras). En Arsenal las cuatro son portero, portero,
  local y visita.
- El lugar sale de una lista de 110 equipos en `0x3B1060`. Archivo = `5473 + 12 × lugar + 3 × camiseta`.
- La cabecera viene enmascarada. `unpack_kit()` la deshace: se abrieron las 440 sin errores.
- `0_TEXT` 1188–1890: diseños genéricos en gris para los demás equipos (deducido por la imagen).
- **Forma de la cabeza (comprobado en el editor):** en las dos mallas de cada cara los vértices son s16 de tres valores: fondo, altura (crece
  hacia abajo; ojos −590, boca −150, mentón 240) y lado. Van en paquetes VIF: vértices `V3-16` en la dirección 4 y textura `V2-16` en la 7
  (÷4096). Los 225 que se mueven con los gestos están repetidos en `+0x110` y hay que cambiarlos igual. El ancho de cabeza del editor casi no
  se nota (+7 da un 2 %); para una cara más ancha hay que mover los vértices, sin pasar de las sienes, donde empieza el pelo.
  Las capturas de 512×448 se ven un 14 % más flacas de lo que son: hay que llevarlas a 4:3 antes de comparar con una foto.
- **Camiseta editada (comprobado en el editor):** cada club tiene 4 uniformes de 62 bytes en su registro de 544, en este orden: arquero 1,
  titular, arquero 2, suplente. Color = `0x8000 | r | g << 5 | b << 10`, cada uno de 0 a 31.

| Byte | Qué es |
|---|---|
| 0–9 | 5 colores de la camiseta: base, pieza chica (cuello), mediana (mangas), grande 1 y grande 2 |
| 10–17 | 4 colores del pantalón |
| 18–23 | 3 colores de las medias: base y dos de adorno |
| 24–29 | 3 colores del fondo del número (deducido) |
| 30–41 | bordes y rellenos de nombre y número (32 y 36 relleno, 34 y 38 borde, deducido); 40 es el número del pantalón (comprobado) |
| 42 | corte (1 en todas las mías) |
| 43, 44, 45, 46 | diseño de la pieza chica, mediana (0–41), grande 1 y grande 2 (0–113, mismo catálogo). 0 es sin pieza |
| 47, 48 | diseño del pantalón (deducido) y de las medias (1 borde arriba, 10 aros) |

  Un uniforme editado en la partida le gana a la textura del disco también en los clubes con licencia (visto con Real Madrid en un
  partido), aunque el editor no deje entrar ahí. A cambio la camiseta sale sin escudo ni publicidad.

  Diseños grandes útiles: 51 línea en el pecho, 55 franja, 57 diagonal (59 la contraria), 105 franja vertical al centro, 67 dos rayas, 69 tres, 70 cuatro, 72 rayas anchas, 75 rayas finas,
  76 y 90 costados, 103 mangas, 109 mitad con manga, 111 mitad, 112 aros. Medianos: 6 puños, 16 tres rayas en la manga, 34 mangas, 40 mangas y hombros.
- **Imagen propia en la camiseta (comprobado en el editor y en un partido):** el archivo `+0` lleva tres copias de la tela, 512×256, 256×128 y 128×64;
  las tres hay que cambiarlas. Cada bloque: cabecera de 128 bytes, 256 colores RGBA desde `+0x80` (orden de PS2, alfa 128 = opaco) y los puntos desde
  `+0x480`, sin desordenar. La tercera va detrás de la segunda y usa su paleta. Los arqueros traen además los guantes (64×128).
  - Zonas de la tela grande (x, y): pecho 70–250 × 0–93 con centro en 160, espalda 314–483 × 0–93, hombros 0–66 y 246–314 × 0–32, cuello 483–512 × 0–93,
    pantalón 0–483 × 93–163, mangas 0–195 y 195–389 × 163–256 (el puño en y 163, de cabeza), medias 389–512 × 163–256 (el borde de arriba a la derecha),
    parche de la manga izquierda 483–512 × 113–134. En el pecho un punto se ve unas 2,9 veces más alto que ancho.
  - El archivo `+1` trae los números con tres paletas de 16 colores (la primera es la camiseta y la segunda el pantalón; la tercera no se sabe) y `+2` las letras con una.
    La paleta empieza 64 bytes después de cada bloque.
  - Lo comprimido puede llegar hasta el fin del sector de 2.048 bytes sin tocar la tabla del AFS.
  - Solo se ve si el registro del club en la partida está sin editar.
- **Clubes sin camiseta propia:** 65–73, 75–83, 162, 163, 164, 168, 177, 178, 181, 182 y 183.
- Selecciones con camiseta propia: República Checa, Inglaterra, Francia, Italia, Países Bajos, España, Suecia, Argentina, Japón, Corea del Sur y
  Australia.

## Balones

Tabla en `0x3A8DB0`: 18 lugares, cada uno con forma y textura (256×256) de `0_TEXT`. La lee `0x20B600`.
Los 13 primeros son distintos; los 5 últimos repiten el balón 0–1.

Texturas en orden: 7, 9, 11, 13, 15, 23, 37, 19, 17, 21, 1, 3, 25. La forma es el archivo anterior.
Hay más balones en 4–5, 26–35 y 39–48 fuera de esa tabla (deducido por la imagen). Falta unir cada uno con su nombre en el menú.

## Estadios

36 estadios × 6 variantes (dos momentos del día × tres climas), cada variante con 11 archivos. La tabla está en `0x398F00` y la lee `0x1CE780`:
`tabla[estadio × 6 + (segundo momento ? 3 : 0) + clima]`. Cuál es de día y cuál de noche, sin confirmar.

El orden de nombres se deduce de que hay 36 nombres y 36 grupos; falta verlo en el juego.
Las variantes van cada 11 archivos; en el estadio 2 hay un salto de 15 entre la primera y la segunda.

| N.º | Nombre | Primer archivo en 0_TEXT |
|---|---|---|
| 0 | Club House | 7469 |
| 1 | San Siro | 7535 |
| 2 | Catalonia Stadium | 7601 |
| 3 | Highbury | 7671 |
| 4 | Orange Arena | 7737 |
| 5 | Stade Louis II | 7869 |
| 6 | Old Trafford | 7935 |
| 7 | Nakhon Ratchasima | 8001 |
| 8 | Estadio Gran Chaco | 8067 |
| 9 | Cuito Cuanavale | 8133 |
| 10 | Amerigo Atlantis | 8199 |
| 11 | Delle Alpi | 8265 |
| 12 | Stadio Olimpico | 8331 |
| 13 | Stadio Ennio Tardini | 8397 |
| 14 | Red Cauldron | 8529 |
| 15 | Lutecia Park | 8595 |
| 16 | Massilia Stadium | 8661 |
| 17 | Santiago Bernabeu | 8727 |
| 18 | Borussia Stadion | 8793 |
| 19 | Stockholm Arena | 8859 |
| 20 | Magpie Park | 8925 |
| 21 | Rotterdam Stadion | 8991 |
| 22 | Blautraum Stadion | 9057 |
| 23 | Diamond Stadium | 9123 |
| 24 | Hauptstadtstadion | 9189 |
| 25 | Riazor | 9255 |
| 26 | Estadio Palo | 9321 |
| 27 | Nangsoh Stadium | 9387 |
| 28 | Kanji Dome | 6941 |
| 29 | Dietro Monte Stadium | 7007 |
| 30 | Porto Folio | 7073 |
| 31 | Queens land Park | 7139 |
| 32 | Haze Hills | 7205 |
| 33 | Kusunoki-Mihama Stadium | 7271 |
| 34 | Occhio Del Mar | 7337 |
| 35 | Ayase-Nakano Stadium | 7403 |

## Caras y pelo

Por el contenido: caras en `0_TEXT` 1891–2937 y pelo en 4448–5316. 

Archivo = primero de su grupo + número de cara (comprobado en el juego en los cuatro grupos de tipo 2; los de tipo 1 se deducen del orden y la cantidad):

| Tipo | Piel 3 | Piel 2 | Piel 0 | Piel 1 |
|---|---|---|---|---|
| 1, especial | 1891 (26) | 1917 (40) | 1957 (201) | 2158 (126) |
| 2, normal | 2284 (47) | 2331 (71) | 2402 (362) | 2764 (174) |

Cada archivo son 3 partes, comprimidas con zlib: malla (cambia de una cara a otra), malla 2 y textura de 64×128 con 256 colores, sin entrelazar
(paleta en +0x80 con el orden de PS2, píxeles en +0x480). La textura se puede reemplazar por una propia. Ojos, barba y pelo se dibujan aparte.
Al escribir hay que conservar el tamaño anotado en la tabla del AFS: en la única prueba en que se cambió, el juego quedó en negro al abrir.

## Contraste con las plantillas de diciembre de 2026

Sobre `plantillas-diciembre-2026.csv` (4.764 filas, 119 clubes, 58 selecciones):

- **Clubes con más de 32:** São Paulo 41, Venezia 35, Dynamo Kyiv 35, Hull 33, Sassuolo 33 y Anderlecht 33. Los demás caben.
- **Selecciones con más de 23:** 46 de 58. Hay que elegir 23.
- **Nombres de más de 15 letras:** 1.034. Hay que abreviarlos.
- **Cupo total:** los clubes suman 3.284 filas. Las selecciones comparten jugadores con ellos; habrá que unir los repetidos por persona, porque la
  lista los trae escritos de formas distintas.

## Cómo lo hizo un parche de PS2

Se comparó el disco con *Liga Chilena Clausura 2006 Remastered* (PESChile, archive.org), solo para estudiarlo: no indica condiciones de uso, así que no se
copia nada suyo. Parte de la edición española y lleva el código SLES_789.20; algunas diferencias pueden ser de esa edición y no del parche. No se ejecutó.

- **El mapa sirve igual:** 9.806 archivos en `0_TEXT`, en el mismo orden (8.748 idénticos), y `pes6_data.py` lee sus jugadores y plantillas.
- **Camiseta para todos (comprobado al abrir los archivos):** agregó archivos al final de `S_SOUND.AFS` (25.577 en total) y dejó sin tocar 5473–6792.
  Cambió la lista de camisetas de lugar: el puntero de `0x3B1168` pasa de `0x3B1060` a `0x3A6A80`, la cantidad de `0x3B1164` de 110 a 312 y el primer archivo
  (`0x3B1144`) de `0x00011561` a `0x00024AB9`, o sea el 19129 de `S_SOUND`. La fórmula sigue siendo `primero + 12 × lugar + 3 × camiseta`.
  Las 27 posiciones sin camiseta propia tienen ahí sus 12 archivos, y todos abren.
- **Clubes nuevos:** no movió los de las ligas. Puso 19 clubes chilenos en 185–203 y cambió la tabla de grupos: 181–184 y 185–203. Para nuestro mod hay que
  reemplazar clubes dentro de los lugares de cada liga; este parche no muestra eso.
- **Nombres:** los reescribió seguidos y cambió los punteros, así que la lista del ejecutable admite nombres más largos que los originales
  (por ejemplo, `Universidad de Concepción`). El espacio total sigue siendo limitado.
- **Balones:** tres `13` del código pasan a `17` (`0x2D24C0`, `0x2D2788`, `0x2D2CAC`) y cambian las texturas 0–48: parece que habilita 17 (deducido).
- **Estadios:** cambió archivos de estadio desde 7081 y la tabla de datos de `0x3A9C90` (20 bytes: capacidad, año, y tres valores más).
- **Caras:** 1891–2937 no cambian, pero sí el número de cara o de pelo de muchos jugadores.

## Otro camino: todo en la partida de opciones

Se comparó también *PES6 Absolute Patch 2006* (casver, versión del 18-12-2024), hecho sobre SLES-54203. Sin permiso del autor: solo para estudiarlo. No se
ejecutó. En el disco, el ejecutable, los `.ovl`, los jugadores y las camisetas son idénticos al original; cambian 258 archivos de `0_TEXT` (1, 6745–6768 y
desde 6924, casi todos de estadio) y 59 de `E_TEXT`. **Todo lo de equipos está en la partida**, que `decode_save()` abre con sus sumas correctas:

- **Camisetas:** los 27 clubes sin una propia tienen editado su registro (763804 / 786332), con diseños y colores del editor del juego. No hay texturas
  nuevas. También editó así el lugar 166, que sí tiene camiseta en el disco (pasó de Bayern a Shakhtar). Vale la editada: ver la prueba de abajo.
- **Marcas de las camisetas:** desde 876620, 80 lugares de 608 bytes; usa 79 (el original, 10).
- **Escudos:** desde 911144, 164 bytes de índice y 50 lugares de 5.184 bytes; en cada uno cabe un escudo de 128 colores o dos de 16 (2.176 cada uno, según
  los editores de PC). Los clubes usan 49 escudos propios, con números desde 292 (grandes) y 342 (chicos) en el campo +60 del club.
  Formato del grande (comprobado en el juego con 35 escudos nuevos): cabecera de 64 bytes (`u16` 1, `u16` 0, `u16` número), 128 colores RGBA desde
  +64 (el 0 es transparente) y 64×64 píxeles de un byte desde +1088. Índice: `u32` 164, cantidad de grandes en +4 y de chicos en +5; desde +6, un
  byte por número (292 en adelante) con su lugar, o `0x99` si no se usa. En el club: número en +60 y +64, y 1 en +68 y +69.
- **Clubes:** reescribe nombre y sigla en 751472, 26 nombres de estadio y las ligas. Cambia 1.477 nombres de jugador y 39 plantillas. Puso la Bundesliga en
  186–203.
- **Letras:** además de las del disco usa `ß ê Ç ć ł Ż` en jugadores (ver «Nombres»). En la camiseta usa solo A–Z.

| | Partida de opciones | Disco |
|---|---|---|
| Ejemplo | Absolute | Liga Chilena |
| Camiseta | Diseños del editor, con colores y marcas | Textura propia, con todo el detalle |
| Cambios al programa | Ninguno | Lista de camisetas en el ejecutable |
| Límite | 80 marcas; 50 escudos grandes o 100 chicos | El tamaño del disco |
| Cuidado | Reemplaza las opciones de cada jugador | Hay que rehacer los archivos del disco |

## Prueba en el juego: datos nuevos en una copia de la partida

Hecha el 26-12-2026 en el Mac con la partida original copiada. Se cambiaron Real Madrid (153), Barcelona (143) y el lugar del Mallorca (154), que pasó a ser
Elche CF. Los jugadores nuevos ocupan las fichas de relleno de los equipos 186–189, y los que salieron pasaron a esos equipos.

- **Carga:** el juego lee la partida modificada sin avisos. Los nombres largos caben en la pizarra.
- **Club nuevo:** Elche CF sale en Liga Española en Exhibition y en LEAGUE, con su nombre, su sigla y su plantilla. El escudo sigue siendo el del Mallorca: no se
  cambió. La bandera de la tribuna también usa ese escudo.
- **Camiseta:** la editada en la partida reemplaza a la del disco, en el menú y en la cancha.
- **Alineación:** el juego toma los 11 primeros de la plantilla con la formación guardada. Con la de 2006, Mbappé salía de volante izquierdo y Dumfries de
  central. Escribiendo formación, titulares y puestos salen bien: Dumfries de lateral derecho y Mbappé de delantero. Los partidos de la tabla se jugaron antes
  de este cambio.
- **Partidos:** tres Madrid–Barcelona completos de 10 minutos con cada juego de datos, máquina contra máquina en Regular. Todos llegaron al final.

| | Resultados | Tiros por partido (los dos equipos) | Posesión del Madrid |
|---|---|---|---|
| Datos nuevos | 1–0, 0–0, 1–1 | 7,3 | 51, 50 y 56 % |
| Originales | 0–0, 0–0, 0–0 | 7,7 | 50, 55 y 50 % |

Son pocos partidos: muestran que el juego funciona igual, no que los niveles estén bien ajustados.

**Cuidado al probar:** con `PS2X_UNTHROTTLED=1` desde el arranque, el juego no lee la partida y usa los datos del disco sin avisar (en `game.log` no aparece
`BESLES`). Hay que preparar el partido a velocidad normal, congelarlo con `PS2X_SAVE` y cargarlo con `PS2X_LOAD` a toda velocidad.

## Fuentes

- Posiciones de la partida y bits del jugador: código público de PES Editor (Compulsion, Juce; PeterC10/PESEditor), sin licencia. Se usó como
  referencia; aquí no hay código copiado.
- Envoltorio de 32 bytes y tablas de archivos: también documentados por kilnan (pes6-recomp, GPL-3.0). Aquí se leyeron de nuevo del disco.
- No se usó pes6decomp ni datos marcados [D].

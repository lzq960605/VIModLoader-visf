<p align="center"><img src="assets/logo/logo.png" width="360" alt="VIModLoader"></p>

<p align="center">Ejecuta en PS5 los mods de PC de GTA VI, <b>tal como son</b>.<br>
<a href="release/VImodloader-beta-0.35.elf">Descargar la beta 0.35</a> · <a href="#botones">Botones</a> · <a href="../../issues/new?template=log.yml">Envía tu registro</a> · <a href="#tu-opinión-importa">Danos tu opinión</a> · <a href="https://ko-fi.com/flashierpeak">Ko-fi</a> · <a href="README.md">English</a></p>

**El objetivo del proyecto es ejecutar en PS5 todos los mods de PC de GTA VI**, con los `.asi` y `.dll` originales, sin reescribirlos ni recompilarlos. Aún no llega a eso: es una beta y no todos funcionan. Los que admite hoy están [más abajo](#mods-admitidos).

> [!WARNING]
> **Esto es una beta. Habrá fallos gráficos, errores y cierres.**
> - El juego puede cerrarse sin avisar. **Guarda antes** y ten una copia de tus partidas.
> - La consola puede apagarse (kernel panic), sobre todo al enviar el cargador. Hasta ahora siempre ha vuelto a encender con normalidad, pero lo haces por tu cuenta y riesgo.
> - Solo para un jugador. No te conectes en línea con mods.

## Novedades de la beta 0.35

**Funciona con el último Homestead, el 0.5.3.** Con la beta 0.34 y anteriores, Homestead 0.4.0 y posteriores no llegaban a abrir su menú. Ahora el menú se abre, va fluido y su rueda se maneja con el panel táctil.

**Funciona junto a [OpenLeonidaMenu](https://github.com/jamesst20/OpenLeonidaMenu).** Antes, si él entraba primero en el juego, nuestros mods no cargaban. Probado con su versión 0.5.1 (aún no con la 0.6) y [kstuff-ng-p2k 1.06.2](https://github.com/Pharaoh2k/kstuff-ng-p2k/releases/tag/v1.06-p2k.2), en firmware 14.42. **Deja unos segundos a kstuff para que cargue** antes de enviar nada más: mira [cómo cargar los dos](#con-openleonidamenu).

Además:
- Los menús a pantalla completa le quitan mucho menos tiempo al juego en cada fotograma. Lo notan todos los mods.
- Los mods hechos con VISE 1.2.0 ya pueden ejecutar sus guiones. Probado solo con un complemento nuestro: cuéntanos cómo va el tuyo.
- **La página de los mods enseña la versión de cada uno**, cuando el mod la dice.
- Los mods que piden mucha memoria, como Homestead con sus fotos, usan también otra memoria libre del juego. Antes, si se acababa, el juego se cerraba.
- Homestead enseña los botones de PlayStation en todas partes, también al decorar.
- **Los mods en Lua hechos para ViceHook** ya encuentran su carpeta `scripts`: mira [cualquier otro mod](#cualquier-otro-mod). Probado solo con un guion nuestro.
- Muchas más funciones de Windows, para mods que no arrancaban sin ellas.
- Nuevo botón **Reset** en la página de los mods, dentro de **Delete**. Borra los ajustes y el progreso de un mod y conserva el mod. Lo de antes se guarda en `/data/viceport/saves-old`.
- Si el juego se cierra pronto dos veces seguidas, VIModLoader te avisa.

De la beta 0.34:

**Arregla «This version of the game is not supported»**, el error que daba la beta 0.33 en algunas consolas con firmware **14.40** y **14.42**, con las versiones del juego **01.002.001** y **01.003.001**. Si te salía, actualiza.

Además: botones **Turn on** / **Turn off** más claros en la página de los mods, y un aviso cuando tienes los mods apagados.

## Qué hace falta

- Una PS5 con jailbreak y un cargador de ELF en el puerto 9021.
- Tu propia copia de GTA VI, en una de estas versiones:

| Versión del juego | Firmware | Estado |
|---|---|---|
| 01.003.001 | 14.42 | nuestra consola principal, probada con la beta 0.35 |
| 01.003.001 | 14.40 | un usuario ha abierto Kerosene |
| 01.002.001 | 14.42 | un usuario confirma que la beta 0.34 funciona |
| 01.002.001 | 13.42 | nuestra segunda consola, probada con una versión previa de la 0.35 |

Con otra versión, el juego se abre sin mods. Otros firmwares no se han probado.

## Cómo se usa

1. **Cierra el juego**, y reinicia la consola si hay otra versión del cargador en marcha.
2. **Copia los mods** a `/data/GTAVI-MODS`, o a una carpeta `GTAVI-MODS` en la raíz de un USB. Copia el mod en sí, no el zip ni la descarga entera: mira [qué archivos copiar](#qué-archivos-copiar).
3. **Envía [`VImodloader-beta-0.35.elf`](release/VImodloader-beta-0.35.elf)** al puerto 9021, con tu programa de enviar payloads o desde un ordenador:
   ```sh
   nc -w 5 IP_DE_TU_PS5 9021 < VImodloader-beta-0.35.elf
   ```
4. **Espera al aviso** «Mods ready. You can open the game now.» si usas modelos de vehículos. Se preparan una sola vez: 534 modelos tardan unos 70 segundos.
5. **Abre el juego.** Un aviso dice qué mods han entrado. Para abrir cada uno, mira los [botones](#botones).

Al enviar el cargador se abre la página de los mods en el navegador de la consola. Ahí se encienden, apagan, instalan y borran, con el juego cerrado.

El cargador también pone un **acceso a esa página, VIModLoader,** en el apartado Multimedia de la consola. Puede tardar unos segundos en salir, y solo se abre con el cargador en marcha: no lo arranca. Si lo borras, vuelve la próxima vez que envíes el cargador.

### Con OpenLeonidaMenu

Es otro cargador, así que se envía aparte. En firmware 14.xx **él necesita kstuff; VIModLoader, no.** Con el juego cerrado:

1. Carga **kstuff** y **espera unos segundos** a que termine de cargar. Nosotros usamos [kstuff-ng-p2k 1.06.2](https://github.com/Pharaoh2k/kstuff-ng-p2k/releases/tag/v1.06-p2k.2) (`v1.06-p2k.2`).
2. Envía **VIModLoader**.
3. Envía **OpenLeonidaMenu**.
4. **Abre el juego antes de 5 minutos** y entra en el modo historia. Pasado ese tiempo, OpenLeonidaMenu deja de esperar: envíalo otra vez.

OpenLeonidaMenu también termina cuando cierras el juego: **envíalo de nuevo cada vez que lo abras.** VIModLoader se queda y entra solo.

> [!WARNING]
> Con el kstuff-NG 1.06 original, nuestra consola se apagó dos veces al abrir el juego, una de ellas sin nuestro cargador en marcha. Con la versión p2k de arriba no ha pasado hasta ahora, pero la hemos probado pocas veces. Guarda antes.

### Qué archivos copiar

Un mod de PC viene en un zip pensado para Windows. **La PS5 no lo necesita todo.** Haz esto con cada mod:

1. **Descomprime el zip en tu ordenador.** No copies el zip a la consola (la única excepción es [Real Vehicles Pack](#real-vehicles-pack)).
2. **Ignora los instaladores:** `install.bat`, `INSTALL.cmd`, los `.exe` y `.ps1`, y también `ViceHook.dll` o `xinput1_4.dll`. Son para PC, y de eso ya se encarga VIModLoader.
3. **Copia los archivos del mod a `/data/GTAVI-MODS`**, por FTP o con un USB. Abajo tienes exactamente cuáles.

> [!IMPORTANT]
> **Casi todos los mods son un archivo y una carpeta con el mismo nombre.** Copia los dos, uno al lado del otro. Si copias solo el `.asi` o el `.dll`, puede que el mod se abra, pero sin sus imágenes, textos o datos.

Elige tu mod: [Kerosene](#kerosene) · [Homestead](#homestead) · [Fight Club VI](#fight-club-vi) · [VISE](#vise) · [SuperGTA](#supergta) · [VI Emotes](#vi-emotes) · [Real Vehicles Pack](#real-vehicles-pack) · [Cualquier otro mod](#cualquier-otro-mod)

Debajo de cada título está la versión que hemos probado. Las más nuevas también pueden funcionar, pero sus archivos podrían venir colocados de otra forma.

#### Kerosene

*Probado: 0.14.5-alpha.* Descarga `Kerosene-<versión>-victory-darner.zip` de [su página](https://github.com/ACDevkit/Kerosene/releases). El `.asi` no se descarga suelto: está dentro del zip, en la carpeta `mods`.

| Dentro del zip | Dentro de `/data/GTAVI-MODS` |
|---|---|
| `mods/Kerosene.asi` | `Kerosene.asi` |
| `mods/Kerosene/` | `Kerosene/` |
| `install.bat`, `licenses/` … | *no hace falta* |

Si el menú se abre pero arriba no sale el logo de Kerosene, te has dejado la carpeta `Kerosene`.

#### Homestead

*Probado: 0.3.1 y 0.5.3.* Descarga `Homestead-<versión>.zip` de [su página](https://git.gtahub.st/seven/homestead/releases). No el que dice `pengvin`, ni el instalador.

| Dentro del zip | Dentro de `/data/GTAVI-MODS` |
|---|---|
| `homestead.dll` | `homestead.dll` |
| `Homestead/` | `Homestead/` |

La carpeta tiene más de 3.000 archivos pequeños, así que por FTP tarda un rato. Espera a que termine.

#### Fight Club VI

*Probado: 0.3.13-beta.* Descarga el zip de [su página](https://github.com/eyedeuh/Fight-Club-VI/releases).

| Dentro del zip | Dentro de `/data/GTAVI-MODS` |
|---|---|
| `fight_club.dll` | `fight_club.dll` |
| `FightClub/` | `FightClub/` |

En la página de VIModLoader, la carpeta `FightClub` sale aparte y dice «There is nothing here VIModLoader can use». Es normal: déjala ahí, el mod la necesita.

#### VISE

*Probado: 1.1.0.* Por sí solo no hace nada: **lo necesitan SuperGTA y VI Emotes.** Descarga `VISE-Runner-Bundle-<versión>-windows-x64.zip` de [su página](https://github.com/letilav0/VISE/releases). Solo necesitas **un archivo**. Las carpetas `VISE` y `plugins` las creas tú en la consola:

| Dentro del zip | Dentro de `/data/GTAVI-MODS` |
|---|---|
| `plugins/vise-luau.asi` | `VISE/plugins/vise-luau.asi` |
| todo lo demás | *no hace falta* |

Con ponerlo una vez basta, aunque uses los dos mods.

#### SuperGTA

*Probado: 1.2.11. Necesita [VISE](#vise).* Descarga el zip que dice `without-VISE` de [su página](https://github.com/iDannyMZ/SuperGTA/releases). Crea en la consola una carpeta llamada `SuperGTA` y mete dentro las dos carpetas, enteras:

| Dentro del zip | Dentro de `/data/GTAVI-MODS` |
|---|---|
| `mods/` | `SuperGTA/mods/` |
| `packages/` | `SuperGTA/packages/` |
| `INSTALL.cmd`, `setup/` … | *no hace falta* |

#### VI Emotes

*Probado: 1.2.1. Necesita [VISE](#vise).* Descárgalo de [su página](https://github.com/skicarver522/VI-Emotes/releases). Crea en la consola una carpeta llamada `VI-Emotes` y mete dentro las dos carpetas, enteras:

| Dentro del zip | Dentro de `/data/GTAVI-MODS` |
|---|---|
| `plugins/` | `VI-Emotes/plugins/` |
| `scripts/` | `VI-Emotes/scripts/` |

#### Real Vehicles Pack

*Probado: 1.0.0-wip.* Este es distinto: **copia los archivos tal como los descargas.** No unas las dos partes ni descomprimas el zip. Descarga estos tres de [su página](https://github.com/Politohh/gta6-real-vehicles-pack/releases) (3,7 GB) y ponlos en una carpeta para ellos solos:

| Lo que descargas | Dentro de `/data/GTAVI-MODS` |
|---|---|
| `levels.o6tail.part1` | `Real Vehicles Pack/levels.o6tail.part1` |
| `levels.o6tail.part2` | `Real Vehicles Pack/levels.o6tail.part2` |
| `pack-extras.zip` | `Real Vehicles Pack/pack-extras.zip` |

Con el juego cerrado, el cargador convierte los vehículos una sola vez y enseña cómo va. Espera al aviso «Mods ready. You can open the game now.»

#### Cualquier otro mod

Descomprímelo y busca el archivo `.asi` o `.dll` con el nombre del mod:

- **Al lado hay una carpeta con el mismo nombre:** copia los dos a `/data/GTAVI-MODS`, como en Kerosene.
- **Trae carpetas `plugins`, `scripts` o `packages`:** crea una carpeta con el nombre del mod y mételas dentro, enteras, como en SuperGTA. Seguramente también necesite [VISE](#vise).
- **Es un mod en Lua para ViceHook** (archivos `.lua` o `.luau`): copia su carpeta `scripts` a `/data/GTAVI-MODS` y, a su lado, `ViceLua.asi`, de [ViceHook](https://github.com/0x000NULL/vicehook).
- **Solo trae un instalador**, sin ningún `.asi` ni `.dll` dentro: busca una descarga manual en la página del mod.

#### Cómo queda con todo puesto

```
/data/GTAVI-MODS/
  Kerosene.asi
  Kerosene/
  homestead.dll
  Homestead/
  fight_club.dll
  FightClub/
  VISE/
    plugins/
      vise-luau.asi
  SuperGTA/
    mods/
    packages/
  VI-Emotes/
    plugins/
    scripts/
  Real Vehicles Pack/
    levels.o6tail.part1
    levels.o6tail.part2
    pack-extras.zip
```

No hacen falta todos. **Empieza con uno**, comprueba que funciona y luego añade el siguiente.

**Para comprobarlo:** abre la página de VIModLoader. Cada mod que has copiado tiene que salir en la lista, y debajo de su nombre tiene que poner **On**. Si pone **Off**, pulsa **Turn on**. Si un mod no sale en la lista, sus archivos no están en su sitio.

## Mods admitidos

Probados en una consola real con los archivos originales. **No se incluye ningún mod**: descarga cada uno de su autor, con sus condiciones.

| Mod | Qué funciona | Qué falta |
|---|---|---|
| **Kerosene** | menú, vehículos, personas, armas, spooner | no se ha repasado cada opción |
| **Homestead** | comprar y amueblar casas, viajar, garaje, taller | dormir y gimnasio, apagados: las camas de tus casas aún no funcionan; sin carteles «For Sale», app del móvil ni sonido propio |
| **Fight Club VI** | noches completas, con público y peleas | bajan los fotogramas; sin premios en dinero |
| **SuperGTA** (necesita VISE) | vuelo, láser y golpes | |
| **VI Emotes** (necesita VISE) | bailes, solo y en grupo | |
| **Real Vehicles Pack** | sus 534 modelos | algunos traen fallos que también tienen en PC |

**VISE** lo necesitan los mods hechos con guiones Luau, y el cargador avisa si falta. Mira [dónde ponerlo](#vise).

**Cualquier otro mod** puede funcionar, funcionar a medias o cerrar el juego. Si pruebas uno, [cuéntanos cómo ha ido](#tu-opinión-importa).

## Botones

Cómo se abre cada mod admitido con el mando de PS5, ya en la partida y con el control del personaje. Son los botones que traen los mods: si los cambias en sus ajustes, valen los tuyos.

| Mod | Cómo se abre |
|---|---|
| **Kerosene** | **R1 + cruceta izquierda** |
| **Homestead** | A pie, **panel táctil + Options** (la tecla H): aprieta el panel, mantenlo apretado y pulsa Options. En la 0.3.1 también vale mantener **L3 + R3**, o su fila en Ajustes. **Desde la 0.4.0 esa fila no existe:** la quitó el autor |
| **SuperGTA** | **R1 + cruceta arriba**. La primera vez, su menú se abre solo |
| **VI Emotes** | Mantén **cruceta izquierda**, a pie |
| **Fight Club VI** | Sin botón. A partir de las 22:00 del juego, ve a uno de sus tres sitios del mapa y habla con Abel, en la entrada |
| **Real Vehicles Pack** | Sin botón. Sus modelos sustituyen a los vehículos del juego |

L3 y R3 son apretar los sticks.

**Kerosene**

| Acción | Botones |
|---|---|
| Moverse, elegir, volver | cruceta, ✕, ○ |
| Noclip | panel táctil + L2 |
| Spooner | panel táctil + ○ |

**Homestead**

| Acción | Botones |
|---|---|
| Mover el puntero | desliza un dedo por el panel táctil |
| Clic, desplazarse | aprieta el panel, desliza dos dedos |
| Editar tu casa | mantén L3 + R3 dentro de una casa tuya |
| Deshacer y rehacer al decorar | L2 + L1 y L2 + R1 |

**SuperGTA** (elige antes **Powers** en su menú)

| Acción | Botones |
|---|---|
| Despegar o aterrizar | R1 + L1 |
| Subir, bajar | R2, L2 |
| Más rápido | R1 + L3, otra vez para más velocidad |
| Salir disparado | mantén R1 + ✕ |
| Golpear o lanzar | R1 + □ |
| Agarrar o soltar | R1 + △ |
| Rayos de los ojos | mantén R1 + R2 |

Se cambian en su menú, en **Controller**, y ahí se pone botón a lo que no lo tiene. La sección **Keys** es para teclado de PC.

**VI Emotes** (con cruceta izquierda mantenida)

| Acción | Botones |
|---|---|
| Elegir un baile | stick derecho, y suelta la cruceta |
| Cambiar de página | L1, R1 |
| Que baile la gente de alrededor, o que pare | △ |
| Cerrar sin bailar | ○ |
| Pararlo todo | □ |

Al caminar también se paran casi todos los bailes.

### Mods pensados para teclado

Si un mod pide una tecla que el mando no tiene, **mantén apretado el panel táctil y pulsa el botón**:

| Tecla | Panel + | Tecla | Panel + | Tecla | Panel + |
|---|---|---|---|---|---|
| F1 | cruceta arriba | F6 | ○ | F11 | L2 |
| F2 | cruceta derecha | F7 | ✕ | F12 | R2 |
| F3 | cruceta abajo | F8 | □ | Insert | L3 |
| F4 | cruceta izquierda | F9 | L1 | Home | R3 |
| F5 | △ | F10 | R1 | H | Options |

Las demás teclas cogen solas un botón libre, y un aviso dice cuál, por ejemplo «K = Touch+R3». Los atajos con Ctrl, Alt o Mayús aún no funcionan, salvo deshacer y rehacer en los menús con puntero: L2 + L1 y L2 + R1.

## Tu opinión importa

Solo tenemos dos consolas. **Lo que nos cuentes es lo que hace mejorar el proyecto**, y decide en qué mods trabajamos después. [Abre un aviso](../../issues/new/choose), aunque todo haya ido bien (vale en español):

- **Un mod que has probado:** nombre y versión, y si funciona, funciona a medias o cierra el juego.
- **Un fallo:** qué estabas haciendo, una foto o un vídeo si se ve en pantalla, y el registro.
- **Un mod que quieres** que funcione.

Pon siempre tu firmware y la versión del juego. Los autores de mods también son bienvenidos.

## Apoya el proyecto

VIModLoader es gratis y lo seguirá siendo. Si te gusta y quieres ayudar, puedes [invitarme a un café en Ko-fi](https://ko-fi.com/flashierpeak). Contarnos cómo te va ayuda igual.

## Si algo falla

- **«This version of the game is not supported»** en la 14.40 o la 14.42: era un fallo de la beta 0.33. Usa la 0.34 o una más nueva. Si te sigue saliendo, [mándanos tu registro](../../issues/new?template=log.yml).
- Mira `/data/GTAVI-MODS/VIModLoader.log` y adjúntalo al avisar de un problema, con tu firmware, la versión del juego y los mods.
- Para saber qué mod es, apaga todos menos uno.
- Si un mod dejó de funcionar, prueba **Reset** en la página de VIModLoader, dentro de **Delete**. Lo que guardan los mods está en `/data/viceport/saves`.
- Para cambiar de cargador, **reinicia antes la consola**.

Cómo compilarlo está en el [README en inglés](README.md#build-it-yourself). Licencia GPL-3.0: [LICENSE](LICENSE) y [THIRD-PARTY.md](THIRD-PARTY.md). Sin relación con Rockstar Games, Take-Two ni Sony.

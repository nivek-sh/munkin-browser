# Plan de Munkin

Munkin es Helium con la experiencia de Zen: espacios, sesiones que no se pierden, contenedores bien
integrados y una interfaz que cada quien deja a su medida. No tocamos el motor (Blink, V8, red):
solo la capa de interfaz y de gestión de pestañas.

Escrito el 2026-12-22 sobre Helium 0.23.4 (Chromium 159.0.8154.112).

## 1. Qué es Helium por dentro

Helium **no contiene el código de Chromium**. Es un conjunto de parches y archivos que se aplican
sobre una copia de Chromium descargada al compilar:

| Parte | Qué es |
|---|---|
| `patches/` | ~460 parches en orden (`series`), en formato quilt |
| `chromium/` | Archivos nuevos de Helium, que se enlazan dentro del árbol de Chromium |
| `chromium_version.txt` | La versión exacta de Chromium |
| `helium-windows` (otro repo) | Compilación, instalador y actualizador de Windows |

Por eso hay dos tipos de conflicto al actualizar, y se resuelven distinto:

1. **De git**, cuando Helium cambia un archivo que nosotros también cambiamos. Se evitan casi
   por completo si todo lo nuestro vive en rutas propias.
2. **De parche**, cuando Chromium cambia el código que un parche nuestro modifica. Son
   inevitables, y su número depende de cuánto código ajeno toquemos.

## 2. Cómo nos mantenemos al día

### El ritmo que hay que aguantar

- Helium para Windows publicó **40 versiones estables en 154 días**: una cada ~4 días.
- Desde septiembre hay un **Chromium mayor cada 2 o 3 semanas** (154 → 159 en 11 semanas).

Las versiones menores deberían ser casi automáticas. El trabajo real llega con cada Chromium mayor.

### La propuesta: una pila de commits rebasada sobre cada release

```
main   ── espejo exacto de Helium. Nunca se toca. El botón "Sync fork" de GitHub funciona.
munkin  ── release de Helium + nuestros commits encima. Es la rama de trabajo.
```

- **Rebasamos sobre la release de Windows, no sobre `main` de Helium.** Cada release de
  `helium-windows` fija el commit exacto del core con el que se compiló. No todas las versiones
  del core llegan a Windows (la 0.23.2 no llegó), así que seguir el core a secas sería
  construir sobre algo que nadie publicó.
- **`munkin/upstream.json` guarda esa pareja.** Cualquiera reproduce la misma compilación.
- **Un solo comando:** `.\munkin\munkin.ps1 sync`. Busca la última release estable, etiqueta el
  estado anterior (`munkin-before-<versión>`), rebasa y actualiza los pines.
- **Cada versión de Munkin que publiquemos lleva su tag**, porque `munkin` se reescribe en cada
  rebase. Los tags son la historia permanente.

### Por qué no las alternativas

| Alternativa | Problema |
|---|---|
| `git merge` de Helium en cada versión | Nuestros cambios se mezclan con los suyos y deja de verse qué es Munkin |
| Fork de `helium-windows` también | Dos repos que rebasar. No hace falta: lo usamos sin modificar, fijado a su tag |
| Repo aparte solo con nuestros parches | Limpio, pero deja de ser un fork y perdemos sus herramientas y su CI |
| Fork del código completo de Chromium | Decenas de GB de historia y perdemos el trabajo de parches de Helium |

### Reglas para que rebasar sea barato

1. **El código nuevo va en archivos nuevos:** `chromium/chrome/browser/ui/munkin/` y similares.
2. **Un parche solo engancha.** Lo ideal es una llamada de una línea a nuestro código.
3. **Un parche por función**, en `patches/munkin/`, siempre al final de `series`.
4. **Nunca editar un parche de Helium.** Si hay que cambiar lo que hace, otro parche encima. Sus
   archivos de `chromium/` no se pueden parchear, así que ahí sí editamos, y solo en estos sitios:
   las direcciones de `helium_services_helpers.*`, las claves de `component_keys.h`, la página
   `services_page.*` de Ajustes, la descarga de `template_url_bang_manager.cc`, el nombre en
   `extstore_fixups/chrome-webstore.js`, los nombres de nuestros atajos en `browser_shortcuts/` y, para no dejar huecos por los pins de
   otro espacio, `helium_pinned_tab_container_view_vertical_layout.cc`.
   Las plantillas de `.github/ISSUE_TEMPLATE` también son nuestras: ante un conflicto, se queda la
   nuestra.
5. **Evitar los archivos calientes.** Helium ya toca `browser_view.cc` en 13 parches,
   `browser_view_tabbed_layout_impl.cc` en 11 y `tab_strip_model.cc` en 10. Ahí chocaremos siempre.
6. **Todo detrás de una preferencia o flag**, para poder apagar algo que se rompa y publicar igual.

## 3. Qué tiene Zen, qué tiene Helium y qué falta

Revisado en el código de Helium 0.23.4 y en la documentación de Zen 1.27.

| Función de Zen | En Helium hoy | Qué haremos | Coste |
|---|---|---|---|
| **Espacios (workspaces)** | No existe. [#1351](https://github.com/imputnet/helium/issues/1351), 94 👍, sin respuesta | Construirlo. Es la función central | Alto |
| **Essentials** (pestañas fijas en todos los espacios) | Pins sincronizados entre ventanas | Añadir alcance: global o por espacio | Medio |
| **Contenedores** | Sí, traídos de Brave; se activan en Ajustes | Uno por defecto en cada espacio, y reglas por sitio | Medio |
| **Sesiones** | Restauración perezosa | Copias automáticas, sesiones con nombre, recuperar una anterior | Medio |
| **Temas por espacio** | Un color por perfil | Motor de temas editable en vivo | Medio |
| **Compact mode** | Sí: "zen mode", y cada barra por separado | Separar las dos barras y ponerlo a mano | Bajo |
| **Pestañas verticales** | Sí, y otros 3 diseños | Nada | — |
| **Atajos configurables** | Sí | Registrar los nuestros | Bajo |
| **Glance** (previsualizar un enlace encima) | No existe | Construirlo | Medio |
| **Carpetas** | Solo grupos de pestañas | Empezar con grupos; carpetas después | Medio |
| **Split de 4** | Máximo 2, fijado en Chromium | En su lugar, una tira de páginas como la de niri | Alto |
| **Mods** (CSS de la comunidad) | No existe | Ver la sección 5 | — |
| **Boosts** (retocar una web) | No existe | CSS por sitio | Medio |
| **Importar desde Zen** | Sí | Ampliarlo a espacios cuando existan | Bajo |

## 4. Diseño de las piezas principales

### Espacios

Cada pestaña lleva el identificador de su espacio, y la barra muestra solo las del activo. Es el
modelo de Zen, y permite cambiar de espacio al instante sin mover pestañas entre ventanas.

- `SpacesService` (uno por perfil) guarda la lista en las preferencias: nombre, icono, orden,
  contenedor y tema. `WindowSpaces` (uno por ventana) sabe en qué espacio está
  cada pestaña y cuál se ve. Las ventanas de incógnito no tienen espacios.
- El espacio de cada pestaña se guarda en la sesión con `CreateAddTabExtraDataCommand`, el
  mecanismo de Chromium que Helium ya usa para sus pins. Sobrevive a reinicios sin formato propio, y
  una pestaña cerrada vuelve a su espacio al recuperarla.
- **Selector:** al pie de la barra vertical, un botón por espacio; en las horizontales, un botón
  delante de las pestañas que abre un menú. En la dinámica, la barra entera se oculta con una sola
  pestaña, y con ella el botón; los atajos siguen funcionando.
- **Ocultar pestañas:** Ctrl+1…9, «cerrar las demás» o «siguiente pestaña» trabajan por posición y
  deben ignorar las ocultas.
  - El modelo ya se salta las pestañas de los grupos plegados. `IsTabCollapsed` y sus parientes
    dicen lo mismo de las de otro espacio.
  - Las barras ya dejan sin hueco las vistas ocultas.
  - Al activarse una pestaña oculta, por lo que sea, la ventana pasa a su espacio. Así la pestaña
    activa siempre se ve.
- **Lo que no se parte:** un grupo o una vista dividida están siempre en un solo espacio. Mover una
  pestaña suelta de un grupo la saca de él; mover todas mueve el grupo.
- **Cerrar la última página** de un espacio deja en él una pestaña nueva, en vez de saltar a otro.
- **Pestañas fijadas:** «Fijar» las deja en todos los espacios, como los Essentials de Zen, y «Fijar
  solo en este espacio», en uno. Mover una a otro espacio la deja fijada solo en él. Helium copia los
  pins a todas las ventanas, así que el espacio de cada uno va aparte, en `munkin.spaces.pins`, y
  vale para todas.
- **Arrastrar a un espacio:** se suelta la pestaña sobre el botón del espacio, o sobre «+» para crear
  uno. En las barras horizontales, soltarla sobre el botón abre la lista de espacios. Usa el mismo
  mecanismo con el que Chromium suelta una pestaña en la vista dividida (`TabDragTarget`).
- **Para apagarlo todo:** `--disable-features=MunkinSpaces`.
- **Lo que cuesta rebasarlo:** `patches/munkin/spaces.patch` toca 33 archivos de Chromium, 10 de ellos
  listas de compilación o de textos. En casi la mitad añade solo 1 o 2 líneas. El que más,
  `tab_strip_model.cc`, con 32.
- Chromium tiene un modo parecido, el de enfocar un grupo (`EnterFocusMode`, apagado por defecto).
  No lo usamos: un espacio sería un grupo, los grupos no se anidan, y perderíamos los grupos dentro
  de cada espacio.

### Contenedores

Los de Brave, tal como los trae Helium. Se activan en Ajustes, y ahí se elige dónde se abren las
pestañas nuevas (`ContainersService::GetNewTabTarget()`). Cada espacio puede seguir ese ajuste, no
usar contenedor o tener el suyo; se elige al crearlo o editarlo. Si su contenedor se borra, vuelve a
seguir el ajuste. Después, reglas del tipo "github.com siempre en Trabajo".

### Sesiones

Chromium guarda una sola sesión; si su archivo se pierde, se pierden todas las pestañas.
`SessionsService` (uno por perfil) guarda además archivos JSON en la carpeta `Munkin Sessions` del
perfil, y `SessionsMenu` los muestra en el menú de Munkin, en «Sesiones».

- **Las pestañas vuelven solas al abrir Munkin,** como en Zen. Es el valor de fábrica, y se cambia en
  Ajustes, «Al iniciar». Helium abre una página nueva, y por eso la actualización a 0.23.4.2 pareció
  llevarse las pestañas. El aviso de Chromium que lo explica está apagado (`restore-tabs.patch`).
- **Copias automáticas:** cada 5 minutos y al salir, si algo ha cambiado. Quedan las 5 últimas y la
  que tiene más pestañas de cada hora del último día y de cada día de las últimas dos semanas. Así,
  las copias hechas después de perder las pestañas no echan a las que aún las tienen.
- **Sesiones con nombre:** todas las ventanas o solo una. Se abren, se reemplazan por lo que haya
  abierto, se renombran, se exportan y se borran. Solo desaparecen si alguien las borra.
- **Abrir una** no toca lo que ya está abierto. Vuelven los espacios, los grupos, las vistas divididas,
  las pestañas fijadas, los contenedores y el historial de cada pestaña. Solo carga la página que se
  ve; las demás, al entrar en ellas.
- **Recuperar:** si al arrancar no queda ni rastro de la última sesión, un aviso ofrece la última
  copia. Si solo es que se cerraron todas las pestañas, no aparece.
- **Exportar** saca las páginas `http` y `https` con su título, sus grupos y sus espacios, pero no lo
  que se escribió en ellas ni los contenedores. Al importar tampoco se abre otra clase de páginas.
- **Borrar el historial** lo borra también de las copias automáticas. Las que tienen nombre se
  quedan, como los marcadores.
- Las ventanas de incógnito nunca se guardan.
- **Sin cifrar,** como la sesión de Chromium hoy: quien pueda leer el perfil puede leerlas. Chromium
  está preparando el cifrado de la suya (`Sessions_Encrypted`); cuando lo active, haremos lo mismo.
- **Para apagarlo:** las copias, en su menú; todo, con `--disable-features=MunkinSessions`.

### Disposición

La barra de pestañas vertical y la superior son independientes, como en Zen:

- **La columna de pestañas ocupa toda la altura,** a la izquierda o a la derecha. Arriba lleva el menú, el
  botón de ocultarla, atrás, adelante y recargar. Con las pestañas a la derecha, los botones de la
  ventana quedan encima, en su esquina.
- **La barra superior empieza donde acaba esa columna.** Lleva la dirección en el centro y las
  extensiones pegadas al lado de las pestañas.
- **Cada una se oculta por separado,** como en el «Modo sin marco» de Helium, y vuelve al acercar el
  cursor a su borde. Sin la columna, la superior usa todo el ancho y la navegación se oculta con ella. Se
  hace con Ctrl+Mayús+L (la superior) y Ctrl+Mayús+S (la de pestañas), o con el botón derecho sobre un
  hueco de la ventana, en «Disposición del navegador».
- **La superior oculta flota, como en Zen:** baja por encima de la página, con su sombra, y la página no se
  mueve. Solo baja si el cursor se queda 0,15 segundos en el borde, así que pasar por ahí de camino a otra
  cosa no la trae. No hace falta acertar: si el cursor se pasa y sale por arriba de la ventana, baja igual
  y se queda mientras esté a menos de 100 píxeles de ella. Se va al alejar el cursor, o un segundo después
  si sale de la ventana por otro lado. Con un panel lateral abierto se queda, y entonces la página sí le
  deja sitio.
- **Con la columna reducida a iconos** los botones no caben y vuelven a la barra superior.
- **Para apagarlo:** en Ajustes, Apariencia, «Barra de pestañas de altura completa».
- **Una sola barra de direcciones,** la de arriba. Se descartó repetirla en la columna.
- **Los marcadores, en horizontal o en vertical, nunca los dos.** En horizontal, la barra de siempre. En
  vertical esa barra se quita, y todos salen en una columna al lado de las pestañas, debajo de la barra
  superior: pestañas | marcadores | página. El primer diseño los repartía entre los dos sitios según
  tuvieran nombre, con la columna siempre a la vista. Se descartó el 2027-01-01: ocupaba demasiado.
  - **Un botón los abre y los cierra,** al pie de las pestañas, junto a los espacios. También Ctrl+Mayús+B.
    Vale para los dos sitios.
  - **Se ocultan solos,** de fábrica. El botón los abre por encima de la página, que no se mueve, y se van
    0,4 segundos después de sacar el cursor de ellos, o con un clic fuera. Mientras hay un menú abierto o se
    arrastra algo, esperan. Los que se abren con el teclado esperan a que el cursor llegue a ellos.
  - **Si no se ocultan solos,** empujan la página y se quedan hasta que alguien los cierra. En vertical cada
    ventana tiene lo suyo, y las nuevas empiezan como quedó la última.
  - Las dos cosas se eligen en Ajustes, Apariencia, «Marcadores» y «Ocultar los marcadores
    automáticamente», o con el clic derecho en un marcador. Solo con pestañas verticales: sin ellas no hay
    dónde poner el botón, y la barra es la de Chromium.
  - Las carpetas se abren ahí mismo, y todo se ordena arrastrando. El borde cambia el ancho. Si la ventana
    es estrecha, la columna se encoge y al final se quita. El panel de marcadores de Chromium no sirve:
    cualquier otro panel ocupa su lugar.
  - **Los grupos de pestañas guardados** tienen su botón al lado, en vez de estar en la barra de marcadores.
- **Fallo de Helium, sin arreglar:** con las pestañas a la derecha y ocultas, el panel lateral de una
  extensión sale sin sus botones de fijar y cerrar. También pasa con su disposición original.
- **Un solo fondo** para toda la ventana, sin cajas alrededor de cada barra.
- **Con pestañas horizontales** nada de esto cambia: la navegación sigue en la barra superior.
- **Cambiar de espacio:** el nombre arriba de las pestañas y los iconos al pie. Las pestañas se desplazan
  y el color de un espacio se funde con el del otro. Lo que está fijado en todos no se mueve.
- **Cómo se cambia:** con dos dedos en el panel táctil, con la rueda sobre los iconos, con Ctrl y la
  rueda sobre las pestañas, con un clic o con los atajos de siempre.
- **El nombre del espacio** no parece una pestaña: va en negrita, sin icono ni fondo. A su lado, un botón
  de tres puntos abre el menú del espacio, igual que el clic derecho. Un doble clic en el nombre lo edita.
- **Sin animación** si el sistema pide menos movimiento. Con un solo espacio, el nombre sigue al pie.

### Búsqueda

Siempre en el centro de la página, como en Zen, sin contar la columna de pestañas ni los paneles. La barra
de arriba solo enseña la dirección completa.

- **Se abre** al pedir una pestaña nueva, al pulsar la dirección, con Ctrl+L y sola en una ventana o
  pestaña vacía. La pestaña no se crea hasta elegir algo, y con Escape todo queda como estaba. Buscar
  dentro de la página no cambia.
- **Encuentra** pestañas abiertas de cualquier espacio, archivadas, favoritos, historial, espacios
  y acciones.
- **Una pestaña ya abierta** sale una sola vez, y elegirla lleva a ella. Escribir su dirección completa y
  pulsar Intro la abre otra vez.
- **Buscar en un solo sitio** sigue igual: `@historial`, `@marcadores` o la palabra de un buscador, y Tab.
- **Lo que se abre** usa el contenedor del espacio.
- **En las ventanas emergentes** no sale: ahí la dirección sigue siendo la de siempre. Ctrl+T lleva a la
  última ventana normal, con la búsqueda abierta en ella.
- **Para apagarla:** en Ajustes, Apariencia, «Buscar en el centro de la ventana».
- **Por dentro,** otro `OmniboxController`, el motor de sugerencias de Chromium, con una lista nuestra.

- **Una pestaña nueva es solo la búsqueda.** No hay página de pestaña nueva ni ajustes para ella. Mientras
  no se elige adónde ir, la pestaña no sale en la lista, y con Escape se vuelve a la anterior. Si no queda
  ninguna otra, se ve la ventana vacía con su tema. El botón de inicio también abre la búsqueda. Una
  extensión que cambie la página de pestaña nueva sigue pudiendo hacerlo (`ui/munkin/start`).
- **Cerrar la última pestaña no cierra la ventana,** como en Zen: queda vacía y con la búsqueda abierta.
  Cerrar otra vez, sin haber ido a ningún sitio, sí la cierra. Si solo quedan pestañas fijadas dormidas
  pasa lo mismo. La pestaña que se saca a otra ventana no deja nada en la suya. Con la búsqueda en el
  centro apagada, la ventana se cierra con su última pestaña, como en Helium.

**Buscar con una imagen:** Ctrl+V en la búsqueda, con una imagen o un archivo de imagen copiados. Se le puede
añadir un texto.

- **Cada vez se elige adónde va:** el buscador predeterminado si admite imágenes, Google, Bing, Yandex, Kagi
  si está en la lista de buscadores, o la IA. La última elección sale la primera. Si el predeterminado no
  las admite, como DuckDuckGo, se dice y se ofrecen los demás.
- **La imagen no sale del equipo hasta elegir.** Se abre en un proceso aparte, porque puede venir de
  cualquier sitio, y se manda reducida a 1600 px y sin sus metadatos.
- **El texto** solo lo usan Google y la IA. Con los demás se avisa antes de elegir.
- **La IA** la recibe en su columna, con Claude Code, Codex u OpenCode. Antigravity no admite imágenes.

### La bienvenida
La rosquilla del logo ocupa un lado y pierde un mordisco en cada paso. Colores y letra (Bricolage Grotesque,
licencia OFL) en `components/helium_onboarding/src/munkin.css`, y el dibujo en `Donut.svelte`; los cambios en
las páginas de Helium, en `patches/munkin/welcome-donut.patch`. En una ventana estrecha no hay rosquilla.

### Enlaces y archivo

- **Reglas por sitio:** cada espacio tiene su lista de sitios que se abren siempre en él y en su
  contenedor, en «Editar espacio». También se elige con el clic derecho en una pestaña. Una regla vale
  para los subdominios y puede llevar el comienzo de una ruta (`github.com/mi-equipo`); si hay varias,
  gana la más concreta.
- **Cuándo se aplican:** a los enlaces de otros programas y a las pestañas nuevas. Un enlace que se abre
  en la misma pestaña se queda en ella. Si alguien elige un contenedor a mano, la regla no lo cambia.
  Una ventana que la página puede controlar (como la de «Iniciar sesión con…») no cambia de contenedor,
  porque dejaría de funcionar. Al cerrar la pestaña se vuelve al espacio de donde se vino.
- **Enlaces de otros programas sin regla:** antes de abrirlos se pregunta en qué espacio, en el centro de
  la página, como la búsqueda. Se puede recordar para ese sitio, y cerrar la pregunta no abre nada.
  Varios enlaces juntos son una sola pregunta. Con un solo espacio no se pregunta, y se puede desactivar
  en Ajustes, Apariencia.
- **Archivar pestañas:** las que nadie mira en 7 días salen de la lista y van a «Archivadas», una sección
  plegada al final de las pestañas, con las de cada espacio. El tiempo se elige en Ajustes, Apariencia, y
  se puede apagar. También se archivan a mano, con el clic derecho, un atajo o la IA.
- **Qué no se archiva solo:** las fijadas, la que está a la vista, las que suenan, graban o están en una
  llamada, los PDF y los formularios a medio rellenar. Un grupo y una vista dividida van enteros, y solo
  si no se ha usado ninguna de sus pestañas. Los días sin abrir el navegador no cuentan.
- **Volver a abrir** una archivada la devuelve a su espacio, con su contenedor y su historial de atrás y
  adelante. Nunca se borran solas, tampoco al borrar el historial, y al borrar un espacio pasan al que se
  queda sus pestañas. Las que cierra uno mismo no van al archivo. En incógnito no hay archivo.
- **Por dentro,** `ArchiveService` guarda un archivo JSON por elemento en la carpeta `Munkin Archive` del
  perfil. Lo escribe antes de cerrar las pestañas, y al reabrirlas tarda medio minuto en borrarlo, para que
  un cierre inesperado no pierda ninguna.

### Vistazo

- **Qué es:** Alt + clic en un enlace lo abre flotando sobre la página, oscurecida, con el sitio escrito
  arriba. También está en el clic derecho del enlace. Se cierra con Esc, con la X o pulsando fuera.
- **Tres botones** a su izquierda: cerrar, abrir como pestaña y poner al lado. No recarga: conserva lo
  escrito y la posición.
- **Pestañas fijadas:** sus enlaces a otro sitio se abren así con un clic normal, para que sigan donde
  estaban. Si el sitio tiene un espacio, manda el espacio.
- **Va con su pestaña:** usa su contenedor, se queda en ella al mirar otra, cambia de espacio con ella y se
  cierra con ella. Hay uno por pestaña. Sus enlaces se abren dentro; los formularios que piden otra
  ventana, en una pestaña. No se guarda al cerrar Munkin ni en las sesiones.
- **Para apagarlo:** en Ajustes, Apariencia, por separado para Alt + clic y para las fijadas. Sin él,
  Alt + clic descarga el enlace, como en Chromium.
- **Por dentro** es una pestaña de verdad que la lista no enseña. Por eso funcionan en ella las
  extensiones, el historial y los permisos.

### Carpetas

- **Qué son:** los grupos de pestañas de Chromium, mejorados. No hay dos cosas parecidas: agrupar pestañas es
  hacer una carpeta. Están en cualquier sitio de la lista, con su icono y su color, y vuelven al reabrir
  Munkin y en las sesiones guardadas. Cada espacio tiene las suyas.
- **Unas dentro de otras**, hasta cinco niveles. Se arrastra una carpeta hacia la derecha para meterla en la
  de arriba y hacia la izquierda para sacarla. Van siempre después de las pestañas sueltas de la que las
  contiene.
- **Se hacen arrastrando:** una pestaña suelta, llevada hacia la derecha, forma carpeta con la de arriba.
- **La X duerme** una pestaña de una carpeta: se queda en su sitio, atenuada y sin gastar memoria, y un clic
  la despierta. Dormida, la X es un «−» que la quita. Igual con el botón central y Ctrl+W. Se apaga en
  Ajustes, Apariencia.
- **Cerrada**, sigue a la vista la pestaña que se está viendo. Al dejar el ratón encima sale una lista
  flotante con sus pestañas y un buscador.
- **En su menú:** nombre, color, icono, subcarpeta, dormir sus pestañas, mover a otro espacio, convertir en
  espacio, deshacerla (deja las pestañas sueltas) y borrarla (las cierra, y pregunta antes).
- **Con pestañas horizontales** solo cambian el icono y el menú: ni niveles ni pestañas dormidas.
- **Una carpeta sin pestañas desaparece**, como los grupos de Chromium.
- **Por dentro**, el nivel y el icono van con cada pestaña en los datos de la sesión. Lo único que dice qué
  hay dentro de qué es el orden y el nivel, así que nada se rompe si algo de Chromium mueve un grupo.
- **Después:** carpetas que se llenan solas, con un canal RSS o con lo de GitHub, como en Zen.

### La tira

- **Qué es:** las páginas de una carpeta, una al lado de otra, como en niri. Cada carpeta tiene un botón para
  verse así. Las demás siguen como siempre, con una página a la vez.
- **Cada página ocupa media ventana o toda.** No hay otros tamaños ni desplazamiento libre: así nunca hay más
  de dos páginas a la vista, y las otras no gastan en dibujarse.
- **El desplazamiento es por grupos que caben enteros.** Con dos páginas enteras seguidas se pasa de una a
  otra de golpe, y con mitades, de mitad en mitad. Solo se ve una página cortada si una mitad no tiene otra
  mitad al lado.
- **Cómo se mueve:** con Alt y la rueda, con Ctrl+Alt+←/→, o eligiendo la pestaña en la lista. Con Mayús se
  mueve la página de sitio, y con Ctrl+Alt+↑/↓ ocupa toda la ventana o media.
- **En la lista**, una raya marca las que están a la vista. La página activa lleva un borde.
- **Sustituye a la vista dividida:** juntar dos pestañas crea una carpeta en tira con dos mitades. Las vistas
  divididas que ya había se convierten solas. Las que llevan una pestaña fijada siguen siendo las de Chromium,
  porque una fijada no puede estar en una carpeta.
- **Se apaga** en Ajustes, Apariencia, y entonces vuelve la vista dividida de Chromium.
- **Por dentro**, las dos páginas a la vista usan los dos huecos que Chromium ya tiene para la vista dividida.
  Las que se van se dibujan aparte mientras dura el movimiento. El motor no se toca.

### Boosts

- **Qué son:** el aspecto de una web, a gusto de cada quien, y se recuerda. Un color que la tiñe, con su
  intensidad, modo oscuro, tipo de letra, tamaño del texto, partes que no se quieren ver y CSS propio.
- **Se hacen en un panel** que flota sobre la página y se arrastra. Lo abre el pincel de la barra de
  direcciones, que se enciende si la web tiene un Boost. Todo se ve y se guarda al momento.
- **Ocultar partes:** se señalan con el ratón o con el teclado, y se pueden ocultar de golpe las parecidas.
  También con «Ocultar esto» en el clic derecho, sin abrir el panel. No bloquea nada: eso es cosa de uBlock.
- **Uno por web**, y si se quiere otro distinto para un espacio, como los temas.
- **La IA propone** los cambios a partir de una frase. Se ven puestos, y la persona se los queda o no. Solo al
  pedírselo recibe la dirección y una lista de las partes de la página, con cómo empieza su texto.
- **La lista de todos** está en Ajustes, Apariencia: apagar, borrar, guardar en un archivo y traer de uno.
- **Solo cambian el aspecto.** No ejecutan nada en la página. Lo que propone la IA o viene en un archivo no
  puede cargar cosas de internet, porque la dirección pedida contaría lo que hay en la página.
- **No hay Boosts** en las páginas internas ni en la tienda de extensiones.
- **Por dentro**, el CSS se pone como si fuera de la persona, no de la web, así que funciona aunque la web
  prohíba estilos de fuera. El color es un filtro sobre toda la página, con el contrario en las fotos y los
  vídeos, que se carga nada más empezar la página porque después su política puede impedirlo. A las webs sin
  fondo se les pone el de por defecto, porque el que pinta Chromium queda fuera del filtro. El modo oscuro y
  el tamaño del texto son los de Chromium. El motor no se toca.
- **Límites:** el color y el modo oscuro quedan mejor en unas webs que en otras (los logos negros casi no se
  ven en oscuro, como los de Wikipedia y la BBC), y una parte oculta puede volver si la web cambia por dentro.

### IA con la suscripción de cada quien

Munkin no tiene IA propia ni servidores: usa el programa que cada quien ya tiene instalado y con su
sesión iniciada (Claude, Codex, Antigravity u OpenCode), como T3 Code. Sin ninguno, no aparece nada.

- **Dónde se pregunta:** en la búsqueda del centro, con Ctrl+Intro. La respuesta va a una columna al otro
  lado de las pestañas, que también se abre con un botón. Hay una conversación por espacio, guardada solo
  en el equipo, y se puede borrar.
- **Qué ve:** la página que está a la vista, que se puede quitar. Con «+» o con @ se añaden otras
  pestañas, el texto seleccionado o la lista de pestañas del espacio. Solo se envía al preguntar, y nunca
  desde incógnito.
- **Qué hace:** agrupar, mover, archivar y cerrar pestañas, abrir páginas y guardar favoritos. La IA solo lo
  propone: Munkin comprueba cada cosa, la enseña con sus propios datos y no la hace hasta que se acepta.
  Hace falta porque una página puede llevar órdenes escondidas para la IA.
- **Programa, modelo y razonamiento** se eligen en la columna, y uno de ellos es el de por defecto.
- **Munkin nunca toca la sesión.** Se inicia en el programa de cada empresa, sin modificarlo.
- **Sin acceso al equipo:** cada programa se lanza sin ninguna herramienta, en una carpeta propia, y solo
  recibe y devuelve texto. Comprobado el 2026-12-27 pidiendo a los cuatro que leyeran un archivo señuelo:

  | Programa | Cómo se lanza | Cómo se le quitan las herramientas |
  | --- | --- | --- |
  | Claude | `claude -p` con `stream-json` | `--tools ""`, sin configuración ni servidores MCP del usuario |
  | Codex | `codex app-server` | hilo con `isolatedDynamicTools` y sin entornos |
  | Antigravity | `agy -p` con `stream-json` | agente propio sin herramientas, y todas las acciones denegadas |
  | OpenCode | `opencode acp` | agente propio, con todos los permisos denegados |

- **Condiciones.** Anthropic deja que un producto ejecute Claude Code si se aceptan sus condiciones
  comerciales, no se modifica el programa y cada persona se identifica con su propia cuenta. No se puede
  usar «Claude Code» en el nombre de una función
  ([su documentación](https://code.claude.com/docs/en/legal-and-compliance), vista el 2026-12-29). Lo que
  no deja es que otra aplicación ofrezca iniciar sesión en Claude. OpenAI ofrece `codex app-server` para
  integrarlo en otras aplicaciones. Faltan por mirar las de Antigravity y OpenCode.

### Traducción

Dos traductores para el mismo botón. Decidido el 2026-12-28.

| | En el equipo (el de por defecto) | Con la IA de cada quien |
|---|---|---|
| Motor | Bergamot, el de Firefox | Claude, Codex, Antigravity u OpenCode |
| Qué traduce | Páginas y texto seleccionado | Páginas y texto seleccionado |
| Qué sale del equipo | Nada | El texto, hacia la empresa del programa elegido |
| Cuándo | Al pulsar, o siempre en los idiomas que se elijan | Solo al pulsar. Nunca solo, ni en incógnito |
| Coste | Una descarga por idioma. Español ↔ inglés, unos 49 MB | Gasta de la suscripción |

**En el equipo.** Helium ya trae el botón, el cambio del texto en la página y la interfaz para conectar
traductores (`TranslationProvider`), todo apagado porque su versión publicada no incluye ninguno. El motor
está en su rama pública `translate`.

- **Se traen los commits de Helium tal cual**, con su autoría, con `git cherry-pick -x`. Es la única
  excepción a la regla 4: tocan parches de Helium, pero son suyos. Por la marca que deja `-x`, `sync` los
  reconoce, quita los que la release ya trae y nombra los que aún no.
- **Lo que haya que arreglar para Windows** va en un parche nuestro aparte, para que siga valiendo después.
- **Los modelos** son de Mozilla (MPL-2.0, 59 idiomas) y los sirve `munkin-services`, que ya sabe hacerlo:
  hay que encenderlo (`BERGAMOT_CHANGESET` y `BERGAMOT_ATTACHMENTS`). Entre dos idiomas que no son el
  inglés se pasa por el inglés, con dos modelos.

**Con la IA.** Otro `TranslationProvider`, en `ui/munkin/translate/`, que usa los programas de la columna de
la IA, igual de aislados: sin herramientas, en su carpeta y sin guardar la conversación.

- **Texto seleccionado:** clic derecho, «Traducir la selección». Sale una tarjeta junto al texto, con el
  original a mano, copiar y «Traducir con…» para cambiar de traductor. Si se puede escribir ahí, también
  «Reemplazar».
- **Página completa:** el mismo botón de traducir. Se traduce lo que está a la vista y un poco más, por
  lotes, y sigue al desplazarse, con el estado y un botón de parar. Lo ya traducido se guarda mientras la
  página siga abierta.
- **La primera vez** dice a qué empresa irá el texto.
- **Una página puede llevar órdenes para la IA.** Lo que devuelve entra solo como texto, nunca como HTML, y
  un lote que no trae los mismos fragmentos se descarta y se repite una vez.
- **Tiempo por lote** de 50 fragmentos (5.800 caracteres), medido una vez el 2026-12-28, con el arranque
  incluido y razonamiento bajo: Claude Haiku 5.5 13 s, Sonnet 5.6 18 s, Antigravity Neon 27 s, Codex Luna
  38 s. Para que lo primero salga antes, el primer lote es pequeño y el programa se queda abierto.

**Selección y página, siempre las dos.** Requisito de quien lo usa, del 2026-12-29:

- Con texto seleccionado, el menú ofrece «Traducir la selección» y también «Traducir toda la página». Sin
  selección, la página. Las dos valen con el traductor del equipo y con la IA.
- La selección empieza en el equipo, al instante, y «Mejorar con…» la rehace con la IA. Sale en una tarjeta
  junto al texto, no en la columna de la IA.
- En Ajustes, Idiomas: a qué idioma se traduce, qué idiomas no se ofrecen nunca, cuáles se traducen siempre
  y los modelos descargados. Chromium ya lo trae. Tienen que verse también con «Ofrecer traducir» apagado,
  porque a mano se puede traducir igual.
- «No traducir nunca» quita el aviso y lo automático, no lo que se pide a mano. «Traducir siempre» usa solo
  el traductor del equipo, nunca la IA.

**Programa, modelo y razonamiento** se eligen igual que en T3 Code, con el mismo selector que la columna:

- **Hay una elección para traducir, aparte de la de preguntar.** T3 Code hace lo mismo con los trabajos
  cortos, como los títulos. De serie, un modelo rápido y razonamiento bajo.
- **Dónde:** en Ajustes, Idiomas, junto al traductor, y en «Traducir con…» para cambiarla al momento.
- **Las listas salen de cada programa**, no de una nuestra, así que un modelo nuevo aparece solo y cada
  modelo enseña los niveles que admite, con el suyo marcado. Visto el 2026-12-28:

  | Programa | De dónde salen los modelos | Razonamiento |
  | --- | --- | --- |
  | Claude | `initialize` de `claude -p`: Opus 5.6 y 5.5, Fable, Sonnet, Haiku… | `--effort`: low, medium, high, xhigh, max |
  | Codex | `model/list` de `codex app-server`. Depende del plan: con el gratuito, solo Luna | `effort` en cada turno, los que diga cada modelo |
  | Antigravity | `session/new` de `agy acp`: Neon, Carbon, Helium, Hydrogen, Claude… | Va en el nombre del modelo: `gemini-4-neon-low` |
  | OpenCode | `opencode api model.list` y `model.default`, según las cuentas conectadas | Las variantes de cada modelo |

- **Las mismas vías que T3 Code** (visto en su código el 2026-12-30): Claude Code por `stream-json`, que es lo que
  usa su SDK; Codex por `app-server`; Antigravity por `agy acp`; OpenCode por su API.
  Las listas ya van así en los cuatro. Las conversaciones de Antigravity siguen con `agy -p`, porque confirma que
  no tiene herramientas y `acp` no lo dice, y las de OpenCode con `opencode acp`.
- **Antigravity** solo dice los niveles del modelo en uso, así que Munkin los recorre todos en la misma
  conexión, unos 10 ms cada uno, sin preguntar nada ni cambiar el que usa la persona.
- **OpenCode no se puede recorrer así:** recuerda el último modelo elegido y lo usa después en todas partes. Su
  API solo lee. Recién arrancado da una lista provisional, sin modelo por defecto, y hay que volver a pedirla.
- Un modelo sin niveles no enseña esa lista.
- **La última lista se guarda** y sale al momento mientras el programa la vuelve a decir, como en T3 Code.
  Antigravity a veces espera a los servidores de Google 15 s o más, también fuera de Munkin. La primera vez,
  sin lista guardada, se le pregunta de nuevo a los 6 s.

- **T3 Code añade un catálogo suyo**, descargado de GitHub, con nombres, modelos antiguos y velocidad. No lo
  copiamos: hoy los programas ya dicen lo que hace falta, y sería otra lista que mantener.

### Agentes en segundo plano

El plan completo está en [`AGENTES.md`](AGENTES.md). Esto es el resumen.

Mientras alguien navega, un agente trabaja en el mismo Munkin con sus propias páginas, que no estorban. Un
icono junto al reloj dice qué agentes hay, y desde él se mira en vivo lo que hace cada uno, sin pararlo, o se
toma el control.

- **Servidor MCP dentro del navegador.** Se conecta cualquier programa de IA (Claude Code, Codex…) por
  un canal local del usuario de Windows, sin abrir ningún puerto. Cada programa se autoriza una vez.
- **Los mismos espacios.** El agente ve qué espacios hay, qué pestañas y qué sesiones iniciadas tiene cada
  uno, y trabaja con ellas. Al autorizarlo se elige en qué espacios puede entrar; las pestañas de los demás
  no existen para él. Las sesiones sí se comparten entre espacios sin contenedor propio.
- **Perfiles de agente.** Los permisos se preparan antes y tienen nombre: espacios, lista blanca y lista negra
  de sitios, y qué pasa con los demás. Se elige uno al lanzar, y el agente no puede cambiarlo.
- **Por qué dentro y no un navegador aparte:** Chromium no deja que dos procesos usen el mismo perfil, y
  copiarlo dejaría las sesiones a medias. Una página del mismo perfil ya comparte todo. Cada
  página va en un marco nuestro que nunca se muestra, y no en una ventana de Munkin oculta.
- **No es un Playwright metido dentro.** Playwright maneja el navegador desde fuera con el protocolo de
  depuración, que es justo lo que las webs notan. Chromium ya trae las piezas para hacerlo desde dentro:
  pulsar, escribir y desplazarse (`chrome/renderer/actor`), describir la página y esperar a que termine. El
  servicio que las junta (`chrome/browser/actor`) no sirve: un parche de ungoogled lo anula, así que se
  llaman directamente. Mandan los
  mismos eventos que el ratón y el teclado. De Playwright se copia lo que mejor hace: describir la página
  como un árbol de accesibilidad con una referencia por elemento, y esperar solo a que se pueda pulsar.
- **Las webs ven un navegador normal porque lo es.** No se falsean huellas ni se resuelven CAPTCHAs: si
  una web pide comprobar que hay una persona, el agente se para y avisa.
- **Lo delicado se pregunta:** comprar, enviar, publicar, borrar, escribir contraseñas y descargar. Hay
  un botón para parar a todos y un registro de lo que ha hecho cada uno.

### Temas

Un tema tiene de 1 a 3 colores, el ángulo del degradado, el grano y el modo claro, oscuro o automático.
Los demás colores (texto, pestañas, botones) se calculan para que siempre se lean.

- **Uno general y, si se quiere, uno por espacio.** Las páginas web siguen el modo claro u oscuro del
  espacio.
- **El editor** es una burbuja junto al espacio, hecha con controles nativos en vez de una página web:
  abre al instante y toca muchos menos archivos de Chromium. Se abre con el clic derecho en un
  espacio, desde Ajustes o con un atajo, y la ventana cambia mientras se edita. Nada se guarda hasta
  pulsar «Guardar»; cambiar de espacio lo cierra sin guardar.
- **El archivo de un tema** es JSON y solo lleva datos, sin código ni direcciones web. Munkin trae once.
  Se importa y se exporta con los dos botones de arriba del editor; lo importado se ve al momento, pero
  se guarda como cualquier otro cambio, con «Guardar».
- **Fuera del tema:** la disposición y la densidad (la de Helium pide reiniciar). Las esquinas son un
  ajuste general: rectas, suaves o redondas, en Ajustes, Apariencia. Cambian al momento las pestañas, los
  botones, los menús, la dirección y la página. No cambian los ajustes ni las páginas web por dentro, ni
  las esquinas de la ventana, que son de Windows.
- **Dónde se guarda:** el general, en la preferencia `munkin.theme`; el de cada espacio, con el espacio, y
  viaja con las sesiones guardadas y exportadas.
- **Dónde engancha:** cada ventana tiene un `WindowTheme`, que cambia la clave de la que Chromium saca
  sus colores (`BrowserWidget::GetColorProviderKey`) y pinta el degradado donde pintan las barras
  (`ThemedBackground`). Las pestañas y la dirección son translúcidas, para que se vea detrás.
- **Lo que no cambia:** incógnito, las aplicaciones web y el contraste alto de Windows. Un tema de
  Munkin tapa al de una extensión, y sin tema Munkin se ve como Helium.

## 5. Lo que no se puede copiar de Zen

- **Su código.** Zen es Firefox: su interfaz es HTML y CSS. La de Chromium es C++ nativo.
  Copiamos ideas y comportamiento, y lo escribimos desde cero.
- **Los mods de Zen.** Por lo mismo, no hay un `userChrome.css`. El motor de temas cubre colores,
  formas, espacios y disposición, pero no "cualquier cosa con CSS".
- **Sin barra lateral web.** Hacerla como página interna (WebUI) daría CSS total y mods de verdad, pero
  habría que reescribir y mantener la pieza más usada del navegador. Chromium prueba una interfaz web
  entera, «Webium», todavía apagada y sin terminar: si cuaja, se vuelve a mirar.

## 6. Fases

Cada fase termina con un navegador usable. No se pasa a la siguiente hasta cumplir su "hecho".

### Fase 0: cimientos
- [x] Fork en `nivek-sh/munkin-browser` y rama `munkin` sobre la última release
- [x] Entorno de Windows y comandos (`munkin/munkin.ps1`)
- [x] `sync` probado de 0.23.3 a 0.23.4, con y sin conflictos
- [x] Primera compilación completa de Helium sin cambios: abre y navega
- [x] Acción diaria en GitHub: con cada versión nueva de Helium prueba el rebase y los parches, y
      abre un issue con el resultado

**Hecho:** compila, abre, y una release nueva de Helium nos avisa sola.

### Fase 1: identidad
- [x] Nombre, iconos y carpeta de datos propios, con identificadores de instalación nuevos.
      Sin esto, Munkin y Helium instalados a la vez se pisan
- [x] Sustitución de textos: «Chromium» y «Helium» pasan a «Munkin», y `helium://` a `munkin://`
- [x] Informes de fallos sin enviar a Helium
- [x] Ningún contacto con los servidores de Helium: servicios apagados, sus direcciones fuera del
      código, y ni la bienvenida ni Ajustes los ofrecen. La compilación se para si una versión nueva
      de Helium añade otra dirección
- [x] Extensiones de la tienda, pedidas directamente a Google y sin cookies: ve la IP, qué extensiones
      hay y sus versiones, pero no la cuenta
- [x] Nombre: Munkin. Antes se llamó Ink, hasta ver que browser.ink ya es un navegador, y Punku
- [x] Logo: una dona mordida que es a la vez una luna
- [x] Los textos de `munkin://flags`, que están en el código y no en los archivos de traducción

**Hecho:** Munkin y Helium se usan a la vez sin compartir nada, y Munkin no contacta con Helium.

### Fase 2: espacios
- [x] Prototipo desechable: ocultar pestañas y contar qué archivos hay que tocar (8)
- [x] Servicio, persistencia y selector, en las cuatro disposiciones de pestañas
- [x] Atajos, configurables en Ajustes, y mover pestañas entre espacios
- [x] Arrastrar pestañas al botón de un espacio
- [x] Pins por espacio, además de los que se ven en todos
- [x] Contenedor por defecto en cada espacio

**Hecho:** se usa a diario una semana sin perder pestañas, y sobrevive a un Chromium mayor.

### Fase 3: sesiones
- [x] Copias automáticas y recuperación
- [x] Sesiones con nombre: guardar, abrir, reemplazar, exportar e importar

**Hecho:** se borra la sesión a mano y se recupera desde la interfaz.

### Fase 4: personalización
- [x] Barras independientes, cada una con su forma de ocultarse, y extensiones según el lado
- [x] Búsqueda en el centro
- [x] Bienvenida propia, pestaña nueva que es solo la búsqueda, y búsqueda con imágenes
- [x] Motor de temas y tema por espacio
- [x] Cambio de espacio deslizando, con fundido de color. De paso, el hueco que queda a veces encima
      de «Nueva pestaña» al cambiar
- [x] Editor de temas con vista previa, y temas incluidos
- [x] Importar y exportar temas
- [x] Columna de favoritos
- [x] Esquinas rectas, suaves o redondas

**Hecho:** cambiar el aspecto por completo sin recompilar ni reiniciar.

### Fase 5: extras, por orden de valor
- [x] Reglas por sitio, y preguntar el espacio de los enlaces de otros programas
- [x] IA con la suscripción propia: preguntar sobre la página, ordenar pestañas y pedir acciones
- [x] Archivo de pestañas
- ~~Espacios con candado~~ (descartado el 2026-12-27, tras ver el diseño)
- [x] Vistazo (el Glance de Zen)
- [x] Carpetas
- [x] Boosts, a mano o descritos a la IA
- [x] La tira, en lugar del split de 3 y 4

Idea de Zen, por decidir: carpetas que se llenan solas con RSS o GitHub.

### Fase 6: servicios propios
Decidida el 2026-12-28. Munkin deja de depender de los servidores de Helium:

| Dónde | Qué |
|---|---|
| Sus autores | Las listas de uBlock, como el uBlock normal. Las 2 propias de Helium, de su GitHub |
| [`munkin-filters`](https://github.com/nivek-sh/munkin-filters) (público, GitHub Pages) | El catálogo de listas, los «Filtros de Munkin» y los `!bangs`, que salen de los de Kagi (MIT) |
| `munkin-services` (privado, en nk-cloud, `https://munkin.nivek.sh`) | Certificados revocados y demás componentes, notificaciones push, diccionarios, detección de redes con página de acceso, y las páginas `/privacy`, `/terms` y `/contact`, en inglés y español |
| Google, sin pasar por nosotros | Las extensiones, sin decirle la cuenta: instalarlas, buscar versiones nuevas y descargarlas |
| Entre los dos | Widevine, solo si se acepta cuando una web lo pide: nuestro servidor dice qué versión hay y el archivo se descarga de Google, porque sus licencias no cubren otra cosa |

- [x] Listas, filtros propios y `!bangs`
- [x] Claves de firma propias. La parte pública está en `component_keys.h`; la privada, fuera de Git
- [x] Nuestras direcciones en `helium_services_helpers.*` y `patches/munkin/services.patch`, que
      devuelve la página de Ajustes y la de la bienvenida con nuestros textos y enlaces
- [x] `munkin-services`, probado en local
- [x] Extensiones por nuestro servidor, preparado y apagado hasta publicar: hoy van directas a Google
- [x] Activarlo en nk-cloud (2026-12-29)
- [x] Cloudflare: la excepción para `/connectivitycheck`
- [x] Cloudflare: Bot Fight Mode apagado, porque cortaría las notificaciones push
- [x] Probar Munkin contra la dirección real: certificados revocados, push (también con el navegador
      cerrado) y diccionarios
- [x] Probar la detección de redes con página de acceso: en una red normal no abre nada, y en una
      simulada abre su página
- [x] Subir `munkin-services` a GitHub
- [x] Activar su despliegue automático: cada push a `munkin-services` valida, despliega y comprueba
- [x] Probar que Widevine se instala y reproduce, con un vídeo de demostración público de Shaka Player.
      Netflix y los demás servicios de pago quedan sin probar: no hay cuentas
- [x] Probar que Widevine se quita: al apagar el contenido protegido en Ajustes se borran sus archivos

Lo único que sigue viniendo de Helium es la lista de certificados revocados, y la descarga nuestro
servidor, no el navegador. Los modelos de traducción se encienden en la fase 6b, que trae el motor.

**Hecho:** todo funciona sin que el navegador hable con los servidores de Helium.

### Fase 6b: traducción
Va después de cerrar el cambio de nombre. El diseño está en la sección 4.

En el equipo:
- [x] Traer los commits de la rama `translate` de Helium, y que `sync` sepa quitarlos. Chocan 6 archivos
      con la 0.23.4, en parte porque el primero ya está publicado
- [x] Traer también el elegir traductor (#3212 de Helium), que está en su `main` y no en la release
- [x] Compilar el motor en Windows, que nadie ha probado aquí, y comprobar que corre en su propio proceso
      aislado. Si no compila, se decide antes de seguir
- [x] Modelos en `munkin-services`, primero en local, y firmados con nuestra clave
- [x] Publicarlos en nk-cloud: son 114, unos 2,5 GB. El servidor prepara cada uno la primera vez que se
      lo piden, así que se piden todos por adelantado
- [x] Textos en inglés y español, y encenderlo de serie
- [x] Pruebas: español ↔ inglés, japonés → español, página larga, página que cambia sola, sin conexión,
      borrar un idioma, y que no sale nada del equipo salvo la descarga del modelo

Con la IA:
- [x] Maqueta de la tarjeta de la selección y de la página, con opciones. Elegidas el 2026-12-29: 1A, 2A y 3A
- [x] Ajustes de idiomas a la vista aunque «Ofrecer traducir» esté apagado
- [x] Elección propia para traducir, con el selector de la columna. De paso, que Codex lea todas las hojas
      de su lista de modelos
- [x] Texto seleccionado, con el equipo y con la IA, y la página completa también en ese menú
- [x] Página completa, siguiendo lo que se lee, con estado y parar
- [x] Pruebas: Claude, Codex y Antigravity de verdad con una página con órdenes escondidas, lotes
      incompletos, límite agotado e incógnito
- [ ] Repetir la de las órdenes escondidas con OpenCode: el 2026-12-29 su plan gratuito estaba agotado

**Hecho:** una página en inglés se lee en español sin que su texto salga del equipo, y la misma se puede
traducir con el programa, el modelo y el razonamiento que se elijan.

### Fase 7: agentes
No depende de la fase 6, así que puede ir antes.
El detalle de cada parte, sus pruebas y las decisiones tomadas están en [`AGENTES.md`](AGENTES.md).
- [x] Elegir las opciones de su sección 6
- [x] Prototipos desechables, el 2026-12-29: una página en un marco oculto carga, se describe, recibe un clic,
      no se frena y se puede mirar en vivo; los cuatro programas conectan; y la página se ve como una pestaña
      normal
- [x] Maquetas: perfiles de agente, mirar en vivo y las preguntas. Aprobadas el 2026-12-30
- [ ] Dejar OpenCode solo con nuestras herramientas y sin leer archivos: su plan gratuito estaba agotado
- [x] 7.1 Canal y lectura: el puente, autorizar un programa, perfiles de agente, ver espacios y leer pestañas.
      Apagado de fábrica (`MunkinAgents`) hasta que se pueda mirar y parar a un agente, en la 7.4
- [x] 7.2 Páginas del agente: abrir, describir, pulsar y escribir
- [x] 7.3 Permisos por sitio, preguntar lo delicado y páginas de ataque
- [x] 7.3b Contestar las preguntas también en el programa (T3 Code, Claude Code), según lo elegido para cada uno
- [x] 7.4 Icono junto al reloj, ventana del agente, tomar el control y parar. Encendido de fábrica
- [x] 7.5 Historial de lo que hace cada agente, límites y atajo para pararlos a todos
- [x] 7.6 Modo agente en la columna de la IA
- [x] 7.6b Cuatro modos, como en T3 Code: supervisado, navegar sin preguntar, automático y acceso completo
- [x] 7.7 Dar una pestaña al agente, que vuelve sola y sin recargar

**Hecho:** un agente rellena un formulario en un espacio permitido mientras se navega en otro, y no puede
ver los que no tiene permitidos.

### Fase 8: publicar
- [x] 8.1 Instalador propio, para instalar Munkin junto a Helium: una ventana con un botón, solo para el
      usuario y sin permiso de administrador (`munkin package`, en el README). Lleva `munkin_mcp.exe`.
      Munkin empieza vacío, y la bienvenida ofrece traer marcadores, historial y extensiones de los demás
      navegadores, ahora también de Helium
- [x] 8.2 Actualizaciones propias: cada hora mira la última release de GitHub, la descarga, comprueba
      nuestra firma y la deja lista para el próximo reinicio (`munkin publish`, en el README). Usa el
      WinSparkle de Helium. Se compila en local; la nube queda para más adelante
- [ ] Firma de código. Sin dinero para una de pago: solo SignPath Foundation, gratis para proyectos
      libres ya publicados, o Microsoft Store, que firma Microsoft
- [ ] Compilación en la nube
- [ ] Revisión legal de la privacidad y los términos, y una forma privada de contacto. Ahora solo hay
      GitHub Issues, que son públicos
- [ ] La lista de Peter Lowe solo permite uso no comercial: quitarla o pedir permiso si algún día hay
      ingresos. Revisar también las licencias de las listas de cada idioma
- [ ] Encender las extensiones por nuestro servidor. Con más gente, Google deja de ver la IP de cada quien.
      El servidor (`/ext/`) y el interruptor (`kProxyExtensions`) están hechos desde la fase 6. Falta
      revisar las condiciones de la tienda y las de Cloudflare, cambiar los textos y avisar a quien ya
      use Munkin. Los pasos, en `docs/operations.md` de `munkin-services`
- [ ] Linux y macOS, que reutilizan todo salvo el empaquetado

## 7. Decisiones pendientes

1. **Vídeo con DRM** (Netflix, Spotify). Decidido el 2026-12-29: Widevine se queda, sin la firma VMP, que
   prueba que el navegador es de confianza. Los servicios que la exigen fallarán. Helium firma con EVS, de
   castLabs, que es gratis solo para las compilaciones oficiales de su Electron. Para un navegador propio
   piden una certificación de pago (3PL), según
   [su documentación](https://github.com/castlabs/electron-releases/wiki/EVS). Queda por decidir si se pide
   al publicar. No usar la cuenta gratuita sin que castLabs lo acepte por escrito.
2. **Firma de Windows.** Sin certificado, SmartScreen avisará al instalar. Solo importa al publicar.
3. **Marca y dominio.** Antes de publicar, comprobar que ni el nombre ni el logo se parecen demasiado
   a otros. El nombre se acerca a *Munchkin*, que es marca de productos para bebés, un juego de cartas
   y las bolitas de dona de Dunkin'. Registrar también un dominio: `munkin.app`, `.dev`, `.link` e
   `.ink` estaban sin registrar el 2026-12-28.
4. **Dónde compilar las releases.** Los runners gratuitos cortan a las 6 horas; Helium usa unos
   patrocinados y divide la compilación en etapas. Al principio, en local.

## 8. Licencia

Helium es GPL-3.0, así que **Munkin también lo es** y el código de lo que publiquemos debe ser
público. Los contenedores vienen de Brave (MPL-2.0) y conservan sus cabeceras. El nombre y los
logos de Helium no se usan en nada que publiquemos.

Si algún arreglo sirve a Helium, conviene enviarlo: es un parche menos que mantener. Su guía
prohíbe las descripciones de issues y PR escritas con IA, así que esas las escribe una persona.

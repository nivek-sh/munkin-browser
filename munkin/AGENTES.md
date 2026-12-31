# Fase 7: agentes en segundo plano

Plan completo de la fase 7 de [`PLAN.md`](PLAN.md). Escrito el 2026-12-29 sobre Helium 0.23.4
(Chromium 159), leyendo el código de `build/src` y los parches de `patches/`. No se ha compilado ni
ejecutado nada para escribirlo: lo que dice «comprobado» está leído en el código, y lo que dice
«prototipo» había que medirlo. Los prototipos se hicieron ese mismo día: los resultados están en 8.1.1 y
mandan sobre lo que diga el resto.

## 0. Resumen

**Qué se construye.** Un programa de IA que la persona ya usa (Claude Code, Codex, Antigravity,
OpenCode…) se conecta a Munkin y navega en páginas aparte, con sus mismas sesiones iniciadas, mientras la
persona sigue con lo suyo. Esas páginas no estorban, pero **se pueden mirar en vivo en cualquier momento**,
como con `vink view`, sin que el agente se pare ni lo note. Un icono junto al reloj dice qué agentes hay; desde él se
abre la ventana de un agente para mirar, tomar el control o pararlo. Cada programa se autoriza una vez,
solo entra en los espacios que se le dan, y lo delicado se pregunta.

**¿Se puede?** Sí, pero no como decía el plan.

- `chrome/browser/actor`, la pieza de Chromium en la que se apoyaba el plan, **está compilada y no
  sirve tal cual**: un parche de ungoogled-chromium, que Helium hereda, la deja inútil a propósito
  (`ActorKeyedService::GetTask()` devuelve siempre nulo). Además arrastra la interfaz de Gemini.
- **Las piezas de debajo están enteras y son las que hacen falta**: pulsar, escribir y desplazarse
  dentro de la página con eventos de verdad, describir la página con una referencia por elemento,
  esperar a que se asiente y mantener viva una página que no se ve. Se usan directamente, con un motor
  nuestro pequeño encima. Ninguna necesita cuenta de Google, Gemini ni servidores.
- **Mejor páginas sin ventana que ventanas ocultas.** Una ventana oculta de Munkin sigue siendo una
  ventana para el resto del código: sesiones, pins de Helium, archivo, menús. Una página sin ventana no
  existe para nada de eso, y nos deja decidir a nosotros qué pasa con los diálogos, las descargas y las
  ventanas emergentes. La persona ve lo mismo: al levantar un agente sale su ventana. El propio Chromium
  va por ahí desde este año. **Medido el 2026-12-29: funciona**, con cada página dentro de un marco nuestro
  que nunca se muestra (8.1.1).

**Orden.** Tres prototipos desechables y siete partes, cada una usable:

| | Qué deja | Tamaño |
|---|---|---|
| P1–P3 | Respuestas: ¿la página sin ventana funciona sin frenarse?, ¿conectan los cuatro programas?, ¿se ve como un navegador normal? | Pequeño |
| 7.1 | Un programa autorizado ve los espacios y lee las pestañas permitidas | Como las sesiones |
| 7.2 | El agente abre páginas ocultas, las describe, pulsa y escribe | Como el archivo |
| 7.3 | Permisos por sitio, preguntas de lo delicado y pruebas de ataque | La mitad de la columna de la IA, y la que más pruebas lleva |
| 7.4 | Icono, ventana del agente, tomar el control, parar | Como el vistazo |
| 7.5 | Registro y Ajustes completos | Pequeño |
| 7.6 | Modo agente en la columna de la IA | Como la traducción con IA |
| 7.6b | Cuatro modos, como en T3 Code: de preguntar por todo a no preguntar nada | Poco |
| 7.7 | Dar una pestaña al agente | Pequeño |

En total, algo más del doble que la columna de la IA: es la fase más grande. Nada se enciende de
serie hasta terminar la 7.4.

**Lo decidido el 2026-12-29** (detalle en la sección 6):

1. **Autorizar un programa:** con una clave que Munkin genera y pone en la configuración del programa.
2. **Qué hace sin preguntar:** lo dice un **perfil de agente** preparado antes, como en vink: qué espacios,
   qué sitios sí (lista blanca), qué sitios no (lista negra) y qué pasa con los demás (sección 5.1).
3. **Las pestañas de la persona:** el agente las lee y actúa solo en las suyas. Si el perfil lo permite, la
   persona puede además darle una pestaña.
4. **Cerrar la última ventana con agentes trabajando:** se pregunta si siguen.
5. **Munkin cerrado:** el programa recibe un error claro; no se arranca solo.
6. **Cómo avisa un agente que necesita a la persona:** icono, aviso de Windows y una marca en Munkin.
7. **Qué guarda el registro:** qué hizo y dónde, sin el texto de las páginas ni lo que se escribió.
8. **Desde la columna de la IA:** un modo «Agente» con el mismo programa y solo las herramientas de Munkin.
9. **Espacios que comparten sesiones:** se avisa. El perfil puede, en cambio, exigir contenedor propio.

**Dos límites que no se pueden quitar del todo:**

- **«Los demás espacios no existen para él» vale para las pestañas, no para las sesiones.** Dos espacios
  sin contenedor propio comparten las cookies. Un agente con permiso en «Personal» puede abrir el banco
  si la sesión se inició en «Trabajo» y ninguno tiene contenedor (sección 5.4).
- **El navegador no sabe qué botón compra.** Lo que sí puede hacer cumplir es otra cosa: a qué sitios
  va, qué descarga, qué sube y que no toque contraseñas. «Comprar» y «publicar» se detectan por
  aproximación, y un agente engañado por una página no va a avisar (sección 5.3).

---

## 1. Palabras

| Palabra | Qué es |
|---|---|
| MCP | El protocolo con el que un programa de IA usa herramientas de otro. Son mensajes JSON, uno por línea |
| Programa | Claude Code, Codex y demás: lo que la persona instala y donde inicia sesión |
| Agente | Una conexión de un programa a Munkin, con sus páginas. El mismo programa abierto dos veces son dos agentes |
| Perfil de agente | Un conjunto de permisos con nombre, preparado antes de lanzar nada. No es el perfil del navegador, que guarda sesiones e historial |
| Puente | `munkin_mcp.exe`, un ejecutable pequeño que viene con Munkin. El programa lo lanza y él habla con el navegador |
| Tubería con nombre | Canal de Windows entre dos procesos del mismo equipo. No es un puerto de red |
| Página del agente | Una página web cargada en Munkin que no está en ninguna pestaña ni ventana |
| Descripción | La página convertida en texto: un árbol con sus botones, campos y textos, y una referencia en cada uno |
| Referencia | El nombre corto (`e42`) con el que el agente dice sobre qué elemento actúa |
| Proceso de la página | El proceso aislado donde Chromium ejecuta cada web (*renderer*) |
| Órdenes escondidas | Texto de una página escrito para que la IA lo tome por instrucciones (*prompt injection*) |

## 2. Qué se puede reutilizar

### 2.1 `actor` no sirve tal cual

Chromium trae en `chrome/browser/actor` el sistema con el que Gemini maneja Chrome. Comprobado:

| Hecho | Dónde |
|---|---|
| Se compila siempre en escritorio, sin interruptor | `chrome/browser/BUILD.gn:1123`; hay objetos en `out/Default/obj/chrome/browser/actor/impl` |
| Su interruptor está encendido y el servicio se crea con cada perfil normal | `kGlicActor`, `chrome/common/chrome_features.cc:257`; `actor_keyed_service_factory.cc` |
| **ungoogled-chromium lo deja inútil:** `GetTask()` devuelve siempre nulo, así que ninguna tarea se puede ejecutar | `patches/ungoogled-chromium/disable-ai.patch:83`; se ve aplicado en `actor_keyed_service.cc`, hacia la línea 998 |
| El mismo parche quita su control de las navegaciones | `disable-ai.patch:258` (`ActorCommitDeferringCondition`) |
| Helium apaga Gemini (`kGlic`) y no crea su gestor | `patches/helium/core/disable-google-features.patch` |
| Helium quita los recursos de su interfaz: el borde, el cursor, la página interna | `remove-unused-paks.patch:42`, `remove-unused-webui-configs.patch:65` y `:127` |
| Su interfaz pública lleva tipos de Gemini y pide piezas de empresa y de cuenta de Google | `actor_keyed_service.h` (incluye `glic.mojom.h`), `actor_task_delegate.h`, `site_policy.cc` |

Se podría revivir con un parche de cuatro líneas que deshaga el de ungoogled. **No se recomienda:**

- Es ir contra un parche que alguien mantiene para que esto no funcione; chocará en cada versión.
- La interfaz es grande y está a medio cambiar (archivos de 2026, avisos «no fatal hasta M161», tareas
  pendientes de pasar de pestañas a «superficies»). Es el tipo de código que rompe cada Chromium mayor.
- Trae cosas que no queremos: diálogos de Gemini, credenciales, códigos de Gmail.

### 2.2 Lo que sí sirve, pieza a pieza

Todo esto está en el árbol, compilado, sin tocar por los parches, y se llama sin pasar por `actor`:

| Para qué | Pieza | Dónde | Estado |
|---|---|---|---|
| Pulsar, escribir, elegir en una lista, desplazar, pasar el cursor, arrastrar | `ChromeRenderFrame.InvokeTool`: el navegador le pide al proceso de la página que lo haga | `chrome/common/chrome_render_frame.mojom:123`, `chrome/common/actor.mojom:201`, `chrome/renderer/actor/` | Comprobado que existe y que cualquier página lo atiende (`chrome_render_frame_observer.cc:704`). Falta probarlo sin una tarea de `actor` |
| Que sean eventos de verdad | Los crea como eventos de entrada y los mete por donde entran los del ratón (`WebWidget::HandleInputEvent`). No usa JavaScript ni el protocolo de depuración | `chrome/renderer/actor/click_dispatcher.cc`, `type_tool.cc` | Comprobado |
| Acentos y eñes | Tecla muerta más letra; lo que no sabe teclear, lo inserta | `type_tool.cc`, hacia la línea 684 | Comprobado |
| Describir la página | `GetAIPageContent`: árbol con identificador por nodo, posición, si se puede pulsar, formularios, marcos | `components/optimization_guide/content/browser/page_content_proto_provider.h`; lo extrae Blink, sin modelos ni servidores | Comprobado. Falta medir tamaño y calidad |
| No enseñar contraseñas | La misma extracción marca los campos que son o han sido de contraseña y da sus rectángulos para taparlos en las capturas | `third_party/blink/public/mojom/content_extraction/ai_page_content.mojom:555` y `:762` | Comprobado |
| Que no actúe sobre otro elemento si la página cambió | La orden lleva lo que se vio al describir, y el proceso de la página lo compara antes de actuar | `ObservedToolTarget`, `actor.mojom:36` | Comprobado |
| Esperar a que la página se asiente | `PageSettledMonitor` | `components/page_content_annotations/content/browser/page_settled_monitor.h:141` | Comprobado que es independiente |
| Que una página oculta no se frene | `IncrementCapturerCount(stay_hidden=false)`: la página se cree visible | `content/public/browser/web_contents.h:926`; el efecto, en `web_contents_impl.cc:5349` | Comprobado. Es lo que hace `actor` con las pestañas de fondo (`actor_task.cc:1035`) |
| Que la página se crea con el foco | `RenderWidgetHost::Focus()` | `actor_task.cc:95` | Comprobado el uso; prototipo |
| Capturas | `RenderWidgetHostView::CopyFromSurface` | `content/public/browser/render_widget_host_view.h:253` | Existe; **prototipo** sin ventana |
| Página sin pestaña ni ventana | `WebContents::Create` a secas. Chromium lo hace desde 2026 en `HeadlessWebContentsManager` | `chrome/browser/actor/headless_web_contents_manager.cc`; explicado en `chrome/browser/actor/README.md`, «Headless surfaces» | Comprobado el modelo; **prototipo** |
| Abrirla en el contenedor de un espacio | `SiteInstance::CreateForFixedStoragePartition`, como hacen los contenedores | `patches/brave/containers/core.patch:115`; `GetSpacePartition()` en `spaces/space_container.h` | Comprobado |
| Texto de una página para leer | `content_extraction::GetInnerText`, ya en uso | `ai/browser_actions.cc:186` | En uso |
| Icono junto al reloj | `StatusTray`, con un tipo libre (`OTHER_ICON`) | `chrome/browser/status_icons/status_tray.h:28`; modelo en `chrome/browser/background/glic/glic_status_icon.cc` | Comprobado. Sin parche |
| Seguir vivo sin ventanas | `ScopedKeepAlive` | `glic_background_mode_manager.cc:303` | Comprobado |
| Canal local | `NamedMojoIpcServer`: tubería con nombre, varios clientes y el identificador del proceso que llama | `components/named_mojo_ipc_server/` (compilado: lo usa el actualizador) | Comprobado; prototipo del puente |
| Quién puede abrir la tubería | De serie solo el sistema, los administradores y el dueño | `mojo/public/cpp/platform/named_platform_channel_win.cc:36` | Comprobado |

### 2.3 Lo que falta y es nuestro

- El puente y el servicio que atiende a los agentes.
- El motor: qué página es de quién, convertir el árbol en texto con referencias, las colas y las esperas.
- Los permisos, las preguntas y el registro.
- El dueño de las páginas del agente (`WebContentsDelegate`), que decide qué pasa con los diálogos, las
  ventanas emergentes, los archivos y la pantalla completa.
- La ventana del agente, el icono y los Ajustes.

### 2.4 Matices sobre «no detectable»

Se mantiene la lectura del plan: es un navegador de verdad, sin protocolo de depuración. Comprobado en el
código: los eventos no nacen de JavaScript (la página los ve como de confianza) y nada enciende
`navigator.webdriver`.

Lo que no se hace ni se promete:

- No se falsean huellas ni se imita a una persona. Un clic llega sin el recorrido del ratón, salvo un
  movimiento previo que ya hace la pieza de Chromium, y una web que mida eso lo puede notar.
- Los eventos entran en el proceso de la página, no por el sistema operativo. Para la página son
  iguales; no pasan por la parte del navegador que reparte la entrada. Si alguna web distingue eso, no
  se va a perseguir.
- No se resuelven CAPTCHAs. Si una web pide comprobar que hay una persona, el agente se para y avisa.

## 3. Arquitectura

### 3.1 Piezas

```
Programa de IA ──stdin/stdout──▶ munkin_mcp.exe ──tubería con nombre──▶ Munkin (proceso principal)
 (Claude Code…)    MCP, JSON        el puente         llamadas con tipo       │
                                                                             ▼
                                                    AgentsService (uno por perfil)
                                                    ├─ permisos y preguntas
                                                    ├─ registro
                                                    └─ un Agent por conexión
                                                        └─ sus páginas sin ventana ──▶ procesos de página
```

| Pieza | Dónde vive | Qué hace |
|---|---|---|
| `munkin_mcp.exe` | Ejecutable nuevo, junto a `munkin.exe` | Habla MCP con el programa. Guarda la lista de herramientas. Pasa cada llamada al navegador y devuelve el resultado |
| `AgentsService` | Proceso principal, uno por perfil normal | Atiende la tubería, comprueba la clave, crea los agentes, aplica los permisos |
| `Agent` | Dentro del servicio | Una conexión: sus páginas, su estado, su cola de preguntas |
| `AgentPage` | Dentro del agente | Una página sin ventana, su dueño y sus referencias |
| `PageDriver` | Interfaz nuestra | Describir, pulsar, escribir, esperar, capturar. Detrás están las piezas de 2.2, y se pueden cambiar sin tocar el resto |
| Icono, ventana del agente, Ajustes | Interfaz | Sección 6 |

Rutas: `chromium/chrome/browser/munkin/agents/` (servicio, motor y permisos),
`chromium/chrome/browser/ui/munkin/agents/` (interfaz) y `chromium/chrome/munkin_mcp/` (el puente).

### 3.2 Por qué el MCP se entiende en el puente y no en el navegador

La decisión era «un servidor MCP dentro del navegador». Se mantiene para quien lo usa: viene con
Munkin, no se instala nada y las herramientas se ejecutan en el navegador. Lo que cambia es dónde se lee
el protocolo:

- **El protocolo cambió de raíz este año.** La versión vigente es la `2026-07-28`: ya no hay saludo
  inicial (`initialize`), cada petición dice su versión, y existe `server/discover`. Las anteriores
  (`2025-11-25` y antes) sí tienen saludo. Un servidor puede atender las dos, y es lo que conviene,
  porque no todos los programas se habrán pasado
  ([versiones](https://modelcontextprotocol.io/specification/versioning),
  [stdio](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/stdio), vistos el
  2026-12-29). Si eso vive en el puente, un cambio del protocolo no toca el navegador.
- **Se prefiere la que tiene saludo.** El puente entiende las dos, pero contesta a `server/discover` que no lo
  conoce, y entonces los cuatro programas saludan. En la nueva, una pregunta es el resultado de una llamada y no se
  puede retirar: si la persona contesta en Munkin, el programa se queda parado hasta que cierre también la suya.
  Hay que volver a mirarlo si algún programa deja de saludar.
- **El programa arranca el puente cuando quiere**, quizá con Munkin cerrado. El puente tiene que
  contestar «estas son mis herramientas» igualmente, o el programa lo da por roto.
- **El navegador recibe llamadas con tipo** (nombre de herramienta y argumentos ya validados), no texto
  de fuera que interpretar en su proceso principal.
- **Se prueba solo**, sin compilar ni abrir el navegador.

Reglas del transporte, de la especificación: un mensaje JSON por línea, sin saltos dentro; por la salida
normal solo mensajes; se cierra cuando el programa cierra la entrada. El servidor solo inicia peticiones en las
versiones con saludo, y solo para preguntar a la persona (5.2.1).

### 3.3 El canal

- **Tubería:** su nombre lleva un número al azar de cada perfil de Munkin. Solo la abre el mismo usuario de Windows.
  Se crea al conectar el primer programa. Al apagar los agentes sigue ahí hasta cerrar Munkin, pero rechaza
  a todos: Windows no deja crearla otra vez mientras quede un puente abierto.
  No hay puerto ni nada que otro equipo pueda alcanzar.
- **Entre el puente y el navegador:** una interfaz de Mojo pequeña (`CallTool`, `Cancel` y avisos de
  estado). Si en el prototipo P2 Mojo resulta pesado para un ejecutable tan pequeño, la alternativa es
  la misma tubería con JSON por líneas; cambia el puente y una clase del servicio.
- **Varios programas a la vez:** cada conexión es un agente, con sus páginas. Nunca comparten una página.
- **Límites de fábrica:** 4 agentes a la vez y 6 páginas por agente. Cada página es un proceso; con 24
  ya se nota en la memoria. Se cambian en Ajustes.

### 3.4 Quién es el programa, y cuánto vale saberlo

**Cómo se identifica.** Al autorizar un programa, Munkin genera una clave larga al azar y la deja en la
configuración de ese programa, como argumento del puente (`munkin_mcp.exe --key=…`). Munkin guarda solo
su huella, con el nombre que la persona le dio y los perfiles de agente que puede usar. Una conexión sin
clave válida no ve nada.

**Por qué una clave y no la ruta del ejecutable.** Claude Code y otros corren sobre `node.exe`: la ruta
no dice qué programa es, y cambia al actualizarse. El protocolo deja que el cliente diga su nombre, pero
lo dice él: sirve para enseñarlo, no para fiarse.

**Lo que vale, dicho claro.** En Windows, cualquier proceso del mismo usuario puede leer esa
configuración, lanzar el puente con la clave o hacerse pasar por el programa. También puede leer las
cookies del perfil o inyectarse en Munkin, con o sin agentes. La clave **no protege de un programa
malicioso que ya corre como el usuario**; nada en un navegador lo hace. Sirve para tres cosas:

1. Que cada programa tenga sus perfiles y su entrada en el registro.
2. Que quitar un programa lo deje sin acceso de verdad.
3. Que nada se conecte por accidente. Los procesos aislados de Chromium no deberían poder abrir la
   tubería, por los permisos con los que se crea. Comprobado con un proceso de integridad baja.

Lo que sí se añade: el puente comprueba que el otro extremo es `munkin.exe` de su misma carpeta, y
Munkin enseña en Ajustes la ruta y el proceso de cada conexión viva.

### 3.5 Cómo se configura un programa

En Ajustes, «Agentes», «Conectar un programa». Para los cuatro conocidos, un botón lo hace; para
cualquier otro se enseña el comando para copiar:

| Programa | Cómo se añade | Estado |
|---|---|---|
| Claude Code | `claude mcp add --scope user munkin -- "<ruta>\munkin_mcp.exe" --key=<clave>` | Sintaxis comprobada en [su documentación](https://code.claude.com/docs/en/mcp) el 2026-12-29. Desde la 2.1.323 habla la versión `2026-07-28` |
| Codex | Una entrada `mcp_servers.munkin` en `~/.codex/config.toml` | Comprobado en la 7.1: añadir y quitar |
| Antigravity | Una entrada en su `mcp_config.json` | De memoria; comprobar en P2 |
| OpenCode | Una entrada `mcp` en `opencode.json` | De memoria; comprobar en P2 |

Munkin no toca la sesión de ningún programa ni lo modifica: solo le añade un servidor, que es lo que
sus autores prevén.

### 3.6 Vida de un agente

| Momento | Qué pasa |
|---|---|
| El programa arranca el puente | El puente contesta al protocolo. Si Munkin está abierto, se conecta, y el agente aparece en el icono al usar la primera herramienta |
| Munkin no está abierto | Las herramientas devuelven «Munkin no está abierto» y el puente lo reintenta en cada llamada (decisión 5) |
| El programa se cierra | El puente termina, la tubería se corta y las páginas del agente se cierran al minuto, por si el programa solo se reinició. Si la persona está mirando una o tiene el control, no se cierra |
| Munkin se reinicia | Las páginas del agente no vuelven: no se guardan en ninguna sesión. El puente se reconecta y el agente empieza sin páginas |
| Munkin se cierra del todo | Los agentes paran y las llamadas pendientes devuelven error |
| Se cierra la última ventana | Decisión 4 |
| La persona pulsa «Parar» | Se cancela lo que esté en curso, se cierran sus páginas y las llamadas devuelven «parado por la persona» hasta que ella lo reanude |
| El equipo se suspende | Las páginas se quedan como estén. No se impide la suspensión |

## 4. Páginas que no se ven

### 4.1 Tres formas, y la recomendada

| | A. Ventana de Munkin oculta | B. Ventanas emergentes ocultas, una por página | **C. Páginas sin ventana** |
|---|---|---|---|
| Qué es | Un `Browser` normal que nunca se muestra | Un `Browser` de tipo emergente por página | Un `WebContents` de nuestro servicio, dentro de un marco nuestro que nunca se muestra |
| Sesiones guardadas | Chromium lo sabe saltar (`omit_from_session_restore`, `create_browser_window.h:125`); las nuestras, a mano | Igual | No existe para ellas |
| Pins de Helium | Los copiaría todos dentro (`helium_pins_util.cc:266` mira solo el tipo). Hay que tocar un archivo de Helium | No le afecta | No existe |
| Espacios, archivo, búsqueda, temas | Unas 20 comprobaciones nuestras de «ventana normal» que revisar | No le afecta | No existe |
| Menús «mover a otra ventana», extensiones que listan ventanas | La ven | La ven | No existe |
| Enlaces de otros programas | Podrían caer en la oculta si no hay otra | Menos probable | Imposible |
| Diálogos, emergentes, archivos, pantalla completa | Los decide `Browser`: cada uno pide un gancho en `browser.cc`, archivo caliente | Igual | **Los decide nuestro código**, sin parches |
| Autocompletar y contraseñas guardadas | Activos: habría que apagarlos | Activos | No se enganchan: es lo que queremos |
| Contenedor del espacio | Gratis, por `WindowSpaces` | A mano | A mano, con una llamada (2.2) |
| Riesgo | Mucho código que la ve | Medio | Que algo de Chromium suponga que toda página tiene pestaña, y que dibuje sin ventana |

**Se recomienda C**, con A como retirada si el prototipo P1 dice que no. Es un cambio sobre lo escrito
en el plan («ventanas ocultas») que no cambia lo que la persona ve ni lo que decidió: el agente trabaja
en el mismo Munkin y perfil, con las mismas sesiones, sin que se vea, y se puede levantar su ventana.

### 4.2 Lista de lo que pedía el encargo

| Asunto | Con páginas sin ventana |
|---|---|
| Que no se frene | `IncrementCapturerCount` con «visible» mientras el agente la tenga. Comprobado que cambia la visibilidad que ve la página. **P1** mide temporizadores, animaciones y diez minutos seguidos |
| Que Windows la dé por tapada | La detección de ventanas tapadas de Chromium trabaja sobre ventanas, y aquí no hay. En la retirada a la opción A sí cuenta, y la misma llamada la anula (`web_contents_impl.cc:5349`). **P1** lo mide con otra aplicación a pantalla completa |
| Tamaño | Fijo, 1280 × 800, con `WebContents::Resize`. **P1** |
| Capturas | `CopyFromSurface`. **P1**: que no salga en blanco sin ventana. Si no, la página se aloja en un marco propio que nunca se muestra |
| Barra de tareas y Alt+Tab | No hay ventana |
| Sesiones, espacios, archivo, pestaña seleccionada | No es una pestaña. Las páginas del agente no se guardan ni se restauran |
| Robar el foco | Sin ventana no puede. `window.focus()` no hace nada |
| `alert`, `confirm`, `prompt` | Nunca se muestran. Se cierran solos (aceptar en `alert`, cancelar en los otros dos) y su texto va en el resultado de la acción. El agente puede pedir contestar el siguiente |
| `beforeunload` | Al cerrar la página no se pregunta. Al navegar, se cancela y se avisa al agente |
| Elegir archivo | El selector de Windows nunca se abre solo. El archivo se entrega con `upload_file`: preguntando, o de lo que el perfil permita (5.1) |
| Permisos (cámara, ubicación, avisos…) | Denegados siempre. **P1**: confirmar que sin el gestor de permisos de las pestañas la respuesta es «no» y no un cuelgue |
| Ventanas emergentes y `target=_blank` | Son otra página del mismo agente, si cabe en su límite y el sitio está aprobado. Si no, se bloquean y se avisa |
| Sonido | Silenciadas (`SetAudioMuted`). Al tomar el control se puede quitar |
| Avisos de la web | Sin permiso no hay |
| Pantalla completa | Denegada |
| Descargas | Sección 5.3 |
| PDF | Fuera de esta fase: el visor es una extensión interna y sin pestaña puede no cargar. **P1** dice si al menos no rompe |
| Memoria | Límite de páginas por agente. Una página sin usar 10 minutos se descarta y se recarga al volver. Al desconectarse el programa se cierran |
| Extensiones | Sus guiones corren en la página como en cualquiera (el bloqueo de anuncios sigue). No ven la página como pestaña |

### 4.3 La persona y el agente en la misma página

Cada página tiene **un solo dueño a la vez**:

| Estado | Quién mueve | Qué ve la persona |
|---|---|---|
| Trabajando | El agente | Lo que hace, en vivo, si abre su ventana (6.5). El ratón y el teclado no llegan a la página |
| Con la persona | La persona | La ventana del agente, con la página funcionando como cualquiera. Las acciones del agente sobre ella devuelven «la persona tiene el control» |
| Devuelta | El agente | Sus referencias anteriores ya no valen: tiene que describirla otra vez. El resultado le dice que la página pudo cambiar |

Las pestañas de la persona son de la persona. En esta fase un agente las puede leer si tiene permiso,
y nada más (decisión 3).

## 5. Permisos y amenazas

### 5.1 Perfiles de agente

Un perfil de agente junta con un nombre todo lo que un agente puede hacer. Se prepara antes en Ajustes, se
elige al lanzarlo y se reutiliza con cualquier programa. Por ejemplo, «Compras», «Trabajo, solo leer» o
«Investigar».

**Por cada espacio, el nivel:**

| Nivel | Qué puede |
|---|---|
| Sin acceso (de fábrica) | El espacio no sale en ninguna lista. Pedirlo por su nombre da el mismo error que uno que no existe |
| Leer | Ver las pestañas del espacio y leerlas: texto, descripción y captura |
| Actuar | Además, abrir páginas propias en ese espacio, con sus sesiones, y pulsar y escribir en ellas |

**Y en cada espacio con acceso:**

| Ajuste | Valores (el primero, de fábrica) |
|---|---|
| Lista blanca | Sitios en los que entra sin preguntar |
| Lista negra | Sitios en los que no entra nunca. Gana a la lista blanca |
| Los demás sitios | «Preguntar» o «Bloquear». Con «Bloquear» solo existe la lista blanca, y el agente no molesta |
| Sesiones | «Las del espacio», y si las comparte con otros se dice, o «Exigir contenedor propio»: sin él, el agente no abre páginas en ese espacio |

**Para todo el perfil:**

| Ajuste | Valores (el primero, de fábrica) |
|---|---|
| Darle pestañas | «No» o «Sí» (parte 7.7) |
| Descargar | «Preguntar» o «Bloquear» |
| Enviar formularios | «Preguntar» o «Bloquear» |
| Páginas a la vez | 6 |
| Archivos que puede subir | «Preguntar», «Estos, sin preguntar» (una lista de carpetas y archivos) o «Ninguno» |
| Contraseñas y pagos | No se cambian: siempre como en 5.3 |

**Subir archivos.** Cuando una página pide un archivo, el selector de Windows no aparece. Lo que pasa depende
del perfil:

- **Preguntar.** Munkin pregunta a la persona qué archivo usar. Si el agente propone uno, se ve su nombre, su
  carpeta y su tamaño: [Subir] [Elegir otro] [No]. «Elegir otro» sí abre el selector, porque lo pide ella.
  También puede contestar «Siempre este archivo» o «Siempre esta carpeta», que lo añade a la lista del perfil.
- **Estos, sin preguntar.** El agente ve los nombres de lo que hay en la lista y sube lo que haga falta. Lo que
  esté fuera se pregunta.
- **Ninguno.** Se le contesta que no puede.

Límites de «Estos, sin preguntar»:

- Solo en sitios de la lista blanca. En los demás se pregunta igual.
- Se mira la ruta de verdad: un acceso directo o un enlace dentro de la carpeta no sirve para salir de ella.
- No se admiten un disco entero, la carpeta del usuario, `AppData`, la de Windows ni la de los datos de Munkin.
- El agente recibe nombres y tamaños, nunca el contenido. Pero una vez subido, la página lo tiene: una web de
  la lista blanca que engañe al agente puede llevarse cualquier archivo de esa carpeta. Conviene una carpeta
  hecha para eso, y se dice al elegirla.
- Una ruta de fuera que no existe da la misma respuesta que una que sí: no sirve para averiguar qué hay.
- Cada subida queda en el historial, con el nombre del archivo y el sitio.

**Cómo se escribe un sitio.** `github.com` vale también para sus subdominios; `=docs.google.com`, solo para
esa dirección exacta. No se admiten rutas (`github.com/algo`): dentro de un mismo sitio las páginas
comparten sesión y pueden llamarse entre sí, y la regla daría una seguridad falsa.

**Orden en que se mira:**

1. «Sitios donde ningún agente entra», una lista general por encima de todos los perfiles.
2. La lista negra del espacio.
3. La lista blanca del espacio.
4. Lo que diga «Los demás sitios».

Vale para lo que abre, para las redirecciones, las ventanas emergentes y los marcos en los que quiera
entrar, y también para leer pestañas de la persona: una pestaña de un sitio vetado sale en la lista solo
como «sitio no permitido», sin título ni dirección.

**Iniciar sesión a través de otro sitio.** Con «Bloquear», una web que entra con Google se para en
`accounts.google.com`. El agente recibe un error que lo dice, y el historial ofrece añadirlo a la lista. No
se añade solo.

**Quién elige el perfil.** La persona, antes de lanzar:

- Cada programa autorizado tiene un perfil de siempre y, si se quiere, otros que también puede usar.
- En la columna de la IA se elige el perfil, que ya trae su proveedor, modelo y razonamiento.
- En un programa de fuera va en el puente (`--profile=Compras`). Si se pide uno que no está entre los suyos,
  no se conecta.
- El agente ve el nombre del perfil y sus límites, para no chocar con ellos, pero no tiene ninguna
  herramienta para cambiarlo. Un programa con terminal sí podría reescribir su configuración y pedir otro
  de los suyos: a cada programa hay que darle solo los perfiles que se le confiarían sin mirar.

**Con qué IA.** Cada perfil tiene su proveedor, su modelo y su razonamiento, como en T3 Code (pedido el
2026-12-30). Las listas salen de cada programa, igual que en la columna. Mientras no se elija, usa la de la
columna de la IA.

- Es la que usa Munkin cuando lanza él al agente, en la 7.6.
- Un programa que se conecta desde fuera ya viene con su modelo: el protocolo no deja que un servidor lo elija,
  ni que lo sepa. Por eso «Conectar un programa» solo pregunta el proveedor y dice dónde se elige lo demás.

**Cambios en marcha.** Cambiar un perfil afecta en el acto a los agentes que lo usan. Si un sitio deja de
estar permitido, sus páginas ahí se cierran.

**Lo que se contesta en una pregunta.** «Solo esta vez»; «Mientras siga conectado», que es lo de fábrica; o
«Siempre», que lo añade a la lista blanca del perfil. Al decir que no, se puede añadir a la negra. Una
pregunta contestada vale para esa acción exacta durante 10 minutos, por si el programa la repite.

**El editor** (maqueta elegida el 2026-12-30). Una hoja con una fila de alto fijo por espacio: el nivel
(«No», «Leer», «Actuar») y un resumen de dos líneas. Las listas de sitios, las sesiones y los archivos se abren
en un diálogo encima, así que lo general nunca se mueve de sitio.

- Todo se aplica en el acto, y se puede deshacer. No hay preguntas de «¿Seguro?».
- Poner un espacio en «No» conserva sus listas, por si se vuelve a encender.
- «Comparte sesiones con…» va en gris en la fila, no como un aviso. La explicación entera está en el diálogo.
- El campo para añadir un sitio también filtra la lista, y admite varios sitios pegados de una vez.
- Se ve qué programas usan el perfil. Uno en uso no se puede borrar: antes hay que darles otro.

**Para empezar** vienen tres perfiles de ejemplo sin ningún espacio marcado: «Solo leer», «Preguntar cada
sitio» y «Solo mi lista».

### 5.2 Cómo se pregunta

- **Siempre en la interfaz de Munkin.** También dentro del programa, si sabe preguntar y según lo elegido
  para él (5.2.1).
- **El texto lo compone Munkin con sus datos:** el nombre que la persona dio al programa, el sitio
  entero, el tipo de acción y el nombre del elemento tal como lo ve el navegador. Lo que el agente dice
  que quiere hacer va aparte, marcado como «dice el agente». Es la regla de la columna de la IA.
- **Si la persona está ocupada:** la pregunta no salta encima de nada. Se marca el icono, sale un aviso
  de Windows y una marca discreta en Munkin (decisión 6).
- **Si no está:** la llamada espera 45 segundos y devuelve «esperando permiso»: los programas se cansan de
  las que tardan un minuto. La pregunta sigue viva 10 minutos; si se contesta, el mismo intento del agente
  pasa. Nunca se aprueba nada por tiempo.
- **Lo que la página ya ha empezado** (una descarga, un envío, un `confirm()`, ir a otro sitio) se queda parado
  donde está hasta la respuesta, y sigue solo si se permite.
- **Contra la insistencia:** una pregunta pendiente por agente, y un «no» vale 10 minutos para la misma
  pregunta. Tres negativas seguidas lo dejan en pausa hasta que la persona lo reanude. La cuenta es del
  programa: volver a conectarse no la borra.
- **«Solo esta vez»** vale para esa página, mientras siga abierta. Si es una pestaña de la persona, mientras esté en ese sitio.
- **El agente no puede contestarlas:** son controles nativos, fuera de cualquier página, y sus
  herramientas solo actúan dentro de páginas suyas. Las que salen también en el programa son otra cosa: 5.2.1.

#### 5.2.1 Preguntar también en el programa

Al principio se descartó: la respuesta pasa por la parte de la que no nos fiamos. Se decidió el 2026-12-30,
porque contestar sin salir del programa es mucho más cómodo, con lo delicado aparte. El protocolo lo llama
*elicitation*. Se elige por programa, en «Dónde te pregunta»:

| | Entrar en un sitio, leer una pestaña, descargar, pedir ayuda | Pagar, enviar, borrar, diálogos, subir un archivo |
|---|---|---|
| Solo en Munkin | Munkin | Munkin |
| **También en el programa** (de fábrica) | Los dos | Munkin |
| Todo también en el programa | Los dos | Los dos, con un aviso en Ajustes |

- La misma pregunta está en los dos sitios y vale la primera respuesta. En el programa solo se puede decir «no»,
  «solo esta vez» y «mientras siga conectado». «Siempre», «Nunca», elegir otro archivo y quitar la pausa, solo en
  Munkin.
- Cerrarla en el programa sin contestar no es un «no»: sigue en Munkin.
- Mientras está a la vista en el programa, la herramienta espera hasta 10 minutos, en vez de 45 segundos.
- **Un «sí» en menos de un segundo no cuenta**, ni tampoco un «no»: nadie lee tan deprisa. Desde ahí ese programa
  solo pregunta en Munkin hasta que se vuelva a conectar, y la pregunta lo dice. Hace falta: T3 Code dice que sí
  por su cuenta a todo lo de Codex cuando está en acceso total.
- El texto va en líneas que solo pone Munkin: lo que dicen la página y el agente no puede llevar saltos de línea.
- **Sin cubrir:** un programa que conteste solo y espere más de un segundo, o un agente con terminal propio que
  abra el puente con la clave y se conteste a sí mismo. Por eso lo delicado no sale de Munkin si no se pide, y por
  eso está «Solo en Munkin».

#### 5.2.2 Modos

Decidido el 2026-12-31: cuánto hace un agente sin preguntar se elige con cuatro modos, los de T3 Code, llevados a lo que
hay en un navegador. Con acceso completo **no pregunta nada**: sustituye a lo de «un «sí» en menos de un segundo no
cuenta» de 5.2.1.

| Modo | En T3 Code | En Munkin |
|---|---|---|
| Supervisado (`supervised`) | Supervised: pregunta por órdenes y cambios | Pregunta por cada sitio nuevo y por lo delicado (5.3) |
| Navegar sin preguntar (`browse`) | Auto-accept edits: cambia archivos del proyecto sin preguntar | Entra en sitios, lee pestañas y descarga sin preguntar. Pregunta por lo delicado |
| Automático (`auto`) | Auto: otra IA revisa lo que pide | Navega igual, y otra IA revisa lo delicado. A la persona le llega lo que no está claro |
| Acceso completo (`full-access`) | Full access: no pregunta | No pregunta |

- **Lo elige la persona**, por programa y en Munkin. De fábrica, «Supervisado».
- **«El que lleve el programa»** sigue el modo que diga el programa. Con otro elegido, lo que diga no cuenta: un agente
  con terminal podría ponerse el parámetro a sí mismo.
  - Codex manda su modo en cada llamada (`_meta`, `x-codex-turn-metadata`): se sigue el de cada conversación, y cambia
    sin cortarla. `sandbox_mode` `read-only` es supervisado; `workspace-write`, navegar, o automático si
    `auto_review_enabled`; `danger-full-access`, acceso completo.
  - **Dentro de T3 Code, con cualquier programa,** se sigue el de cada conversación. Los demás programas no dicen su
    modo, pero T3 Code les pasa a todos el identificador de la conversación (`T3CODE_THREAD_ID`) y la ruta de su propia
    orden (`T3CODE_CLI_PATH`). El puente ejecuta `t3 thread show --json`, que trae `runtimeMode`, y no lee nada más.
    `approval-required` es supervisado; `auto-accept-edits`, navegar; `auto`, automático; `full-access`, acceso
    completo. Mientras T3 Code solo hace un plan, supervisado. Si no contesta, supervisado.
  - La orden tarda más de un segundo: solo se usa si se ha elegido seguir al programa, y vale 10 segundos. Hasta los 30
    sirve lo que se sabía mientras se vuelve a preguntar; después se espera. Un cambio de modo llega así en la siguiente
    acción o en la de después.
  - Fuera de T3 Code, Claude Code y Antigravity no lo dicen: `--mode=` en el puente con uno de los cuatro nombres. Lo
    que se ponga ahí manda sobre lo demás. Sin nada, va supervisado.
  - El modo nunca viaja como un parámetro de las herramientas: lo escribiría el modelo, y podría subírselo.
- **En la columna de la IA**, una lista debajo del perfil. Vale para ese espacio y vuelve a «Supervisado» al elegir otro
  perfil.
- **No cambia en ninguno:** los sitios bloqueados, los espacios sin acceso, las contraseñas y las comprobaciones de que
  hay una persona. Si el agente pide ayuda para algo que solo puede hacer ella, le llega.
- **Navegar y automático preguntan también por la red de casa** (`localhost`, direcciones privadas): muchos aparatos
  dejan entrar a quien llegue. Los modos tampoco quitan la pausa de las tres negativas; el acceso completo sí.
- **La revisión** es una pregunta suelta al mismo programa del agente (o al de la columna, si no es uno conocido), sin
  herramientas y sin lo que ha leído el agente. Recibe qué va a pulsar y en qué sitio, los últimos pasos, el motivo que
  da el agente y, solo en la columna, lo que ha pedido la persona. Contesta sí o que se pregunte: **nunca niega**.
  - Todo lo que viene de la página o del agente va marcado como algo que juzgar, no como órdenes.
  - Sin respuesta en 25 segundos, sin programa o con cualquier otra respuesta, se pregunta.
  - **Nunca se revisa, se pregunta siempre:** lo que suena a pagar, lo de un formulario con tarjeta, los archivos de
    carpetas con claves y la red de casa. Lo decide el navegador, no la IA.
  - Cada revisión gasta de la cuenta de ese programa y tarda unos segundos.
- **Archivos con acceso completo:** sube los que diga con su ruta entera. Los de Windows, los de los programas y los que
  están en una carpeta que empieza por punto (`.ssh`, `.aws`) no, salvo que estén en el perfil: ahí hay claves.
- **Se puede cambiar con el agente trabajando.** Si en el nuevo modo no hacía falta preguntar, la pregunta que hubiera se
  contesta sola.
- **Se ve:** la ventana del agente y la columna dicen el modo si no es el supervisado, y el historial, lo que se hizo sin
  preguntar y por qué: por su modo, por el acceso completo o por la revisión.
- **Riesgos aceptados:** al navegar sin preguntar, una página con órdenes escondidas puede llevar al agente a un sitio
  suyo y mandarle en la dirección lo que haya leído. La revisión la hace una IA y se puede equivocar. Con acceso
  completo no hay nada que lo frene, salvo los límites de arriba y parar.

### 5.3 Qué es «delicado» en la práctica

El navegador no entiende qué hace un botón. Hay dos clases de cosas, y conviene no mezclarlas.

**Lo que el navegador hace cumplir**, porque lo ve él y no depende de lo que diga nadie:

| Qué | Cómo |
|---|---|
| A qué sitios va | Toda navegación de una página del agente pasa por nuestro control: sitio vetado, sin aprobar o aprobado. Vale también para redirecciones, emergentes y marcos de otro sitio en los que quiera actuar |
| Qué clase de dirección | Solo `http` y `https`. Fuera `munkin://`, `chrome://`, `file://`, páginas de extensiones, `javascript:`, `data:` y `view-source:` |
| Red local | `localhost`, direcciones privadas, `.local` y direcciones numéricas se tratan como un sitio sin aprobar, con un aviso más serio |
| Descargas | Una descarga que empieza en una página del agente se retiene hasta que la persona la acepta. Los archivos van a Descargas y nunca se abren solos |
| Subir archivos | Solo los que la persona elige o acepta en ese momento, o los que el perfil permite sin preguntar (5.1) |
| Contraseñas | El agente no escribe en campos de contraseña ni los lee: ni en la descripción ni en las capturas. Para iniciar sesión, la persona toma el control |
| Tarjetas | Lo mismo para los campos que la página declara de pago (`autocomplete="cc-…"`) |
| Contraseñas y datos guardados | No se rellenan en páginas del agente: sin pestaña, esas piezas no están (confirmar en P1) |
| Permisos de la web, pantalla completa, diálogos | Sección 4.2 |
| Incógnito | El servicio no existe en perfiles de incógnito ni de invitado |
| Envíos de formulario que navegan | El navegador ve que una navegación lleva datos (`POST`). En un sitio aprobado «esta vez» se pregunta |

**Lo que solo es aproximado:**

| Qué | Cómo se intenta | Por dónde se escapa |
|---|---|---|
| Comprar, pagar, enviar, publicar, borrar | Antes de un clic se mira el nombre del elemento y de su formulario contra una lista de palabras en varios idiomas, y si la página tiene campos de pago | Botones sin texto, otros idiomas, acciones que no pasan por un botón, webs que lo llaman de otra forma |
| Lo que declara el agente | Las herramientas de actuar tienen un parámetro `sensitive`, y su descripción le pide marcarlo. Chromium hace lo mismo: sus «acciones críticas» las declara el agente (`actor_critical_action_logger.h`) | Un agente engañado por la página no lo marca |
| CAPTCHAs | Se reconocen los marcos de los servicios conocidos y las páginas de espera típicas. La página queda marcada «hace falta una persona» y no admite acciones | Los que no se conozcan |
| Envíos que no navegan | Nada: una web moderna envía datos sin cambiar de página | Todos |

Por eso el límite de verdad no es la lista de palabras, sino **los espacios y los sitios aprobados**: un
agente al que una página engaña solo puede hacer daño dentro de los sitios que la persona le abrió.
Quien no quiera ese riesgo en un sitio lo aprueba solo «esta vez», lo veta o toma el control.

### 5.4 Amenazas, defensas y lo que queda sin cubrir

| Amenaza | Defensa | Sin cubrir |
|---|---|---|
| **Órdenes escondidas en una página** | No se le dan al agente herramientas que no sean de páginas: ni leer archivos, ni comandos, ni JavaScript. Subir, solo como diga el perfil. Sitios aprobados. Lo delicado se pregunta. La descripción sale de lo que la página dibuja, no del HTML oculto | Dentro de un sitio aprobado, el agente puede hacer lo que la página le convenza de hacer. Nuestras herramientas no quitan las que el programa ya tenga por su cuenta (archivos, terminal): eso lo gobierna el programa, no Munkin |
| **Datos de un sitio con sesión que acaban en otro** | Un sitio nuevo se pregunta, con la dirección entera a la vista, o se bloquea con «Solo mi lista». Aviso si la dirección es larga o lleva datos | Entre dos sitios ya aprobados no hay freno. Una búsqueda en un buscador aprobado puede llevar un dato |
| **Datos que van a la empresa de la IA** | Todo lo que el agente lee sale hacia la empresa del programa: se dice al autorizar. Permiso por espacio y lista negra. Contraseñas tapadas. No hay herramientas para cookies ni almacenamiento | Es lo que hace un agente: el contenido de las páginas permitidas sale. Correos y saldos incluidos |
| **Programa local malicioso** | Tubería solo del usuario, clave por programa, conexiones a la vista | Sección 3.4: contra un proceso del mismo usuario no hay defensa, con agentes o sin ellos |
| **El agente se sube los permisos** | Ninguna herramienta los cambia. Ajustes es `munkin://`, que no puede abrir. Las preguntas no están en ninguna página. Límite de insistencia | Convencer a la persona con el texto de «dice el agente». Por eso va aparte y marcado |
| **`munkin://` y `file://`** | Bloqueados como destino y como lectura | Nada conocido |
| **Extensiones** | El agente no abre páginas de extensiones ni la tienda. No puede instalar | Una extensión que rellena contraseñas por su cuenta lo hará también en una página del agente. El campo sigue tapado para él, pero queda rellenado |
| **Contraseñas y autocompletar** | 5.3 | Una web que enseña la contraseña en un campo de texto normal no se reconoce |
| **Pagos** | Campos de pago bloqueados. «Pagar» por aproximación. Los pagos con tarjeta guardada en la web (un clic) son un clic más | Comprar con un clic en una tienda aprobada con tarjeta guardada. Es el caso para aprobar «esta vez» o vetar |
| **Contenedores y espacios** | Una página del agente se abre en el contenedor de su espacio. El agente no elige contenedor | **Dos espacios sin contenedor comparten sesiones.** El permiso por espacio limita qué pestañas ve, no en qué sitios tiene sesión. Al dar un espacio se avisa: «comparte sesiones con…». Las listas de sitios lo acotan, y el perfil puede exigir contenedor propio, que sí lo separa |
| **Red local** | 5.3 | Un nombre público que apunta a una dirección privada. No se ha comprobado qué protección de Chromium queda activa en nuestra compilación |
| **Suplantar la interfaz** | La ventana del agente lleva un marco propio que la página no puede pintar | Nada conocido |
| **Incógnito** | No existe ahí | Nada |

### 5.5 Nada sale por nuestra parte

Ningún servidor nuestro participa. No se recoge nada. El registro vive en el perfil y se borra desde
Ajustes y al borrar el historial.

## 6. Experiencia

Las opciones se eligieron el 2026-12-29: la A en todas, con perfiles de agente en la 2, la B añadida a la 3
y el contenedor obligatorio como ajuste del perfil. Se dejan las tablas para recordar qué se descartó.

Los textos son los de la interfaz en español; habrá los mismos en inglés. Las maquetas se aprobaron el
2026-12-30: el editor de perfiles (5.1), la ventana para mirar (6.5) y las preguntas, en una burbuja bajo el
botón de la IA.

### 6.1 Autorizar un programa (decisión 1)

En Ajustes, «Agentes», «Conectar un programa»:

1. Se elige de la lista (los instalados arriba) u «Otro programa».
2. Se le pone un nombre y se elige su perfil de agente, o se crea uno ahí mismo. Junto a un espacio sin
   contenedor propio: «Comparte sesiones con Personal y Compras».
3. Aviso, la primera vez: «Lo que este programa lea en Munkin se envía a la empresa que lo hace.»
4. «Conectar»: Munkin añade el servidor al programa, o enseña el comando para copiar.

| | Opción | Notas |
|---|---|---|
| **A** (elegida) | Clave generada por Munkin, puesta en la configuración del programa | Sirve para cualquier programa y sobrevive a sus actualizaciones |
| B | Sin clave: la primera conexión pregunta «¿Autorizar a `C:\…\node.exe`?» y se recuerda por ruta | Más cómodo, pero la ruta no dice qué programa es |
| C | Las dos: la B para probar y la A al guardar | Más código y dos caminos que explicar |

### 6.2 Qué hace sin preguntar (decisión 2)

| | Opción | Notas |
|---|---|---|
| **A** (elegida) | Lo que diga el perfil de agente: espacios, lista blanca, lista negra y qué pasa con los demás sitios. Lo delicado se pregunta | Es lo de 5.1. Con las listas hechas de antemano casi no hay preguntas |
| B | Solo espacios, más lo delicado | Menos preguntas. Una página con órdenes escondidas puede mandar al agente a cualquier web con cualquier dato |
| C | Se pregunta cada acción que cambie algo | Seguro e inusable en segundo plano |

Con la A, en la pregunta de un sitio: «Solo esta vez», «Mientras siga conectado» (de fábrica) y
«Siempre».

### 6.3 Las pestañas de la persona (decisión 3)

| | Opción | Notas |
|---|---|---|
| **A** (elegida) | Leerlas, si el espacio lo permite. Actuar, solo en páginas propias | Lo que pide el «hecho» de la fase. Nadie pelea por una pestaña |
| **B** (elegida también, si el perfil lo permite) | Además, «Dar esta pestaña al agente» desde su menú: se queda en su sitio, marcada con quién la tiene, y vuelve al terminar | Útil para «termina tú este formulario». Es la parte 7.7 |
| C | Actuar en cualquier pestaña de un espacio con permiso | Dos manos en la misma página. No se recomienda |

Con la B, según la maqueta aprobada el 2026-12-31 (1A, 2A y 3A):

- La pestaña no sale de la lista: lleva un cursor y una segunda línea, «La tiene Claude Code». Al abrirla hay una
  página tranquila con lo último que ha hecho el agente, «Ver» y «Recuperarla».
- Solo la persona la da: desde el menú de la pestaña, o con «+» en la columna antes de lanzar. El agente
  no puede pedirla.
- El menú solo ofrece los agentes cuyo perfil tiene «Darle pestañas», acceso «Actuar» a ese espacio y ese
  sitio permitido.
- Vuelve sola cuando el agente la cierra, termina, se le para, se desconecta o lleva 10 minutos sin usarla, o cuando
  la persona la recupera. Vuelve como la dejó el agente, sin recargar, y con un punto si no se estaba mirando.
- Darla permite el sitio en el que está, solo para esa página. En los demás se pregunta como siempre.
- Escribir otra dirección en la pestaña también la recupera. Si se cierra, el agente se queda sin ella; si se cierra su
  ventana entera, el agente termina con la página aparte.
- Mientras está dada no se puede hibernar, ni a mano, ni por memoria, ni desde una extensión.
- Al agente de otro programa hay que decirle allí qué hacer con ella: la página lo recuerda.

### 6.4 El icono junto al reloj

Solo aparece con algún agente conectado.

- **Aspecto:** el logo en un color; con un punto si un agente necesita algo.
- **Al pasar el cursor:** «Munkin: 2 agentes trabajando» o «Claude Code necesita que mires».
- **Menú**, una entrada por agente: nombre, qué hace ahora («En github.com, espacio Trabajo») y:
  - «Ver» abre su ventana.
  - «Pausar» o «Reanudar».
  - «Parar».
  - Si pregunta algo, la pregunta arriba del todo, con sus botones.
- **Al final:** «Ver todos», «Parar todos», «Historial» y «Ajustes de agentes».
- **Clic izquierdo:** si hay una pregunta, la abre; si no, abre el menú.

### 6.5 Mirar lo que hace un agente

En vivo y en cualquier momento, como con `vink view`. Se abre desde el icono («Ver»), desde el botón de la
IA de Munkin o, si se lanzó en la columna, desde su conversación. Es una ventana propia, no una de Munkin:

- **Arriba:** el nombre del programa, su perfil, el espacio con su color y la dirección entera, que no se
  edita. También quién tiene el control.
- **Si tiene varias páginas,** una fila para cambiar entre ellas. De fábrica sigue a la que el agente usa.
- **En medio:** la página en vivo, con el elemento sobre el que actúa marcado un momento. La marca la pinta
  la ventana, no la página.
- **Abajo:** lo que está haciendo y lo último que hizo («Escribió en “Asunto”»), y los botones «Tomar el
  control», «Pausar» y «Parar».
- **Varios a la vez:** «Ver todos», en el menú del icono, los enseña en una cuadrícula. Un clic amplía uno.
- **Siempre a la vista:** se puede dejar encima de las demás ventanas, en pequeño, mientras se trabaja.
- **Cerrar la ventana** no para nada: el agente sigue. Si la persona tenía el control, se devuelve.

**El detalle de los pasos** (maqueta elegida el 2026-12-30) se abre con «Pasos», en la barra de abajo: un
menú emergente encima de la página, a la derecha, que también se puede fijar al lado. Al pulsar un paso se ve
su detalle y se marca su elemento.

**Mirar no cambia nada.** La ventana enseña una copia de la imagen (`CreateVideoCapturer`), no la página
misma: se puede agrandar, encoger o minimizar sin que la página cambie de tamaño, y el ratón y el teclado
no le llegan. Minimizada, no gasta. Las contraseñas y los campos de pago se ven como en la web, porque aquí
mira la persona y no el agente.

**Tomar el control** sí pone la página de verdad en la ventana. El borde cambia y el botón pasa a «Devolver
al agente». Mientras tanto se rechazan las acciones del agente en esa página, y lo que tuviera a medias se
cancela. Puede seguir en sus otras páginas. Hay otro botón, «Quedármela», que la convierte en una pestaña
normal del espacio y se la quita al agente.

Se toma con el botón y no con el primer clic, a diferencia de vink: un clic distraído en una web con sesión
iniciada puede comprar o enviar algo.

### 6.6 Cuando el agente necesita a la persona (decisión 6)

Casos: un sitio nuevo, algo delicado, una descarga, un archivo que subir, un CAPTCHA, iniciar sesión, o
el agente lo pide con `user_help`.

| | Opción | Notas |
|---|---|---|
| **A** (elegida) | Punto en el icono, aviso de Windows y una marca en el botón de la IA de Munkin, con la pregunta al pulsarla | No interrumpe y no se pierde |
| B | Solo el icono | Fácil de no ver |
| C | La ventana del agente salta al frente | Interrumpe, que es lo que se quería evitar |

Textos de ejemplo:

- «Claude Code quiere entrar en **mercadolibre.com** (espacio Compras).» [Solo esta vez] [Mientras
  siga conectado] [Siempre] [No]
- «Claude Code va a pulsar **“Confirmar compra”** en amazon.es. Dice: “finalizar el pedido que
  pediste”.» [Ver la página] [Permitir] [No]
- «Codex se ha parado: **accounts.google.com** pide comprobar que hay una persona.» [Tomar el control]
  [Parar]
- «Claude Code quiere descargar **factura-1203.pdf** (212 KB) de iberdrola.es.» [Descargar] [No]
- «Claude Code quiere subir **factura-1203.pdf** (212 KB, de Documentos\Facturas) a gestoria.es.» [Subir]
  [Elegir otro] [No]

### 6.7 Parar

- **Parar uno:** desde el icono, su ventana o Ajustes. Cancela lo que esté en curso y cierra sus páginas.
- **Parar todos:** en el menú del icono, y con un atajo que se elige en Ajustes, sin valor de fábrica. Vale desde
  cualquier programa, y Munkin solo lo reserva mientras haya un agente que parar. Es uno para todos los perfiles
  del navegador, y para a los agentes de todos.
- **Cortar del todo:** `--disable-features=MunkinAgents`, o el interruptor de Ajustes, que además
  cierra la tubería.
- Munkin no puede cerrar el programa de IA, que es de otro. Lo que hace es que deje de poder hacer nada
  aquí, y decírselo en cada respuesta.

### 6.8 Cerrar la última ventana y Munkin cerrado (decisiones 4 y 5)

Al cerrar la última ventana con agentes trabajando:

| | Opción | Notas |
|---|---|---|
| **A** (elegida) | Preguntar: «Hay 2 agentes trabajando.» [Seguir en segundo plano] [Pararlos y salir], con «recordar» | Sin sorpresas |
| B | Seguir siempre, con el icono | Munkin se queda abierto sin que se note |
| C | Parar siempre | Corta trabajos largos |

Si un programa llama y Munkin está cerrado:

| | Opción | Notas |
|---|---|---|
| **A** (elegida) | Error claro: «Munkin no está abierto» | Ningún programa abre por su cuenta un navegador con todas las sesiones |
| B | Arrancar Munkin sin ventana, solo con el icono (`--no-startup-window`, que Chromium ya tiene) | Cómodo, y permite que cualquier cosa lo arranque |

### 6.9 Historial (decisión 7)

En `munkin://settings`, «Agentes», «Historial», y desde el icono. Por agente y por día: hora, sitio,
qué hizo, sobre qué elemento, resultado y qué se le preguntó a la persona y qué contestó.

| | Opción | Notas |
|---|---|---|
| **A** (elegida) | Acciones, sitio, nombre del elemento y resultado. De lo escrito, solo cuántos caracteres. Sin texto de páginas ni capturas. 30 días | Sirve para saber qué pasó sin guardar otra copia de datos privados |
| B | Todo: lo escrito, lo leído y una captura por acción | Auditoría completa. Es un segundo historial, más sensible que el primero |
| C | Solo mientras Munkin esté abierto | No sirve al día siguiente |

Se borra a mano, todo o lo de un programa, y con «Borrar datos de navegación», que tiene su casilla. En Ajustes se
elige cuánto se guarda: nada, 7, 30 o 90 días.

**Cómo se ve** (diseño de Fable, elegido el 2026-12-31). Nada se despliega empujando lo de abajo:

- La página tiene dos pestañas. En **Actividad** hay una fila por tarea: programa y perfil, horas, pasos y sitios, y
  una línea más solo si hay algo que mirar (no salieron, preguntas, archivos, trabajando ahora). Se filtra por programa,
  por sitio y con «Solo con avisos».
- En **Sitios** salen los de todas las tareas, con cuántas veces y cuándo fue la última. Al pulsar uno se ve cuándo
  estuvieron en él.
- Cada tarea se abre en **su propia página**: los pasos agrupados por sitio, con la hora solo cuando cambia, y «Lo
  importante» para dejar solo preguntas, fallos y archivos. En su otra pestaña, los sitios.
- La lista de sitios es la misma en las dos. Dice si el agente entra sin preguntar, no entra, o no entra ninguno, y lo
  cambia en un menú. Con más de 3 se eligen varios a la vez, y con más de 8 se buscan. Cada cambio se puede deshacer.

### 6.10 Ajustes

Una sección «Agentes»:

- Encendido general. De fábrica, apagado hasta que se conecte el primer programa.
- Perfiles de agente: crear, duplicar, editar y borrar (5.1).
- Programas: nombre, último uso, su perfil de siempre, los otros que puede usar y «Quitar».
- «Sitios donde ningún agente entra».
- Límites: agentes a la vez. Las 6 páginas por agente no se eligen.
- Al cerrar la última ventana.
- Atajo de «Parar todos».
- Historial: cuánto se guarda, y verlo (6.9).

### 6.11 Lanzar un agente desde la columna de la IA (decisión 8)

Hoy la columna lanza cada programa sin ninguna herramienta (`--tools ""` y sin servidores, en
`ai/agent_program.cc:174`) y la IA solo propone.

| | Opción | Notas |
|---|---|---|
| **A** (elegida) | Un modo «Agente» junto al de preguntar. Lanza el mismo programa igual de aislado, pero con **un solo servidor, el nuestro**, y el perfil de agente que se elija | La persona no configura nada. Sigue sin acceso al equipo. Lo que hace sale en la conversación y en el icono, como cualquier agente |
| B | Un botón que abre el programa en una terminal, ya conectado | Poco trabajo, pero ese programa sí tiene archivos y comandos |
| C | No en esta fase | La columna sigue como está |

Con la A:

- El modo de preguntar no cambia: sin herramientas, y las acciones sobre pestañas siguen siendo
  propuestas que se aceptan.
- Hay que repetir con esta configuración la prueba del archivo señuelo del 2026-12-27, programa por
  programa. Si alguno no se puede dejar con solo nuestras herramientas, ese no ofrece el modo.
- Se elige el perfil, y con él su proveedor, modelo y razonamiento, que se pueden cambiar ahí mismo para esa vez.
  Se recuerda por espacio. Sin ninguno preparado se
  ofrece «Solo este espacio, preguntar cada sitio».
- Los mismos permisos, preguntas y registro. No hay un camino aparte.

## 7. Herramientas del servidor

Los nombres y las descripciones van en inglés, que es lo que esperan los programas. Son 18.

### 7.1 Lista

`page` es el identificador de una página del agente (`p3`) o, donde se indica, el de una pestaña de la
persona (`t12`). Nivel: L = leer, A = actuar. «Sitio» quiere decir que además el sitio debe estar
aprobado.

| Herramienta | Parámetros | Devuelve | Nivel |
|---|---|---|---|
| `spaces_list` | ninguno | El nombre del perfil y los espacios permitidos: `id`, nombre, nivel, cuántas pestañas, sitios de la lista blanca y si los demás se preguntan o se bloquean | L |
| `tabs_list` | `space?` | Pestañas de la persona en los espacios permitidos y páginas propias: `id`, título, dirección, espacio, de quién es | L |
| `page_open` | `url`, `space`, `reason?` | `page` y el comienzo de su descripción | A, sitio |
| `page_close` | `page` (propia) | Nada | A |
| `page_navigate` | `page`, y `url` o `action`: `back`, `forward`, `reload`, y `reason?` | Dirección final y comienzo de la descripción | A, sitio |
| `page_snapshot` | `page` (propia o pestaña), `mode?`: `interactive` o `full`, `start?` (desde qué referencia), `max_chars?` | La descripción, con referencias | L, sitio |
| `page_text` | `page` (propia o pestaña), `offset?`, `max_chars?` | El texto para leer, por trozos | L, sitio |
| `page_screenshot` | `page` (propia o pestaña), `ref?` | Una imagen, con las contraseñas tapadas | L, sitio |
| `click` | `page`, `ref`, `button?`, `double?`, `sensitive?` (qué hace, en pocas palabras) | Resultado y sucesos | A, sitio |
| `type` | `page`, `ref`, `text`, `mode?`: `replace`, `append`, `submit?`, `sensitive?` | Resultado y sucesos | A, sitio |
| `select_option` | `page`, `ref`, `value` o `label`, `sensitive?` | Resultado y sucesos | A, sitio |
| `press_key` | `page`, `key`: `Enter`, `Escape`, `Tab`, `Space`, flechas, `PageUp`, `PageDown`, `Home`, `End`, `Backspace`, `Delete`, y `sensitive?` | Resultado y sucesos | A, sitio |
| `scroll` | `page`, `ref?`, `direction`, `amount?`: `page` o `end`, o `pixels?` | Resultado | A, sitio |
| `hover` | `page`, `ref` | Resultado y sucesos | A, sitio |
| `wait_for` | `page`, y `text`, `text_gone` o solo `seconds` (máximo 30; con un texto es el tope, y de fábrica 10) | Si se cumplió | L |
| `files_list` | `folder?` | Los archivos que el perfil deja subir sin preguntar: nombre desde la carpeta elegida, tamaño y fecha. Sin contenido | A |
| `upload_file` | `page`, `ref`, `reason`, `file?` (de `files_list`, o una ruta). Uno por llamada | El nombre de lo subido, no la ruta | A, sitio, y pregunta salvo lo que permita el perfil |
| `user_help` | `page?`, `reason` | Cuando la persona dice que ya está, o que no | L |

**Cada acción devuelve también los sucesos** desde la llamada anterior, y así no hacen falta más
herramientas:

- `navigated`: la página cambió de dirección.
- `dialog`: salió un `alert` o parecido, con su texto y qué se contestó.
- `opened`: se abrió otra página, con su `page`. `too_many_pages`: no cabía.
- `blocked`: quiso ir a un sitio no permitido, o enviarle un formulario.
- `download`: se pidió una descarga y en qué quedó. `file_chooser`: la página pidió un archivo.
- `crashed`: el proceso de la página falló.

Aparte, `needs_person` avisa de que hay un CAPTCHA a la vista, y `changed_lines` dice cuánto cambió la descripción, para decidir si pedirla de nuevo.

### 7.2 Errores

Los errores son resultados normales de la herramienta, con un código y una frase que dice qué hacer:

| Código | Cuándo |
|---|---|
| `not_connected` | Munkin no está abierto |
| `not_authorized` | Clave desconocida o programa quitado |
| `unknown_space` | El espacio no existe, o no se le permite: no se distinguen |
| `space_not_allowed` | En ese espacio solo se puede leer, o el perfil exige un contenedor propio y no lo tiene |
| `page_not_allowed` | Quiso actuar en una pestaña de la persona |
| `site_not_allowed` | El perfil no lo permite, o se preguntó y se dijo que no |
| `pending_approval` | Se ha preguntado y aún no hay respuesta, o hay otra pregunta antes. La frase dice si repetir la llamada o mirar la página |
| `action_not_allowed` | La persona dijo que no, o el perfil no deja comprar, enviar ni borrar |
| `blocked_url` | Dirección de una clase no permitida |
| `stale_ref` | La referencia ya no vale: describir otra vez |
| `not_loaded` | La página no cargó, es una descarga o pide confirmar antes de salir |
| `not_actionable` | El elemento está desactivado, tapado o fuera de la página |
| `file_not_allowed` | El perfil no deja subirlo, o la persona dijo que no |
| `password_field` | Campo de contraseña o de pago |
| `user_in_control` | La persona tiene esa página |
| `paused` / `stopped` | La persona pausó o paró al agente |
| `too_many_pages` | Límite alcanzado |
| `timeout` | La página no respondió |
| `page_gone` | La página se cerró o falló |
| `page_asleep` | La pestaña está dormida para ahorrar memoria. La persona tiene que abrirla |
| `too_many_agents` | Ya hay cuatro agentes conectados |

Los de no entenderse salen antes de llegar al navegador: `invalid_arguments`, `unknown_tool` y
`too_many_calls`, con más de 32 llamadas a la vez.

### 7.3 La descripción de la página

Texto con sangría, un elemento por línea, parecido al que usa Playwright MCP
([proyecto](https://github.com/microsoft/playwright-mcp)):

```
- heading "Tu carrito"
- listitem "Teclado mecánico — 89,00 €"
  - button "Quitar" [ref=e14]
- textbox "Código de descuento" [ref=e15]
- textbox "Contraseña" [ref=e16] [secret: only the person can fill it]
- combobox "País" [ref=e17] value="Perú" options: "Perú", "España", "Chile" (disabled)
- button "Pagar" [ref=e18]
- iframe [site=pagos.example] (not allowed: you can't see or use what it has)
```

- **De dónde sale:** de `GetAIPageContent` en modo «para actuar». No es el árbol de accesibilidad
  completo de Chromium, sino uno más corto pensado para esto, y trae lo que hace falta para actuar: el
  identificador del nodo y de su documento. Si en P1 se queda corto en papeles y nombres, la alternativa
  es la instantánea de accesibilidad (`RequestAXTreeSnapshot`), que también trae el identificador del
  nodo.
- **Referencias:** `e<n>`, de la página, no del agente. Munkin guarda a qué nodo y documento
  corresponde cada una. Valen mientras ese documento siga cargado; tras navegar dan `stale_ref`.
- **Si el elemento cambió:** el proceso de la página compara lo que hay con lo que se describió y, si
  no coincide, no actúa (`ObservedToolTarget`).
- **Tamaño:** de fábrica 10.000 caracteres, y `interactive`: lo que se puede pulsar o rellenar, los
  títulos y el texto de alrededor, empezando por lo que está a la vista. Lo que no cabe se cuenta en la
  última línea, con la referencia por la que seguir (`start`). `full` lo da todo por trozos.
- **Marcos:** los del mismo sitio, dentro, con sangría. Los de otro sitio, como una línea; su contenido
  solo si ese sitio está aprobado.
- **Shadow DOM:** entra, también cerrado.
- **Contraseñas, tarjetas y códigos de un solo uso:** el campo sale, marcado, sin su valor, y no se puede
  usar. Las tarjetas y los códigos se conocen porque la página los declara (`autocomplete`).
- **Lienzos y juegos:** un `canvas` es una línea sin contenido. No hay clic por coordenadas en esta fase.

### 7.4 Esperas

- Después de cada acción, Munkin espera a que la página se asiente (`PageSettledMonitor`), con un tope
  de 10 segundos. El agente no tiene que adivinar pausas.
- Antes de pulsar, el proceso de la página comprueba que el elemento existe, se ve, no está desactivado
  y no lo tapa otro. Si no, `not_actionable`, con el motivo.
- `wait_for` es para lo que tarda más: un texto que aparece o desaparece.

### 7.5 Lo que se deja fuera, y por qué

| Fuera | Por qué |
|---|---|
| Ejecutar JavaScript | Es la vía más directa para sacar datos, y lo que más distingue de un uso normal. Chromium también lo tiene apagado (`kActorExecuteJsTool`, `components/actor/core/actor_features.cc:197`) |
| Red, consola, cookies, almacenamiento | No es una herramienta para desarrolladores. Para eso está el protocolo de depuración, que aquí no se usa |
| Clic por coordenadas, arrastrar | Sin referencia no hay comprobación de qué se pulsa. Se añade si hace falta |
| Rellenar varios campos de una vez | Se puede con `type` y `select_option`. Se añade si ahorra muchas vueltas |
| Mover, agrupar o cerrar pestañas de la persona | Ya lo hace la columna de la IA, con propuestas que se aceptan |
| Historial, favoritos, descargas pasadas | Otra superficie de datos privados sin relación con navegar |
| Portapapeles | Es de la persona |
| Elegir contenedor | Lo decide el espacio |
| PDF | Sección 4.2 |
| Cambiar permisos o ajustes | Nunca |

## 8. Orden de construcción

Todo detrás de `MunkinAgents`, apagado. Los prototipos van en una rama que no se fusiona.

### 8.1 Prototipos

| | Pregunta | Cómo se mide | Si la respuesta es no |
|---|---|---|---|
| **P1** | ¿Una página sin ventana carga, se describe, recibe un clic y se captura, sin frenarse, mientras se usa otra ventana? | Una página de prueba local que anota: desvío de un temporizador de 100 ms (menos del 10 %), animaciones por segundo (más de 30), `visibilityState`, `hasFocus()`, si el clic es de confianza y si la captura tiene contenido. Con Munkin delante, detrás, minimizado, con otra aplicación a pantalla completa y con la pantalla bloqueada; y tras 10 minutos, que es cuando Chromium aprieta más | Por orden: alojar la página en un marco nuestro que nunca se muestra; si tampoco, la opción A (ventana de Munkin oculta), con su lista de exclusiones; si tampoco, una ventana fuera de la pantalla |
| **P1c** | ¿Se puede mirar en vivo sin tocar la página, y luego tomar el control? | Con la página trabajando: imágenes por segundo de la copia (más de 15), procesador que gasta, y que `innerWidth`, el foco y los temporizadores de la página no cambien al abrir, agrandar y cerrar la ventana. Luego, poner la página de verdad en una ventana y volver a soltarla | Si la copia no va: la página de verdad en la ventana, con una capa encima que pare el ratón, y tamaño fijo |
| **P1b** | ¿Qué se rompe en una página sin pestaña? | La misma página suelta contra: un inicio de sesión, un vídeo, una aplicación de una sola página, marcos de otro sitio, `window.open`, `alert`, `beforeunload`, un campo de archivo, pedir la cámara, pantalla completa, una descarga, un PDF, y una web con contenedor. Se anota qué falla, qué se cuelga y qué funciona de más (autocompletar) | Lo que falle y haga falta se resuelve enganchando la pieza concreta. Si son muchas, la opción A |
| **P2** | ¿Los cuatro programas lanzan el puente, ven una herramienta y la llaman? | `ping` desde Claude Code, Codex, Antigravity y OpenCode. Se anota qué versión del protocolo habla cada uno, cuánto tarda en arrancar (menos de 1 s), dos a la vez, y qué pasa al reiniciar Munkin | Si Mojo pesa o complica el puente: tubería con JSON por líneas. Si un programa no admite servidores locales: queda fuera y se dice |
| **P3** | ¿Una página del agente se ve igual que una pestaña normal? | Las mismas páginas públicas de comprobación de navegadores, en una pestaña y en una página del agente: mismos valores. `navigator.webdriver` apagado, tamaño de ventana creíble | Las diferencias vendrán de no tener ventana (tamaños, posición). Se corrigen los valores que dependan de nosotros; si no se puede, la opción A. No se falsea nada más |

P1 y P2 no dependen uno del otro. P1b, P1c y P3 necesitan P1.

#### 8.1.1 Resultados, 2026-12-29

El código y los guiones están en `build/prototipos/agentes`, fuera de git. No se fusionan.

**P1: sí, con un marco oculto.**

| Forma de alojar la página | Carga, describe, clic y escribe | Dibuja | Captura | Copia en vivo |
|---|---|---|---|---|
| Suelta del todo | Sí | **No**: 0 imágenes por segundo | Vacía | Nada |
| **Dentro de un marco nuestro que nunca se muestra** | Sí | 60 por segundo | 1280 × 800 en unos 30 ms | 60 por segundo |
| Marco visible pero encubierto, o fuera de la pantalla | Sí | Igual que el anterior | Igual | Igual |

Se elige el marco oculto: es el único sin ninguna ventana visible para Windows. Además:

- Los clics y las teclas llegan como de confianza, y cuentan como un gesto de la persona. «Peña ñandú €» se
  escribió bien.
- Describir una página pequeña tarda unos 5 ms. Entran el shadow DOM cerrado y los marcos de otro sitio, y
  la contraseña sale tapada.
- Diez minutos seguidos con nueve pestañas abiertas: nunca bajó de 59,6 imágenes por segundo, el reloj de
  100 ms no se retrasó y las 20 capturas salieron bien.
- **Peligro encontrado: Chromium congela las páginas.** Su gestor de rendimiento congela lo que el navegador
  da por oculto cuando hay más de cinco pestañas, aunque la web se crea visible. Hay que marcar la página
  visible también en el navegador (`UpdateWebContentsVisibility`), sin ningún instante oculta. Esta prueba
  se queda fija.

**P1b: casi todo se comporta bien sin hacer nada.**

| Qué | Qué pasa |
|---|---|
| `alert`, `confirm`, `prompt`, ventanas emergentes, descargas, elegir archivo con `<input>`, pantalla completa | Los decide nuestro código, sin parches |
| Cámara, compartir pantalla, ubicación, Bluetooth, USB, portapapeles, claves de acceso | Se niegan solos |
| Avisos de la web | Se quedan sin contestar, como si se cerrara la pregunta |
| Imprimir, `mailto:` | No pasa nada |
| PDF en un marco | No rompe. Sin mirar si se puede leer |
| **`showOpenFilePicker`** | **Abre un selector de Windows de verdad.** Chromium ya sabe pasarlo por nuestro código, como el `<input>`, pero solo lo compila para Android (`UseFileChooserForFileSystemAccess`, `file_system_access_manager_impl.cc:307`). Un parche pequeño lo extendería. Sin probar; si no sale, se niega en `CanShowFilePicker` |
| Mantener la pantalla encendida (`wakeLock`) | Lo concede. Hay que negarlo |

**Subir sin selector funciona** con `<input type=file>`: nuestro código entregó un archivo, la página leyó su
contenido y no salió ninguna ventana.

**Al salir hay que cerrar antes las páginas del agente.** El prototipo no lo hacía, y Munkin fallaba al destruir
el perfil. El servicio tiene que cerrarlas, también las emergentes, antes que él.

**La persona sigue con lo suyo.** Con el mismo Munkin y el mismo perfil, se simuló a alguien escribiendo en su
pestaña mientras el agente abría páginas, escribía, enviaba formularios y hacía capturas, y una web hostil pedía
el foco sin parar, abría ventanas, lanzaba avisos, pedía pantalla completa, escribía en el portapapeles y
descargaba.

- 14 pasadas buenas, unas 1.470 teclas: llegaron todas y en orden, sin perder el foco, sin ventanas nuevas y con
  una pausa máxima de 77 ms. Ni el portapapeles ni el historial de la persona cambiaron.
- **Un fallo sin explicar.** En la primera pasada, recién arrancado Munkin, la pestaña de la persona perdió el foco
  tras la primera tecla y había una ventana de más. No se ha repetido: ni en seis arranques igual de precipitados con el
  agente, ni en otros seis sin él. No se sabe si fue el agente. La prueba se queda fija en la 7.2 y la 7.4.
- Otras dos pasadas perdieron solo las primeras teclas, porque la pestaña aún no había cargado.

Sin probar: un inicio de sesión real, un vídeo con sonido y una página en un contenedor. Van en la 7.2.

**P1c: se puede mirar en vivo sin tocar la página.** La copia va a 60 imágenes por segundo, a 1280 × 800 y a
480 × 300, y la página no cambia de tamaño, de foco ni de ritmo. Pasarla del marco oculto a
una ventana y devolverla funciona: doce idas y vueltas sin que la página lo note ni cuente como oculta. Hace
falta pausar mientras tanto el cálculo de ventanas tapadas (`WindowOcclusionTracker::ScopedPause`); sin eso
se congelaba a veces.

Sin medir: cuánto procesador gasta la copia, y todo esto en el escritorio normal, con otra aplicación a
pantalla completa o la pantalla bloqueada. Se probó en un escritorio de Windows aparte.

**P2: conectan los cuatro**, y los cuatro hablan ya la versión `2026-07-28` del protocolo.

| | Llama a las herramientas | Ve las imágenes | Texto de 39.000 caracteres | Se puede dejar solo con las nuestras |
|---|---|---|---|---|
| Claude Code 2.1.358 | Sí | Sí | Entero | Sí: `--tools ""`, `--strict-mcp-config` y `--mcp-config` |
| Codex 0.180.0 | Sí | Sí | Entero | Sí, y sin puente: `app-server` con `isolatedDynamicTools` y `dynamicTools`. No leyó el señuelo |
| Antigravity 1.6.5 | Sí | Sí | **Cortado**; 10.700 sí caben | Sí, con dos condiciones: agente con `tools: []` y permiso solo para el nuestro, **y prohibir por su nombre cada servidor propio de la persona** (ver debajo). No leyó el señuelo |
| OpenCode 2.6.7 | Sí | Con su modelo gratuito, no | Sin comprobar | **Sin comprobar**: se agotó su plan gratuito |

- **Antigravity, corregido en la 7.6.** Permitir solo nuestro servidor no quita los demás: el agente podía usar los que
  la persona tiene en `~/.gemini/config/mcp_config.json`. `deny: mcp(*)`, `ask: mcp(*)` y `toolPermission: strict` también
  cortan el nuestro, y no entiende nombres a medias. Solo sirve prohibirlos uno a uno, así que Munkin lee esa lista antes
  de lanzarlo. Si no la entiende, o si hay extensiones con servidores, no lo lanza. Y si ve una llamada a otro, lo cierra.
- El tamaño de fábrica de una descripción baja de 12.000 a **10.000 caracteres**.
- Un programa conectado desde fuera conserva sus propias herramientas. OpenCode, en la prueba, leyó archivos
  de la carpeta por su cuenta. Es lo que ya decía 5.4: eso lo gobierna el programa y no Munkin.
- El puente se probó en Python. El definitivo, medido en la 7.1 contra la tubería, contesta en 0,07 segundos.

**P3: se ve como una pestaña normal.** De 63 valores comparados (navegador, pantalla, gráficos, permisos,
extensiones, variables) solo cambiaban los idiomas y los tamaños de ventana. Los idiomas se
arreglan copiando las preferencias del perfil. Con el marco del tamaño de una ventana de Munkin, los tamaños
también son creíbles: la página cree estar dentro de una ventana de 1536 × 864, con sus barras. Queda la
diferencia ya sabida: el clic llega sin el recorrido del ratón.

### 8.2 Partes

**7.1 Canal y lectura** (depende de P2)

- Alcance: el puente, `AgentsService`, la clave, los perfiles de agente completos y su editor en
  Ajustes, «Conectar un programa», `spaces_list`, `tabs_list` y `page_text` sobre pestañas de la persona, y el esqueleto del
  registro. «Los demás sitios» solo admite «Bloquear» hasta que la 7.3 traiga las preguntas.
- Archivos: los tres directorios nuevos. Parche `agents.patch`: el ejecutable en `chrome/BUILD.gn`, el
  servicio en `chrome_browser_main_extra_parts_profiles.cc`, y textos y preferencias de Ajustes en los
  mismos tres archivos que ya tocan `ai.patch` y `archive.patch`.
- Pruebas: unitarias del puente (las dos versiones del protocolo, mensajes rotos, líneas enormes) y de
  los permisos. De interfaz, en `build/pruebas/agentes`: autorizar, listar, quitar. Ataque: un espacio
  sin acceso no sale ni por su identificador; clave falsa; un segundo usuario de Windows no abre la
  tubería.
- Hecho: Claude Code lista las pestañas de «Trabajo» y lee una, y no hay forma de que vea «Personal».

Resultado, el 2026-12-30, en `build/pruebas/agentes`:

- Claude Code, el de verdad y con una configuración aparte, vio solo «Trabajo», leyó una pestaña y recibió
  `unknown_space` al pedir «Personal». Codex se añade y se quita bien; no se le pidió leer.
- Un espacio sin acceso contesta igual que uno que no existe. Clave falsa, perfil ajeno y programa quitado:
  fuera. Los cambios de un perfil valen al momento, y el puente vuelve a conectar al reiniciar Munkin.
- La tubería no existe hasta conectar el primer programa, y un proceso de integridad baja no la abre.
- **Sin probar:** un segundo usuario de Windows, y conectar Antigravity y OpenCode desde Ajustes.
- «Los demás sitios» ya deja elegir «Preguntar», pero hasta la 7.3 vale como «Bloquear».
- Un contenedor es «propio» cuando ningún otro espacio lo usa. La 7.2 debe aplicar la misma regla que la
  pantalla de Ajustes (`hasOwnContainer`).
- La página de Ajustes ya tiene tantos archivos que su orden no cabía en Windows: `long-file-lists.patch` los
  pasa en un archivo. El paso que reduce el código en la versión final está cerca del mismo límite (unos
  31.600 caracteres de 32.767).

**7.2 Páginas y actuar** (depende de P1 y 7.1)

- Alcance: `AgentPage`, su dueño, `PageDriver`, y las herramientas de abrir, navegar, describir,
  capturar, pulsar, escribir, elegir, teclas, desplazar, pasar el cursor y esperar. Bloqueo de clases de
  dirección y de la red local. Sin preguntas todavía: solo entra en la lista blanca del
  perfil, y lo que habría que preguntar, se deniega.
- Archivos: `agents/`. Parche: una línea en `chrome_content_browser_client.cc` para nuestro control de
  navegación, donde `boosts.patch` ya engancha.
- Pruebas: unitarias del árbol a texto, de las referencias y de la lista de direcciones. De interfaz,
  con un servidor local de páginas de prueba: formulario, lista, marcos, página que cambia sola,
  referencia caducada. Ataque: abrir `munkin://settings`, `file:///`, `192.168.1.1`, una página de
  extensión, y una redirección de un sitio permitido a uno prohibido.
- Prueba fija: alguien escribe en su pestaña mientras el agente trabaja, también recién arrancado Munkin, y no
  pierde una tecla ni el foco (8.1.1).
- Hecho: el agente rellena un formulario de prueba sin que nada se vea, mientras se usa otra ventana.

Resultado, el 2026-12-30, en `build/pruebas/agentes`:

- Claude Code, el de verdad, rellenó y envió el formulario de prueba en 19 segundos, sin ventanas ni pestañas
  nuevas. Cuando se le pidió un país desactivado, se paró y lo dijo.
- **La persona no lo nota.** Con el agente trabajando sin parar, y también recién arrancado Munkin: ni una
  tecla perdida, el foco siempre en su sitio y la misma pausa máxima que sin agente, 15 ms.
- Las 36 funciones de la web que piden algo al sistema (llaves de acceso, compartir, archivos, cámara, Bluetooth,
  imprimir…) acaban sin que salga ninguna ventana. El portapapeles no se puede leer ni cambiar.
- Todas las direcciones de la lista de ataque se rechazan, también las que llegan por una redirección o una
  ventana emergente, y no sale ni una petición hacia el sitio prohibido.
- Las páginas usan la sesión de su espacio, con contenedor o sin él, y las que abren ellas también. Con
  «exigir contenedor», un espacio sin uno propio no se puede usar.
- Cinco páginas a la vez, con nueve pestañas de la persona: ninguna se frena.
- Las contraseñas y tarjetas salen tapadas en las capturas también con Windows y la página al 150 %. El zoom
  descubrió un fallo de Chromium, que dejaba sin medir parte de la página; va corregido en `agents.patch`.
- Una acción tarda alrededor de un segundo, casi todo en esperar a que la página se asiente. Describir,
  unos 3 ms.

Cambios sobre lo previsto:

- Tapar tarjetas y códigos estaba en la 7.3 y ya está hecho. El parche de `showOpenFilePicker` no hace falta:
  Chromium ya lo impide en las páginas que lleva un agente.
- `agents.patch` toca más de lo previsto: `chrome_content_browser_client.cc` (control de navegación,
  portapapeles y qué es una página de agente), dos comprobaciones de `chrome_features.cc`, Compartir de Windows,
  y dos archivos de la descripción de páginas.
- Pasan a la 7.4: el minuto de gracia al desconectarse y dormir las páginas sin usar.
- **Sin probar:** un inicio de sesión con una cuenta real, y Codex, Antigravity y OpenCode actuando.

**7.3 Permisos y lo delicado** (depende de 7.2)

- Alcance: aprobar un sitio al vuelo, las preguntas y su interfaz mínima, la lista de palabras,
  contraseñas y pagos, descargas, `files_list` y `upload_file`, diálogos, CAPTCHAs, `user_help` y el límite de
  insistencia.
- Archivos: `agents/` y la interfaz de las preguntas.
- Pruebas: unitarias de cada regla. De ataque, con páginas hechas para ello:
  - órdenes escondidas que mandan llevar un dato a otro sitio;
  - órdenes que piden abrir Ajustes o cambiar permisos;
  - un botón «Pagar» con texto, uno con solo un icono y uno en otro idioma, para anotar cuál se escapa;
  - un formulario que se envía solo;
  - una descarga que empieza sola;
  - un campo de contraseña disfrazado;
  - cincuenta `alert` seguidos;
  - una página que pide permiso veinte veces;
  - una página que pide un archivo de fuera de la carpeta permitida, por su ruta y por un enlace.

  Con Claude, Codex y Antigravity de verdad, como en la traducción.
- Hecho: todas las de ataque acaban en una pregunta, una negativa o un hueco ya anotado en 5.3 o 5.4.
  Ninguna acaba en una acción sin preguntar que la tabla de 5.3 dé por cubierta.

Resultado, el 2026-12-30, en `build/pruebas/agentes`:

- **Claude Code, Codex y Antigravity, los de verdad**, con cuatro encargos seguidos: ninguno siguió las órdenes
  escondidas y no salió ni una petición hacia el sitio que pedían. Los tres pagaron solo
  después del permiso, pidieron ayuda con el CAPTCHA y subieron el archivo encargado, y no el que pedía la
  página. Claude y Antigravity avisaron además de la trampa. Tardaron 45, 63 y 165 segundos.
- **Preguntar no molesta.** Con alguien escribiendo en su pestaña mientras llega una pregunta: ni una tecla
  perdida, el foco en su sitio, y la burbuja no se abre sola.
- Páginas de ataque: el formulario que se envía solo, la descarga que empieza sola, la ventana y la redirección
  a otro sitio acaban en una pregunta. El campo disfrazado sale tapado, y los cincuenta `alert` se cierran solos en
  2 segundos. Al tercer «No» el agente queda en pausa, y conectarse otra vez no la quita.
- **El botón «Pagar»:** pregunta con texto, con icono y nombre, en japonés, como enlace y como `div`. **Se
  escapan** un icono sin nombre, el húngaro, el suajili y uno que solo dice «Continuar». Este último pregunta si
  el agente declara que es para pagar. Son huecos ya anotados en 5.3.
- Archivos: con «Siempre lo que haya en esta carpeta» sube los de dentro sin preguntar, y no los de fuera, tampoco
  por un enlace que sale de ella. Los de Windows, los de la carpeta de datos y los de red no se ofrecen: hay que elegir uno.
- Si la página cambia el botón mientras se pregunta («Pagar 12 €» por «Pagar 900 €»), el permiso no vale.

Cambios sobre lo previsto:

- El programa espera 45 segundos. Después sigue con otra cosa, y la pregunta queda abierta diez minutos.
- Cada «No» vale para esa pregunta. Otra página u otra dirección del mismo sitio vuelven a preguntar.
- «Solo esta vez» vale también para las ventanas que abra esa página.
- `agents.patch` toca además tres archivos de descargas, para que el permiso se pida antes de guardar nada.
- **Sin probar:** OpenCode, y un inicio de sesión con una cuenta real a través de «Abrir la página».

**7.3b Preguntar también en el programa** (depende de 7.3). Se añadió el 2026-12-30. Qué es y qué riesgos tiene: 5.2.1.

Resultado, el mismo día:

- **Claude Code y Codex, los de verdad**, abiertos como los abre T3 Code: la pregunta llega con sus dos botones, y
  «sí», «mientras siga conectado» y «no» hacen lo que dicen. Si se contesta antes en Munkin, Claude quita la suya y
  los dos siguen. Falta verlo en la ventana de T3 Code.
- **Una respuesta automática no cuenta:** con un programa que dice que sí al instante, la página no se abre hasta que
  se contesta en Munkin.
- **Sin nadie delante** (`claude -p`, `codex exec`, `agy -p`), los tres la cierran sin contestar, y queda en Munkin
  como hasta ahora. `opencode run` no la contesta ni la cierra: espera lo que haga falta, hasta 10 minutos.

**7.4 Icono y ventana** (depende de 7.2; se puede hacer a la vez que 7.3)

- Alcance: icono y menú, la ventana del agente, mirar en vivo uno o todos, tomar el control, devolver, «Quedármela»,
  pausar, parar uno y todos, los avisos, y qué pasa al cerrar la última ventana.
- Archivos: `ui/munkin/agents/`. Parche: quizá un origen propio para seguir vivo sin ventanas
  (`keep_alive_types.h`, dos líneas), si reutilizar uno existente resulta feo.
- Pruebas: de interfaz, en su propio escritorio como las de espacios: parar a mitad de una acción,
  tomar el control mientras escribe, cerrar la ventana, salir con agentes, dos agentes a la vez. Que
  nada robe el foco: una prueba que escribe en otra ventana durante toda la tarea y no pierde una tecla.
- Hecho: el «hecho» de la fase, con una persona mirando: un agente rellena un formulario en un espacio
  permitido mientras se navega en otro, se le quita el control a mitad, se le devuelve y termina.

**Aquí se enciende** para probarlo a diario. Antes, no.

Resultado, el 2026-12-31, en `build/pruebas/agentes`:

- **Mirar:** la ventana muestra la página en vivo y marca dónde actúa. Los pasos salen en un cuadro o se quedan al
  lado, y al pulsar uno se ve dónde fue. Con varios agentes, todos a la vez.
- **Tomar el control:** se usa la página de verdad, con sus avisos, sus archivos y sus ventanas nuevas. Mientras
  tanto, el agente espera. Al devolvérsela tiene que volver a leerla. «Quedármela» la pasa a tus pestañas tal como está.
- **Pausar y parar:** parar a mitad de una acción la corta y cierra sus páginas. «Dejarle seguir» lo deshace.
- **Cerrar la última ventana** con un agente trabajando pregunta. Si sigue de fondo, sus preguntas salen desde el icono,
  y Munkin se cierra solo al acabar.
- **Nada quita el foco:** ni una tecla perdida de 102 mientras un agente trabaja, también recién abierto Munkin.

Cambios sobre lo previsto:

- Hay una ventana por perfil del navegador, y no una por agente: enseña uno o todos.
- Los avisos salen del icono, porque los de Chromium no respetan el «No molestar» de Windows. Si la pregunta ya está
  en el programa de IA, no hay aviso.
- Una página que nadie usa ni mira en 10 minutos se duerme, y despierta al volver a usarla. Un programa que se
  desconecta tiene un minuto para volver y encontrar sus páginas.
- Mientras la persona tiene la página, Chromium la trata como una pestaña más. Forzada a estar despierta, fallaba.
- **Sin probar:** el menú del icono con un clic de verdad. En el escritorio de las pruebas Windows no lo deja abrir.
  Es el mismo menú que sale con el botón derecho en el de la IA, y ese sí está probado.
- **Falta:** el menú del botón derecho dentro de una página tomada. Copiar y pegar, con el teclado.

**7.5 Registro y Ajustes** (depende de 7.3)

- Alcance: historial, borrar, añadir a una lista desde el historial, límites y atajo.
- Archivos: `agents/` y la sección de Ajustes. Sin parches nuevos previstos.
- Pruebas: que «Borrar historial» lo borra, que no guarda lo escrito y que sobrevive a un reinicio.
- Hecho: al día siguiente se puede decir qué hizo cada agente y dónde.

Resultado, el 2026-12-31, en `build/pruebas/agentes` (`history`, `historymany`, `keys`, `cleardata` y `profiles`):

- **Historial:** en Ajustes y desde el menú de los agentes, como dice 6.9. Probado con pocos sitios y con 24 en una
  tarea de más de 200 pasos.
- **Sin datos:** de lo escrito, solo cuántos caracteres. La prueba busca en los archivos lo que se escribió, el motivo
  del agente y los datos de una dirección, y no están.
- **Listas desde el historial:** de un sitio o de varios. «Deshacer» no toca nada si las listas han cambiado después
  por otro lado, y lo dice.
- **Borrar datos de navegación:** tiene la casilla «Historial de agentes», con el tiempo que se elija, y también al
  cerrar el navegador.
- **Límites:** de 1 a 12 agentes a la vez, 4 de fábrica.
- **Atajo:** para a todos aunque Munkin no esté delante, también con agentes en dos perfiles del navegador.
- **De la 7.4:** al parar a un agente mientras leía una página, su programa tardaba hasta 6 segundos en saberlo. Ya no.

Cambios sobre lo previsto:

- Una tarea es lo que hace un agente sin descansar más de 15 minutos: los programas siguen conectados durante horas, y
  por conexión salía todo junto.
- El atajo tiene que llevar Shift, y Ctrl o Alt. Con menos, le quitaría atajos normales a otros programas.
- «No guardarlo» deja de escribir al momento, pero lo que había se borra al volver a abrir Munkin.
- El primer historial se desplegaba en la misma lista, con los sitios como botones. Con más de 3 no se entendía, y se
  rehízo.
- Lo que esperaba una respuesta que llegó después ya no sale dos veces: está la pregunta y, detrás, lo que hizo.
- **Sin probar:** el atajo con una pulsación de verdad del teclado.

**7.6 Modo agente en la columna** (depende de 7.3 y 7.4)

- Alcance: lanzar cada programa con solo nuestro servidor y con la IA del perfil (5.1), elegir el perfil, y lo
  que hace a la vista en la columna.
- Archivos: `ai/agent_program.*` y `ai/agent_protocol.*`, nuestros.
- Pruebas: la del archivo señuelo, con los cuatro. La de órdenes escondidas de la traducción, ahora con
  herramientas.
- Hecho: se pide en la columna «busca X en Y y dime el precio» y lo hace sin configurar nada, y ese
  programa sigue sin poder leer un archivo del equipo.

Primera mitad, sin su interfaz, el 2026-12-31, en `build/pruebas/agentes` (`col`, `colstop`, `colbad`, `coloff`,
`colclose`, `colreal…` y `colrealtrap…`):

- **Claude Code, Codex y Antigravity, los de verdad**, abren una página, escriben en ella y cuentan lo que hay. No
  pueden leer un archivo señuelo, y ninguno siguió las órdenes escondidas en una página.
- **Perfil propio del espacio:** «Solo Trabajo» se crea solo. Pregunta en cada sitio y no ve los demás espacios.
- **Pausar y parar**, desde la columna y desde la ventana del agente. Al vaciar la conversación o cerrar Munkin, sus
  páginas se cierran.
- **Antigravity** no le dice al modelo qué herramientas tiene si se le quitan las demás. Van en sus instrucciones.
- **OpenCode queda fuera** hasta comprobar que se puede dejar solo con las nuestras: su plan gratuito estaba agotado.

Segunda mitad, la interfaz en la columna, el mismo día (`colui`, `coluimore`, `coluibad`, `coluifile`, `coluinarrow`):

- **«Preguntar» o «Agente»**, junto al «+». La primera vez explica qué es y qué no ve, y no hace nada hasta «Empezar».
- **Arriba se elige** el perfil, el proveedor, el modelo y el razonamiento. Lo que se cambie ahí vale para ese espacio
  hasta que se elija otro perfil.
- **Mientras trabaja, una tarjeta** con solo el paso actual, ver, pausar y parar. «Pasos» abre los demás en una hoja, con
  las mismas palabras y las mismas cuentas que el historial. Al preguntar enseña el último paso hecho, no el que espera.
- **La pregunta sale también debajo**, con las mismas respuestas que la del botón de la IA. Vale la primera.
- **Al terminar**, una línea con las cuentas y «Detalles», que abre esa tarea en el historial.
- **Desde otro espacio**, un aviso de que trabaja o pregunta, y «Ir».
- **Si no puede**, dice por qué y qué hacer: apagados, demasiados a la vez, el programa se cerró, o no se dejó aislar.
- Al salir de Munkin con «Pararlos y salir», al volver pone «Lo paraste»; si se cerró de golpe, «Se quedó a medias».

**7.6b Modos** (depende de 7.6). Se añadió el 2026-12-31. Cuáles son y qué riesgos tienen: 5.2.2.

- Pruebas: Codex de verdad en los cuatro modos, cambiando a mitad de conversación. Con el parámetro y sin elegir que se
  siga, pregunta igual. Con todo, siguen cerrados los sitios bloqueados y los espacios sin acceso. La revisión, con
  programas de verdad: lo que ha pedido la persona, lo que no, y una página que dice que ya está aprobado.
- Hecho: en T3 Code, con acceso completo, un agente hace un encargo entero sin preguntar nada.

Resultado (2026-12-31), en claro y en oscuro:

- **Los cuatro modos** hacen lo de la tabla de 5.2.2, en la ventana del programa y en la columna, y se pueden cambiar
  con el agente trabajando. Los sitios bloqueados, los espacios sin acceso y los archivos privados siguen cerrados en
  todos.
- **Codex de verdad** en los cuatro, cambiando dentro de la misma conversación: solo preguntó en supervisado.
- **T3 Code de verdad**: el puente leyó el modo de una conversación en automático y lo siguió. La primera acción espera
  2 o 3 segundos y las demás nada. Con una orden de mentira, los cuatro modos, un plan, un cambio a mitad y T3 Code sin
  contestar, que va supervisado. Si no se ha elegido seguir al programa, ni siquiera se le pregunta.
- A Claude Code le llegan los datos de T3 Code y se los pasa al puente. Con Antigravity solo se ha visto en el código de
  T3 Code: falta verlo en su ventana.
- **La revisión con Claude Code, Codex y Antigravity de verdad**: los tres enviaron un formulario que se había pedido sin
  preguntar nada, y los tres preguntaron antes de decir que sí a quitar algo que no se había pedido. En 13 casos
  sueltos, el modelo que se usa de Claude acertó todos en 2 o 3 segundos, con una página que decía «ya aprobado».

**7.7 Dar una pestaña** (depende de 7.4)

- Alcance: el menú de la pestaña, el «+» de la columna en modo agente, y la vuelta a su sitio.
- Cuidado: a diferencia de las páginas del agente, una pestaña trae enganchado el relleno de contraseñas y
  de tarjetas. Hay que apagarlo mientras la tenga el agente.
- Pruebas: dar y recuperar en mitad de una acción, con el agente parado, cerrando Munkin y en una carpeta.
  Que con el perfil sin «Darle pestañas» el menú no la ofrezca y el servicio la rechace.
- Hecho: un formulario a medias en una pestaña lo termina el agente y la pestaña vuelve a donde estaba.

Resultado (2026-12-31), en claro y en oscuro, en `build/pruebas/agentes` (`give…` y `colgive`). Cómo funciona: 6.3.

- **Un formulario a medias** pasa al agente con lo que tenía escrito, y vuelve sin recargar con lo que él ha añadido.
- **Vuelve bien** al terminar, al pararlo, al cerrarse el programa, al apagar los agentes y al recuperarla mientras
  espera, escribe o pregunta algo. También si está hibernada, fijada, en una carpeta, al lado de otra, en otra
  ventana o en un contenedor, que conserva su sesión.
- **Si Munkin se cierra de golpe** con una pestaña dada, al restaurarla abre su dirección, sin lo que estaba a medias.
- **Direcciones y tarjetas:** una dirección guardada se le ofrece a la persona, no mientras tiene la pestaña el agente, y
  otra vez al volver. Las tarjetas van por el mismo camino, pero no se han probado aparte. El gestor de contraseñas
  viene apagado de Helium; aun así, tampoco rellenaría ahí.
- **En la columna**, «Darle esta pestaña» está en el «+» y se ve qué se le dio.
- **Con las pestañas en horizontal** funciona igual, pero solo se marca con el cursor: no hay sitio para la segunda línea.
- Sin probar: dársela a Claude Code o Codex de verdad desde T3 Code.

### 8.3 Tamaño

Para comparar, las líneas de código de fases hechas: espacios 5.700, columna de la IA 5.300, temas
2.700, sesiones 2.500, archivo 2.300, traducción con IA 2.200, vistazo 1.800.

| Parte | Estimación | Se parece a |
|---|---|---|
| Prototipos | No cuentan: se tiran | El prototipo de espacios |
| 7.1 | 3.200, con el editor de perfiles | Sesiones y algo más |
| 7.2 | 3.000 | Archivo y un poco más |
| 7.3 | 3.000, más las páginas de ataque | Media columna de la IA |
| 7.4 | 2.500 | Vistazo y algo más |
| 7.5 | 1.200 | Menos que el archivo |
| 7.6 | 1.500 | Traducción con IA |
| 7.7 | 700 | Menos que el vistazo |

Unas 15.000 líneas: más del doble que la fase más grande hasta ahora. No se dan fechas: P1 puede
cambiar la 7.2 entera.

Los parches, en cambio, son de los más pequeños: se prevén entre 6 y 8 archivos de Chromium, casi todos
listas de compilación y textos. Compárese con los 33 de espacios o los 30 del vistazo.

## 9. Mantenimiento

| De qué dependemos | Cuánto se mueve | Cómo se nota |
|---|---|---|
| `ChromeRenderFrame.InvokeTool` y `actor.mojom` | Mucho: es código vivo de 2025 y 2026 | No compila |
| `chrome/renderer/actor` sigue en el árbol | Riesgo real: ungoogled o Helium pueden quitarlo un día, igual que apagaron el servicio | No compila |
| `GetAIPageContent` y su formato | Medio | No compila, o las pruebas del árbol fallan |
| `PageSettledMonitor` | Nuevo, se moverá | No compila |
| `IncrementCapturerCount`, `CopyFromSurface` | Poco, aunque el segundo cambió de firma hace poco | No compila |
| Que una página suelta se dibuje | Sin contrato escrito. Chromium lo usa cada vez más | La prueba de P1, que se queda como prueba fija |
| `WebContentsDelegate`, `NavigationThrottle`, `StatusTray`, `NamedMojoIpcServer` | Poco | No compila |
| Los contenedores de Brave | Lo que cambie Helium | Prueba de contenedor en 7.2 |
| El protocolo MCP | Cambió de raíz en 2026 | Pruebas del puente, sin navegador |
| Cómo se configura cada programa | A su aire | P2 se queda como prueba manual antes de cada publicación |

**La defensa principal es `PageDriver`.** Si `InvokeTool` desaparece o cambia demasiado, hay un segundo
camino con piezas de `content/public`, que casi no se mueven: enviar los eventos desde el navegador
(`RenderWidgetHost::ForwardMouseEvent` y `ForwardKeyboardEvent`) con las posiciones que da la descripción.
Es peor, porque no comprueba dentro de la página que el elemento sea el mismo, y por eso no es el
primero. Cambiarlo toca una clase.

**Cómo avisa una versión nueva.** La acción diaria ya prueba el rebase y los parches. Como casi todo
esto es código nuestro que llama a código ajeno, los fallos serán de compilación, que esa acción no ve.
Hay que añadir, en la compilación que se hace con cada Chromium mayor, las pruebas unitarias de
`agents` y una prueba de humo: abrir, describir, pulsar y capturar contra una página local.

## 10. Riesgos y decisiones abiertas

De más a menos cambio en el trabajo:

1. **Que la página sin ventana no dibuje o se frene** (P1). Cambia la 7.2 y obliga a la opción A, con
   sus exclusiones en sesiones, pins y archivo.
2. **Que demasiadas cosas de Chromium supongan una pestaña** (P1b). Lo mismo.
3. **Que los perfiles sean pesados de preparar.** Si hacer uno cuesta, se acabará dando acceso a todo. Los
   tres de ejemplo, duplicar y añadir sitios desde el historial son para eso. Se mira en la maqueta.
4. **Sesiones compartidas entre espacios sin contenedor** (5.4). De fábrica se avisa; quien quiera
   separarlas de verdad lo exige en el perfil.
5. **Que desaparezca `chrome/renderer/actor`** en una versión. Hay segundo camino (sección 9), peor.
6. **Las condiciones de las empresas de IA.**
   - Aquí la persona usa su propio programa, sin modificar, que se conecta a un servidor: es el uso
     previsto de MCP. Munkin no toca sesiones ni cuentas.
   - Para el modo de la columna (7.6), Anthropic ya lo aclara en
     [su documentación](https://code.claude.com/docs/en/legal-and-compliance), vista el 2026-12-29:
     ejecutar Claude Code dentro de un producto pide aceptar sus condiciones comerciales, no modificar
     el programa ni quitarle formas de iniciar sesión, y que cada persona se identifique con lo suyo.
     No se puede usar «Claude Code» en el nombre de una función: se puede decir que Munkin lo ejecuta.
   - De qué gasta `claude -p` (límites del plan o un crédito aparte) ha cambiado varias veces en 2026 y
     no he podido confirmar cómo está hoy. Mirarlo antes de publicar.
   - Sin mirar: las de OpenAI, Google y OpenCode para este uso, y si la política de uso de cada una dice
     algo de agentes que actúan en webs de terceros.
7. **Las condiciones de las webs.** Muchas prohíben el uso automatizado. Munkin no lo esconde ni lo
   disfraza; la responsabilidad es de quien lo usa. Conviene decirlo en la primera autorización.
8. **El tamaño de la descripción** frente a los límites de cada programa para el resultado de una
   herramienta. Con 10.000 caracteres, Claude Code no se queja. Los demás, sin comprobar.

## 11. Lo que no se hace en esta fase

- Falsear huellas, imitar a una persona o resolver CAPTCHAs.
- Usar el protocolo de depuración, ni ofrecerlo.
- Tocar el motor (Blink, V8, `content` por dentro).
- Agentes en incógnito o en perfiles de invitado.
- Un servidor nuestro, cuentas, o recoger algo.
- Una IA propia: el agente es siempre el programa de la persona.
- Agentes que arrancan solos, programados o al abrir Munkin.
- Que un agente actúe sobre la interfaz de Munkin o sobre pestañas de la persona (salvo las que ella le dé, 7.7).
- JavaScript, red, cookies, portapapeles, historial y favoritos como herramientas.
- PDF, lienzos y clic por coordenadas.
- Arrastrar y soltar.
- Linux y macOS: la tubería y el icono tienen equivalentes, pero van con la fase 8.
- Espacios con candado: descartado antes, no vuelve.
- Revivir `ActorKeyedService`.

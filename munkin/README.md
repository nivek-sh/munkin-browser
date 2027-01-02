# Desarrollar Munkin en Windows

Todo lo propio de Munkin vive en esta carpeta, en `patches/munkin/` y en `chromium/`. El resto es
Helium y no se edita. El plan completo está en [PLAN.md](PLAN.md).

## Preparar una máquina

Hace falta Windows 11, Git, 7-Zip o NanaZip, y al menos 100 GB libres (lo que pide Chromium).

```powershell
git clone -c core.autocrlf=false -b munkin https://github.com/nivek-sh/munkin-browser.git
cd munkin-browser
git remote add upstream https://github.com/imputnet/helium.git

# Como administrador: Modo Desarrollador, Visual Studio Build Tools 2026 y SDK
.\munkin\setup-admin.ps1

# Sin permisos especiales: descarga Chromium y aplica los parches
.\munkin\munkin.ps1 setup
```

`core.autocrlf=false` es obligatorio: con finales de línea de Windows, los parches no aplican.

## Día a día

```powershell
.\munkin\munkin.ps1 build     # compila
.\munkin\munkin.ps1 run       # abre Munkin con un perfil de desarrollo aparte
.\munkin\munkin.ps1 status    # en qué versión de Helium estamos y cuál es la última
.\munkin\munkin.ps1           # lista todos los comandos
```

Todo lo descargado y compilado queda en `build/`, que git ignora.

La primera compilación tarda horas; las siguientes solo rehacen lo que cambia. Con 32 GB de RAM,
12 hilos (`build -j 12`) caben si no hay otro trabajo pesado abierto; si la memoria se agota, basta
con repetir el comando con menos y sigue donde estaba. Excluir `build/` de Windows Defender
acelera bastante.

## La versión para instalar

```powershell
.\munkin\munkin.ps1 package            # la compila y crea su instalador; -j N para usar otros hilos
.\munkin\munkin.ps1 package installer  # solo vuelve a crear el instalador
```

Queda en `build/release/munkin-<versión>-instalador.exe`. La primera vez tarda horas y ocupa unos 40 GB;
después, solo rehace lo que cambia. No es la de cada día: va optimizada, en un solo archivo, y se
compila en una copia del código, `build/release/src`, para inutilizar allí las direcciones de Google
y de otros que quedan en Chromium (`domain_substitution.list`). En `build/src` ese paso cambiaría los
archivos con los que trabajan los parches.

- **El instalador** es `munkin/installer/munkin.nsi`: una ventana con un botón. El trabajo lo hace el
  `setup.exe` de Chromium, que él lleva dentro. Con `/S` no enseña nada, y con `/NODESKTOP` no pone
  el acceso directo del escritorio. Deja dicho que el navegador empiece en español, como él, y no en
  el idioma de Windows.
- **Instala** solo para el usuario, en `%LOCALAPPDATA%\Munkin\Application`, con `munkin_mcp.exe` al
  lado. Los datos van en `%LOCALAPPDATA%\Munkin\User Data`. Se desinstala desde Windows, y los datos
  solo se borran si se marca.
- **Junto a Helium y Chrome.** Los tres se llaman `chrome.exe`, así que `patches/munkin/installer.patch`
  hace que Munkin no use las entradas del registro que llevan el nombre del archivo.
- **No va firmado.** Windows avisa si el archivo se ha descargado, pero no si se ha creado en el equipo.

## Publicar una versión

```powershell
.\munkin\munkin.ps1 publish "Qué hay de nuevo"   # sube la última versión compilada
```

Sube el instalador y `appcast-win-x86_64.xml` a una release de GitHub, `v<versión>`, sobre el commit del
que sale. Los Munkin instalados miran ese archivo cada hora, en `releases/latest`, y se actualizan solos:
descargan el instalador, comprueban la firma y lo ejecutan con `/S`. La versión nueva se pone al reiniciar.

- **La versión** son los tres primeros números de Helium y el de `munkin/revision.txt`, que `publish` sube
  al terminar y `sync` devuelve a 1 cuando cambian los otros.
- **La firma** es la clave `updates.pem`, que solo está en WSL (`~/.local/share/munkin-keys`) y en
  Vaultwarden. La pública va en `munkin/flags.gn`. Si se pierde, los instalados no se pueden actualizar.
- **Solo se actualiza lo instalado** con el instalador. Una compilación de desarrollo no busca nada.
- **Para probarlo sin publicar:** `publish appcast http://127.0.0.1:<puerto>` lo firma para esa dirección, y
  Munkin lo busca ahí con `--custom-update-server-url=http://127.0.0.1:<puerto>/`.

## Crear un parche

Los parches se editan sobre el código ya parcheado de `build/src`, con `q` (compatible con quilt):

```powershell
.\munkin\munkin.ps1 q pop helium/windows/updater/update-notifications.patch  # último del core
.\munkin\munkin.ps1 q new munkin/mi-funcion.patch
.\munkin\munkin.ps1 q add chrome/browser/ui/browser.cc                        # antes de editarlo
# ...editar...
.\munkin\munkin.ps1 q refresh
.\munkin\munkin.ps1 push                                                      # el resto encima
```

Cuando ya exista algún parche de Munkin, el primer `q pop` va al último de ellos. Un parche creado
después de los de `helium-windows` acabaría en su checkout en vez de en este repo.

Los archivos nuevos no van en parches: se crean en `build/src` y se registran con
`.\munkin\munkin.ps1 add <ruta>`, que los mueve a `chromium/`.

Para eliminar un parche, `q delete -r` y borrar también su archivo de `patches/munkin/`.

Antes de hacer commit, `.\munkin\munkin.ps1 unmerge` devuelve los parches a `patches/`. Para seguir
trabajando, `.\munkin\munkin.ps1 merge`.

## Nombre y logo

- **Nombre.** `chromium/tools/grit/grit/munkin_name.py` cambia «Chromium» y «Helium» por «Munkin»
  al empaquetar los textos, en todos los idiomas y sin tocar las traducciones. Conserva «Helium»
  donde se habla de sus socios y de su desarrollo, porque no son nuestros.
- **Logo.** Los originales son los SVG de `munkin/branding/`. `munkin/branding.py` dibuja con ellos
  los iconos de todos los tamaños y los pone donde Helium pone los suyos. Tras cambiar un SVG,
  `.\munkin\munkin.ps1 resources` y volver a compilar. Los SVG solo pueden tener `rect` y `path`, con
  coordenadas absolutas. Un hueco es un contorno dentro de otro, trazado en sentido contrario.
- **Identidad en Windows.** `patches/munkin/identity.patch`: carpetas, registro e identificadores.

## Servicios

Munkin no usa los servidores de Helium. Sus direcciones están cambiadas en
`chromium/components/helium_services/` por las nuestras, y `patches/munkin/services.patch` ajusta lo
que depende de ellas:

- [`munkin-filters`](https://github.com/nivek-sh/munkin-filters): las listas de uBlock y los `!bangs`.
- `munkin-services`, en `https://munkin.nivek.sh`: componentes, notificaciones push, diccionarios y las
  páginas de privacidad y contacto.

Antes de compilar, `check_servers` en `munkin/munkin.py` busca direcciones de Helium y se para si
aparece una que no conoce. Entonces hay que ver qué hace: si conecta, se quita; si no, se añade a
`HELIUM_ADDRESSES` con el motivo.

Las extensiones se instalan y se actualizan directamente desde Google. `patches/munkin/webstore.patch`
añade la versión que Google exige y quita las cookies, para que no sepa de qué cuenta son.

## Actualizar a la última versión de Helium

Cada día, `.github/workflows/munkin-upstream.yml` mira si hay una versión nueva. Si la hay, prueba el
rebase y todos los parches con `munkin/check_release.py`, y abre un issue: o está lista para
actualizar, o dice en qué commit choca o qué parches no aplican. No compila ni cambia nada. Si el
repositorio tiene los issues apagados, lo que falla es la propia acción, y GitHub avisa por correo.

De las acciones de Helium solo está activa «Check patch series correctness». Las demás publicarían
versiones suyas aquí o descargarían Chromium entero con cada push, y están desactivadas en la
pestaña Actions.

```powershell
.\munkin\munkin.ps1 pop
.\munkin\munkin.ps1 unmerge
.\munkin\munkin.ps1 sync
.\munkin\munkin.ps1 reset
.\munkin\munkin.ps1 setup
```

Si hay conflictos, se resuelven como en cualquier rebase, se termina con `git rebase --continue` y
se repite `sync`. El estado anterior queda en el tag `munkin-before-<versión>`.

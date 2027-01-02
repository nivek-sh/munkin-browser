#!/usr/bin/env python3
# Copyright 2026 The Munkin Authors
# You can use, redistribute, and/or modify this source code under
# the terms of the GPL-3.0 license that can be found in the LICENSE file.
"""
Munkin development commands. Run them through munkin.ps1.

Munkin is this repository: Helium's core with our patches on top. The Windows
build comes from an unmodified helium-windows checkout in build/win, pinned in
munkin/upstream.json. It expects Helium in its own submodule, so the paths it uses
are pointed at this repository before its modules are imported.
"""

import email.utils
import json
import os
import re
import shutil
import subprocess
import sys
import time
import urllib.request
from compression import zstd
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / 'build'
WIN = BUILD / 'win'
PINS = ROOT / 'munkin' / 'upstream.json'
RELEASE = BUILD / 'release'
# How Helium is usually run, see fetch_pgo_profile().
PGO_PROFILE = 'chrome/build/pgo_profiles/helium.profdata'
SEVENZIP_KEY = r'SOFTWARE\Microsoft\Windows\CurrentVersion\App Paths\7zFM.exe'
# Where the versions of Munkin are. The browser looks for them there, see
# kUpdateBaseUrl in components/helium_services/helium_services_helpers.cc.
REPOSITORY = 'nivek-sh/munkin-browser'
APPCAST = 'appcast-win-x86_64.xml'
REVISION = ROOT / 'munkin' / 'revision.txt'
# Signs the updates. Only in WSL, and never in the repository.
UPDATE_KEY = '~/.local/share/munkin-keys/updates.pem'
RELEASES = 'https://api.github.com/repos/imputnet/helium-windows/releases?per_page=30'

# These commands of helium-windows would rebase onto Helium's main branch, or
# create worktrees of helium-windows rather than of this repository.
BLOCKED = {'pull': "use 'munkin sync'", 'wt': 'worktrees are not supported yet'}


# Files that name an address of Helium without ever connecting to it
HELIUM_ADDRESSES = {
    # Adds usage data to extension updates, only if they come from this domain
    'chrome/browser/extensions/updater/chrome_extension_downloader_factory.cc',
    # Contact details of the Linux package, which Munkin doesn't have yet
    'chrome/installer/linux/common/chromium-browser.info',
    # The hint in an empty text field, on a page that Munkin doesn't show
    'chrome/browser/resources/settings/privacy_page/services_page.html',
}


class MunkinError(Exception):
    pass


def git(*args, repo=ROOT, check=True):
    """Runs git and returns its output"""
    result = subprocess.run(['git', '-C', str(repo), *args], text=True, encoding='utf-8',
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if check and result.returncode != 0:
        raise MunkinError(f'git {" ".join(args)} failed:\n{result.stderr.strip()}')
    return result.stdout.strip() if check else result.returncode


def find_visual_studio():
    """
    Tells Chromium where Visual Studio 2026 is. It only looks in Program Files,
    but the Build Tools are installed in Program Files (x86).
    """
    if 'vs2026_install' in os.environ:
        return
    vswhere = Path(os.environ['ProgramFiles(x86)'],
                   'Microsoft Visual Studio/Installer/vswhere.exe')
    if vswhere.exists():
        path = subprocess.run([str(vswhere), '-products', '*', '-latest', '-version',
                               '[18.0,19.0)', '-property', 'installationPath'],
                              check=True, text=True, stdout=subprocess.PIPE).stdout.strip()
        if path:
            os.environ['vs2026_install'] = path


def load_dev():
    """Imports dev.py of helium-windows, set up to build this repository"""
    # pylint: disable=import-outside-toplevel,import-error
    # Only here, so that 'sync' also works on Linux, see check_release.py.
    import _winapi
    import winreg

    sys.path[:0] = [str(WIN), str(ROOT / 'utils')]
    import scripts

    scripts.HELIUM_REPO = ROOT
    scripts.BUILD_DIR = BUILD
    scripts.SOURCE_TREE = BUILD / 'src'
    scripts.DOWNLOAD_CACHE = BUILD / 'download_cache'
    scripts.OUT_DIR = scripts.SOURCE_TREE / 'out' / 'Default'

    import branding
    import dev

    # Its icons are generated from Helium's, by their path in the submodule.
    # Only this folder is linked, since linking all of this repository would
    # put build/win inside of itself.
    resources = WIN / 'helium-chromium/resources'
    if not resources.exists():
        _winapi.CreateJunction(str(ROOT / 'resources'), str(resources))

    try:
        winreg.CloseKey(winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, SEVENZIP_KEY))
    except OSError:
        # 7-Zip isn't installed, but NanaZip provides the same command.
        dev.USE_REGISTRY = '7z'

    upstream_resources = dev.source.copy_resources

    def copy_resources():
        upstream_resources()
        branding.install(scripts.SOURCE_TREE, [WIN / 'resources/platform_resources.txt',
                                               ROOT / 'resources/helium_resources.txt'])

    dev.source.copy_resources = copy_resources

    upstream_autoninja = dev.gn.autoninja

    def autoninja(*args):
        check_servers(scripts.SOURCE_TREE)
        write_version(scripts.SOURCE_TREE)
        drop_stale_welcome_page(scripts.SOURCE_TREE, scripts.OUT_DIR)
        return upstream_autoninja(*args)

    dev.gn.autoninja = autoninja

    upstream_args = dev.gn.args
    flags = (ROOT / 'munkin' / 'flags.gn').read_text(encoding='utf-8')
    dev.gn.args = lambda arm, is_dev: upstream_args(arm, is_dev) + flags
    return dev


def drop_stale_welcome_page(tree, out):
    """
    Removes the bundled welcome page if its sources are newer. Its build only
    depends on the folders they are in, so changes inside a file go unnoticed.
    """
    bundle = out / 'gen/components/helium_onboarding/dist/index.html'
    page = tree / 'components/helium_onboarding'
    if bundle.exists():
        built = bundle.stat().st_mtime
        if any(path.stat().st_mtime > built for folder in ('src', 'public')
               for path in (page / folder).rglob('*')):
            shutil.rmtree(bundle.parent)


def check_servers(tree):
    """
    Stops the build if the source tree refers to a server of Helium that we don't
    know. Munkin must not contact them, and a new release could add one.
    """
    helium = re.compile(rb'helium\.computer|imput\.net|heliumconnectivitycheck')
    paths = {tree / path.relative_to(ROOT / 'chromium')
             for path in (ROOT / 'chromium').rglob('*')}
    applied = (tree / '.pc/applied-patches').read_text(encoding='utf-8').split()
    for patch in applied:
        folder = tree / '.pc' / patch
        paths.update(tree / path.relative_to(folder) for path in folder.rglob('*'))
    for folder in ('components/helium_onboarding/src', 'third_party/ublock'):
        paths.update((tree / folder).rglob('*'))

    known = {tree / path for path in HELIUM_ADDRESSES}
    found = []
    for path in sorted(paths - known):
        if path.is_file():
            content = path.read_bytes()
            found += [f'{path}:{content.count(b'\n', 0, match.start()) + 1}'
                      for match in helium.finditer(content)]
    if found:
        raise MunkinError("these files refer to Helium's servers, see check_servers in munkin.py:\n"
                       + '\n'.join(found))


def copy_for_release(tree):
    """
    Copies the source tree to build/release/src and disables there the addresses
    of Google and others that Chromium still has, as in Helium's releases. In the
    tree itself it would change the files that the patches and git work with.

    Only copies what has changed, and keeps the dates, so that a second release
    compiles only that. What has changed since the last copy is dated now: it may
    be older than what was compiled from the previous version of it, if it changed
    meanwhile, and then it would be left out of the release without a word.
    """
    import domain_substitution # pylint: disable=import-outside-toplevel,import-error

    copy = RELEASE / 'src'
    record = RELEASE / 'last-copy.json'
    # The files of the previous copy that don't have the date of the tree.
    previous = json.loads(record.read_text('utf-8')) if record.exists() else None
    started = time.time_ns()
    print(f'copying the source tree to {copy}')
    robocopy = subprocess.run(['robocopy', str(tree), str(copy), '/MIR', '/MT:16', '/R:1', '/W:1',
                               '/NDL', '/NJH', '/NJS', '/NP', '/NC', '/NS', '/FP',
                               # Only the copy has it, and everything is compiled with it.
                               '/XF', str(copy / PGO_PROFILE),
                               '/XD', str(tree / 'out'), str(tree / '.pc'), str(copy / 'out')],
                              check=False, stdout=subprocess.PIPE, text=True, errors='replace')
    # Up to 7 it only tells what it did, and 8 is that some file wasn't copied.
    # Chromium's tests have a few links to folders, or to files that it lacks.
    failed = re.findall(r'ERROR \d+ \(0x\w+\) .*?(\w:\\.*)', robocopy.stdout)
    failed = [path for path in failed if os.path.isfile(path) or not os.path.islink(path)]
    if robocopy.returncode > 15 or failed:
        raise MunkinError(f'robocopy failed with {robocopy.returncode}:\n{robocopy.stdout}')

    names = ROOT / 'domain_substitution.list'
    domain_substitution.apply_substitution(ROOT / 'domain_regex.list', names, copy, None)
    for name in filter(None, names.read_text(encoding='utf-8').splitlines()):
        if (copy / name).exists():
            date = (tree / name).stat()
            os.utime(copy / name, ns=(date.st_atime_ns, date.st_mtime_ns))

    dated = {}
    if previous:
        substituted = set(names.read_text(encoding='utf-8').splitlines())
        for line in robocopy.stdout.splitlines():
            path = Path(line.strip())
            if not line.strip().startswith(str(tree)) or not path.is_file():
                continue
            name = path.relative_to(tree).as_posix()
            date = path.stat().st_mtime_ns
            known = previous['dated'].get(name)
            if known and known[0] == date:
                # The same again, so that it's only compiled if it wasn't.
                dated[name] = known
            elif name not in substituted or date >= previous['started']:
                # Those with other addresses are copied every time.
                dated[name] = [date, started]
            else:
                continue
            os.utime(copy / name, ns=(dated[name][1],) * 2)
        changed = sum(copied == started for _, copied in dated.values())
        print(f'{changed} files have changed since the last copy')
    record.write_text(json.dumps({'started': started, 'dated': dated}), encoding='utf-8')
    return copy


def fetch_pgo_profile(tree):
    """
    Downloads how Helium is usually run, published by them for each version, which
    the compiler uses to make the browser faster. Returns whether there is one.
    """
    import pgo_profile # pylint: disable=import-outside-toplevel,import-error

    base = f'{pgo_profile.URL}/profiles/windows-x86_64'
    try:
        entry = pgo_profile.pick(json.loads(pgo_profile.fetch(f'{base}/index.json')),
                                 pgo_profile.CHROMIUM_VERSION)
        if not entry:
            print(f'no pgo profile for {pgo_profile.CHROMIUM_VERSION}')
            return False
        # pgo_profile.py needs the zstd program, which Windows doesn't have.
        profile = zstd.decompress(pgo_profile.fetch(f'{base}/{entry["file"]}', timeout=120))
    except (OSError, ValueError, KeyError, zstd.ZstdError) as error:
        print(f'no pgo profile, since it could not be fetched: {error}')
        return False
    path = tree / PGO_PROFILE
    if not path.exists() or path.read_bytes() != profile:
        path.write_bytes(profile)
    print(f'pgo profile of {entry["version"]}')
    return True


def version():
    """
    Returns the version of Munkin: the three first numbers are those of Helium, and
    the last one is how many versions of Munkin there are on top of it
    """
    import helium_version # pylint: disable=import-outside-toplevel,import-error

    parts = helium_version.get_version_parts(ROOT, ROOT / 'munkin')
    return '.'.join(str(parts[f'HELIUM_{part}']) for part in ('MAJOR', 'MINOR', 'PATCH', 'PLATFORM'))


def write_version(tree):
    """Writes the version of Munkin where the build takes it from"""
    path = tree / 'chrome/VERSION'
    old = path.read_text(encoding='utf-8')
    new = re.sub(r'(?<=HELIUM_PLATFORM=)\d+', version().rsplit('.', 1)[1], old)
    if new != old:
        path.write_text(new, encoding='utf-8', newline='\n')


def make_installer(tree, out):
    """Puts what was compiled in a single file, see munkin/installer"""
    number = version()
    installer = RELEASE / f'munkin-{number}-instalador.exe'
    # helium.7z has the files as they are, and helium.packed.7z is compressed.
    size = round((out / 'helium.7z').stat().st_size / 1e6, -1)
    defines = {'VERSION': number, 'SIZE_MB': f'{size:.0f}', 'SETUP_EXE': out / 'setup.exe',
               'ARCHIVE': out / 'helium.packed.7z', 'OUTPUT_FILE': installer,
               'ICON_FILE': tree / 'chrome/app/theme/chromium/win/chromium.ico'}
    subprocess.run([str(tree / 'third_party/nsis/makensis.exe'), '/INPUTCHARSET', 'UTF8', '/WX',
                    '/V2', *(f'/D{name}={value}' for name, value in defines.items()),
                    str(ROOT / 'munkin/installer/munkin.nsi')], check=True)
    print(f'{installer} ({installer.stat().st_size / 1e6:.0f} MB)')


def package(dev, *args):
    """[prepare | installer | -j N] - compiles the version to install and its installer"""
    import scripts # pylint: disable=import-outside-toplevel,import-error

    tree = RELEASE / 'src'
    out = tree / 'out' / 'Release'
    jobs = '12'
    if len(args) == 2 and args[0] == '-j' and args[1].isdigit():
        jobs, args = args[1], ()
    if args not in ((), ('prepare',), ('installer',)):
        raise MunkinError(f'usage: munkin package {package.__doc__.split(' - ', maxsplit=1)[0]}')
    if args != ('installer',):
        check_servers(scripts.SOURCE_TREE)
        write_version(scripts.SOURCE_TREE)
        copy_for_release(scripts.SOURCE_TREE)
        drop_stale_welcome_page(tree, out)
        dev.gn.fetch_pgo_profile = lambda arm: fetch_pgo_profile(tree)
        flags = dev.gn.args(False, False)
        out.mkdir(parents=True, exist_ok=True)
        # Writing it again would compile everything again.
        if not (out / 'args.gn').exists() or (out / 'args.gn').read_text('utf-8') != flags:
            (out / 'args.gn').write_text(flags, encoding='utf-8')
        dev.gn.run_build_process('buildtools\\win\\gn.exe', 'gen', 'out\\Release',
                                 '--fail-on-unused-args', cwd=tree)
        if args:
            return
        os.environ['SISO_PATH'] = str(tree / 'third_party/siso/cipd/siso.exe')
        dev.gn.run_build_process(sys.executable, 'third_party\\depot_tools\\autoninja.py',
                                 '-j', jobs, '-C', 'out\\Release', 'chrome', 'setup', 'mini_installer', cwd=tree)
    make_installer(tree, out)


def sign(path):
    """Returns the signature of a file with the key of the updates, in base64"""
    script = (f'openssl pkeyutl -sign -rawin -inkey {UPDATE_KEY} '
              '-in "$(wslpath -u "$1")" | base64 --wrap=0')
    return subprocess.run(['wsl.exe', '-e', 'bash', '-o', 'pipefail', '-c', script, 'sign', str(path)],
                          check=True, capture_output=True, text=True).stdout.strip()


def make_appcast(installer, number, address):
    """Writes the file that tells the browsers what the last version is"""
    path = RELEASE / APPCAST
    path.write_text(f'''<?xml version="1.0" encoding="utf-8"?>
<rss version="2.0" xmlns:sparkle="http://www.andymatuschak.org/xml-namespaces/sparkle">
  <channel>
    <title>Munkin</title>
    <item>
      <title>Munkin {number}</title>
      <pubDate>{email.utils.formatdate(usegmt=True)}</pubDate>
      <sparkle:version>{number}</sparkle:version>
      <enclosure url="{address}/{installer.name}" length="{installer.stat().st_size}"
                 type="application/octet-stream" sparkle:os="windows"
                 sparkle:edSignature="{sign(installer)}"/>
    </item>
  </channel>
</rss>
''', encoding='utf-8', newline='\n')
    return path


def publish(*args):
    """
    [appcast <address> | <notes>] - uploads the version that "munkin package" has made, and
    the browsers that are installed get it. With "appcast", only signs it for <address>
    """
    number = version()
    installer = RELEASE / f'munkin-{number}-instalador.exe'
    if not installer.exists():
        raise MunkinError(f"{installer} doesn't exist; run 'munkin package' first")
    if len(args) == 2 and args[0] == 'appcast':
        print(make_appcast(installer, number, args[1]))
        return
    if len(args) != 1:
        raise MunkinError('usage: munkin publish "what is new"')

    # The license asks for the code of what is published.
    if git('status', '--porcelain'):
        raise MunkinError('commit or stash your changes first')
    git('fetch', '--quiet', 'origin')
    if git('merge-base', '--is-ancestor', 'HEAD', 'origin/munkin', check=False) != 0:
        raise MunkinError('push the munkin branch first')
    for name in git('ls-files', 'chromium', 'patches', 'i18n/translations', 'munkin/flags.gn',
                    'munkin/installer').splitlines():
        if (ROOT / name).stat().st_mtime > installer.stat().st_mtime:
            raise MunkinError(f"{name} is newer than the installer; run 'munkin package' again")

    tag = f'v{number}'
    files = f'https://github.com/{REPOSITORY}/releases/download/{tag}'
    appcast = make_appcast(installer, number, files)
    # It's a draft until everything has been uploaded, so that no browser sees half of it.
    subprocess.run(['gh', 'release', 'create', tag, str(installer), str(appcast), '--repo', REPOSITORY,
                    '--target', git('rev-parse', 'HEAD'), '--title', f'Munkin {number}',
                    '--notes', args[0], '--latest'], check=True)
    REVISION.write_text(f'{int(REVISION.read_text('utf-8')) + 1}\n', encoding='utf-8', newline='\n')
    print(f"published; {REVISION.name} has the number of the next one, which has to be committed")


def restore_line_endings():
    """
    Undoes the CRLF line endings that merging and unmerging patches writes to
    the series files on Windows, which would show up as changes to every line
    """
    for series in (ROOT / 'patches/series', WIN / 'patches/series'):
        # Merging moves the series of helium-windows away.
        content = series.read_bytes() if series.exists() else b''
        if b'\r\n' in content:
            series.write_bytes(content.replace(b'\r\n', b'\n'))


def run(*args):
    """[args] - runs the development build with its own profile"""
    profile = Path(os.environ['LOCALAPPDATA']) / 'Munkin' / 'dev-profile'
    subprocess.run([str(BUILD / 'src/out/Default/chrome.exe'), f'--user-data-dir={profile}',
                    '--enable-ui-devtools', *args], check=True)


def check():
    """- checks that all patches apply, on an unpatched build/src"""
    if (BUILD / 'src/.pc/applied-patches').exists():
        raise MunkinError("build/src has patches applied; run 'munkin pop' first")
    subprocess.run([sys.executable, str(ROOT / 'devutils/validate_patches.py'), '-l',
                    str(BUILD / 'src'), '-s', str(ROOT / 'patches/series'), '-p',
                    str(ROOT / 'patches'), '-v'], check=True)


def latest_release():
    """Returns the newest stable helium-windows release"""
    with urllib.request.urlopen(RELEASES, timeout=30) as response:
        releases = json.load(response)
    stable = [item['tag_name'] for item in releases
              if not item['prerelease'] and not item['draft']]
    return max(stable, key=lambda tag: tuple(map(int, tag.split('.'))))


def status():
    """- shows the Helium release Munkin is based on, and the newest one"""
    pins = json.loads(PINS.read_text(encoding='utf-8'))
    ours = git('rev-list', '--count', f'{pins["helium_commit"]}..HEAD')
    print(f'base:     helium-windows {pins["helium_windows"]} (core {pins["helium_commit"][:8]})')
    print(f'chromium: {(ROOT / "chromium_version.txt").read_text().strip()}')
    print(f'munkin:    {ours} commits on top')
    print(f'newest:   helium-windows {latest_release()}')


def borrowed(base, release):
    """
    Finds the commits after base that were cherry-picked from Helium (git cherry-pick -x).
    Returns the ones that the release has, by hash or by subject, and the ones it doesn't.
    """
    titles = {re.sub(r' \(#\d+\)$', '', title)
              for title in git('log', '--format=%s', f'{base}..{release}').splitlines()}
    landed, missing = [], []
    for item in git('log', '--reverse', '-z', '--format=%H%n%s%n%b', f'{base}..HEAD').split('\0'):
        commit, title, body = (item.lstrip('\n') + '\n\n').split('\n', 2)
        origin = re.search(r'\(cherry picked from commit ([0-9a-f]{40})\)', body)
        if not origin:
            continue
        found = (re.sub(r' \(#\d+\)$', '', title) in titles or
                 git('merge-base', '--is-ancestor', origin[1], release, check=False) == 0)
        (landed if found else missing).append((commit, title))
    return landed, missing


def sync(*args):
    """[release] - rebases Munkin onto a helium-windows release, by default the newest"""
    if len(args) > 1:
        raise MunkinError('usage: munkin sync [release]')
    if git('status', '--porcelain'):
        raise MunkinError('commit or stash your changes first')
    if (WIN / 'patches/series.merged').exists():
        raise MunkinError("run 'munkin pop' and 'munkin unmerge' first, "
                         'so that no patch edits are lost')

    pins = json.loads(PINS.read_text(encoding='utf-8'))
    release = args[0] if args else latest_release()

    # A Windows release pins the exact core commit that it was built from.
    git('fetch', '--quiet', '--tags', 'origin', repo=WIN)
    git('fetch', '--quiet', '--tags', 'upstream')
    commit = git('rev-parse', f'{release}:helium-chromium', repo=WIN)

    if release == pins['helium_windows']:
        print(f'already on {release}')
        return

    # When it is already on a newer one, a rebase with conflicts was finished by hand.
    if (git('merge-base', '--is-ancestor', commit, 'HEAD', check=False) != 0 or
            git('merge-base', '--is-ancestor', commit, pins['helium_commit'], check=False) == 0):
        backup = f'munkin-before-{release}'
        git('tag', '--force', backup, 'HEAD')
        print(f'rebasing onto {release} ({commit[:8]}); the previous state is tagged {backup}')
        landed, missing = borrowed(pins['helium_commit'], commit)
        for _, title in landed:
            print(f'dropping, the release has it: {title}')
        for _, title in missing:
            print(f'still ahead of the release: {title}')
        edit = 'true'
        if landed:
            edit = f"sed -i -E '/^pick ({'|'.join(item for item, _ in landed)})/d'"
        if subprocess.run(['git', '-C', str(ROOT), '-c', 'core.abbrev=40', '-c',
                           f'sequence.editor={edit}', 'rebase', '--interactive', '--onto',
                           commit, pins['helium_commit']]).returncode != 0:
            raise MunkinError("resolve the conflicts, run 'git rebase --continue', "
                           f"and then 'munkin sync {release}' again\n"
                           "or go back with 'git rebase --abort'")

    git('checkout', '--quiet', release, repo=WIN)
    # The number of Munkin starts again when one of the others changes.
    old, new = ([git('show', f'{core}:{name}').split('.')[0]
                 for name in ('version.txt', 'chromium_version.txt', 'revision.txt')]
                for core in (pins['helium_commit'], commit))
    if old != new:
        REVISION.write_text('1\n', encoding='utf-8', newline='\n')
    pins.update(helium_windows=release, helium_commit=commit)
    PINS.write_text(json.dumps(pins, indent=2) + '\n', encoding='utf-8', newline='\n')
    git('commit', '--quiet', '-m', f'munkin: base on helium-windows {release}', '--', str(PINS), str(REVISION))
    print(f"now on {release}; run 'munkin reset' and 'munkin setup' to rebuild the source tree")


OWN = {function.__name__: function for function in (run, check, status, sync)}


def usage(dev):
    commands = {**dev.COMMANDS, **OWN, 'package': package, 'publish': publish}
    lines = ['usage: munkin <command>', '\tq <args> runs the patch tool in build/src']
    lines += [f'\t{name} {function.__doc__}' for name, function in commands.items()
              if name not in BLOCKED]
    return '\n'.join(lines)


def main(argv):
    """CLI entrypoint"""
    # The build looks up python3 on PATH; Windows' own is only a store link.
    os.environ['PATH'] = os.pathsep.join(
        [str(BUILD / 'tools/python'), str(BUILD / 'tools'), os.environ['PATH']])

    name = argv[0] if argv else None
    try:
        if name in BLOCKED:
            raise MunkinError(f"'{name}' is not available: {BLOCKED[name]}")
        if name in OWN:
            OWN[name](*argv[1:])
            return 0
        find_visual_studio()
        dev = load_dev()
        if name == 'q':
            return dev.q(*argv[1:], check=False).returncode
        if name == 'package':
            package(dev, *argv[1:])
            return 0
        if name == 'publish':
            publish(*argv[1:])
            return 0
        if name not in dev.COMMANDS:
            print(usage(dev), file=sys.stderr)
            return 1
        try:
            return dev.main(argv)
        finally:
            restore_line_endings()
    except MunkinError as error:
        print(f'munkin: {error}', file=sys.stderr)
        return 1
    except subprocess.CalledProcessError as error:
        print(f'munkin {name}: {error}', file=sys.stderr)
        return error.returncode or 1


if __name__ == '__main__':
    if shutil.which('git') is None:
        sys.exit('munkin: git is not on PATH')
    sys.exit(main(sys.argv[1:]))

"""ycxx.org/try/ (#1990): a Linux machine in the page, with ycxx on it, and the guide beside it.

unkernel (https://github.com/pithings/unkernel) boots an AArch64 Linux kernel compiled to
WebAssembly in the browser. The page serves its SDK (from npm, pinned and checked in
tools/site/playground/playground.toml) and a root image: the playground image CI builds
(tools/site/playground/image/), or, until there is one, unkernel's own Alpine as a preview. The
terminals are site/assets/try/wm.js and playground.js.
"""

import base64
import hashlib
import io
import json
import shutil
import tarfile
import urllib.request
from html import escape
from pathlib import Path

from .layout import Page, REPO_URL
from .md import inline

UNKERNEL_SITE = 'https://unkernel.dev/'
COPY_ICON = ('<svg viewBox="0 0 16 16" aria-hidden="true"><rect x="5.5" y="5.5" width="8" height="8" rx="1.5"/>'
             '<path d="M10.5 5.5v-2A1.5 1.5 0 0 0 9 2H3.5A1.5 1.5 0 0 0 2 3.5V9a1.5 1.5 0 0 0 1.5 1.5h2"/></svg>')
DONE_ICON = '<svg viewBox="0 0 16 16" aria-hidden="true"><path d="m3 8.5 3 3 7-7"/></svg>'
RUN_ICON = '<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M5 3.5v9l7-4.5z"/></svg>'
NEEDS = {
    'image': ('with the image', 'This runs once the playground image is published; the preview has no ycxx.'),
    'aarch64': ('soon', 'ycxx checks and traces this today; linking AArch64 Linux executables arrives with #1991.'),
}


def _download(url, dest):
    dest.parent.mkdir(parents=True, exist_ok=True)
    with urllib.request.urlopen(url, timeout=300) as r, open(dest, 'wb') as f:
        shutil.copyfileobj(r, f)


def unkernel_sdk(cfg, cache, out):
    """The SDK's browser files in `out` (web.mjs, its chunks, unkernel.wasm): from the npm tarball
    `cfg` pins, downloaded once into `cache` and checked against npm's integrity hash."""
    version = cfg['version']
    tgz = cache / f'unkernel-{version}.tgz'
    if not tgz.is_file():
        _download(f'https://registry.npmjs.org/unkernel/-/unkernel-{version}.tgz', tgz)
    algo, _, want = cfg['integrity'].partition('-')
    got = base64.b64encode(hashlib.new(algo, tgz.read_bytes()).digest()).decode()
    if got != want:
        tgz.unlink()
        raise SystemExit(f'site: unkernel {version}: the tarball does not match its integrity hash')
    out.mkdir(parents=True, exist_ok=True)
    with tarfile.open(tgz) as t:
        for m in t.getmembers():
            name = m.name.removeprefix('package/')
            # The browser entry and what it loads; not the Node and CLI entries.
            if not m.isfile() or not (name.startswith('dist/') or name in ('LICENSE', 'LICENSE-MIT', 'THIRD-PARTY.md')):
                continue
            rel = name.removeprefix('dist/')
            if rel in ('node.mjs', 'node.d.mts', 'cli.mjs', 'cli.d.mts', '_chunks/node.mjs', '_chunks/cli-imports.mjs') or rel.endswith('.d.mts'):
                continue
            dest = out / rel
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(t.extractfile(m).read())
    return version


def _sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()


def preview_image(cfg, cache, out):
    """unkernel's own image, for the page until the playground image exists."""
    img = cache / f'{cfg["name"]}-{cfg["sha256"][:12]}.erofs'
    if not img.is_file():
        _download(cfg['url'], img)
    if hashlib.sha256(img.read_bytes()).hexdigest() != cfg['sha256']:
        img.unlink()
        raise SystemExit(f'site: {cfg["url"]} does not match its sha256')
    out.mkdir(parents=True, exist_ok=True)
    name = f'{cfg["name"]}-{cfg["sha256"][:16]}.erofs'
    shutil.copy(img, out / name)
    return name


def assets(repo, cache, out, image=None):
    """Put the SDK and a root image under out/try/. `image` is the playground image directory CI
    built (ycxx.erofs and image.json), or None. Returns what the page needs to know."""
    cfg = load(repo)
    # Each under a name that changes with its content: the SDK under its version, the image under
    # its hash. unkernel reads the image by byte ranges through the browser's cache, which may reuse
    # a range for a while without asking (GitHub Pages allows 10 minutes): under one name, an old
    # image's cached ranges and a new one's fresh ranges made one broken file system (#2641).
    sdk = f'unkernel/{cfg["unkernel"]["version"]}'
    version = unkernel_sdk(cfg['unkernel'], cache, out / 'try' / sdk)
    # Its decoded size: Pages serves it gzipped, without a length the SDK can report progress against.
    kernel = out / 'try' / sdk / 'unkernel.wasm'
    info = {'unkernel': version, 'sdk': sdk, 'preview': image is None,
            'kernel_bytes': kernel.stat().st_size if kernel.is_file() else 0}
    if image is not None:
        dest = out / 'try' / 'image'
        dest.mkdir(parents=True, exist_ok=True)
        meta = json.loads((image / 'image.json').read_text()) if (image / 'image.json').is_file() else {}
        digest = meta.get('sha256') or _sha256(image / 'ycxx.erofs')
        name = f'ycxx-{digest[:16]}.erofs'
        shutil.copy(image / 'ycxx.erofs', dest / name)
        info.update(image=f'image/{name}', meta=meta)
    else:
        info['image'] = 'image/' + preview_image(cfg['preview'], cache, out / 'try' / 'image')
    return info


def load(repo):
    import tomllib
    return tomllib.loads((Path(repo) / 'tools/site/playground/playground.toml').read_text())


def command(c, preview):
    needs = c.get('needs')
    badge = ''
    if needs == 'aarch64' or (needs == 'image' and preview):
        label, why = NEEDS['aarch64' if needs == 'aarch64' else 'image']
        badge = f'<span class="cmd-needs" title="{escape(why)}">{label}</span>'
    # Lines break between words, never at a word's own hyphens (`--watch`, `-I/opt/...`).
    words = ' '.join(f'<span class="w">{escape(w)}</span>' for w in c['cmd'].split(' '))
    return (f'<div class="cmd"><span class="cmd-p" aria-hidden="true">$</span><code>{words}</code>{badge}'
            f'<button type="button" class="cmd-b" data-copy title="Copy" aria-label="Copy">{COPY_ICON}{DONE_ICON}</button>'
            f'<button type="button" class="cmd-b cmd-run" data-run title="Type it into the focused terminal and run it" '
            f'aria-label="Run in the playground">{RUN_ICON}{DONE_ICON}</button></div>')


def samples_list(repo, cfg):
    """The [[sample]] rows of playground.toml, with each sample's size. Every sample in the samples
    directory needs a row, and every row a sample: the build fails otherwise."""
    root = Path(repo) / 'tools/site/playground/samples'
    present = {p.name for p in root.iterdir() if p.suffix == '.cpp' or (p.is_dir() and not p.name.startswith('.'))}
    listed = {x['path'].rstrip('/') for x in cfg['sample']}
    if present != listed:
        raise SystemExit(f'playground.toml: samples without a [[sample]] row: {sorted(present - listed)}; '
                         f'rows without a sample: {sorted(listed - present)}')
    rows = []
    for x in cfg['sample']:
        p = root / x['path']
        if p.is_dir():
            files = [f for f in p.rglob('*') if f.is_file() and '.ycxx' not in f.parts]
            size = f'{len(files)} files'
        else:
            size = f'{len(p.read_text().splitlines())} lines'
        rows.append(f'<li><code>{escape(x["path"])}</code><span class="sample-size">{size}</span>'
                    f'<span class="sample-what">{inline(x["shows"])}</span></li>')
    return ''.join(rows)


def try_page(repo, info):
    cfg = load(repo)
    preview = info['preview']
    meta = info.get('meta', {})
    if preview:
        notice = ('<div class="notice"><b>Preview.</b> The playground image, with ycxx, GCC 16, vim, emacs, tmux and the samples, '
                  f'is not published yet (<a href="{REPO_URL}/issues/1990">#1990</a>), so this boots unkernel\'s own Alpine Linux. '
                  'The terminals, layouts and keys work; the steps below need the image.</div>')
    else:
        built = escape(meta.get('commit', '')[:10])
        notice = ('<div class="notice ok">The image was built by CI from '
                  f'<a href="{REPO_URL}/commit/{escape(meta.get("commit", ""))}"><code>{built}</code></a>'
                  f'{" on " + escape(meta["date"]) if meta.get("date") else ""}, with the samples built and run by its ycxx.</div>')
    groups, nav, n = [], [], 0
    for g in cfg['group']:
        steps = []
        for s in g['step']:
            n += 1
            cmds = ''.join(command(c, preview) for c in s['commands'])
            steps.append(f'<li class="step"><div class="step-n">{n}</div><div class="step-b"><h4>{escape(s["title"])}</h4>'
                         f'<p>{inline(s["text"])}</p>{cmds}</div></li>')
        first = n - len(g['step']) + 1
        gid = escape(g['id'])
        nav.append(f'<a href="#steps-{gid}" id="tab-{gid}" role="tab" aria-controls="steps-{gid}">{escape(g["title"])}'
                   f'<span class="step-count">{len(g["step"])}</span></a>')
        groups.append(f'<div class="step-group" id="steps-{gid}" role="tabpanel" aria-labelledby="tab-{gid}"><h3>{escape(g["title"])}</h3>'
                      f'<p>{inline(g["text"])}</p><ol class="steps-list" start="{first}">{"".join(steps)}</ol></div>')
    body = f'''<div class="label">Try it</div>
<h1>ycxx in your browser</h1>
<p class="lede">A Linux machine runs in this page: <a href="{UNKERNEL_SITE}">unkernel</a> boots an AArch64 Linux kernel compiled to
WebAssembly, with ycxx, GCC 16, vim, emacs and tmux on it. Nothing is installed and nothing leaves your browser; each load starts a
fresh machine, and your changes last until you reload or close the page.</p>
{notice}
<div class="pg-zone">
<div class="pg-stage">
<div id="playground" class="pg-frame" data-unkernel="{escape(info["sdk"])}/web.mjs" data-distro="{escape(info["image"])}" data-memory="1024" data-kernel-bytes="{info.get("kernel_bytes", 0)}">
  <div class="pg-root"></div>
  <div id="pg-boot" class="pg-boot"><div class="pg-boot-card"><img class="pg-boot-logo" src="../assets/logo.svg" alt="">
  <div class="pg-boot-bar"></div><div class="pg-boot-msg">Starting…</div><pre class="pg-boot-log" hidden></pre>
  <noscript>The playground needs JavaScript.</noscript></div></div>
</div>
<div class="pg-under">
  <span class="pg-hint-wide">Terminals are windows: drag, resize, snap to an edge, or pick a layout in the dock. <kbd>Ctrl</kbd> <kbd>Shift</kbd> <kbd>Space</kbd> then <kbd>?</kbd> lists the keys.</span>
  <span class="pg-hint-narrow">Each terminal is a tab. Tap one to type: it fills the screen, and the corner button brings the page back.</span>
  <span class="pg-timing" id="pg-timing" hidden></span>
  <div class="pg-warm" id="pg-warm" hidden><progress class="pg-warm-bar" max="1" value="0"></progress><span class="pg-warm-msg" aria-live="polite"></span><button type="button" class="pg-warm-btn" data-act="pause">Pause</button><button type="button" class="pg-warm-btn" data-act="cancel">Cancel</button></div>
</div>
<div id="pg-bridge" class="pg-bridge" data-open="false"></div>
</div>
<section id="steps">
<div class="sec-head"><span class="no">Steps</span><h2>Things to try</h2></div>
<p>Each command has a copy button and a run button, which types it into the focused terminal.</p>
<nav class="step-nav" aria-label="Groups of steps" role="tablist">{"".join(nav)}</nav>
{"".join(groups)}
</section>
</div>
<section id="samples">
<div class="sec-head"><span class="no">Samples</span><h2>What is in <code>~/samples</code></h2></div>
<p>Each sample's first lines say what it shows and what to try. CI builds and runs them all with ycxx and with GCC 16, and checks
what they promise: the output, the exit status, the error, or the policy that ycxx reports.</p>
<ul class="samples-list">{samples_list(repo, cfg)}</ul>
</section>
<section id="using">
<div class="sec-head"><span class="no">Use</span><h2>Using the playground</h2></div>
<ul class="prose-list">
  <li><b>Several terminals, one machine.</b> <code>+</code> opens another shell on its own pty in the same Linux: the same files, the same processes, the same resident ycxx.</li>
  <li><b>WebAssembly in the browser and file transfer.</b> <code>~/browser</code> (mounted at <code>/mnt/browser</code>) is shared live between the VM and the browser page. From any terminal, <code>wasm-run</code> runs a compiled <code>.wasm</code> binary natively in your browser (exported functions, live canvas, WASI, or <code>--in</code>/<code>--out</code> round-trip), <code>browser-download</code> saves any VM file to your computer, and <code>browser-upload</code> (or drag-and-drop in the panel above) loads files from your computer into the VM.</li>
  <li><b>Layouts.</b> Floating windows, or tiled: main and stack, columns, rows, grid. Drag a title bar to an edge to snap a window to half the screen, to a corner for a quarter, to the top to maximise it.</li>
  <li><b>On a phone.</b> Terminals become tabs, and a row of keys above the dock gives Esc, Tab, Ctrl, Alt, arrows and the symbols a phone keyboard hides. Tapping a terminal fills the screen above the keyboard; the dock's corner button returns to the page.</li>
  <li><b>A fresh machine each time.</b> Your changes live in the page's memory: reloading or closing the page discards them and starts the machine from scratch.</li>
  <li><b>Browsers.</b> unkernel needs WebAssembly JSPI: Chrome and Edge 137+, Firefox 153+, Safari 27+ (macOS and iOS).</li>
</ul>
</section>
<section id="credits">
<div class="sec-head"><span class="no">Credits</span><h2>What runs here</h2></div>
<ul class="prose-list">
  <li><a href="{UNKERNEL_SITE}">unkernel</a> by Pooya Parsa and contributors (<a href="{escape(cfg["unkernel"]["repository"])}">source</a>):
  Linux compiled to WebAssembly, with an AArch64 CPU emulated in the page; the playground uses its SDK {escape(info["unkernel"])} as published on npm.
  The SDK is MIT-licensed and the kernel GPL-2.0; <a href="{escape(info["sdk"])}/LICENSE">its licences</a> and <a href="{escape(info["sdk"])}/THIRD-PARTY.md">third-party notices</a> are served beside it.
  The playground's windows follow the example of unkernel.dev's own desktop.</li>
  <li><a href="https://github.com/coder/ghostty-web">ghostty-web</a> by Coder draws the terminals: <a href="https://ghostty.org/">Ghostty</a>'s terminal emulator compiled to WebAssembly (MIT).
  <a href="https://xtermjs.org/">xterm.js</a> (MIT) takes over where it does not start, or with <a href="?term=xterm"><code>?term=xterm</code></a>.</li>
  <li>The image is <a href="https://www.debian.org/">Debian</a> with <a href="https://gcc.gnu.org/">GCC 16</a>, vim, emacs and tmux, built by CI
  from <a href="{REPO_URL}/tree/main/tools/site/playground"><code>tools/site/playground</code></a>.</li>
</ul>
</section>'''
    md_steps, n = [], 0
    for g in cfg['group']:
        md_steps += [f'### {g["title"]}', '', g['text'], '']
        for s in g['step']:
            n += 1
            md_steps += [f'{n}. **{s["title"]}.** {s["text"]}', '']
            md_steps += [f'   ```sh\n   {c["cmd"]}\n   ```' + (f'\n   ({NEEDS[c["needs"]][1]})' if c.get('needs') == 'aarch64' else '') for c in s['commands']]
            md_steps.append('')
    md_steps += ['## The samples', '', *(f'- `{x["path"]}`: {x["shows"]}' for x in cfg['sample']), '']
    md = '\n'.join(['# Try ycxx in your browser', '',
                    'https://ycxx.org/try/ boots a Linux machine in the page with unkernel (Linux compiled to WebAssembly, AArch64 emulated), '
                    'with ycxx, GCC 16, vim, emacs and tmux installed and the samples of tools/site/playground/samples in ~/samples. '
                    'Terminals are windows of the page, each a shell on its own pty in the same machine.',
                    '', ('Status: preview. The playground image is not published yet; the page boots unkernel\'s Alpine without ycxx (#1990).'
                         if preview else f'Image built from commit {meta.get("commit", "")}.'), '', '## Things to try', '', *md_steps,
                    '## Credits', '', f'- unkernel ({cfg["unkernel"]["repository"]}), SDK {info["unkernel"]}: MIT (SDK) and GPL-2.0 (kernel).',
                    '- ghostty-web (MIT), Ghostty\'s terminal emulator in WebAssembly; xterm.js (MIT) as the fallback, or with ?term=xterm.', '- Debian, GCC 16, vim, emacs, tmux.'])
    return Page(path='try/', title='Try it in your browser', description='Run ycxx in your browser: a Linux machine in the page, with ycxx, GCC 16, vim, emacs and tmux, and terminals as windows.',
                nav='try', body=body, markdown=md, css=['vendor/xterm/xterm.css', 'try/try.css'], js=[], wide=False,
                module_js=['try/playground.js'])

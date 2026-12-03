# The playground image

ycxx.org/try (#1990) boots this image in the browser with [unkernel](https://github.com/pithings/unkernel):
Debian 13 arm64 with GCC 16, vim, emacs, tmux, Midnight Commander (`mc`), sudo, the ycxx of the newest `main`, and the
samples in `~/samples`. The user is `user` (uid 1000, home `/home/user`), with sudo and no
password.

## How it is built

Two layers, then unkernel's own image build:

1. **The base**, `ghcr.io/yrashk/ycxx-playground-base:<tag>` (`Dockerfile`, `setup-base`,
   `packages`, `prune-gcc`, `check-editors`, `rootfs/`): unkernel's pinned Debian root file
   system (the one its Debian image is built from, named by its `guest/distro/debian/pins.sh` at
   the commit of `../playground.toml`), plus
   - GCC 16: the official `gcc:16` image's `/usr/local`, without Fortran and Go, as `gcc`, `g++`,
     `cc`, `c++` and `g++-16`, its runtime first for the loader;
   - the packages of `packages` and the ones unkernel's build installs, from snapshot.debian.org
     at the root file system's date, so they are the versions the image's apt lists show;
   - vim with `syntax on`, `filetype plugin indent on` and `.cppm`/`.ixx` as C++
     (`rootfs/etc/vim/vimrc.local`); emacs with `c-mode` and `c++-mode` for `.c .h .cpp .hpp .cppm
     .ixx` and `global-font-lock-mode` (`rootfs/etc/emacs/site-start.d/`). `check-editors` opens
     each kind of file in both, headlessly, and fails when a mode or highlighting is off.

   The tag is a hash of those files and the unkernel commit (`base tag`), and CI builds the base
   only when GHCR has no image of that tag: a change to the definition costs one build of about
   ten minutes, every other run seconds. The package is public, like the repository it is linked
   to (`org.opencontainers.image.source`), so anyone can rebuild the image from it. GHCR makes a
   new package private, and its visibility is set once in the package's settings: the REST API
   cannot change it.
2. **ycxx and the samples**, per commit: CI's `playground-ycxx` job makes a Release build for
   aarch64 Linux, beside `linux-arm64`'s tested Dev build, and stages it as a relocatable
   prefix (`stage-ycxx`: the binary without debug information, the resource headers and libycxx's
   headers and libycxx's runtime for hosted links in `lib/ycxx/aarch64-unknown-linux-gnu`, which
   ycxx finds beside itself, and the YCXX Policies headers in `include/`), and builds and runs the
   samples with it and with GCC (`../check-samples --gcc g++`). The `linux-x86_64` job does the
   same with its ycxx and GCC 16. `assemble` adds the prefix as `/opt/ycxx` (with
   `/usr/local/bin/ycxx`) and the samples as `~/samples` to the base's file system: the programs,
   the policy examples in `policies/` and the `ycxx build` projects, each a directory with its
   `build.ycxx`, sources, headers and README.
3. **The unkernel image** (`build-image`): unkernel's Debian build (`guest/distro/debian/build.sh`,
   as `guest/build.sh distro debian` runs it, then its `index`) at the pinned commit, with that
   file system as `DEBIAN_TARBALL`, and the kernel bundle of the SDK version the
   page serves. It adds what every unkernel Debian has (`kw-init`, the user, sudo without a
   password, apt's lists and source cache, the command-not-found map) and writes the erofs image
   with unkernel's header and its boot-ordered layout, so the page reads the boot's files in one
   request and the rest lazily. The layout's lists (`KW_DISTRO_DIR`) are unkernel's Debian boot
   set and our warm set, `warm-files`: what the playground's first steps read past the boot
   (`warm-steps`: vim and emacs opening a C++ file, ycxx and g++ building `hello.cpp`, `tmux -V`,
   `mc --version`, the policy check of `payment.cpp`). Its files follow the boot set's, small files
   first, and the image's header names both sets. The page (`site/assets/try/playground.js`)
   fetches the boot set beside the kernel, and the warm set as soon as the first terminal has its
   shell, in sequential pieces of 4 MiB under a bar below the machine that the visitor can pause
   or cancel (with the browser's data saver on, it waits for Start). The first vim, emacs or
   compile then finds what it reads already there or on its way. The image is booted once more to check it (ycxx and g++ on a
   sample, the editors, tmux, sudo as the user). The result, `ycxx.erofs` and `image.json`
   (commit, date, versions, image id, size, SHA-256, unkernel's ABI and base), is CI's
   `playground-image` artifact, which `tools/site/build --fetch` serves at `/try/image/`.

unkernel's scripts are GPL-2.0-or-later: they are fetched at the pinned commit when the image is
built, never copied into this repository.

## CI

- Pull requests that touch `tools/site/` run `base check` (in `pages.yml`): the pin and the
  package list, and that every script here parses. Seconds.
- Pushes to `main` (`ci.yml`): `playground-ycxx` builds ycxx in Release, stages it and checks the
  samples, in parallel with the tested builds;
  `playground-base` builds and pushes the base when its tag is new; `playground-image` builds the
  image from both (about 15 minutes on `ubuntu-24.04-arm`) and uploads it. None of these fails the
  run: the page keeps the last image until a new one is built.

## Building it here

```sh
tools/site/playground/image/base build                 # docker buildx, linux/arm64; --push to publish
tools/site/playground/image/base export build/playground/base.tar
tools/build && tools/site/playground/image/stage-ycxx  # on aarch64 Linux: build/playground/ycxx
tools/site/playground/image/build-image build/playground/base.tar build/playground/ycxx build/playground/image
tools/site/build --playground-image build/playground/image
```

The warm set is recorded, not written by hand: after a `build-image`, `record-warm` boots the
image's tree uncompressed under unkernel's trace (its `vm-run.ts --trace`, `erofs-trace.py` and
`warm_select`, at the pinned commit), runs `warm-steps` as the user, and rewrites `warm-files`
with the files read past unkernel's Debian boot set. unkernel's own `KW_DISTRO_TRACE=1` cannot do
it here: its Debian build sets the warm script to apt's commands. Record it again, then build
again, when the steps or what they run change (a new GCC, emacs, or ycxx's resource files); a list
that is behind costs lazy reads, nothing else, and its files that the image no longer has are
skipped.

```sh
tools/site/playground/image/build-image build/playground/base.tar build/playground/ycxx build/playground/image
tools/site/playground/image/record-warm   # rewrites warm-files; commit it
```

`build-image` needs Node 24 or later (unkernel's build boots the image in its VM), zig 0.16
(unkernel builds its pinned `mkfs.erofs` with it), python3, curl, git, xz, zstd and gzip; no root,
no docker, any host architecture.

## Size

The image is served from GitHub Pages with the rest of the site (at most 1 GB in all), and the
page reads it by range requests: the boot reads its front, and the rest comes as programs run.
Built on 2026-12-03 with CI's ycxx: a 249 MiB erofs image (zstd level 15 in 128 KiB clusters).
The boot reads 6 MiB ahead; the warm set follows to 71 MiB: 343 files, 203 MiB of data and 65
MiB in the image, 9 of them for the 316 files of at most 1 MiB. The largest are cc1plus (16 MiB
in the image), emacs's libgccjit (11, which it loads at start), ycxx (6.4), emacs's dump (3.3)
and ycxx's libgcc.a (2.9, which its link reads whole). GCC is about 200 MiB of the files, emacs
another 190 (with Debian's GCC 14 runtime that its native compilation needs).

The warm set, measured on 2026-12-03 with the page served locally at 40 Mbit/s and 40 ms: right
after the boot, a tool's first run waits for the network about as long as before (emacs 10.9 s
instead of 14.4, g++ on `hello.cpp` 9.8 instead of 12.1, ycxx 5.7 instead of 6.9), since it needs
most of what it reads at once; but the first one starts the warm set's fetch, and the tools after
it find their files there: the guide's steps in order (ycxx, g++, vim, emacs, tmux and mc, the
policy check) take 17 s instead of 31, and at 4 Mbit/s and 100 ms 142 s instead of 218. Since the
page starts the warm set at the first shell, it is in after about 15 s at 40 Mbit/s, and then the
first runs are warm: vim 0.14 s, emacs 1.8 s, ycxx building and running `hello.cpp` 1.6 s.

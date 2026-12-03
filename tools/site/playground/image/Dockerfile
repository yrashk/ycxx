# syntax=docker/dockerfile:1
# The playground base image, ghcr.io/yrashk/ycxx-playground-base (#1990): Debian 13 arm64, GCC 16,
# vim and emacs set up for C and C++, tmux, mc. No ycxx: CI adds it per commit (build-image).
# Built by `base build` from the context `base context` prepares, never by hand: the context
# holds unkernel's pinned Debian root file system (debian-rootfs.tar.gz, the one its Debian image
# is built from) and its package list.

# The official gcc:16 image (Debian trixie, GCC built into /usr/local), by digest: only its
# /usr/local is taken, without Fortran and Go.
FROM gcc:16@sha256:b560ecf8f694944afa8137ba7462a73f75bb799880535fcd7e0dfc890ba8b27a AS gcc
COPY prune-gcc /tmp/prune-gcc
RUN /tmp/prune-gcc /usr/local

FROM scratch
ADD debian-rootfs.tar.gz /
COPY --from=gcc /usr/local/ /usr/local/
COPY rootfs/ /
RUN --mount=type=bind,target=/tmp/def /tmp/def/setup-base
LABEL org.opencontainers.image.source="https://github.com/yrashk/ycxx" \
      org.opencontainers.image.description="ycxx.org playground base: Debian 13 arm64, GCC 16, vim, emacs, tmux, mc"
CMD ["/bin/bash"]

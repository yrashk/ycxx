# The version `ycxx --version` prints (#2455), run as a script on every build:
#   cmake -DSRC=version.cppm.in -DOUT=version.cppm -DVERSION=<project version>
#         -DSOURCE_DIR=<checkout> [-DGIT=<git>] -P ycxx-version.cmake
# A commit tagged v<VERSION>, or a tree without git, gives the version alone. Any other commit adds
# its revision and commit date, with -dirty for uncommitted changes to tracked files:
#   0.0.1 (git 9e46a5490, 2026-12-04)
# configure_file rewrites OUT only when its text changes, so an unchanged revision rebuilds
# nothing and a new one rebuilds the version module and what imports it.

set(YCXX_REVISION "")
if(NOT GIT)
  find_program(GIT git)
endif()
if(GIT)
  execute_process(COMMAND "${GIT}" -C "${SOURCE_DIR}" rev-parse --short=9 HEAD
                  OUTPUT_VARIABLE _hash OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE _no_git)
endif()
if(GIT AND _no_git EQUAL 0)
  execute_process(COMMAND "${GIT}" -C "${SOURCE_DIR}" tag --points-at HEAD --list "v${VERSION}"
                  OUTPUT_VARIABLE _tag OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  execute_process(COMMAND "${GIT}" -C "${SOURCE_DIR}" status --porcelain --untracked-files=no
                  OUTPUT_VARIABLE _changes OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(NOT _tag STREQUAL "" AND _changes STREQUAL "")
    # The release itself.
  else()
    execute_process(COMMAND "${GIT}" -C "${SOURCE_DIR}" log -1 --format=%cs HEAD
                    OUTPUT_VARIABLE _date OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    set(_dirty "")
    if(NOT _changes STREQUAL "")
      set(_dirty "-dirty")
    endif()
    set(YCXX_REVISION "git ${_hash}${_dirty}, ${_date}")
  endif()
endif()

configure_file("${SRC}" "${OUT}" @ONLY)

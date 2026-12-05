"""`ycxx --version` names the git revision of an untagged build (#2455).

cmake/ycxx-version.cmake runs in throwaway repositories: a tree without git and a commit tagged
v<version> give the version alone; an untagged commit adds `git <revision>, <date>`, and
uncommitted changes to tracked files add `-dirty`, also on a tagged commit. Then the built ycxx
must name the checkout's own revision, unless that commit is the release.
"""

import os
from pathlib import Path
import subprocess
import sys
import tempfile


def main():
    ycxx, cmake, source = sys.argv[1:]
    script = Path(source) / 'cmake/ycxx-version.cmake'
    env = dict(os.environ, LC_ALL='C', GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM='1')

    def git(repo, *args):
        return subprocess.run(['git', '-C', str(repo), *args], check=True, capture_output=True, text=True,
                              env=env).stdout.strip()

    with tempfile.TemporaryDirectory(prefix='ycxx-version-') as temp:
        temp = Path(temp)
        template = temp / 'version.in'
        template.write_text('@VERSION@|@YCXX_REVISION@\n')

        def revision(tree):
            out = temp / 'version.out'
            subprocess.run([cmake, f'-DSRC={template}', f'-DOUT={out}', '-DVERSION=1.2.3', f'-DSOURCE_DIR={tree}',
                            '-P', str(script)], check=True, capture_output=True, text=True, env=env)
            version, _, rev = out.read_text().strip().partition('|')
            assert version == '1.2.3', version
            return rev

        plain = temp / 'plain'
        plain.mkdir()
        assert revision(plain) == '', 'a tree without git names no revision'

        repo = temp / 'repo'
        repo.mkdir()
        git(repo, 'init', '-q')
        (repo / 'a').write_text('a\n')
        git(repo, 'add', 'a')
        git(repo, '-c', 'user.name=t', '-c', 'user.email=t@example.invalid', 'commit', '-q', '-m', 'a',
            '--date=2026-01-02T03:04:05Z')
        head = git(repo, 'rev-parse', '--short=9', 'HEAD')
        date = git(repo, 'log', '-1', '--format=%cs', 'HEAD')
        assert revision(repo) == f'git {head}, {date}', revision(repo)

        (repo / 'a').write_text('changed\n')
        assert revision(repo) == f'git {head}-dirty, {date}', revision(repo)
        (repo / 'untracked').write_text('x\n')
        git(repo, 'checkout', '-q', '--', 'a')
        assert revision(repo) == f'git {head}, {date}', 'untracked files do not make a build dirty'

        git(repo, 'tag', 'v1.2.2')
        assert revision(repo) == f'git {head}, {date}', "another version's tag is not this release"
        git(repo, 'tag', 'v1.2.3')
        assert revision(repo) == '', 'the release names no revision'
        (repo / 'a').write_text('changed\n')
        assert revision(repo) == f'git {head}-dirty, {date}', 'a changed release tree names its revision'

    # The built ycxx: the checkout's revision, unless the checkout is a release.
    printed = subprocess.run([ycxx, '--version'], check=True, capture_output=True, text=True).stdout
    try:
        head = git(source, 'rev-parse', '--short=9', 'HEAD')
    except (OSError, subprocess.CalledProcessError):
        return  # built from a tree without git
    version = printed.split()[1]
    released = git(source, 'tag', '--points-at', 'HEAD', '--list', f'v{version}')
    if not released:
        assert f'(git {head}' in printed, f'ycxx --version does not name {head}: {printed!r}'


if __name__ == '__main__':
    main()

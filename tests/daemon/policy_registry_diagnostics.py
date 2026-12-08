"""Check policy registry causes and declaration evidence on every compiler reporting surface."""

from dataclasses import dataclass
import json
import os
import re
import sys

from diagnostics import POLICIES_INCLUDE, terminal
from lsp import Editor
from process import Env
from trace_tui import Tui, plain_lines


@dataclass(frozen=True)
class Case:
    filename: str
    source: str
    code: str
    primary: tuple[int, int, int]
    cause: str
    repair: str
    note: str = ''
    related: tuple[int, int, int, str] | None = None
    guide: str = ''
    repaired_source: str | None = None


CASES = (
    Case('signature.cpp', '''\
#include <ycxx/effects.hpp>
namespace fx = ycxx::effects;
struct Payload {};
using NoEffects = fx::set<>;
[[=fx::contract<NoEffects>{}]] Payload publish(int);
''', 'policy.effect_signature', (5, 3, 1),
         "'publish' has type 'Payload (int)'",
         'attach the effect bound to a function with this signature shape'),
    Case('alternatives.cpp', '''\
#include <ycxx/ownership.hpp>
#include <ycxx/ownership/variant.hpp>
namespace own = ycxx::ownership;
struct Receipt {};
struct Permit {};
using Choice = own::variant<const Receipt, Permit>;
using Active = own::use_policy<own::linear<Receipt>, own::affine<Permit>, own::tracks_variant<Choice>>;
''', 'policy.variant_owners', (7, 1, 5),
         'a tracked variant requires two unqualified registered owners',
         'use unqualified alternatives with active affine or linear declarations',
         "alternative 'const Receipt' is cv-qualified"),
    Case('effect-differences.cpp', '''\
#include <ycxx/effects.hpp>
namespace fx = ycxx::effects;
namespace network {
struct Audit {};
struct Read {};
struct Send {};
}
using Allowed = fx::set<network::Send, network::Read, network::Audit>;
using Denied = fx::set<>;
[[=fx::contract<Allowed>{}]] void dispatch();
[[=fx::contract<Denied>{}]] void dispatch();
''', 'policy.effect_bound_conflict', (11, 3, 1),
         "conflicting effect bounds for a function 'dispatch'",
         'make the allowed effects, use limits, and verification mode agree across declarations',
         "this declaration requires verification and allows no uses for effect 'network::Audit' (2 other effect differences omitted)",
         (10, 3, 1, "previous declaration requires verification and allows unlimited uses for effect 'network::Audit'")),
)

OWNERSHIP_HEADER = '#include <ycxx/ownership.hpp>\nnamespace own = ycxx::ownership;\n'
AFFINE = 'struct [[=own::resource_mode::affine]] Receipt {};\n'
AFFINE_MOVE = 'struct [[=own::resource_mode::affine, =own::move_constructor::transfers]] Receipt {};\n'
ANNOTATION_GUIDE = 'https://ycxx.org/guides/editors/#declare-ownership-with-annotations'


def ownership_annotation_case(filename, body, written, code, cause, help_text, repaired):
    source = OWNERSHIP_HEADER + body
    [(line, column)] = [(line, text.index(written) + 1) for line, text in enumerate(source.splitlines(), 1)
                       if written in text]
    return Case(filename, source, 'policy.' + code, (line, column, len(written)), cause, help_text,
                guide=ANNOTATION_GUIDE, repaired_source=OWNERSHIP_HEADER + repaired)


OWNERSHIP_ANNOTATION_CASES = (
    ownership_annotation_case(
        'resource-placement.cpp', 'struct Receipt {};\n[[=own::resource_mode::affine]] Receipt open() noexcept;\n',
        'own::resource_mode::affine', 'ownership_resource_placement',
        'an ownership resource annotation applies to a class declaration',
        "attach 'resource_mode::affine' or 'resource_mode::linear' to the class that owns the resource",
        AFFINE + 'Receipt open() noexcept;\n'),
    ownership_annotation_case(
        'move-placement.cpp', AFFINE + '[[=own::move_constructor::transfers]] int inspect(const Receipt&) noexcept;\n',
        'own::move_constructor::transfers', 'ownership_move_placement',
        'a move-transfer annotation applies to a class declaration',
        "attach 'move_constructor::transfers' to the affine or linear class whose move constructor transfers ownership",
        AFFINE_MOVE + 'int inspect(const Receipt&) noexcept;\n'),
    ownership_annotation_case(
        'resource-value.cpp', 'struct [[=static_cast<own::resource_mode>(42)]] Receipt {};\n',
        'static_cast<own::resource_mode>(42)', 'ownership_resource_value',
        'unsupported value for an ownership resource annotation',
        "use 'resource_mode::affine' for at-most-once consumption or 'resource_mode::linear' "
        'when every checked path must consume or transfer the resource',
        AFFINE),
    ownership_annotation_case(
        'move-value.cpp', 'struct [[=own::resource_mode::affine, =static_cast<own::move_constructor>(0)]] Receipt {};\n',
        'static_cast<own::move_constructor>(0)', 'ownership_move_value',
        'unsupported value for a move-constructor annotation',
        "use 'move_constructor::transfers' on an affine or linear class whose move constructor transfers ownership",
        AFFINE_MOVE),
    ownership_annotation_case(
        'operation-value.cpp', AFFINE + '[[=static_cast<own::operation>(12)]] int inspect(const Receipt&) noexcept;\n',
        'static_cast<own::operation>(12)', 'ownership_operation_value',
        'unsupported value for an ownership operation annotation',
        "use a named 'operation' value such as 'operation::observes', matching how the function handles the resource",
        AFFINE + '[[=own::operation::observes]] int inspect(const Receipt&) noexcept;\n'),
)

EFFECT_LIMIT_TYPES = '''\
#include <ycxx/effects.hpp>
namespace fx = ycxx::effects;
namespace mail { struct Send; }
using Once = fx::at_most<mail::Send, 1>;
using Twice = fx::at_most<mail::Send, 2>;
'''
EFFECT_LIMIT_ANNOTATION = '[[=fx::contract<Bound>{}]] int send() noexcept { return 0; }\n'
EFFECT_LIMIT_POLICY = ('int send() noexcept { return 0; }\n'
                       'using Active = fx::use_policy<fx::bound<decltype(&send), &send, Bound>>;\n')
EFFECT_LIMIT_ACTIVATION = 'fx::use_policy<fx::trusted<decltype(&send), &send, Bound>>{}'


def conflicting_limit_case(filename, limits, declaration, primary, note):
    source = EFFECT_LIMIT_TYPES + f'using Bound = fx::set<{limits}>;\n' + declaration
    repaired = EFFECT_LIMIT_TYPES + 'using Bound = fx::set<Once>;\n' + declaration
    return Case(filename, source, 'policy.effect_limit_conflict', primary,
                "effect set gives 'mail::Send' conflicting per-call limits",
                'keep one entry for this effect with the intended limit', note,
                guide='https://ycxx.org/guides/editors/#declare-per-call-effect-limits', repaired_source=repaired)


CONFLICTING_EFFECT_LIMITS = (
    conflicting_limit_case('unlimited-and-one.cpp', 'Once, mail::Send', EFFECT_LIMIT_ANNOTATION,
                           (7, 4, len('fx::contract<Bound>{}')),
                           'one entry allows unlimited uses per call and another allows at most 1 use per call'),
    conflicting_limit_case('two-finite-limits.cpp', 'Twice, Once', EFFECT_LIMIT_ANNOTATION,
                           (7, 4, len('fx::contract<Bound>{}')),
                           'one entry allows at most 1 use per call and another allows at most 2 uses per call'),
    conflicting_limit_case('activated-policy-limits.cpp', 'Once, Twice', EFFECT_LIMIT_POLICY, (8, 1, len('using')),
                           'one entry allows at most 1 use per call and another allows at most 2 uses per call'),
    conflicting_limit_case('trusted-annotation-limits.cpp', 'Once, Twice',
                           EFFECT_LIMIT_ANNOTATION.replace('contract', 'trusted_contract'),
                           (7, 4, len('fx::trusted_contract<Bound>{}')),
                           'one entry allows at most 1 use per call and another allows at most 2 uses per call'),
    conflicting_limit_case('trusted-policy-limits.cpp', 'Once, mail::Send',
                           EFFECT_LIMIT_POLICY.replace('fx::bound', 'fx::trusted'), (8, 1, len('using')),
                           'one entry allows unlimited uses per call and another allows at most 1 use per call'),
    conflicting_limit_case('annotated-policy-limits.cpp', 'Once, Twice',
                           f'int send() noexcept {{ return 0; }}\nstruct [[={EFFECT_LIMIT_ACTIVATION}]] Activate {{}};\n',
                           (8, 11, len(EFFECT_LIMIT_ACTIVATION)),
                           'one entry allows at most 1 use per call and another allows at most 2 uses per call'),
)


def marker(column, length):
    return f'| {" " * (column - 1)}^' + '~' * (length - 1)


def check_cli(env, scope, case, flags):
    line, column, length = case.primary
    anchor = f'{case.filename}:{line}:{column}:'
    args = ['-fsyntax-only', *flags, case.filename]
    reports = []
    for execution, outcome in ((env.cold, 'executed'), (env.daemon, 'executed'), (env.daemon, 'reused')):
        status, stdout, stderr = env.cxx(['--trace-engine=json', *args], scope, execution)
        assert status == 1 and not stdout, stderr
        records = [json.loads(line) for line in stderr.splitlines()]
        [build] = [r for r in records if r.get('kind') == 'Build' and r.get('errors')]
        [final] = [r for r in records if 'exit_status' in r]
        assert build['errors'] == final['diagnostics'] and '\x1b' not in build['errors'], (build, final)
        assert build['outcome'] == outcome, build
        reports.append(build['errors'])
    report = reports[0]
    assert all(repeated == report for repeated in reports[1:]), reports
    assert report.startswith(f'{anchor} error:') and case.cause in report, report
    assert case.note in report and f'help: {case.repair}' in report, report
    if case.guide:
        assert f'see: {case.guide}' in report, report
    lines = report.splitlines()
    assert lines[2].strip() == marker(column, length), report
    if case.related:
        row, col, size, note = case.related
        related = lines.index(f'{case.filename}:{row}:{col}: note: {note}')
        assert lines[related + 1].strip().startswith(f'{row} |') and lines[related + 2].strip() == marker(col, size), report

    status, colored = terminal(env, args)
    assert status == 1 and b'\x1b[1;31merror' in colored and b'\x1b[1;32mhelp' in colored, colored
    assert b'\x1b[1;31m' + (b'^' + b'~' * (length - 1)) in colored, colored
    if case.note:
        assert b'\x1b[1;36mnote' in colored, colored
    assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored).decode() == report, (colored, report)

    tui = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(48, 340),
              command=['cxx', '--trace-engine=interactive', *args])
    try:
        assert tui.read_until(lambda out: b'the build has ended' in out, timeout=15)
        tui.send(b'x')

        def shows_report(out):
            pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
            rows = [row.strip() for row in plain_lines(pane)]
            plain = ' '.join(rows)

            def colored_excerpt(row, col, size, color, label):
                excerpt = f'{row} | {case.source.splitlines()[row - 1]}'
                for i in range(1, len(rows) - 1):
                    if rows[i] != excerpt or rows[i + 1] != marker(col, size) or color not in pane[i + 1]:
                        continue
                    heading = next((pane[j] for j in range(i - 1, -1, -1)
                                    if ': error:' in rows[j] or ': note:' in rows[j]), '')
                    return label in heading and color in heading
                return False

            if case.related:
                row, col, size, note = case.related
                if note not in plain or not colored_excerpt(row, col, size, '\x1b[1;36m', f'{case.filename}:{row}:{col}:'):
                    return False
            return (case.cause in plain and case.note in plain and case.repair in plain and case.guide in plain
                    and colored_excerpt(line, column, length, '\x1b[1;31m', anchor)
                    and any('help' in row and '\x1b[1;32m' in row for row in pane))

        assert tui.read_until(shows_report, timeout=15), plain_lines(tui.last_frame())
    finally:
        tui.send(b'q')
        status, cooked = tui.wait()
        os.close(tui.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)


def check_editor(editor, unit, case, version, added_lines=0):
    notification = editor.wait(
        lambda m: m.get('method') == 'textDocument/publishDiagnostics'
        and m['params']['uri'] == unit.as_uri() and m['params']['version'] == version,
        f'policy registry diagnostic for {case.filename} at version {version}')
    [diagnostic] = notification['params']['diagnostics']

    def token_range(line, column, length):
        return {'start': {'line': line + added_lines - 1, 'character': column - 1},
                'end': {'line': line + added_lines - 1, 'character': column - 1 + length}}

    assert diagnostic['code'] == case.code and diagnostic['severity'] == 1, diagnostic
    assert diagnostic['range'] == token_range(*case.primary), diagnostic
    if case.guide:
        assert diagnostic['codeDescription']['href'] == case.guide, diagnostic
    message = diagnostic['message']
    assert case.cause in message and case.note in message and f'help: {case.repair}' in message, diagnostic
    if case.related:
        row, column, length, note = case.related
        assert diagnostic['relatedInformation'] == [
            {'location': {'uri': unit.as_uri(), 'range': token_range(row, column, length)}, 'message': note}
        ], diagnostic


def main(ycxx):
    env = Env(ycxx)
    try:
        scope = env.scope.resolve()
        flags = ['--target=x86_64-linux-gnu', '-fcheck-policies', '-I', str(POLICIES_INCLUDE)]
        cases = CASES + OWNERSHIP_ANNOTATION_CASES + CONFLICTING_EFFECT_LIMITS
        commands = []
        for case in cases:
            (scope / case.filename).write_text(case.source)
            commands.append({'directory': str(scope), 'file': case.filename,
                             'arguments': ['c++', *flags, '-c', case.filename]})
        (scope / 'compile_commands.json').write_text(json.dumps(commands))
        for case in cases:
            check_cli(env, scope, case, flags)
        editor = Editor(env, scope)
        try:
            for case in cases:
                unit = scope / case.filename
                editor.open(unit, case.source)
                check_editor(editor, unit, case, 1)
                editor.change(unit, '\n' + case.source, 2)
                check_editor(editor, unit, case, 2, added_lines=1)
                if case.repaired_source is not None:
                    editor.change(unit, case.repaired_source, 3)
                    if case.code == 'policy.effect_limit_conflict':
                        assert editor.diagnostics(unit, 3, f'apply the intended limit in {case.filename}') == []
                    else:
                        assert editor.diagnostics(unit, 3, 'repair the ownership annotation') == []
                    unit.write_text(case.repaired_source)
                    args = ['-fsyntax-only', *flags, case.filename]
                    assert env.cxx(args, scope, env.cold) == env.cxx(args, scope, env.daemon) == (0, b'', b'')
        finally:
            assert editor.finish() == 0
    finally:
        env.close()


if __name__ == '__main__':
    main(os.path.abspath(sys.argv[1]))

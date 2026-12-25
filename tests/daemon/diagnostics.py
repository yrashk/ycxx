"""Exercise rich diagnostic output through cold, resident, terminal and editor entry points."""
import json
import os
import pty
import re
import select
import shutil
import subprocess
import sys
import time
from pathlib import Path
from typing import NamedTuple

from lsp import Editor
from process import Env


HEADER = """template<class T> concept Number = requires(T a) { a + a; };
auto twice(Number auto x) { return x + x; }
"""
CALL = '#include "number.hpp"\nstruct Point {};\nint f() { /* 🌱 */ return twice(Point{}); }\n'
FALLBACK = """template<class T>
    requires requires(T value) { value.ready(); }
constexpr int choose(T) { return 1; }
constexpr int choose(long) { return 2; }
static_assert(choose(0) == 2);
"""
AMBIGUOUS = 'void choose(int, long);\nvoid choose(long, int);\nvoid f() { choose(0, 0); }\n'
SYNTAX = "auto tag() { return 'az'; }\nstruct Record { int value; }\n"
MISSING_CLASS_SEMICOLON = 'struct Record { int value; }\n'
MISSING_MACRO_SEMICOLON = '#define RECORD struct Record { int value; }\nRECORD\n'
EXPLICIT_TEMPLATE_DECLARATION = 'template<class T, int Count>\ninline constexpr int cells = Count;\n'
EXPLICIT_TEMPLATE_USE = 'int value = cells<long, char>;\n'
MEMBER_CONSTRAINT_HEADER = '''\
template<unsigned Granted, unsigned Required>
concept Fits = (Granted & Required) == Required;

template<unsigned Granted, unsigned Unused = 17>
struct Gate {
  template<unsigned Required> requires (Fits<Granted, Required> && Required != 0)
  int take(int) const;

  template<unsigned Filter> requires (Filter == 0)
  int take(double) const;
};
struct Child : Gate<1> {};
'''
MEMBER_CONSTRAINT_CALL = 'int read(const Child& gate) { return gate.take<3>(1); }\n'
POLICIES_INCLUDE = Path(__file__).resolve().parents[2] / 'packages' / 'ycxx-policies' / 'include'
POLICIES_EXAMPLES = Path(__file__).resolve().parents[2] / 'examples' / 'affine'
OWNERSHIP_CONTROL_FLAGS = ('-fcheck-policies', '-I', str(POLICIES_INCLUDE), '-I', str(POLICIES_EXAMPLES))
OWNERSHIP_CONTROL_CASES = (
    ('switch', "a 'switch' statement", 'switch (n) { case 0: break; default: break; }'),
    ('goto', "a 'goto' jump", 'goto done;\n  done: ;'),
    ('done', 'a statement label', 'done: ;'),
    ('try', "a 'try' block", 'try { (void)0; } catch (...) {}'),
    ('if consteval', "an 'if consteval' statement", 'if consteval { (void)0; } else { (void)0; }'),
    ('if !consteval', "an 'if !consteval' statement", 'if !consteval { (void)0; } else { (void)0; }'),
)


def ownership_control_source(statement):
    return ('#include "permit.hpp"\nusing namespace ycxx_affine;\n'
            'void run(int n) {\n  auto p = issue();\n  ' + statement + '\n  inspect(p);\n}\n')


OWNERSHIP_INITIALIZATION = 'tx = begin()'
OWNERSHIP_INITIALIZATION_NOTE = "linear resource 'tx' is initialized here"


class OwnershipExitCase(NamedTuple):
    name: str
    body: str
    line: str
    span: str
    headline: str
    help: str
    repair: tuple[str, str]
    clause: str = ''
    owner_span: str = OWNERSHIP_INITIALIZATION
    owner_note: str = OWNERSHIP_INITIALIZATION_NOTE

    @property
    def source(self):
        return '#include "transaction.hpp"\nusing namespace ycxx_affine;\n' + self.body

    @property
    def source_range(self):
        line = self.source.splitlines().index(self.line)
        column = self.line.index(self.span)
        return ownership_source_range(line, column, self.span)

    @property
    def owner_line(self):
        return next(line for line in self.source.splitlines() if self.owner_span in line)


OWNERSHIP_SCOPE_HEADLINE = "linear resource 'tx' may leave its scope without being consumed or transferred"
OWNERSHIP_SCOPE_HELP = 'consume the resource or transfer its obligation to a surviving owner on every path that leaves this scope'
OWNERSHIP_DESTRUCTOR_HELP = ("end the object's lifetime before acquiring or after consuming the resource, "
                             'or use a non-throwing destructor')
OWNERSHIP_ALLOCATION_HELP = 'move this operation before acquiring or after consuming the resource'
OWNERSHIP_EXIT_CASES = (
    OwnershipExitCase('early-return', '''\
void finish(bool cancel) {
  auto tx = begin();
  if (cancel) return;
  commit(static_cast<Transaction&&>(tx));
}
''', '  if (cancel) return;', 'return', OWNERSHIP_SCOPE_HEADLINE, OWNERSHIP_SCOPE_HELP,
        ('if (cancel) return;', 'if (cancel) { rollback(static_cast<Transaction&&>(tx)); return; }')),
    OwnershipExitCase('incoming-parameter', '''\
void finish(Transaction tx) {
  return;
}
''', '  return;', 'return', OWNERSHIP_SCOPE_HEADLINE, OWNERSHIP_SCOPE_HELP,
        ('  return;', '  rollback(static_cast<Transaction&&>(tx));\n  return;'),
        owner_span='void finish(Transaction tx)', owner_note="linear resource 'tx' enters this function as a live parameter"),
    OwnershipExitCase('fallthrough', '''\
void finish(bool success) {
  auto tx = begin();
  if (success) commit(static_cast<Transaction&&>(tx));
}
''', '}', '}', OWNERSHIP_SCOPE_HEADLINE, OWNERSHIP_SCOPE_HELP,
        ('  if (success) commit(static_cast<Transaction&&>(tx));',
         '  if (success) commit(static_cast<Transaction&&>(tx));\n  else rollback(static_cast<Transaction&&>(tx));')),
    OwnershipExitCase('break', '''\
void finish(bool running) {
  while (running) {
    auto tx = begin();
    break;
  }
}
''', '    break;', 'break', OWNERSHIP_SCOPE_HEADLINE, OWNERSHIP_SCOPE_HELP,
        ('    break;', '    rollback(static_cast<Transaction&&>(tx));\n    break;')),
    OwnershipExitCase('continue', '''\
void finish(bool running) {
  while (running) {
    auto tx = begin();
    continue;
  }
}
''', '    continue;', 'continue', OWNERSHIP_SCOPE_HEADLINE, OWNERSHIP_SCOPE_HELP,
        ('    continue;', '    rollback(static_cast<Transaction&&>(tx));\n    continue;')),
    OwnershipExitCase('throwing-call', '''\
int measure();
void record(int) noexcept;
void finish() {
  auto tx = begin();
  record(measure());
  commit(static_cast<Transaction&&>(tx));
}
''', '  record(measure());', 'measure()', "this operation can throw while linear resource 'tx' is still live",
        'move the potentially throwing operation before acquiring or after consuming the resource, or use a non-throwing operation',
        ('  auto tx = begin();\n  record(measure());', '  record(measure());\n  auto tx = begin();'), 'except.spec'),
    OwnershipExitCase('default-argument', '''\
int measure(int, int);
void record(int = measure(1, 2)) noexcept;
void finish() {
  auto tx = begin();
  record();
  commit(static_cast<Transaction&&>(tx));
}
''', '  record();', 'record()', "ownership checking cannot verify this call's default argument while linear resource 'tx' is live",
        'pass an equivalent non-throwing argument, or move the call before acquiring or after consuming the resource',
        ('  auto tx = begin();\n  record();', '  record();\n  auto tx = begin();'), 'dcl.fct.default'),
    OwnershipExitCase('default-member-initializer', '''\
int measure(int, int);
struct Audit { int value = measure(1, 2); };
void finish() {
  auto tx = begin();
  Audit marker{};
  commit(static_cast<Transaction&&>(tx));
}
''', '  Audit marker{};', '{}', "ownership checking cannot verify this default member initializer while linear resource 'tx' is live",
        'supply an equivalent non-throwing initializer, or construct the object before acquiring or after consuming the resource',
        ('  auto tx = begin();\n  Audit marker{};', '  Audit marker{};\n  auto tx = begin();'), 'class.mem.general'),
    OwnershipExitCase('nested-default-member-initializer', '''\
extern int (*read_value)(int, int) noexcept;
struct Audit { int value = read_value(1, 2); };
struct Outer { Audit member; };
void finish() {
  auto tx = begin();
  Outer marker{};
  commit(static_cast<Transaction&&>(tx));
}
''', '  Outer marker{};', '{}', "ownership checking cannot verify this default member initializer while linear resource 'tx' is live",
        'supply an equivalent non-throwing initializer, or construct the object before acquiring or after consuming the resource',
        ('  auto tx = begin();\n  Outer marker{};', '  Outer marker{};\n  auto tx = begin();'), 'class.mem.general'),
    OwnershipExitCase('throw-expression', '''\
void finish() {
  auto tx = begin();
  throw 42;
}
''', '  throw 42;', 'throw 42', "throwing here can leave linear resource 'tx' live",
        'consume the resource or transfer its obligation to a surviving owner before throwing',
        ('  throw 42;', '  rollback(static_cast<Transaction&&>(tx));\n  throw 42;'), 'except.throw'),
    OwnershipExitCase('scope-cleanup', '''\
struct Audit { ~Audit() noexcept(false); };
void finish() {
  auto tx = begin();
  {
    Audit marker;
  }
  commit(static_cast<Transaction&&>(tx));
}
''', '  }', '}', "destroying 'marker' can throw while linear resource 'tx' is still live", OWNERSHIP_DESTRUCTOR_HELP,
        ('  {\n    Audit marker;\n  }\n  commit(static_cast<Transaction&&>(tx));',
         '  commit(static_cast<Transaction&&>(tx));\n  {\n    Audit marker;\n  }'), 'except.spec'),
    OwnershipExitCase('temporary-cleanup', '''\
struct Audit { ~Audit() noexcept(false); };
void finish() {
  auto tx = begin();
  Audit{};
  commit(static_cast<Transaction&&>(tx));
}
''', '  Audit{};', 'Audit{}', "a destructor can throw while linear resource 'tx' is still live", OWNERSHIP_DESTRUCTOR_HELP,
        ('  auto tx = begin();\n  Audit{};', '  Audit{};\n  auto tx = begin();'), 'except.spec'),
    OwnershipExitCase('indirect-call', '''\
void finish(void (*record)() noexcept) {
  auto tx = begin();
  record();
  commit(static_cast<Transaction&&>(tx));
}
''', '  record();', 'record()',
        "ownership checking cannot establish that this indirect call is non-throwing while linear resource 'tx' is live",
        'call a known non-throwing function directly, or move the call before acquiring or after consuming the resource',
        ('  auto tx = begin();\n  record();', '  record();\n  auto tx = begin();'), 'except.spec'),
    OwnershipExitCase('allocation', '''\
void finish() {
  auto tx = begin();
  auto p = new int;
  commit(static_cast<Transaction&&>(tx));
  delete p;
}
''', '  auto p = new int;', 'new int', "ownership checking cannot verify this allocation while linear resource 'tx' is live",
        OWNERSHIP_ALLOCATION_HELP, ('  auto tx = begin();\n  auto p = new int;', '  auto p = new int;\n  auto tx = begin();'),
        'expr.new'),
    OwnershipExitCase('allocation-in-c-style-cast', '''\
void finish() {
  auto tx = begin();
  (void)new int;
  commit(static_cast<Transaction&&>(tx));
}
''', '  (void)new int;', 'new int', "ownership checking cannot verify this allocation while linear resource 'tx' is live",
        OWNERSHIP_ALLOCATION_HELP, ('  auto tx = begin();\n  (void)new int;', '  (void)new int;\n  auto tx = begin();'), 'expr.new'),
    OwnershipExitCase('allocation-in-named-cast', '''\
void finish() {
  auto tx = begin();
  static_cast<void>(new int);
  commit(static_cast<Transaction&&>(tx));
}
''', '  static_cast<void>(new int);', 'new int',
        "ownership checking cannot verify this allocation while linear resource 'tx' is live", OWNERSHIP_ALLOCATION_HELP,
        ('  auto tx = begin();\n  static_cast<void>(new int);', '  static_cast<void>(new int);\n  auto tx = begin();'), 'expr.new'),
    OwnershipExitCase('deallocation', '''\
static_assert(noexcept(delete static_cast<int*>(nullptr)));
void finish(int* p) {
  auto tx = begin();
  delete p;
  commit(static_cast<Transaction&&>(tx));
}
''', '  delete p;', 'delete p', "ownership checking cannot verify this deallocation while linear resource 'tx' is live",
        OWNERSHIP_ALLOCATION_HELP, ('  auto tx = begin();\n  delete p;', '  delete p;\n  auto tx = begin();'), 'expr.delete'),
)


def ownership_source_range(line, column, span):
    return {'start': {'line': line, 'character': column}, 'end': {'line': line, 'character': column + len(span)}}


class OwnershipVariantCase(NamedTuple):
    name: str
    source: str
    line: str
    expression: str
    headline: str
    evidence: str
    related_line: str
    related: str
    help: str

    @property
    def source_range(self):
        line = self.source.splitlines().index(self.line)
        return ownership_source_range(line, self.line.index(self.expression), self.expression)

    @property
    def related_start(self):
        if not self.related_line:
            return None
        line = self.source.splitlines().index(self.related_line)
        column = self.related_line.index('choice' if self.evidence else self.expression)
        return line, column


def ownership_variant_cases():
    fixture = Path(__file__).resolve().parents[1] / 'unit' / 'pipeline' / 'policies_variants.cpp'
    selection = 'using Choice = own::variant<Receipt, Permit>;'
    valid = fixture.read_text().replace(selection, selection + '\nusing VariantPolicy = own::use_policy<own::tracks_variant<Choice>>;')
    wrong = valid.replace('choice.first()', 'choice.second()').replace('    read(view);', '    read_permit(view);')
    wrong_direct = valid.replace('    const auto& view = choice.first();\n    read(view);', '    read_permit(choice.second());')
    close = '    close(static_cast<Receipt&&>(receipt));'
    initial_take = '    auto receipt = choice.take_first();'
    cases = [OwnershipVariantCase(name, source, line, 'choice.second()',
                "'second()' requires the second alternative 'Permit' to be active in owner variant 'choice'",
                "the first alternative 'Receipt' may be active on this path",
                '  auto choice = must_close ? Choice(own::first_t{}, issue_receipt())',
                'the owner variant is initialized here', "guard this use with 'holds_second()' or handle the active alternative")
             for name, source, line in (
                 ('wrong-borrow', wrong, '    const auto& view = choice.second();'),
                 ('wrong-direct-observation', wrong_direct, '    read_permit(choice.second());'),
             )]
    def taken_case(name, source, line, related_line):
        return OwnershipVariantCase(name, source, line, 'choice.take_first()',
            "'take_first()' requires the first alternative 'Receipt' to be active in owner variant 'choice'",
            '', related_line, 'the active alternative may already have been taken here',
            'take the active value at most once on each path and handle it as part of that extraction')

    repeat = '    auto again = choice.take_first();'
    consume = '    close(choice.take_first());'
    cases.append(taken_case('repeated-extraction', valid.replace(close, close + '\n' + repeat), repeat, initial_take))
    cases.append(taken_case('repeated-direct-extraction', valid.replace(close, close + '\n' + consume), consume, initial_take))
    direct_first = valid.replace(initial_take + '\n' + close, f'    close(\n        choice.take_first());\n{repeat}')
    cases.append(taken_case('direct-first-extraction', direct_first, repeat, '        choice.take_first());'))
    prior_on_this_path = '      if (again) close(choice.take_first());'
    take_on_join = '      auto receipt = choice.take_first();'
    narrowed = valid.replace('bool must_close', 'bool must_close, bool early, bool again').replace(
        'handle(argc == 1)', 'handle(argc == 1, argc == 2, argc == 3)').replace(initial_take + '\n' + close,
        f'''    if (early) close(choice.take_first());
    if (choice.holds_first()) {{
{prior_on_this_path}
{take_on_join}
  {close}
    }}''')
    cases.append(taken_case('narrowed-extraction', narrowed, take_on_join, prior_on_this_path))
    uninitialized_line = '  Choice choice(own::first_t{}, choice.take_first());'
    uninitialized = valid.replace('  auto choice = must_close ? Choice(own::first_t{}, issue_receipt())\n'
                                  '                           : Choice(own::second_t{}, issue_permit());', uninitialized_line)
    cases.append(OwnershipVariantCase('uninitialized-selection', uninitialized, uninitialized_line, 'choice.take_first()',
        "'take_first()' requires the first alternative 'Receipt' to be active in owner variant 'choice'",
        'the variant may be unavailable on a path to this use', '', '',
        'initialize the variant on every reaching path before selecting an alternative'))
    return valid, cases


POLICY_BUDGET = '''\
#include <ycxx/effects.hpp>
namespace fx = ycxx::effects;
struct Send;
using One = fx::set<fx::at_most<Send, 1>>;
[[=fx::trusted_contract<One>{}]] int send(int) noexcept;
[[=fx::contract<One>{}]] int run(int n) noexcept {
  send(n);
  return send(n);
}
'''
POLICY_BUDGET_LOOP = POLICY_BUDGET.replace('  send(n);\n', '  while (n-- > 0) send(n);\n')
POLICY_BUDGET_CONTROL_CASES = (
    ('switch', '  switch (n) { case 0: return send(n); }', 2, 'express the selection with if and else'),
    ('goto', '  if (n) goto done;', 9, 'use conditionals, loops, or early returns'),
)


def budget_control_source(statement, keyword):
    remainder = '  send(n);\ndone:\n  return 0;' if keyword == 'goto' else '  return 0;'
    return POLICY_BUDGET.replace('  send(n);\n  return send(n);', statement + '\n' + remainder)


def budget_control_reports():
    return tuple(
        (budget_control_source(statement, keyword), f"cannot verify that limit through '{keyword}'",
         f'budget.cpp:7:{column + 1}', (f'7 | {statement}',), help_text, '^' + '~' * (len(keyword) - 1))
        for keyword, statement, column, help_text in POLICY_BUDGET_CONTROL_CASES
    )


POLICY_BUDGET_UNCAPPED_DECLARATION = '''\
#include <ycxx/effects.hpp>
namespace fx = ycxx::effects;
struct Send;
using One = fx::set<fx::at_most<Send, 1>>;
using Unbounded = fx::set<Send>;
[[=fx::trusted_contract<Unbounded>{}]] int send(int) noexcept;
'''
POLICY_BUDGET_UNCAPPED_CALL = '''\
#include "uncapped.hpp"
[[=fx::contract<One>{}]] int run(int n) noexcept {
  return send(n);
}
'''

POLICY_EFFECT_CALL_DECLARATIONS = '''\
#include <ycxx/effects.hpp>
namespace fx = ycxx::effects;
struct Send;
using SendEffects = fx::set<Send>;
[[=fx::trusted_contract<SendEffects>{}]] int publish(int) noexcept;
int external(int) noexcept;
'''
POLICY_EFFECT_CALLS = '''\
#include "effect-service.hpp"
using None = fx::set<>;
[[=fx::contract<None>{}]] int without_effect() noexcept {
  return publish(42);
}
[[=fx::contract<None>{}]] int without_contract() noexcept {
  return external(42);
}
'''
POLICY_EFFECT_CALL_GUIDE = 'https://ycxx.org/guides/editors/#check-ycxx-policies'


def terminal(env, args, *, front='cxx', **variables):
    master, slave = pty.openpty()
    try:
        settings = dict(env.daemon, TERM='xterm-256color', NO_COLOR='')
        settings.update(variables)
        with subprocess.Popen([env.ycxx, front, *args], cwd=env.scope, env=settings, stderr=slave) as child:
            # Darwin can drop queued output when the last slave descriptor closes. Keep this
            # descriptor open and drain the master while the child runs.
            chunks = []
            deadline = time.monotonic() + 30
            while child.poll() is None:
                if time.monotonic() >= deadline:
                    child.kill()
                    raise subprocess.TimeoutExpired(child.args, 30)
                if select.select([master], [], [], 0.1)[0]:
                    chunks.append(os.read(master, 4096))
            while select.select([master], [], [], 0)[0]:
                chunks.append(os.read(master, 4096))
            return child.returncode, b''.join(chunks).replace(b'\r\n', b'\n')
    finally:
        os.close(slave)
        os.close(master)


def rewrite_invocation(env):
    scope = env.scope.resolve()
    proposal = '-fproposal=p2688r6'
    invalid = b'void f(int count) {\n  match (count) {\n    case 1 return;\n  }\n}\n'
    good = b'int f(int value) { return match (value) { case _ => 0; }; }\n'
    (scope / 'missing-arrow.cpp').write_bytes(invalid)
    (scope / 'rewrite-valid.cpp').write_bytes(good)
    (scope / 'rewrite-clean.cpp').write_text('int already_standard;\n')

    def run(*args, input=None):
        return subprocess.run([env.ycxx, 'rewrite', *args], cwd=scope, env=dict(env.cold, LC_ALL='C'),
                              input=input, capture_output=True, timeout=30)

    source_error = b"3:18: error: expected '=>' after the pattern of a match case"
    for name, arguments, data in (
        (b'missing-arrow.cpp', ('missing-arrow.cpp',), None),
        (b'<stdin>', (), invalid),
    ):
        rejected = run(proposal, *arguments, input=data)
        assert rejected.returncode == 1 and rejected.stdout == invalid, rejected
        assert name + b':' + source_error in rejected.stderr, rejected
        assert b'3 |     case 1 return;' in rejected.stderr and b'^' in rejected.stderr, rejected
        assert b'see: https://wg21.link/p2688r6' in rejected.stderr, rejected

    plain = run(proposal, '--check', 'missing-arrow.cpp')
    status, ansi = terminal(env, (proposal, '--check', 'missing-arrow.cpp'), front='rewrite')
    assert status == plain.returncode == 1 and not plain.stdout, plain
    assert b'\x1b[1;31merror' in ansi and b'\x1b[1;31m^' in ansi, ansi
    assert re.sub(rb'\x1b\[[0-9;]*m', b'', ansi) == plain.stderr, (ansi, plain)

    for arguments, headline, help_text in (
        ((proposal, '-o'), b"'-o' requires an output file name", b"pass an output path after '-o'"),
        (('rewrite-valid.cpp',), b'no proposal was selected to rewrite', b"'-fproposal=p2688r6'"),
        (('-fproposal=unsupported', 'rewrite-valid.cpp'), b'unsupported', b'the supported proposal names'),
        ((proposal, '--diff', '--check', 'rewrite-valid.cpp'), b'cannot be combined', b'choose one output mode'),
        ((proposal, '-o', 'target.cpp', 'rewrite-valid.cpp', 'rewrite-clean.cpp'),
         b"'-o' takes one input file", b'pass one input'),
        ((proposal, 'rewrite-valid.cpp', 'rewrite-clean.cpp'), b'several input files require', b"'--diff'"),
        ((proposal, '-i', '-'), b"'-i' cannot rewrite standard input", b"omit '-i'"),
    ):
        rejected = run(*arguments)
        assert rejected.returncode == 2 and not rejected.stdout, rejected
        assert b'ycxx rewrite: error:' in rejected.stderr and headline in rejected.stderr, rejected
        assert b'help: ' in rejected.stderr and help_text in rejected.stderr, rejected
    unknown = run(proposal, '--unknown-rewrite-option')
    assert unknown.returncode == 2 and b'unknown option "--unknown-rewrite-option"' in unknown.stderr, unknown
    assert b'usage: ycxx rewrite' in unknown.stderr, unknown

    missing = run(proposal, 'missing-source.cpp')
    assert missing.returncode == 1 and not missing.stdout, missing
    assert b'cannot read source "missing-source.cpp":' in missing.stderr, missing
    assert b'help: check the input path and whether it is readable' in missing.stderr, missing
    directory = scope / 'rewrite-directory'
    directory.mkdir()
    rejected_directory = run(proposal, directory.name)
    assert rejected_directory.returncode == 1 and not rejected_directory.stdout, rejected_directory
    assert b'cannot read source "rewrite-directory":' in rejected_directory.stderr, rejected_directory
    assert b'help: pass the path of a source file in this directory' in rejected_directory.stderr, rejected_directory

    marker = directory / 'keep.txt'
    marker.write_text('keep this directory\n')
    nested = directory / 'nested'
    nested.mkdir()
    for destination, expected_help, staging in (
        ('missing-parent/rewrite.cpp', b'check that the output directory exists and that you can write there', True),
        (directory.name, b'choose an output file path, or write to a file inside this directory', False),
        (directory.name + '//nested', b'choose an output file path, or write to a file inside this directory', False),
    ):
        failed_write = run(proposal, '-o', destination, 'rewrite-valid.cpp')
        assert failed_write.returncode == 1 and not failed_write.stdout, failed_write
        assert f'cannot write rewritten source "{destination}":'.encode() in failed_write.stderr, failed_write
        assert b'help: ' + expected_help in failed_write.stderr, failed_write
        assert (b'note: while preparing the temporary output' in failed_write.stderr) == staging, failed_write
    assert not list(scope.glob('.ycxx-rewrite-*'))
    assert marker.read_text() == 'keep this directory\n'
    assert (scope / 'rewrite-valid.cpp').read_bytes() == good and (scope / 'missing-arrow.cpp').read_bytes() == invalid

    # A privileged process can create a temporary directory here despite the restricted permissions.
    if os.geteuid() != 0:
        readonly = scope / 'rewrite-read-only'
        readonly.mkdir()
        original = readonly / 'original.cpp'
        original.write_bytes(good)
        readonly.chmod(0o500)
        try:
            unwritable = run(proposal, '-i', 'rewrite-read-only/original.cpp')
            assert unwritable.returncode == 1 and not unwritable.stdout, unwritable
            assert b'cannot write rewritten source "rewrite-read-only/original.cpp":' in unwritable.stderr, unwritable
            assert b'note: while preparing the temporary output at "rewrite-read-only/.ycxx-rewrite-' in unwritable.stderr
            assert original.read_bytes() == good and list(readonly.iterdir()) == [original]
        finally:
            readonly.chmod(0o700)

    changed = run(proposal, '--check', 'rewrite-valid.cpp')
    assert changed.returncode == 1 and not changed.stdout and changed.stderr == b'rewrite-valid.cpp: would be rewritten\n', changed
    unchanged = run(proposal, '--check', 'rewrite-clean.cpp')
    assert unchanged.returncode == 0 and not unchanged.stdout and not unchanged.stderr, unchanged
    old_temporary_name = scope / 'successful-rewrite.cpp.ycxx-rewrite.tmp'
    old_temporary_name.symlink_to(marker)
    output = run(proposal, '-o', 'successful-rewrite.cpp', 'rewrite-valid.cpp')
    assert output.returncode == 0 and not output.stdout and not output.stderr, output
    assert b'ycxx_pm::analyze' in (scope / 'successful-rewrite.cpp').read_bytes()
    assert old_temporary_name.readlink() == marker and marker.read_text() == 'keep this directory\n'
    assert not list(scope.glob('.ycxx-rewrite-*'))


def archive_invocation(env):
    def run(*args):
        return subprocess.run([env.ycxx, 'archive', *args], cwd=env.scope, env=dict(env.cold, LC_ALL='C'),
                              capture_output=True, timeout=30)

    missing_path = run('-o')
    assert missing_path.returncode == 2 and b"error: '-o' requires a nonempty archive file path" in missing_path.stderr
    assert b'usage: ycxx archive -o libfoo.a' in missing_path.stderr
    (env.scope / 'member.cpp').write_text('int archive_test() { return 5; }\n')
    built = env.cxx(['--target=x86_64-pc-linux-gnu', '-c', 'member.cpp', '-o', 'member.o'], env.scope, env.cold)
    assert built == (0, b'', b''), built
    (env.scope / '-member.o').write_bytes((env.scope / 'member.o').read_bytes())
    unknown = run('-o', 'out.a', 'member.o', '-member.o')
    assert unknown.returncode == 2 and b"error: unknown option '-member.o'" in unknown.stderr
    assert b"help: put '--' immediately after the archive path" in unknown.stderr
    fixed = run('-o', 'out.a', '--', 'member.o', '-member.o')
    assert fixed.returncode == 0 and fixed.stderr == b'', fixed

    blocked = env.scope / 'archive-directory.a'
    blocked.mkdir()
    guard = blocked / 'guard'
    guard.write_text('keep this file\n')
    directory = run('-o', blocked.name)
    assert directory.returncode == 1 and not directory.stdout, directory
    assert directory.stderr == (b"ycxx archive: error: cannot write archive 'archive-directory.a': it is a directory\n"
                                b"help: pass an archive file path to '-o'\n"), directory
    status, report = terminal(env, ['-o', blocked.name], front='archive')
    assert status == 1 and b'\x1b[1;31merror\x1b[0m:' in report and b'\x1b[1;32mhelp\x1b[0m:' in report, report
    assert terminal(env, ['-o', blocked.name], front='archive', NO_COLOR='1') == (1, directory.stderr)
    assert guard.read_text() == 'keep this file\n'

    parent = run('-o', 'absent-parent/out.a')
    assert parent.returncode == 1 and b"cannot stage archive 'absent-parent/out.a': No such file or directory" in parent.stderr
    assert b"help: create the destination directory 'absent-parent'" in parent.stderr
    prior = env.scope / 'out.a'
    assert run('-o', prior.name).returncode == 0
    old = prior.read_bytes()
    absent = run('-o', prior.name, 'absent-member.o')
    assert absent.returncode == 1 and b"cannot read archive member 'absent-member.o': No such file or directory" in absent.stderr
    (env.scope / 'bad-member.o').write_bytes(b'\x7fELF')
    malformed = run('-o', prior.name, 'bad-member.o')
    assert malformed.returncode == 1 and b"error: bad-member.o: truncated ELF header" in malformed.stderr, malformed
    assert b"note: while creating archive 'out.a'" in malformed.stderr
    assert prior.read_bytes() == old and not list(env.scope.glob('.ycxx-archive-*'))


def command_line(env):
    watch_args = ['--watch', '--no-daemon', '-fsyntax-only', 'syntax.cpp']
    status, watch = terminal(env, watch_args)
    assert status == 2 and b"\x1b[1;31merror\x1b[0m: '--watch' needs the daemon" in watch, watch
    assert b"\x1b[1;32mhelp\x1b[0m: remove '--no-daemon'" in watch, watch
    status, no_color = terminal(env, ['-fno-color-diagnostics', *watch_args])
    assert status == 2 and b"help: remove '--no-daemon'" in no_color and b'\x1b' not in no_color, no_color
    status, plain = terminal(env, ['-fdiagnostics-plain-output', *watch_args])
    assert status == 2 and plain == no_color.splitlines(keepends=True)[0], plain
    assert terminal(env, ['-o', '-fno-color-diagnostics', *watch_args]) == (2, watch)

    def compile_file(path, *flags, status=1):
        args = ['-ffreestanding', '-fsyntax-only', *flags, path]
        cold = env.cxx(args, env.scope, env.cold)
        warm = env.cxx(args, env.scope, env.daemon)
        assert cold == warm and cold[0] == status, (args, cold, warm)
        return cold[2]

    report = compile_file('call.cpp')
    assert b"no matching function for call to 'twice'" in report, report
    assert report.count(b': error:') == 1 and b'\x1b' not in report, report
    assert b"number.hpp:1:" in report and b"constraint 'Number<Point>'" in report and b'a + a' in report, report
    assert b"operator '+' cannot be used with 'Point' and 'Point'" in report and b'help: pass a type' in report, report
    plain = compile_file('call.cpp', '-fdiagnostics-plain-output')
    assert plain.splitlines() == report.splitlines()[:1], (plain, report)
    assert compile_file('fallback.cpp', status=0) == b''
    ambiguous = compile_file('ambiguous.cpp')
    assert ambiguous.count(b'note: viable candidate') == 2 and b'better than every other' in ambiguous, ambiguous

    declaration = 'void grouped(int), grouped(int*);'
    (env.scope / 'grouped.cpp').write_text('#include "grouped.hpp"\nstruct Arg {};\nvoid f() { grouped(Arg{}); }\n')
    for line in (1, 3):
        (env.scope / 'grouped.hpp').write_text('\n' * (line - 1) + declaration + '\n')
        grouped = compile_file('grouped.cpp')
        for position, target in ((declaration.index('grouped'), 'int'), (declaration.rindex('grouped'), 'int *')):
            note = (f"grouped.hpp:{line}:{position + 1}: note: candidate 'grouped': "
                    f"argument 1 of type 'Arg' cannot convert to '{target}'")
            assert note.encode() in grouped, grouped
            assert b'    | ' + b' ' * position + b'^~~~~~~' in grouped, grouped

    syntax = compile_file('syntax.cpp')
    assert b"insert ';' at syntax.cpp:2:29" in syntax and b"[dcl.pre]" in syntax, syntax
    assert b"'az'" in syntax and b'[lex.ccon]' in syntax, syntax
    assert b'multicharacter' not in compile_file('syntax.cpp', '-Wno-multichar')
    assert b': error: multicharacter' in compile_file('syntax.cpp', '-Werror')
    (env.scope / 'fixed.cpp').write_text(SYNTAX[:-1] + ';\n')
    assert compile_file('fixed.cpp', '-Wno-multichar', status=0) == b''

    (env.scope / 'macro-semicolon.cpp').write_text(MISSING_MACRO_SEMICOLON)
    macro = compile_file('macro-semicolon.cpp')
    assert b"macro-semicolon.cpp:2:1: error: expected ';'" in macro and b'2 | RECORD\n    | ^~~~~~' in macro, macro
    assert b'help: insert' not in macro and b'[dcl.pre]' in macro, macro

    flags = ('-ffreestanding', '-fsyntax-only', 'syntax.cpp')
    status, colored = terminal(env, flags)
    assert status == 1 and b'\x1b[1;33mwarning' in colored and b'\x1b[1;31m^' in colored, colored
    assert b'\x1b[1;32mhelp' in colored, colored
    status, text = terminal(env, [*flags, '-fdiagnostics-color=never'])
    assert status == 1 and text == syntax, text
    status, text = terminal(env, flags, NO_COLOR='1')
    assert status == 1 and text == syntax, text

    flags = ('-ffreestanding', '-fsyntax-only', 'absent.cpp')
    status, colored = terminal(env, flags)
    assert status == 1 and colored == b"ycxx: \x1b[1;31merror\x1b[0m: cannot read 'absent.cpp'\n", colored

    (env.scope / 'number.hpp').write_text('\n' + HEADER)
    moved = compile_file('call.cpp')
    assert b'number.hpp:2:' in moved and moved != report, moved
    (env.scope / 'number.hpp').write_text(HEADER)

    args = ['--trace-engine=json', '-ffreestanding', '-fsyntax-only', 'call.cpp']
    result = env.cxx(args, env.scope, env.cold)
    records = [json.loads(line) for line in result[2].splitlines()]
    details = [r['errors'] for r in records if r.get('kind') == 'TuFront' and 'errors' in r]
    assert details and 'Number<Point>' in details[0] and '^~~~~' in details[0], details
    assert '\x1b' not in details[0], details


def class_semicolon_trace(env):
    source = MISSING_CLASS_SEMICOLON.rstrip('\n')
    brace = len(source)
    examples = (
        ('missing-semicolon.cpp', MISSING_CLASS_SEMICOLON,
         f"missing-semicolon.cpp:1:{brace}: error: expected ';'\n"
         f"  1 | {source}\n"
         f"    | {' ' * (brace - 1)}^\n"
         f"help: insert ';' at missing-semicolon.cpp:1:{brace + 1}\n"),
        ('generated-semicolon.cpp', MISSING_MACRO_SEMICOLON,
         "generated-semicolon.cpp:2:1: error: expected ';'\n"
         "  2 | RECORD\n"
         "    | ^~~~~~\n"),
    )
    clause = "see: C++ working draft [dcl.pre] (https://eel.is/c++draft/dcl.pre)\n"
    for name, text, detail in examples:
        unit = env.scope / name
        unit.write_text(text)
        before = detail + clause
        args = ['--trace-engine=json', '-ffreestanding', '-fsyntax-only', name]
        for execution, outcome in ((env.cold, 'executed'), (env.daemon, 'executed'), (env.daemon, 'reused')):
            status, _, stderr = env.cxx(args, env.scope, execution)
            records = [json.loads(line) for line in stderr.splitlines()]
            [final] = [record for record in records if 'exit_status' in record]
            assert status == 1 and final == {'exit_status': 1, 'diagnostics': before}, final
            [build] = [event for event in records if event.get('kind') == 'Build']
            assert build['outcome'] == outcome and build['errors'] == before, build
            if outcome == 'executed':
                assert any(event.get('kind') == 'TuFront' and event.get('errors') == before for event in records), records

        unit.write_text(text.rstrip('\n') + ';\n')
        status, _, stderr = env.cxx(args, env.scope, env.daemon)
        records = [json.loads(line) for line in stderr.splitlines()]
        [final] = [record for record in records if 'exit_status' in record]
        assert status == 0 and final == {'exit_status': 0, 'diagnostics': ''}, final


def deduction_guide_reports(env):
    from trace_tui import Tui, plain_lines

    scope = env.scope.resolve()
    header, unit = scope / 'guides.hpp', scope / 'guides.cpp'
    declarations = '''\
template<class T> struct Pair { Pair(T, T) {} };
template<class T> struct Wire { Wire(T*) {} };
Wire(int*) -> Wire<int>;
template<class T> concept Ready = requires(T v) { v.ready(); };
template<Ready T> struct Box { Box(T) {} };
template<class T> struct Direct { Direct(T) {} };
template<class T> explicit Direct(T) -> Direct<T>;
template<class T> struct Choice { Choice(int, int) {} };
Choice(int, long) -> Choice<int>;
Choice(long, int) -> Choice<long>;
template<class T, class U> struct Same {};
template<class T> struct Nested { Nested(const Same<T,T>&) {} };
template<class... T> struct Spread { Spread(T...) {} };
void select(int);
void select(long);
'''
    prefix = '#include "guides.hpp"\n'
    conflict = "Pair conflicting(1, 'x');"
    attempt = prefix + conflict + '\n'
    selection = prefix + 'Direct copy = {1};\nChoice ambiguous(1, 2);\n'
    header.write_text(declarations)
    unit.write_text(attempt)
    flags = ['-ffreestanding', '-fsyntax-only', unit.name]
    (scope / 'compile_commands.json').write_text(json.dumps([{
        'directory': str(scope), 'file': unit.name, 'arguments': ['c++', *flags],
    }]))
    cause = "argument 2 deduces 'char', conflicting with 'int' for the same template parameter"
    clause = '[over.match.class.deduct]'
    status, _, report = env.cxx(flags, scope, env.cold)
    assert status == 1 and (status, b'', report) == env.cxx(flags, scope, env.daemon), report
    assert cause.encode() in report and clause.encode() in report, report
    assert b'guides.hpp:1:' in report and b'help: pass arguments accepted by a deduction guide' in report, report
    start = conflict.index('(')
    initializer = conflict[start:-1]
    marker = '    | ' + ' ' * start + '^' + '~' * (len(initializer) - 1)
    assert marker.encode() in report, report
    status, colored = terminal(env, flags)
    assert status == 1 and all(role in colored for role in (b'\x1b[1;31merror', b'\x1b[1;36mnote', b'\x1b[1;32mhelp')), colored
    assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored) == report, colored

    for execution, kind in ((env.cold, 'TuFront'), (env.daemon, 'Build')):
        status, _, stderr = env.cxx(['--trace-engine=json', *flags], scope, execution)
        records = [json.loads(line) for line in stderr.splitlines()]
        [origin] = [record for record in records if record.get('error_here')]
        assert status == 1 and origin['kind'] == kind and origin['errors'] == report.decode(), origin
        if kind == 'Build':
            assert origin['outcome'] == 'reused', origin

    trace = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(34, 440),
                command=['cxx', '--trace-engine=interactive', *flags])
    def shows_guide(output):
        pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
        return ('TuFront' in [row.strip() for row in plain_lines(pane)]
                and any(cause in row and '\x1b[1;36m' in row for row in pane)
                and any('matches the initializer' in row and '\x1b[1;31m' in row for row in pane)
                and any('write the template arguments' in row and '\x1b[1;32m' in row for row in pane))
    try:
        assert trace.read_until(lambda output: b'the build has ended' in output, timeout=15)
        trace.send(b'x')
        assert trace.read_until(shows_guide, timeout=15), plain_lines(trace.last_frame())
    finally:
        trace.send(b'q')
        status, cooked = trace.wait()
        os.close(trace.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

    editor = Editor(env, scope)
    try:
        editor.open(header, declarations)
        editor.open(unit, attempt)
        def check_guide(version, shift):
            published = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics' and
                                    m['params']['uri'] == unit.as_uri() and m['params'].get('version') == version,
                                    'class deduction with conflicting argument types')
            [error] = published['params']['diagnostics']
            assert error['code'] == 'ctad.no_viable_guide' and error['codeDescription']['href'].endswith('over.match.class.deduct'), error
            assert error['range'] == {'start': {'line': 1 + shift, 'character': start},
                                      'end': {'line': 1 + shift, 'character': start + len(initializer)}}, error
            [note] = [note for note in error['relatedInformation'] if cause in note['message']]
            assert note['location']['uri'] == header.as_uri(), note
            assert note['location']['range']['start'] == {'line': shift, 'character': declarations.index('Pair(T, T)')}, note
        check_guide(1, 0)
        editor.change(header, '\n' + declarations, 2)
        editor.change(unit, '\n' + attempt, 2)
        check_guide(2, 1)
        editor.change(unit, prefix + 'Pair<int> fixed(1, 2);\n', 3)
        assert editor.diagnostics(unit, 3, 'explicit class template arguments') == []
        editor.change(unit, selection, 4)
        published = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics' and
                                m['params']['uri'] == unit.as_uri() and m['params'].get('version') == 4,
                                'explicit and ambiguous deduction guide selection')
        explicit, ambiguous = published['params']['diagnostics']
        assert (explicit['code'], ambiguous['code']) == ('ctad.explicit_guide', 'ctad.ambiguous_guide'), published
        assert explicit['codeDescription']['href'].endswith('over.match.list'), explicit
        assert explicit['relatedInformation'][0]['location']['uri'] == header.as_uri(), explicit
        assert len(ambiguous['relatedInformation']) == 2, ambiguous
    finally:
        assert editor.finish() == 0

    unit.write_text(prefix + '''\
Wire invalid('x');
struct Missing {};
Box broken(Missing{});
Direct copy = {1};
Choice ambiguous(1, 2);
Same<int, char> unequal;
Nested nested(unequal);
Spread unresolved(select);
''')
    status, _, detail = env.cxx(flags, scope, env.daemon)
    assert status == 1 and b"argument 1 of type 'char' cannot convert to 'int *'" in detail, detail
    assert b'guides.hpp:3:' in detail and b"candidate 'Box' has unsatisfied constraints" in detail, detail
    assert b'  3 | Wire(int*) -> Wire<int>;\n    | ^~~~\n' in detail, detail
    assert b'v.ready()' in detail and b"constraint 'Ready<Missing>'" in detail, detail
    assert b'this explicit deduction guide was selected' in detail and b"by removing '='" in detail, detail
    assert b"deduction for class template 'Choice' is ambiguous" in detail, detail
    assert detail.count(b'note: viable candidate') == 2 and b'better than every other candidate' in detail, detail
    assert b"argument 1 deduces 'char', conflicting with 'int' for the same template parameter" in detail, detail
    assert b"candidate 'Spread': template arguments could not be deduced from argument 1\n" in detail, detail
    unit.write_text(selection)
    status, _, selected = env.cxx(flags, scope, env.daemon)
    assert status == 1 and b'this explicit deduction guide was selected' in selected, selected
    assert selected.count(b'note: viable candidate') == 2 and b'better than every other candidate' in selected, selected
    status, _, stderr = env.cxx(['--trace-engine=json', *flags], scope, env.daemon)
    records = [json.loads(line) for line in stderr.splitlines()]
    [origin] = [record for record in records if record.get('error_here')]
    assert status == 1 and origin['outcome'] == 'reused' and origin['errors'] == selected.decode(), origin

    trace = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(34, 440),
                command=['cxx', '--trace-engine=interactive', *flags])
    def shows_selection(output, note):
        pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
        return any(note in row and '\x1b[1;36m' in row for row in pane)
    try:
        assert trace.read_until(lambda output: b'the build has ended' in output, timeout=15)
        trace.send(b'x')
        assert trace.read_until(lambda out: shows_selection(out, 'this explicit deduction guide was selected'), timeout=15), plain_lines(trace.last_frame())
        trace.send(b'J' * 18)
        assert trace.read_until(lambda out: shows_selection(out, 'better than every other candidate'), timeout=15), plain_lines(trace.last_frame())
    finally:
        trace.send(b'q')
        status, cooked = trace.wait()
        os.close(trace.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

    unit.write_text(prefix + '''\
int i;
Wire valid(&i);
struct HasReady { void ready(); };
Box made(HasReady{});
Direct direct{1};
Choice selected(1, 2L);
template<class T> concept CanChoose = requires(T value) { Choice(value, 1L); };
static_assert(CanChoose<int>);
static_assert(!CanChoose<long>);
Same<int, int> equal;
Nested nested(equal);
Spread resolved(1, 2L);
''')
    assert env.cxx(flags, scope, env.daemon) == (0, b'', b'')


def function_deduction_reports(env):
    from trace_tui import Tui, plain_lines

    scope = env.scope.resolve()
    header, unit = scope / 'templates.hpp', scope / 'function-deduction.cpp'
    declarations = '''\
template<class T> int mix(T, T);
struct Wire {
  template<class T> int send(T, T) const;
  template<class T> int send_from(this const Wire&, T, T);
  template<class T> int via_pointer(T*) const;
};
template<class A, class B> struct Receiver {
  template<class T> int same(this const Receiver<T, T>&);
};
template<class T> int choose(T, T);
int choose(int, char);
'''
    prefix = '#include "templates.hpp"\n'
    header.write_text(declarations)
    flags = ['-ffreestanding', '-fsyntax-only', unit.name]
    (scope / 'compile_commands.json').write_text(json.dumps([{
        'directory': str(scope), 'file': unit.name, 'arguments': ['c++', *flags],
    }]))
    conflict = "argument 2 deduces 'char', conflicting with 'int' for the same template parameter"

    def check_deduction(name, call, fixed, reason):
        source = prefix + call
        unit.write_text(source)
        line, column = next((i, decl.index(name)) for i, decl in enumerate(declarations.splitlines())
                            if name + '(' in decl)
        note = f"candidate '{name}': {reason}"
        status, _, report = env.cxx(flags, scope, env.cold)
        located_note = f'templates.hpp:{line + 1}:{column + 1}: note: {note}'
        assert status == 1 and located_note.encode() in report, report
        assert env.cxx(flags, scope, env.daemon) == (status, b'', report)
        status, colored = terminal(env, flags)
        assert status == 1 and b'\x1b[1;31merror' in colored and b'\x1b[1;36mnote' in colored, colored
        assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored) == report, colored

        for execution, kind in ((env.cold, 'TuFront'), (env.daemon, 'Build')):
            status, _, stderr = env.cxx(['--trace-engine=json', *flags], scope, execution)
            records = [json.loads(line) for line in stderr.splitlines()]
            [origin] = [record for record in records if record.get('error_here')]
            assert status == 1 and origin['kind'] == kind and origin['errors'] == report.decode(), origin
            if kind == 'Build':
                assert origin['outcome'] == 'reused', origin

        trace = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(32, 440),
                    command=['cxx', '--trace-engine=interactive', *flags])
        def shows_deduction(output):
            pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
            return ('TuFront' in [row.strip() for row in plain_lines(pane)]
                    and any(note in row and '\x1b[1;36m' in row for row in pane)
                    and any('no matching function' in row and '\x1b[1;31m' in row for row in pane))
        try:
            assert trace.read_until(lambda output: b'the build has ended' in output, timeout=15)
            trace.send(b'x')
            assert trace.read_until(shows_deduction, timeout=15), plain_lines(trace.last_frame())
        finally:
            trace.send(b'q')
            status, cooked = trace.wait()
            os.close(trace.fd)
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

        editor = Editor(env, scope)
        try:
            editor.open(header, '\n' + declarations)
            editor.open(unit, source)
            published = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics' and
                                    m['params']['uri'] == unit.as_uri() and m['params'].get('version') == 1,
                                    'function-template deduction and its declaration range')
            [error] = published['params']['diagnostics']
            assert error['code'] == 'overload.no_viable' and error['range'] == {
                'start': {'line': 1, 'character': call.index('return ') + len('return ')},
                'end': {'line': 1, 'character': call.index(';')},
            }, error
            [related] = [related for related in error['relatedInformation'] if related['message'] == note]
            assert related['location']['uri'] == header.as_uri(), related
            assert related['location']['range']['start'] == {'line': line + 1, 'character': column}, related
            editor.change(unit, prefix + fixed, 2)
            assert editor.diagnostics(unit, 2, 'a call that permits function template deduction') == []
        finally:
            assert editor.finish() == 0

    for name, call in (
        ('mix', "int free_call() { return mix(1, 'x'); }\n"),
        ('send', "int member_call(const Wire& wire) { return wire.send(1, 'x'); }\n"),
        ('send_from', "int explicit_object(const Wire& wire) { return wire.send_from(1, 'x'); }\n"),
    ):
        check_deduction(name, call, call.replace("'x'", '2'), conflict)
    pointer_call = 'int pointer_call(const Wire& wire, int* pointer) { return wire.via_pointer(1); }\n'
    check_deduction('via_pointer', pointer_call, pointer_call.replace('pointer(1)', 'pointer(pointer)'),
                    "template arguments could not be deduced from argument 1 of type 'int'")
    receiver_call = 'int calls(const Receiver<int, char>& value) { return value.same(); }\n'
    check_deduction('same', receiver_call, receiver_call.replace('int, char', 'int, int'),
                    "the object deduces both 'int' and 'char' for the same template parameter")

    unit.write_text(prefix + 'int short_call(const Wire& wire) { return wire.send_from(1); }\n')
    status, _, report = env.cxx(flags, scope, env.daemon)
    assert status == 1 and b"candidate 'send_from' requires at least 2 arguments, but the call supplies 1" in report, report
    unit.write_text(prefix + "int fallback() { return choose(1, 'x'); }\n")
    assert env.cxx(flags, scope, env.daemon) == (0, b'', b'')

    unit.write_text('int lambda_default() {\n'
                    '  auto select = [](auto x, int y = 1) { return x + y; };\n'
                    '  return select.operator()(1);\n}\n')
    status, _, report = env.cxx(flags, scope, env.daemon)
    if status:  # #300 will make the lambda default usable.
        assert b"candidate 'operator()': template argument deduction failed" in report, report

    unit.write_text('''\
struct Memory {
  template<class T> static void* operator new(decltype(sizeof(0)), T, T);
  static void* operator new(decltype(sizeof(0)), float*, char);
  static void* named() { return operator new(sizeof(Memory), 1, 'x'); }
};
void* placement() { return new (1, 'x') Memory; }
''')
    status, _, report = env.cxx(flags, scope, env.daemon)
    assert status == 1 and f"candidate 'operator new': {conflict}".encode() in report, report
    assert f"candidate 'operator new': {conflict.replace('argument 2', 'argument 3')}".encode() in report, report
    for position in (1, 2):
        assert f"candidate 'operator new': argument {position} of type 'int' cannot convert to 'float *'".encode() in report, report


def driver_invocations(env):
    scope = env.scope
    (scope / 'driver.cpp').write_text('int main() { return 0; }\n')
    target = '--target=x86_64-pc-linux-gnu'

    def rejected(*args):
        cold = env.cxx([target, *args], scope, env.cold)
        resident = env.cxx([target, *args], scope, env.daemon)
        assert cold == resident and cold[0] == 1 and not cold[1], (args, cold, resident)
        return cold[2]

    for flags, message in (
        (('-MF', 'deps.d'), b"'-MF' requires '-MD'"),
        (('-MTdecorated',), b"'-MT' requires '-MD'"),
        (('-MFdeps.d', '-MT', 'decorated'), b"'-MF' and '-MT' require '-MD'"),
    ):
        report = rejected('-fsyntax-only', *flags, 'driver.cpp')
        assert report.startswith(b'ycxx: error: ' + message + b'\n'), report
        assert b"help: generate dependencies by compiling one source with '-c -MD'" in report, report
    assert not (scope / 'deps.d').exists()
    report = rejected('-E', '-MD', '-MF', 'deps.d', 'driver.cpp')
    assert report.startswith(b"ycxx: error: '-MD' requires an object-producing '-c' invocation\n"), report
    assert b"help: compile a source with '-c'" in report and b'remove the dependency-file options' in report, report
    report = rejected('-fsyntax-only', 'driver.cpp', '-o')
    assert b"argument to '-o' is missing\nhelp: supply the output file path" in report, report
    report = rejected('-dynamiclib', 'driver.cpp')
    assert b"'-dynamiclib' requires an arm64 Darwin link" in report, report
    assert b"note: this invocation targets 'x86_64-pc-linux-gnu'" in report and b'help:' in report, report
    report = rejected('--target=arm64-apple-darwin', '-dynamiclib', 'driver.cpp')
    assert report.startswith(b"ycxx: error: '-dynamiclib' requires '-nostdlib'\n"), report
    report = rejected('--target=arm64-apple-darwin', '-dynamiclib', '-nostdlib', '-fno-pic', 'driver.cpp')
    assert report.startswith(b"ycxx: error: '-dynamiclib' source compilation requires '-fPIC' or '-fpic'\n"), report
    report = rejected('--target=invalid-triple', '-fsyntax-only', 'driver.cpp')
    assert b"unsupported target 'invalid-triple'\nhelp:" in report and b'arm64-apple-darwin' in report, report

    flags = (target, '-fsyntax-only', '-fcheck-policy', 'driver.cpp')
    headline = b"ycxx: error: unsupported option '-fcheck-policy'\n"
    help_text = b"use '-fcheck-policies' to enable YCXX policy checks"
    text = headline + b'help: ' + help_text + b'\n'
    assert rejected(*flags[1:], '-also-unknown') == text
    status, colored = terminal(env, flags)
    assert status == 1 and b'\x1b[1;31merror' in colored and b'\x1b[1;32mhelp' in colored, colored
    assert terminal(env, [*flags, '-fdiagnostics-color=never']) == (1, text)
    assert terminal(env, [*flags, '-fdiagnostics-plain-output']) == (1, headline)
    # The last token is the name requested by '-o', even on an already rejected invocation.
    status, color_operand = terminal(env, [*flags, '-o', '-fdiagnostics-color=never'])
    assert status == 1 and color_operand == colored, color_operand
    (scope / 'flags.rsp').write_text('-fcheck-policy -fdiagnostics-plain-output')
    assert rejected('-fsyntax-only', '@flags.rsp', 'driver.cpp') == headline

    for mode in (env.cold, env.daemon):
        status, stdout, stderr = env.cxx(['--trace-engine=json', *flags, '-o', '-dumpmachine'], scope, mode)
        assert status == 1 and not stdout, (status, stdout, stderr)
        records = [json.loads(line) for line in stderr.splitlines()]
        [event] = [record for record in records if record.get('kind') == 'Invocation']
        assert event['outcome'] == 'failed' and event['errors'] == text.decode() and 'span' not in event, event
        [result] = [record for record in records if 'exit_status' in record]
        assert result == {'exit_status': 1, 'diagnostics': text.decode()}, result
        assert records[-1]['summary']['executed'] == 0, records[-1]

    source = 'pedantic-warning.cpp'
    (scope / source).write_text('#warning pedantic ordering witness\nint check_marker(void);\n')
    for before, after, severity in (
        ((), (), b'warning'),
        (('-Wno-pedantic',), (), b'warning'),
        ((), ('-Wno-pedantic',), b'warning'),
        (('-pedantic-errors',), (), b'warning'),
        (('-Werror',), (), b'error'),
        (('-w', '-Werror'), (), b''),
    ):
        args = [target, '-fsyntax-only', *before]
        reference = env.cxx([*args, '-Wpedantic', *after, source], scope, env.cold)
        assert reference[0] == (severity == b'error') and not reference[1], reference
        if severity:
            assert b':1:2: ' + severity + b': pedantic ordering witness' in reference[2], reference
        else:
            assert not reference[2], reference
        for mode in (env.cold, env.daemon):
            found = env.cxx([*args, '-pedantic', *after, source], scope, mode)
            assert found == reference, (before, after, found, reference)
    assert b"unsupported option '-pedantic=warning'" in rejected(
        '-fsyntax-only', '-pedantic=warning', 'driver.cpp')

    accepted = env.cxx([target, '-fsyntax-only', '-fcheck-policies', 'driver.cpp'], scope, env.cold)
    assert accepted == (0, b'', b''), accepted
    accepted = env.cxx([target, '-c', '-MD', '-MF', 'deps.d', '-o', 'driver.o', 'driver.cpp'], scope, env.cold)
    assert accepted == (0, b'', b'') and (scope / 'driver.o').is_file(), accepted
    assert 'driver.cpp' in (scope / 'deps.d').read_text()


def unreadable_link_inputs(env):
    scope = env.scope
    target = '--target=x86_64-pc-linux-gnu'
    flags = (target, '-nostdlib', '-o', 'link-app')
    (scope / 'directory.o').mkdir()
    (scope / 'link-source.cpp').write_text('int main() { return 0; }\n')
    status, _, stderr = env.cxx([target, '-c', 'link-source.cpp', '-o', 'present.o'], scope, env.cold)
    assert status == 0 and not stderr, stderr

    for args, message, repair in (
        (('missing.o',), "cannot read object file 'missing.o': No such file or directory",
         'check the input path, or build the file before linking'),
        (('directory.o',), "cannot read object file 'directory.o': the path is a directory",
         'replace the directory with the path to the file you want to link'),
        (('present.o', 'missing.a'), "cannot read archive 'missing.a': No such file or directory",
         'check the input path, or build the file before linking'),
    ):
        headline = f'ycxx: error: {message}\n'
        report = headline + f"note: this invocation links to 'link-app'\nhelp: {repair}\n"
        status, colored = terminal(env, [*flags, *args], LC_ALL='C')
        assert status == 1 and all(style in colored for style in
                                   (b'\x1b[1;31merror', b'\x1b[1;36mnote', b'\x1b[1;32mhelp')), colored
        assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored) == report.encode(), colored
        for mode in (env.cold, env.daemon):
            env_vars = dict(mode, LC_ALL='C')
            assert env.cxx([*flags, *args], scope, env_vars) == (1, b'', report.encode())
            assert env.cxx([*flags, *args, '-fdiagnostics-plain-output'], scope, env_vars) == (1, b'', headline.encode())
            status, stdout, stderr = env.cxx(['--trace-engine=json', *flags, *args], scope, env_vars)
            assert status == 1 and not stdout, (status, stdout, stderr)
            records = [json.loads(line) for line in stderr.splitlines()]
            [inputs] = [event for event in records if event.get('kind') == 'LinkInputs']
            assert inputs['key'] == 'link-app' and inputs['outcome'] == 'failed' and 'span' not in inputs, inputs
            assert inputs['errors'] == report and '\x1b' not in inputs['errors'], inputs
            [result] = [record for record in records if 'exit_status' in record]
            assert result == {'exit_status': 1, 'diagnostics': report}, result
        assert not (scope / 'link-app').exists()

    status, _, stderr = env.cxx(['--trace-engine=stream', target, '-nostdlib', '-o',
                               'link\napp', 'missing\x1b.o'], scope, dict(env.cold, LC_ALL='C'))
    assert status == 1 and b'LinkInputs(link\\u{a}app)' in stderr and b'link\napp' not in stderr, stderr
    assert b"object file 'missing\\u{1b}.o'" in stderr and b'\x1b' not in stderr, stderr

    (scope / 'bad\nformat.o').write_bytes(b'\x7fELF')
    status, colored = terminal(env, [*flags, 'bad\nformat.o'], LC_ALL='C')
    assert status == 1 and b'\x1b[1;31merror' in colored and b'bad\\u{a}format.o: truncated ELF header' in colored, colored
    status, _, stderr = env.cxx(['--trace-engine=stream', *flags, 'bad\nformat.o'], scope, env.cold)
    assert status == 1 and b'bad\\u{a}format.o: truncated ELF header' in stderr, stderr
    assert b'bad\nformat.o' not in stderr and b'LinkInputs(link-app)' in stderr, stderr

    (scope / 'bad-link-source.cpp').write_text('int main() { return unknown; }\n')
    status, _, stderr = env.cxx(['--trace-engine=json', *flags, 'bad-link-source.cpp', 'missing.o'],
                               scope, env.daemon)
    records = [json.loads(line) for line in stderr.splitlines()]
    assert status == 1 and any(event.get('kind') == 'TuFront' and 'unknown' in event.get('errors', '')
                               for event in records), records
    assert not any(event.get('kind') == 'LinkInputs' for event in records), records

    # Replace the directory operand with a valid file and rerun the same invocation.
    (scope / 'directory.o').rmdir()
    (scope / 'present.o').rename(scope / 'directory.o')
    status, stdout, stderr = env.cxx(['--trace-engine=json', *flags, 'directory.o'], scope, env.daemon)
    assert status == 0 and not stdout and (scope / 'link-app').is_file(), (status, stdout, stderr)
    records = [json.loads(line) for line in stderr.splitlines()]
    [result] = [record for record in records if 'exit_status' in record]
    assert result == {'exit_status': 0, 'diagnostics': ''}, result
    assert not any(event.get('kind') == 'LinkInputs' for event in records), records


def instantiation_paths(env):
    header = env.scope / 'template.hpp'
    header.write_text(
        'template<class T> int step(T value) { return value.count(); }\n'
        'template<class T> int run(T value) { return step(value); }\n')
    source = env.scope / 'instantiate.cpp'
    prefix = '#include "template.hpp"\nstruct Request {};\n'
    first = 'int first() { return run(Request{}); }\n'
    second = 'int second() { return run(Request{}); }\n'

    def report(text):
        source.write_text(text)
        args = ['-ffreestanding', '-fsyntax-only', source.name]
        cold = env.cxx(args, env.scope, env.cold)
        warm = env.cxx(args, env.scope, env.daemon)
        assert cold == warm and cold[0] == 1, (cold, warm)
        return cold[2].decode()

    shared = report(prefix + first + second)
    assert shared.count(': error:') == 1 and shared.count('required here') == 2, shared
    assert "no member named 'count'" in shared and 'step<' in shared and 'run<' in shared, shared
    assert '[temp.inst]' in shared, shared
    assert 'template.hpp:2:' in shared and 'instantiate.cpp:3:' in shared and 'return run(Request{})' in shared, shared
    assert 'instantiate.cpp:4:' not in shared, shared
    moved = report(prefix + '\n' + second)
    assert 'instantiate.cpp:4:' in moved and 'instantiate.cpp:3:' not in moved, moved

    distinct = report(
        'template<class T> int fail(T) { static_assert(sizeof(T) == 0, "too big"); return 0; }\n'
        'int a() { return fail(1); }\nint b() { return fail(1L); }\n')
    assert distinct.count(': error:') == 2 and 'fail<int>' in distinct and 'fail<long>' in distinct, distinct

    many = ('template<class T> int leaf(T value) { return value.count(); }\n' +
            ''.join(f'template<class T> int f{i}(T x) {{ return {prior}(x); }}\n'
                    for i, prior in enumerate(['leaf', 'f0', 'f1', 'f2', 'f3', 'f4'])) +
            'struct Request {};\nint root() { return f5(Request{}); }\n')
    deep = report(many)
    assert deep.count('required here') == 5 and '2 intermediate instantiation sites omitted' in deep, deep
    assert 'return f5(Request{})' in deep and 'leaf<' in deep, deep

    member_source = ('struct Mailbox {\n  template<class T> int send(T value) { return value.count(); }\n};\n'
                     'template<class T> int send_all(T value) { return Mailbox{}.send(value); }\n')
    member_call = 'int run() { return send_all(Request{}); }\n'
    written_member = 'Mailbox{}.send(value)'
    member_column = member_source.splitlines()[3].index(written_member)
    member_underline = '    | ' + ' ' * member_column + '^' + '~' * (len(written_member) - 1) + '\n'
    for blank in ('', '\n'):
        header.write_text(blank + member_source)
        member = report(prefix + blank + member_call)
        member_line = 4 + len(blank)
        outer_line = 3 + len(blank)
        assert member.count(': error:') == 1 and member.count('required here') == 2, member
        assert 'Mailbox::send<::Request>' in member and 'send_all<::Request>' in member, member
        assert f'template.hpp:{member_line}:{member_column + 1}: note:' in member and member_underline in member, member
        assert f'instantiate.cpp:{outer_line}:' in member and 'send_all(Request{})' in member, member
        assert '[temp.inst]' in member, member

    traced = env.cxx(['--trace-engine=json', '-ffreestanding', '-fsyntax-only', source.name], env.scope, env.cold)
    events = [json.loads(line) for line in traced[2].splitlines()]
    assert any('Mailbox{}.send(value)' in e.get('errors', '') and 'send_all(Request{})' in e.get('errors', '')
               for e in events if e.get('kind') == 'TuFront'), events

    editor = Editor(env, env.scope.resolve())
    # An editor's names: the scope resolved, as macOS's /var is /private/var.
    opened_header, opened_source = header.resolve(), source.resolve()
    header_uri = opened_header.as_uri()
    source_uri = opened_source.as_uri()
    editor.open(opened_header, member_source)
    editor.open(opened_source, prefix + member_call)

    def editor_member(header_line, outer_line):
        def current(message):
            if message.get('method') != 'textDocument/publishDiagnostics' or message['params']['uri'] != header_uri:
                return False
            for diagnostic in message['params']['diagnostics']:
                related = diagnostic.get('relatedInformation', [])
                if related and related[-1]['location']['range']['start']['line'] == outer_line:
                    return True
            return False

        published = editor.wait(current, 'member-template instantiation with both written calls')
        [diagnostic] = published['params']['diagnostics']
        assert "no member named 'count'" in diagnostic['message'], diagnostic
        first, second = diagnostic['relatedInformation']
        for note, uri, line, column, width in (
            (first, header_uri, header_line, member_column, len(written_member)),
            (second, source_uri, outer_line, member_call.index('send_all'), len('send_all(Request{})')),
        ):
            assert note['location'] == {'uri': uri, 'range': {
                'start': {'line': line, 'character': column},
                'end': {'line': line, 'character': column + width},
            }}, diagnostic

    editor_member(3, 2)
    editor.change(opened_header, '\n' + member_source, 2)
    editor.change(opened_source, prefix + '\n' + member_call, 2)
    editor_member(4, 3)
    assert editor.finish() == 0

    address = report('template<class T> int leaf(T value) { return value.count(); }\n'
                     'template<class T> int dispatch(T value) {\n  auto call = &leaf<T>;\n  return call(value);\n}\n'
                     'struct Request {};\nint run() { return dispatch(Request{}); }\n')
    assert address.count('required here') == 1 and 'dispatch<::Request>' in address, address
    assert 'instantiate.cpp:7:' in address and 'dispatch(Request{})' in address and '[temp.inst]' in address, address

    header.write_text('template<class T> int leaf(T value) { return value.count(); }\n'
                      'template<class T> int dispatch(T value) {\n  auto call = &leaf<T>;\n  return call(value);\n}\n'
                      'struct Request {};\nint first() { return dispatch(Request{}); }\n')
    split = report('#include "template.hpp"\nint second() { return leaf(Request{}); }\n')
    assert split.count(': error:') == 1 and split.count('required here') == 1, split
    assert 'instantiate.cpp:2:' in split and 'return leaf(Request{});' in split and 'leaf<::Request>' in split, split
    assert 'dispatch<::Request>' not in split, split

    unevaluated = report('struct Request {};\nint run() {\n'
                         '  auto action = [](auto value) -> int { return value.count(); };\n'
                         '  using Result = decltype(action(Request{}));\n'
                         '  return action(Request{});\n}\n')
    assert unevaluated.count('required here') == 1 and 'instantiate.cpp:5:' in unevaluated, unevaluated
    assert 'instantiate.cpp:4:' not in unevaluated, unevaluated

    nested_unevaluated = report('struct Request {};\n'
                                'template<class T> int run(T value) {\n'
                                '  auto action = [](auto x) -> int { return x.count(); };\n'
                                '  using Result = decltype(action(value));\n'
                                '  return action(value);\n}\n'
                                'int outer() { return run(Request{}); }\n')
    assert nested_unevaluated.count('required here') == 2, nested_unevaluated
    assert 'instantiate.cpp:5:' in nested_unevaluated and 'instantiate.cpp:7:' in nested_unevaluated, nested_unevaluated
    assert 'instantiate.cpp:4:' not in nested_unevaluated, nested_unevaluated
    failed_return_instantiation_paths(env)
    generic_lambda_return_instantiation_path(env)


def generic_lambda_return_instantiation_path(env):
    from trace_tui import Tui, plain_lines

    scope = env.scope.resolve()
    unit = scope / 'generic-lambda.cpp'
    source = ('struct Device {};\n'
              'template<class T> auto wrap(T value) {\n'
              '  auto read = [](auto x) { return x.read(); };\n'
              '  return read(value);\n'
              '}\n'
              'int run() { return wrap(Device{}); }\n')
    unit.write_text(source)
    args = ['-ffreestanding', '-fsyntax-only', unit.name]
    (scope / 'compile_commands.json').write_text(json.dumps([{
        'directory': str(scope), 'file': unit.name, 'arguments': ['c++', *args],
    }]))
    cause = b"generic-lambda.cpp:3:37: error: no member named 'read' in 'Device'"
    sites = (b'generic-lambda.cpp:4:10: note:', b'generic-lambda.cpp:6:20: note:')
    status, stdout, report = env.cxx(args, scope, env.cold)
    assert (status, stdout, report) == env.cxx(args, scope, env.daemon) and status == 1 and not stdout, report
    assert report.count(b': error:') == 1 and report.startswith(cause), report
    assert report.count(b'required here') == 2 and 0 < report.index(sites[0]) < report.index(sites[1]), report
    assert b'return read(value);' in report and b'return wrap(Device{});' in report and b'[temp.inst]' in report, report

    for execution, outcome in ((env.cold, 'executed'), (env.daemon, 'reused')):
        status, stdout, trace = env.cxx(['--trace-engine=json', *args], scope, execution)
        entries = [json.loads(line) for line in trace.splitlines()]
        [origin] = [entry for entry in entries if entry.get('error_here')]
        [final] = [entry for entry in entries if 'exit_status' in entry]
        assert status == 1 and not stdout and origin['outcome'] == outcome, (origin, final)
        assert origin['errors'] == final['diagnostics'] == report.decode(), (origin, final)

    status, styled = terminal(env, args)
    assert status == 1 and b'\x1b[1;31merror\x1b[0m:' in styled and styled.count(b'\x1b[1;36mnote\x1b[0m:') == 2, styled
    assert re.sub(rb'\x1b\[[0-9;]*m', b'', styled) == report, styled

    view = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(36, 290),
               command=['cxx', '--trace-engine=interactive', *args])

    def selected(output):
        pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
        return ('TuFront' in [row.strip() for row in plain_lines(pane)]
                and any(cause.decode() in row and '\x1b[1;31m' in row for row in pane)
                and all(any(site.decode() in row and '\x1b[1;36m' in row for row in pane) for site in sites))

    try:
        assert view.read_until(lambda out: b'the build has ended' in out, timeout=15)
        view.send(b'x')
        assert view.read_until(selected, timeout=15), plain_lines(view.last_frame())
    finally:
        view.send(b'q')
        state, cooked = view.wait()
        os.close(view.fd)
    assert os.WIFEXITED(state) and os.WEXITSTATUS(state) == 1 and cooked, (state, cooked)

    repaired = source.replace('struct Device {};', 'struct Device { int read() { return 0; } };')
    editor = Editor(env, scope)
    try:
        editor.open(unit, source)
        for version, shift in ((1, 0), (2, 1)):
            if shift:
                editor.change(unit, '\n' + source, version)
            published = editor.wait(lambda item: item.get('method') == 'textDocument/publishDiagnostics'
                                    and item['params']['uri'] == unit.as_uri()
                                    and item['params'].get('version') == version, 'single generic lambda failure')
            assert published is not None
            [diagnostic] = published['params']['diagnostics']
            assert "no member named 'read' in 'Device'" in diagnostic['message'], diagnostic
            assert diagnostic['range'] == ownership_source_range(2 + shift, 36, 'read'), diagnostic
            inner, outer = diagnostic['relatedInformation']
            for note, line, column, call in ((inner, 3, 9, 'read(value)'), (outer, 5, 19, 'wrap(Device{})')):
                assert 'required here' in note['message'], note
                assert note['location'] == {'uri': unit.as_uri(),
                                           'range': ownership_source_range(line + shift, column, call)}, note
        editor.change(unit, repaired, 3)
        assert editor.diagnostics(unit, 3, 'add Device::read') == []
    finally:
        assert editor.finish() == 0

    unit.write_text(repaired)
    assert env.cxx(args, scope, env.cold) == env.cxx(args, scope, env.daemon) == (0, b'', b'')

    unit.write_text('template<class T> auto late(T);\nint run() { return late(0); }\n')
    status, _, report = env.cxx(args, scope, env.cold)
    assert status == 1 and b"'late' is used before its return type is deduced" in report, report

    unit.write_text('struct Device {};\n'
                    'auto read = [](auto x) -> int { return x.missing(); };\n'
                    'using Result = decltype(read(Device{}));\n'
                    'int run() { return read(Device{}); }\n')
    status, stdout, report = env.cxx(args, scope, env.cold)
    assert (status, stdout, report) == env.cxx(args, scope, env.daemon) and status == 1 and not stdout, report
    assert report.count(b': error:') == 1 and report.count(b'required here') == 1, report
    assert b"no member named 'missing' in 'Device'" in report and b'generic-lambda.cpp:4:20: note:' in report, report
    assert b'generic-lambda.cpp:3:' not in report, report


def failed_return_instantiation_paths(env):
    from trace_tui import Tui, plain_lines

    scope = env.scope.resolve()
    header, source = scope / 'auto-return.hpp', scope / 'auto-return.cpp'
    templates = ('template<class T> auto parse(T value) { return value.read(); }\n'
                 'template<class T> auto decode(T value) { return parse(value); }\n'
                 'template<class T> auto record(T value) { return decode(value); }\n')
    prefix = '#include "auto-return.hpp"\nstruct Device {};\n'
    call = 'int run() { return record(Device{}); }\n'
    header.write_text(templates)
    source.write_text(prefix + call)
    args = ['-ffreestanding', '-fsyntax-only', source.name]
    (scope / 'compile_commands.json').write_text(json.dumps([{
        'directory': str(scope), 'file': source.name, 'arguments': ['c++', *args],
    }]))
    cause = "no member named 'read' in 'Device'"
    sites = ('parse(value)', 'decode(value)', 'record(Device{})')

    status, stdout, raw = env.cxx(args, scope, env.cold)
    assert (status, stdout, raw) == env.cxx(args, scope, env.daemon) and status == 1 and not stdout, raw
    report = raw.decode()
    assert report.count(': error:') == 1 and report.count('required here') == 3 and cause in report, report
    assert all(site in report for site in sites) and '[temp.inst]' in report, report
    assert [report.index(site) for site in sites] == sorted(report.index(site) for site in sites), report

    for execution, kind, outcome in ((env.cold, 'TuFront', 'executed'), (env.daemon, 'Build', 'reused')):
        status, stdout, trace = env.cxx(['--trace-engine=json', *args], scope, execution)
        assert status == 1 and not stdout, trace
        events = [json.loads(line) for line in trace.splitlines()]
        [event] = [item for item in events if item.get('error_here')]
        [final] = [item for item in events if 'exit_status' in item]
        assert event['kind'] == kind and event['outcome'] == outcome, event
        assert event['errors'] == final['diagnostics'] == report, (event, final)

    status, styled = terminal(env, args)
    assert status == 1 and b'\x1b[1;31merror\x1b[0m:' in styled, styled
    assert styled.count(b'\x1b[1;36mnote\x1b[0m:') == 3, styled
    assert re.sub(rb'\x1b\[[0-9;]*m', b'', styled) == raw, styled

    view = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(44, 300),
               command=['cxx', '--trace-engine=interactive', *args])

    def selected_return_failure(output):
        pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
        return ('TuFront' in [row.strip() for row in plain_lines(pane)]
                and any(cause in row and '\x1b[1;31m' in row for row in pane)
                and sum('required here' in row and '\x1b[1;36m' in row for row in pane) == 3
                and all(any(site in row for row in pane) for site in sites))

    try:
        assert view.read_until(lambda out: b'the build has ended' in out, timeout=15)
        view.send(b'x')
        assert view.read_until(selected_return_failure, timeout=15), plain_lines(view.last_frame())
    finally:
        view.send(b'q')
        state, cooked = view.wait()
        os.close(view.fd)
    assert os.WIFEXITED(state) and os.WEXITSTATUS(state) == 1 and cooked, (state, cooked)

    editor = Editor(env, scope)
    try:
        editor.open(header, templates)
        editor.open(source, prefix + call)

        def check_notes(root_line):
            def report_for_current_source(message):
                if message.get('method') != 'textDocument/publishDiagnostics' or message['params']['uri'] != header.as_uri():
                    return False
                for diagnostic in message['params']['diagnostics']:
                    related = diagnostic.get('relatedInformation', [])
                    if related and related[-1]['location']['range']['start']['line'] == root_line:
                        return True
                return False

            notification = editor.wait(report_for_current_source, 'failed deduction with the three written calls')
            [diagnostic] = notification['params']['diagnostics']
            assert cause in diagnostic['message'], diagnostic
            [inner, middle, outer] = diagnostic['relatedInformation']
            for note, file, line, column, spelling in (
                (inner, header, 1, templates.splitlines()[1].index(sites[0]), sites[0]),
                (middle, header, 2, templates.splitlines()[2].index(sites[1]), sites[1]),
                (outer, source, root_line, call.index(sites[2]), sites[2]),
            ):
                assert note['location'] == {'uri': file.as_uri(), 'range': {
                    'start': {'line': line, 'character': column},
                    'end': {'line': line, 'character': column + len(spelling)},
                }}, diagnostic

        check_notes(2)
        editor.change(source, prefix + '\n' + call, 2)
        check_notes(3)
    finally:
        assert editor.finish() == 0

    header.write_text(templates.replace('return parse(value)', 'return value.write() + parse(value)'))
    status, _, report = env.cxx(args, scope, env.cold)
    assert status == 1 and report.count(b': error:') == 2, report
    assert cause.encode() in report and b"no member named 'write' in 'Device'" in report, report
    header.write_text(templates)
    source.write_text(prefix.replace('struct Device {};', 'struct Device { int read() { return 0; } };') + call)
    assert env.cxx(args, scope, env.cold) == env.cxx(args, scope, env.daemon) == (0, b'', b'')

    source.write_text('template<class T> auto leaf(T x) { return x.read(); }\n'
                      'struct Device {};\n'
                      'template<class T> auto wrapper(T x) { auto value = leaf(Device{}); return x.other(); }\n'
                      'int run() { return wrapper(Device{}); }\n')
    status, _, report = env.cxx(args, scope, env.cold)
    assert status == 1 and cause.encode() in report and b"no member named 'other' in 'Device'" in report, report

    member = ('template<class T> struct Reader { auto get(T v) { return v.read(); } };\n'
              'struct Device {};\n')
    for nested in (False, True):
        if nested:
            source.write_text(member + 'template<class T> auto wrap(T v) { return Reader<T>{}.get(v); }\n'
                              'int run() { return wrap(Device{}); }\n')
        else:
            source.write_text(member + 'int run() { return Reader<Device>{}.get(Device{}); }\n')
        status, _, report = env.cxx(args, scope, env.cold)
        assert status == 1 and report.count(b': error:') == 1 and cause.encode() in report, report
        notes = [line for line in report.splitlines() if b'required here' in line]
        assert len(notes) == 1 + nested and b'get' in notes[0], report
        if nested:
            assert b'Reader<T>{}.get(v)' in report and b'wrap(Device{})' in report, report
        else:
            assert b'Reader<Device>{}.get(Device{})' in report, report

    wrapped = 'template<class T> auto wrap(T v) { return Reader<T>{}.get(v); }\n'
    direct, indirect = 'Reader<Device>{}.get(Device{});', 'wrap(Device{});'
    for first, second, expected in ((direct, indirect, 1), (indirect, direct, 2)):
        source.write_text(member + wrapped + f'int run() {{\n  {first}\n  {second}\n  return 0;\n}}\n')
        status, _, report = env.cxx(args, scope, env.cold)
        assert status == 1 and report.count(b': error:') == 1 and cause.encode() in report, report
        assert report.count(b'required here') == expected and b'auto-return.cpp:5:3: note:' in report, report
        assert b'auto-return.cpp:6:' not in report, report

    static = member.replace('auto get(T v)', 'static auto get(T v)')
    for callee in ('Reader<Device>::get', '((Reader<Device>::get))'):
        invocation = f'{callee}(Device{{}})'
        source.write_text(static + f'int run() {{ return {invocation}; }}\n')
        status, _, report = env.cxx(args, scope, env.cold)
        assert status == 1 and report.count(b': error:') == 1 and cause.encode() in report, report
        assert report.count(b'required here') == 1 and invocation.encode() in report, report
        assert b'auto-return.cpp:3:20: note:' in report, report
    source.write_text(static + 'auto address = (&Reader<Device>::get);\n')
    status, _, report = env.cxx(args, scope, env.cold)
    assert status == 1 and report.count(b': error:') == 1 and cause.encode() in report, report
    assert b'required here' not in report, report

    source.write_text('auto forward();\nint call() { return forward(); }\n'
                      'auto recurse() { return recurse(); }\n')
    status, _, report = env.cxx(args, scope, env.cold)
    assert status == 1 and report.count(b'is used before its return type is deduced') == 2, report
    source.write_text('auto recurse(int n) { if (!n) return 0; return recurse(n - 1); }\n')
    assert env.cxx(args, scope, env.cold) == (0, b'', b'')


def member_constraint_arguments(env):
    scope = env.scope.resolve()
    header = scope / 'member-gate.hpp'
    source = scope / 'member-constraint.cpp'
    text = '#include "member-gate.hpp"\n' + MEMBER_CONSTRAINT_CALL
    header.write_text(MEMBER_CONSTRAINT_HEADER)
    source.write_text(text)
    args = ['-ffreestanding', '-fsyntax-only', source.name]
    wanted = ('Granted = 1', 'Required = 3', 'Filter = 3')

    status, _, stderr = env.cxx(args, scope, env.cold)
    report = stderr.decode()
    assert status == 1 and "no matching function for call to 'take'" in report, report
    assert report.count("candidate 'take' has unsatisfied constraints") == 2, report
    assert report.count('this constraint evaluated to false') == 2, report
    notes = [line.split('note: this specialization supplies ')[-1] for line in report.splitlines()
             if 'note: this specialization supplies ' in line]
    assert tuple(notes) == wanted, report
    first, second = report.split("candidate 'take' has unsatisfied constraints")[1:]
    assert all(value in first for value in wanted[:2]) and wanted[2] not in first, report
    assert wanted[2] in second and all(value not in second for value in wanted[:2]), report
    assert 'gate.take<3>(1)' in report and '[over.match.viable]' in report, report

    status, colored = terminal(env, args)
    assert status == 1 and b'\x1b[1;31merror' in colored, colored
    assert all(any(b'\x1b[1;36mnote' in line and value.encode() in line for line in colored.splitlines())
               for value in wanted), colored
    for mode, kind, outcome in ((env.cold, 'TuFront', 'executed'),
                                (env.daemon, 'Build', 'reused')):
        status, _, stderr = env.cxx(['--trace-engine=json', *args], scope, mode)
        records = [json.loads(line) for line in stderr.splitlines()]
        [owner] = [event for event in records if event.get('kind') == kind]
        [result] = [record for record in records if 'exit_status' in record]
        assert owner['outcome'] == outcome and owner['errors'] == report, owner
        assert status == 1 and result == {'exit_status': 1, 'diagnostics': report}, result

    editor = Editor(env, scope)
    editor.open(header, MEMBER_CONSTRAINT_HEADER)
    editor.open(source, text)

    def editor_report(version, shift):
        def received(message):
            params = message.get('params', {})
            if (message.get('method') != 'textDocument/publishDiagnostics' or params.get('uri') != source.as_uri()
                    or params.get('version') != version or not params.get('diagnostics')):
                return False
            return any(item['location']['range']['start']['line'] == 1 + shift
                       for item in params['diagnostics'][0].get('relatedInformation', [])
                       if item['message'].endswith('Granted = 1'))

        [diagnostic] = editor.wait(received, 'bound values from both member template candidates')['params']['diagnostics']
        related = diagnostic['relatedInformation']
        [granted, required, filtered] = [note for note in related if 'this specialization supplies ' in note['message']]
        assert [note['message'].split('supplies ')[-1] for note in (granted, required, filtered)] == list(wanted), related
        [first, second] = [note for note in related if note['message'].startswith('this constraint evaluated to false')]
        assert granted['location'] == required['location'] == first['location'], related
        assert filtered['location'] == second['location'], related
        for note, index, expression in ((first, 1, '(Granted & Required) == Required'), (second, 8, 'Filter == 0')):
            column = MEMBER_CONSTRAINT_HEADER.splitlines()[index].index(expression)
            assert note['location'] == {'uri': header.as_uri(), 'range': {
                'start': {'line': index + shift, 'character': column},
                'end': {'line': index + shift, 'character': column + len(expression)},
            }}, related

    editor_report(1, 0)
    editor.change(header, '\n' + MEMBER_CONSTRAINT_HEADER, 2)
    editor.change(source, '\n' + text, 2)
    editor_report(2, 1)
    valid = text.replace('take<3>(1)', 'take<0>(1)')
    editor.change(source, valid, 3)
    assert editor.diagnostics(source, 3, 'a different overload meets the constraint') == []
    assert editor.finish() == 0

    for accepted in (valid, text.replace('take<3>(1)', 'take<1>(1)')):
        source.write_text(accepted)
        assert env.cxx(args, scope, env.daemon) == (0, b'', b'')

    # A plain class has no outer template head, but its member still binds its own argument.
    source.write_text('struct Local { template<unsigned Flags> requires (Flags == 0) int read() const; };\n'
                      'int read(const Local& local) { return local.read<4>(); }\n')
    status, _, stderr = env.cxx(args, scope, env.daemon)
    assert status == 1 and b'note: this specialization supplies Flags = 4' in stderr, stderr


def named_class_constraints(env):
    scope = env.scope.resolve()
    header = scope / 'positive.hpp'
    source = scope / 'class-constraints.cpp'
    requirement = 'template<class Tag, unsigned Limit> requires (Limit > 0)'
    definition = requirement + '\nstruct Budget {};\n'
    specialization = 'Budget<int, 0>'
    written = specialization + ' value;\n'
    prefix = '#include "positive.hpp"\n'
    flags = ['-ffreestanding', '-fsyntax-only', source.name]

    for blank in ('', '\n'):
        header.write_text(blank + definition)
        source.write_text(prefix + blank + written)
        cold = env.cxx(flags, env.scope, env.cold)
        warm = env.cxx(flags, env.scope, env.daemon)
        assert cold == warm and cold[0] == 1, (cold, warm)
        report = cold[2].decode()
        assert f'{source.name}:{2 + len(blank)}:1: error: the constraints of \'Budget\' are not satisfied' in report, report
        assert '| ^' + '~' * (len(specialization) - 1) + '\n' in report, report
        assert f'{header.name}:{1 + len(blank)}:' in report and 'note: this constraint evaluated to false' in report, report
        assert 'this specialization supplies Limit = 0' in report and '[temp.constr]' in report, report
        assert requirement in report, report

    for execution, kind, outcome in ((env.cold, 'TuFront', 'executed'), (env.daemon, 'Build', 'reused')):
        status, out, traced = env.cxx(['--trace-engine=json', *flags], scope, execution)
        assert status == 1 and not out, (status, out, traced)
        events = [json.loads(line) for line in traced.splitlines()]
        [origin] = [e for e in events if e.get('kind') == kind and e.get('error_here')]
        [final] = [e for e in events if 'exit_status' in e]
        assert origin['outcome'] == outcome and origin['errors'] == final['diagnostics'] == report, (origin, final, report)

    status, colored = terminal(env, flags)
    assert status == 1 and b'\x1b[1;31merror' in colored and b'\x1b[1;36mnote' in colored, colored
    assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored).decode() == report, (colored, report)

    editor = Editor(env, scope)
    try:
        def editor_constraint(version, source_shift, header_shift):
            published = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics' and
                                    m['params']['uri'] == source.as_uri() and m['params']['version'] == version,
                                    'failed concrete class template and its constraint source')
            [diagnostic] = published['params']['diagnostics']
            assert diagnostic['code'] == 'constraint.unsatisfied', diagnostic
            line = 1 + source_shift
            assert diagnostic['range'] == {'start': {'line': line, 'character': 0},
                                           'end': {'line': line, 'character': len(specialization)}}, diagnostic
            related, binding = diagnostic['relatedInformation']
            assert related['location']['uri'] == header.as_uri(), diagnostic
            constraint = 'Limit > 0'
            column = requirement.index(constraint)
            assert related['location']['range'] == {
                'start': {'line': header_shift, 'character': column},
                'end': {'line': header_shift, 'character': column + len(constraint)},
            }, diagnostic
            assert binding['location'] == {'uri': source.as_uri(), 'range': diagnostic['range']}, diagnostic
            assert 'Limit = 0' in binding['message'], diagnostic

        editor.open(header, definition)
        editor.open(source, prefix + written)
        editor_constraint(1, 0, 0)
        editor.change(header, '\n\n' + definition, 2)
        editor.change(source, prefix + '\n' + written, 2)
        editor_constraint(2, 1, 2)
    finally:
        assert editor.finish() == 0

    for declaration in ('template<class> struct Holder {};\nHolder<Budget<int, 0>> value;\n',
                        'template<> struct Budget<int, 0> {};\n'):
        source.write_text(prefix + declaration)
        rejected = env.cxx(flags, env.scope, env.daemon)
        width = len(specialization) - ('>>' in declaration)
        column = declaration.splitlines()[-1].index(specialization)
        marker = ('| ' + ' ' * column + '^' + '~' * (width - 1) + '\n').encode()
        assert rejected[0] == 1 and marker in rejected[2], rejected

    compound = 'template<unsigned N> requires ((N == 1 || N == 0) && N > 0)\n'
    source.write_text(compound + 'struct Choice {};\nChoice<0> value;\n')
    rejected = env.cxx(flags, env.scope, env.cold)
    assert rejected == env.cxx(flags, env.scope, env.daemon) and rejected[0] == 1, rejected
    failure = f'{source.name}:1:{compound.index("N > 0") + 1}: note: this constraint evaluated to false'
    assert failure.encode() in rejected[2], rejected

    concept_source = 'template<int X> concept Positive = X > 0;\n'
    source.write_text(concept_source + 'template<int X, int Y> requires Positive<Y>\n'
                      'struct Shape {};\nShape<7, 0> value;\n')
    rejected = env.cxx(flags, env.scope, env.daemon)
    assert rejected[0] == 1, rejected
    details = rejected[2].decode()
    assert f'{source.name}:1:{concept_source.index("X > 0") + 1}: note: this constraint evaluated to false' in details, details
    assert f'{source.name}:4:1: note: this specialization supplies X = 7' in details, details
    assert f'{source.name}:4:1: note: this specialization supplies Y = 0' in details, details
    assert details.count('4 | Shape<7, 0> value;') == 1, details

    source.write_text(prefix + 'Budget<int, 1> value;\n'
                      'template<unsigned N> concept Available = requires { typename Budget<int, N>; };\n'
                      'static_assert(Available<1>);\nstatic_assert(!Available<0>);\n')
    assert env.cxx(flags, env.scope, env.daemon) == (0, b'', b'')


def policy_runtime_budget_constraint(env):
    scope = env.scope.resolve()
    unit = scope / 'runtime-budget.cpp'
    header = (POLICIES_INCLUDE / 'ycxx' / 'effects' / 'runtime.hpp').resolve()
    source = '#include <ycxx/effects/runtime.hpp>\nstruct Send;\nycxx::effects::budget<Send, 0> quota;\n'
    unit.write_text(source)
    flags = ['--target=x86_64-linux-gnu', '-ffreestanding', '-I', str(POLICIES_INCLUDE), '-fsyntax-only', unit.name]
    (scope / 'compile_commands.json').write_text(json.dumps([{
        'directory': str(scope), 'file': unit.name, 'arguments': ['c++', *flags],
    }]))
    constraint = 'Maximum > 0'
    [written] = [(line, text.index(constraint)) for line, text in enumerate(header.read_text().splitlines())
                 if constraint in text]
    line, column = written
    binding = 'this specialization supplies Maximum = 0'
    status, _, report = env.cxx(flags, scope, env.daemon)
    assert status == 1 and b'budget<Send, 0>' in report and constraint.encode() in report, report
    assert binding.encode() in report, report
    status, colored = terminal(env, flags)
    assert status == 1 and b'\x1b[1;31merror' in colored and b'\x1b[1;36mnote' in colored, colored
    assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored) == report, colored

    for execution, kind, outcome in ((env.cold, 'TuFront', 'executed'), (env.daemon, 'Build', 'reused')):
        status, _, stderr = env.cxx(['--trace-engine=json', *flags], scope, execution)
        records = [json.loads(text) for text in stderr.splitlines()]
        [origin] = [event for event in records if event.get('error_here')]
        [result] = [record for record in records if 'exit_status' in record]
        assert status == 1 and origin['kind'] == kind and origin['outcome'] == outcome, origin
        assert origin['errors'] == result['diagnostics'] == report.decode(), (origin, result)

    editor = Editor(env, scope)
    try:
        editor.open(unit, source)
        published = editor.wait(lambda message: message.get('method') == 'textDocument/publishDiagnostics'
                                and message['params']['uri'] == unit.as_uri()
                                and message['params'].get('version') == 1, 'the runtime budget requirement')
        [diagnostic] = published['params']['diagnostics']
        assert diagnostic['code'] == 'constraint.unsatisfied', diagnostic
        specialization = 'budget<Send, 0>'
        use_column = source.splitlines()[2].index(specialization)
        use_range = {'start': {'line': 2, 'character': use_column},
                     'end': {'line': 2, 'character': use_column + len(specialization)}}
        assert diagnostic['range'] == use_range, diagnostic
        related, value = diagnostic['relatedInformation']
        assert related['location'] == {'uri': header.as_uri(), 'range': {
            'start': {'line': line, 'character': column},
            'end': {'line': line, 'character': column + len(constraint)},
        }}, related
        assert value == {'location': {'uri': unit.as_uri(), 'range': use_range}, 'message': binding}, value
        editor.change(unit, source.replace('budget<Send, 0>', 'budget<Send, 1>'), 2)
        assert editor.diagnostics(unit, 2, 'a positive runtime budget') == []
    finally:
        assert editor.finish() == 0


def explicit_template_argument(env):
    from trace_tui import Tui, plain_lines

    scope = env.scope.resolve()
    header = scope / 'template-parameters.hpp'
    source = scope / 'explicit-template-argument.cpp'
    declaration = EXPLICIT_TEMPLATE_DECLARATION
    include = '#include "template-parameters.hpp"\n'
    call = EXPLICIT_TEMPLATE_USE
    column = call.index('char')
    header.write_text(declaration)
    source.write_text(include + call)
    flags = ['-ffreestanding', '-fsyntax-only', source.name]

    cold = env.cxx(flags, scope, env.cold)
    warm = env.cxx(flags, scope, env.daemon)
    assert cold == warm and cold[0] == 1, (cold, warm)
    report = cold[2].decode()
    headline = f"{source.name}:2:{column + 1}: error: argument 2 to template 'cells' must be a constant value"
    repair = "supply a constant template argument for parameter type 'int'"
    assert report.startswith(headline + '\n'), report
    assert '| ' + ' ' * column + '^~~~\n' in report, report
    assert "note: template 'cells' is declared here" in report and f'{header.name}:2:' in report, report
    assert "names parameter 2 'Count'" in report and '[temp.arg.nontype]' in report, report
    assert f'help: {repair}' in report, report

    for execution, kind, outcome in ((env.cold, 'TuFront', 'executed'), (env.daemon, 'Build', 'reused')):
        status, out, traced = env.cxx(['--trace-engine=json', *flags], scope, execution)
        assert status == 1 and not out, (status, out, traced)
        events = [json.loads(line) for line in traced.splitlines()]
        [origin] = [event for event in events if event.get('kind') == kind and event.get('error_here')]
        [final] = [event for event in events if 'exit_status' in event]
        assert origin['outcome'] == outcome and origin['errors'] == final['diagnostics'] == report, (origin, final)

    status, colored = terminal(env, flags)
    assert status == 1 and b'\x1b[1;31m^~~~' in colored and b'\x1b[1;36mnote' in colored, colored
    assert b'\x1b[1;32mhelp\x1b[0m: ' + repair.encode() in colored, colored
    assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored).decode() == report, (colored, report)

    def visible(out):
        pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
        lines = [row.strip() for row in plain_lines(pane)]
        source_row = f'2 | {call.rstrip()}'
        caret_row = '| ' + ' ' * column + '^~~~'
        return ('TuFront' in lines
                and any(lines[i:i + 2] == [source_row, caret_row] and '\x1b[1;31m' in pane[i + 1]
                        for i in range(len(lines) - 1))
                and any("template 'cells' is declared here" in row and '\x1b[1;36m' in row for row in pane)
                and any(repair in row and '\x1b[1;32m' in row for row in pane))

    trace = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(46, 400),
                command=['cxx', '--trace-engine=interactive', *flags])
    try:
        assert trace.read_until(lambda out: b'the build has ended' in out, timeout=15)
        trace.send(b'x')
        assert trace.read_until(visible, timeout=15), plain_lines(trace.last_frame())
    finally:
        trace.send(b'q')
        status, cooked = trace.wait()
        os.close(trace.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

    editor = Editor(env, scope)
    try:
        def check_report(version, source_line, declaration_line):
            published = editor.wait(lambda message: message.get('method') == 'textDocument/publishDiagnostics' and
                                    message['params']['uri'] == source.as_uri() and message['params']['version'] == version,
                                    'wrong explicit template argument')
            [diagnostic] = published['params']['diagnostics']
            assert diagnostic['code'] == 'template.argument_kind', diagnostic
            assert f'help: {repair}' in diagnostic['message'], diagnostic
            assert diagnostic['range'] == {
                'start': {'line': source_line, 'character': column},
                'end': {'line': source_line, 'character': column + len('char')},
            }, diagnostic
            [note] = [entry for entry in diagnostic['relatedInformation'] if entry['location']['uri'] == header.as_uri()]
            name_column = declaration.splitlines()[1].index('cells')
            assert note['location']['range'] == {
                'start': {'line': declaration_line, 'character': name_column},
                'end': {'line': declaration_line, 'character': name_column + len('cells')},
            }, note

        editor.open(header, declaration)
        editor.open(source, include + call)
        check_report(1, 1, 1)
        editor.change(header, '\n\n' + declaration, 2)
        editor.change(source, include + '\n' + call, 2)
        check_report(2, 2, 3)
        editor.change(source, include + call.replace('char', '3'), 3)
        assert editor.diagnostics(source, 3, 'corrected explicit template argument') == []
    finally:
        assert editor.finish() == 0

    fallback = "help: replace this argument with a constant expression that satisfies the parameter's declaration"
    for header_source, arguments in (('template<auto Count> constexpr auto slots = Count;\n', 'char'),
                                     ('template<class T, T Count> constexpr T slots = Count;\n', 'int, char')):
        header.write_text(header_source)
        bad = f'int result = slots<{arguments}>;\n'
        source.write_text(include + bad)
        status, _, stderr = env.cxx(flags, scope, env.cold)
        assert status == 1 and fallback.encode() in stderr, stderr
        source.write_text(include + bad.replace('char', '3'))
        assert env.cxx(flags, scope, env.cold) == (0, b'', b'')


def template_template_arguments(env):
    from trace_tui import Tui, plain_lines

    scope = env.scope.resolve()
    header = scope / 'template-heads.hpp'
    declarations = '''\
template<class T, class U> struct Pair {};
template<class T, int N> struct Block {};
template<class T, class U = T> struct DefaultPair {};
template<class T> struct Single {};
template<template<class> class F> struct AcceptsOne { F<int> field; };
template<template<class, class> class F> struct AcceptsTwo { F<int, int> field; };
template<template<class...> class F> struct AcceptsPack { F<int> field; };
'''
    header.write_text(declarations)
    kind_cause = "template 'Block' takes a constant value at parameter 2, but the receiving parameter supplies a type"
    cases = (
        ('required', 'AcceptsOne', 'Pair', 'DefaultPair',
         "template 'Pair' needs an argument for parameter 2, but the receiving parameter does not supply one"),
        ('kind', 'AcceptsTwo', 'Block', 'Pair', kind_cause),
        ('extra', 'AcceptsTwo', 'Single', 'Pair',
         "template 'Single' has no parameter for argument 2 supplied by the receiving parameter"),
        ('pack-kind', 'AcceptsPack', 'Block', 'Single', kind_cause),
    )
    editor = Editor(env, scope)
    try:
        editor.open(header, declarations)
        for name, receiver, supplied, replacement, cause in cases:
            source = scope / f'template-head-{name}.cpp'
            include = f'#include "{header.name}"\n'
            use = f'{receiver}<{supplied}> value;\n'
            source.write_text(include + use)
            start = use.index(supplied)
            diagnostic_range = {'start': {'line': 1, 'character': start},
                                'end': {'line': 1, 'character': start + len(supplied)}}
            marker = '^' + '~' * (len(supplied) - 1)
            help_text = f"help: supply a template that accepts the argument list declared in '{receiver}'"
            flags = ['-ffreestanding', '-fsyntax-only', source.name]
            status, out, report = env.cxx(flags, scope, env.cold)
            assert status == 1 and not out and (status, out, report) == env.cxx(flags, scope, env.daemon), report
            assert report.startswith(f'{source.name}:2:{start + 1}: error: {cause}\n'.encode()), report
            assert ('| ' + ' ' * start + marker + '\n').encode() in report, report
            assert help_text.encode() in report and b'[temp.arg.template]' in report, report

            for execution, kind, outcome in ((env.cold, 'TuFront', 'executed'), (env.daemon, 'Build', 'reused')):
                status, out, traced = env.cxx(['--trace-engine=json', *flags], scope, execution)
                events = [json.loads(line) for line in traced.splitlines()]
                [origin] = [event for event in events if event.get('error_here')]
                [final] = [event for event in events if 'exit_status' in event]
                assert (status, out, origin['kind'], origin['outcome']) == (1, b'', kind, outcome), origin
                assert origin['errors'] == final['diagnostics'] == report.decode(), (origin, final)

            status, colored = terminal(env, flags)
            assert status == 1 and b'\x1b[1;31m' + marker.encode() in colored, colored
            assert b'\x1b[1;36mnote' in colored and b'\x1b[1;32mhelp' in colored, colored
            assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored) == report, colored

            def visible(output):
                pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
                lines = [row.strip() for row in plain_lines(pane)]
                source_row = f'2 | {use.rstrip()}'
                caret_row = '| ' + ' ' * start + marker
                marked_use = any(lines[i:i + 2] == [source_row, caret_row] and '\x1b[1;31m' in pane[i + 1]
                                 for i in range(len(lines) - 1))
                return ('TuFront' in lines and marked_use
                        and any(cause in row and '\x1b[1;31m' in row for row in pane)
                        and any(f"template '{supplied}' is declared here" in row and '\x1b[1;36m' in row for row in pane)
                        and any(help_text in row and '\x1b[1;32m' in row for row in pane))

            trace = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(40, 400),
                        command=['cxx', '--trace-engine=interactive', *flags])
            try:
                assert trace.read_until(lambda output: b'the build has ended' in output, timeout=15)
                trace.send(b'x')
                assert trace.read_until(visible, timeout=15), plain_lines(trace.last_frame())
            finally:
                trace.send(b'q')
                status, cooked = trace.wait()
                os.close(trace.fd)
            assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

            editor.open(source, include + use)
            published = editor.wait(lambda message: message.get('method') == 'textDocument/publishDiagnostics' and
                                    message['params']['uri'] == source.as_uri() and message['params']['version'] == 1,
                                    'template template parameter mismatch')
            [diagnostic] = published['params']['diagnostics']
            assert diagnostic['code'] == 'template.argument_compatibility', diagnostic
            assert diagnostic['range'] == diagnostic_range and cause in diagnostic['message'], diagnostic
            assert help_text in diagnostic['message'] and diagnostic['codeDescription']['href'].endswith('/temp.arg.template'), diagnostic
            related = {entry['message']: entry['location'] for entry in diagnostic['relatedInformation']}
            for declared in (receiver, supplied):
                line, declaration = next((i, row) for i, row in enumerate(declarations.splitlines())
                                         if f'struct {declared} ' in row)
                column = declaration.index(declared)
                assert related[f"template '{declared}' is declared here"] == {
                    'uri': header.as_uri(),
                    'range': {'start': {'line': line, 'character': column},
                              'end': {'line': line, 'character': column + len(declared)}},
                }, related
            fixed = include + use.replace(f'<{supplied}>', f'<{replacement}>')
            editor.change(source, fixed, 2)
            assert editor.diagnostics(source, 2, 'compatible template argument') == []
            source.write_text(fixed)
            assert env.cxx(flags, scope, env.cold) == (0, b'', b'')
    finally:
        assert editor.finish() == 0


def policy_runtime_mode_reports(env):
    from trace_tui import Tui, plain_lines

    scope = env.scope.resolve()
    header = POLICIES_INCLUDE / 'ycxx' / 'ownership' / 'runtime.hpp'
    declarations = header.read_text().splitlines()
    source = '#include <ycxx/ownership/runtime.hpp>\nusing Guard = ycxx::ownership::affine_state;\n'
    cases = (
        ('YCXX_POLICIES_RUNTIME_CHECKS', 'to enable runtime guards', 'to disable them.'),
        ('YCXX_POLICIES_HOSTED_DIAGNOSTICS', 'to explain hosted guard failures on stderr', 'for trap-only guards.'),
    )
    common = ['--target=x86_64-pc-linux-gnu', '-ffreestanding', '-nostdinc',
              '-I', str(POLICIES_INCLUDE), '-fsyntax-only']
    for macro, enabled, disabled in cases:
        unit = scope / f'{macro.lower()}.cpp'
        unit.write_text(source)
        flags = [*common, f'-D{macro}=2', unit.name]
        [line] = [i for i, text in enumerate(declarations) if text.startswith(f'static_assert({macro}')]
        assertion = declarations[line]
        message = f'static assertion failed: {macro} must be 0 or 1. Use -D{macro}=1 {enabled} or -D{macro}=0 {disabled}'
        status, stdout, report = env.cxx(flags, scope, env.daemon)
        assert status == 1 and not stdout and report.count(b': error:') == 1, report
        assert re.search(rb'runtime\.hpp:' + str(line + 1).encode() + rb':\d+: error: ' + re.escape(message.encode()),
                         report), report
        assert assertion.encode() in report, report
        status, styled = terminal(env, flags)
        assert status == 1 and b'\x1b[1;31merror' in styled and b'\x1b[1;31m^' in styled, styled
        assert re.sub(rb'\x1b\[[0-9;]*m', b'', styled) == report, styled

        for execution, kind, outcome in ((env.cold, 'TuFront', 'executed'), (env.daemon, 'Build', 'reused')):
            status, stdout, encoded = env.cxx(['--trace-engine=json', *flags], scope, execution)
            records = [json.loads(row) for row in encoded.splitlines()]
            [origin] = [record for record in records if record.get('error_here')]
            [final] = [record for record in records if 'exit_status' in record]
            assert status == final['exit_status'] == 1 and not stdout, final
            assert origin['kind'] == kind and origin['outcome'] == outcome, origin
            assert origin['errors'] == final['diagnostics'] == report.decode(), final

        trace = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(35, 600),
                    command=['cxx', '--trace-engine=interactive', *flags])

        def selected_setting(out):
            pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
            red_rows = [row.partition('\x1b[1;31m')[2].partition('\x1b[0m')[0] for row in pane]
            return ('TuFront' in [row.strip() for row in plain_lines(pane)]
                    and message in ''.join(red_rows) and any('^' in row for row in red_rows)
                    and any(assertion in row for row in plain_lines(pane)))

        try:
            assert trace.read_until(lambda out: b'the build has ended' in out, timeout=15)
            trace.send(b'x')
            assert trace.read_until(selected_setting, timeout=15), plain_lines(trace.last_frame())
        finally:
            trace.send(b'q')
            status, cooked = trace.wait()
            os.close(trace.fd)
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

        (scope / 'compile_commands.json').write_text(json.dumps([{
            'directory': str(scope), 'file': unit.name, 'arguments': ['c++', *flags],
        }]))
        editor = Editor(env, scope)
        try:
            editor.open(unit, source)

            def is_header_report(packet):
                return (packet.get('method') == 'textDocument/publishDiagnostics'
                        and packet['params']['uri'] == header.as_uri())

            published = editor.wait(is_header_report, macro)
            [diagnostic] = published['params']['diagnostics']
            assert diagnostic['severity'] == 1 and diagnostic['message'] == message, diagnostic
            assert diagnostic['range']['start']['line'] == line, diagnostic
            editor.change(unit, f'#undef {macro}\n#define {macro} 0\n' + source, 2)
            cleared = editor.wait(is_header_report, f'{macro} repaired')
            assert cleared['params']['diagnostics'] == [], cleared
        finally:
            assert editor.finish() == 0

        # A valid hosted setting with active guards requires libc. The standalone package tests exercise that mode.
        repairs = [*common, '-DYCXX_POLICIES_RUNTIME_CHECKS=0'] if macro == 'YCXX_POLICIES_HOSTED_DIAGNOSTICS' else common
        for value in (0, 1):
            assert env.cxx([*repairs, f'-D{macro}={value}', unit.name], scope, env.cold) == (0, b'', b'')

def editor_snapshot(env):
    scope = env.scope.resolve()
    editor = Editor(env, scope)
    unit = scope / 'call.cpp'
    header = scope / 'number.hpp'
    editor.open(header, '\n' + HEADER)
    editor.open(unit, CALL)
    def diagnostic(version):
        uri = unit.as_uri()
        msg = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics' and
                          m['params']['uri'] == uri and m['params'].get('version') == version,
                          'structured diagnostics with related header ranges')
        [diagnostic] = msg['params']['diagnostics']
        return diagnostic

    def location(line, column):
        return dict(line=line, character=column)

    d = diagnostic(1)
    call_line = CALL.splitlines()[2]
    start = len(call_line[:call_line.index('twice')].encode('utf-16-le')) // 2
    assert d['range'] == dict(start=location(2, start), end=location(2, start + len('twice(Point{})'))), d
    assert d['code'] == 'overload.no_viable' and d['codeDescription']['href'].endswith('over.match.viable'), d
    related = d['relatedInformation']
    assert len(related) == 3 and all(note['location']['uri'] == header.as_uri() for note in related), d
    assert related[-1]['location']['range']['start'] == location(1, HEADER.index('a + a')), d

    editor.change(header, '\n\n' + HEADER, 2)
    editor.change(unit, CALL + '\n', 2)
    moved = diagnostic(2)
    assert moved['relatedInformation'][-1]['location']['range']['start'] == location(2, HEADER.index('a + a')), moved
    assert editor.finish() == 0


def editor_multicharacter_literal(env):
    scope = env.scope.resolve()
    source = "auto tag() { /* 🌱 */ return 'az'; }\n"
    cases = (
        ('warning.cpp', [], 2),
        ('promoted.cpp', ['-Werror'], 1),
        ('suppressed.cpp', ['-Werror', '-Wno-multichar'], None),
    )
    (scope / 'compile_commands.json').write_text(json.dumps([
        {'directory': str(scope), 'file': name, 'arguments': ['c++', *flags, '-c', name]}
        for name, flags, _ in cases
    ]))
    editor = Editor(env, scope)

    def diagnostics(unit, version):
        report = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics' and
                             m['params']['uri'] == unit.as_uri() and m['params'].get('version') == version,
                             'multicharacter literal diagnostics')
        assert report is not None
        return report['params']['diagnostics']

    start = len(source[:source.index("'az'")].encode('utf-16-le')) // 2
    for name, _, severity in cases:
        unit = scope / name
        unit.write_text(source, encoding='utf-8')
        editor.open(unit, source)
        published = diagnostics(unit, 1)
        if severity is None:
            assert published == [], published
            continue
        [warning] = published
        assert warning['code'] == 'lex.multichar' and warning['severity'] == severity, warning
        assert warning['range'] == {
            'start': {'line': 0, 'character': start},
            'end': {'line': 0, 'character': start + len("'az'")},
        }, warning
        assert warning['codeDescription']['href'].endswith('/lex.ccon'), warning
        assert 'multicharacter literal has an implementation-defined value' in warning['message'], warning
        assert 'help: use a string literal for text' in warning['message'], warning
        assert '\x1b' not in warning['message'], warning

    unit = scope / 'warning.cpp'
    editor.change(unit, source.replace("'az'", "'a'"), 2)
    assert diagnostics(unit, 2) == []
    assert editor.finish() == 0


def floating_literal_reports(env):
    scope = env.scope.resolve()
    examples = (
        ('float', 'float high = 0x1p128f;', '0x1p128f', 'overflows', 'float_overflow'),
        ('double', 'double high64 = 1e309;', '1e309', 'overflows', 'float_overflow'),
        ('long double', 'long double high_ext = 1e5000L;', '1e5000L', 'overflows', 'float_overflow'),
        ('float', 'float tiny = 0x1p-150f;', '0x1p-150f', 'is too small for', 'float_underflow'),
    )
    source = ''.join(line + '\n' for _, line, _, _, _ in examples)
    unit = scope / 'floating-range.cpp'
    unit.write_text(source, encoding='utf-8')
    args = ['-ffreestanding', '-fsyntax-only', unit.name]
    for mode in ('spec', 'gcc', 'clang'):
        options = ['-fcompat=' + mode]
        use = examples[:-1] if mode == 'spec' else examples
        cold = env.cxx([*options, *args], scope, env.cold)
        warm = env.cxx([*options, *args], scope, env.daemon)
        assert warm == cold and warm[0] == 0, (mode, cold, warm)
        report = warm[2].decode()
        for execution in (env.cold, env.daemon):
            status, stdout, trace = env.cxx(['--trace-engine=json', *options, *args], scope, execution)
            records = [json.loads(line) for line in trace.splitlines()]
            [final] = [record for record in records if 'exit_status' in record]
            assert status == final['exit_status'] == 0 and stdout == warm[1] and final['diagnostics'] == report, final
            assert not any(record.get('error_here') for record in records), records
        for number, (ty, line, token, cause, _) in enumerate(use, 1):
            column = line.index(token)
            assert f"{unit.name}:{number}:{column + 1}: warning: floating-point literal {cause} '{ty}'" in report, report
            assert f'{number} | {line}\n    | {" " * column}^{"~" * (len(token) - 1)}' in report, report
        assert report.count('[lex.fcon]') == len(use) and report.count('help:') == len(use), report
        assert ('rounds to zero' in report) == (mode != 'spec'), report
        if mode != 'spec':
            category = 'overflow' if mode == 'gcc' else 'literal-range'
            quiet = env.cxx([*options, '-Wno-' + category, *args], scope, env.daemon)
            assert quiet[0] == 0 and b'rounds to zero' not in quiet[2] and quiet[2].count(b'becomes infinity') == 3, quiet

    prep = env.cxx(['-E', '-fcompat=gcc', unit.name], scope, env.daemon)
    assert prep[0] == 0 and prep[1] and prep[2] == b'', prep
    status, styled = terminal(env, ['-fcompat=gcc', *args])
    assert status == 0 and b'\x1b[1;33mwarning' in styled and b'\x1b[1;32mhelp' in styled, styled

    fixed = scope / 'fixed-floating-range.cpp'
    fixed.write_text('auto high32 = 0x1p128f32;\nauto high64 = 1e309f64;\n')
    for mode in ('spec', 'gcc'):
        fixed_args = ['-fcompat=' + mode, '-ffreestanding', '-fsyntax-only', fixed.name]
        cold = env.cxx(fixed_args, scope, env.cold)
        warm = env.cxx(fixed_args, scope, env.daemon)
        assert warm == cold and warm[0] == 0, (mode, cold, warm)
        for number, spelling, kind in ((1, b'0x1p128f32', b'_Float32'), (2, b'1e309f64', b'_Float64')):
            headline = f'{fixed.name}:{number}:15: warning: floating-point literal overflows '.encode()
            assert headline + b"'" + kind + b"' and becomes infinity" in warm[2], warm
            assert b' ' + spelling + b';\n    | ' + b' ' * 14 + b'^' + b'~' * (len(spelling) - 1) in warm[2], warm

    for mode in ('spec', 'gcc', 'clang'):
        trace_args = ['-fcompat=' + mode, '-Werror', '--trace-engine=json', *args]
        for execution in (env.cold, env.daemon, env.daemon):
            status, _, trace = env.cxx(trace_args, scope, execution)
            records = [json.loads(line) for line in trace.splitlines()]
            [final] = [record for record in records if 'exit_status' in record]
            [build] = [record for record in records if record.get('kind') == 'Build']
            report = final['diagnostics']
            assert status == 1 and build['errors'] == report and '\x1b' not in report, records
            expected = len(examples) - int(mode == 'spec')
            assert report.count(': error: floating-point literal') == expected and report.count('[lex.fcon]') == expected, report

    editor_units = [
        (mode, promoted, scope / f'floating-range-{mode}-{int(promoted)}.cpp')
        for mode in ('spec', 'gcc', 'clang') for promoted in (False, True)
    ]
    (scope / 'compile_commands.json').write_text(json.dumps([
        {'directory': str(scope), 'file': unit.name,
         'arguments': ['c++', '-fcompat=' + mode, *(['-Werror'] if promoted else []), '-c', unit.name]}
        for mode, promoted, unit in editor_units
    ]))
    editor = Editor(env, scope)
    repaired = (source.replace('0x1p128f', '0x1p100f').replace('1e309', '1e300')
                .replace('1e5000L', '1e30L').replace('0x1p-150f', '0x1p-120f'))
    for mode, promoted, unit in editor_units:
        unit.write_text(source, encoding='utf-8')
        editor.open(unit, source)
        published = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics'
                                and m['params']['uri'] == unit.as_uri() and m['params'].get('version') == 1,
                                f'{mode} floating-point range reports')
        assert published is not None
        warnings = published['params']['diagnostics']
        expected = examples[:-1] if mode == 'spec' else examples
        assert len(warnings) == len(expected), (mode, promoted, warnings)
        for number, (ty, line, token, cause, code) in enumerate(expected):
            warning = warnings[number]
            column = line.index(token)
            assert warning['range'] == {
                'start': {'line': number, 'character': column},
                'end': {'line': number, 'character': column + len(token)},
            }, warning
            assert warning['severity'] == (1 if promoted else 2) and warning['code'] == f'literal.{code}', warning
            assert warning['codeDescription']['href'].endswith('/lex.fcon'), warning
            assert f"{cause} '{ty}'" in warning['message'] and 'help:' in warning['message'], warning
        editor.change(unit, repaired, 2)
        assert editor.diagnostics(unit, 2, 'floating literals within range') == []
    assert editor.finish() == 0


def floating_preprocessor_reports(env):
    from trace_tui import Tui, plain_lines

    scope = env.scope.resolve()
    source = ('#if 0x1p128f\n#endif\n#if 0\n#elif 1e309\n#endif\n'
              '#embed "bytes.bin" limit(0x1p128f)\n#if 0x1p128f32\n#endif\n')
    directive = scope / 'floating-directive.cpp'
    directive.write_text(source)
    (scope / 'bytes.bin').write_bytes(b'y')
    help_line = 'help: use an integer expression in this directive'
    cases = ((1, '0x1p128f', 'float'), (4, '1e309', 'double'),
             (6, '0x1p128f', 'float'), (7, '0x1p128f32', '_Float32'))
    lines = source.splitlines()
    reports = []
    for line, token, kind in cases:
        row = lines[line - 1]
        column = row.index(token)
        cause = f"'{kind}' literal overflows and cannot be used in an integer preprocessor expression"
        marker = '^' + '~' * (len(token) - 1)
        reports.append((line, row, column, cause, marker))

    for front in ('-E', '-fsyntax-only'):
        for promoted in (False, True):
            severity = 'error' if promoted else 'warning'
            controls = ['-Werror'] if promoted else []
            arguments = [front, *controls, directive.name]
            expected = ''.join(f'{directive.name}:{line}:{column + 1}: {severity}: {cause}\n'
                               f'  {line} | {row}\n    | {" " * column}{marker}\n{help_line}\n'
                               for line, row, column, cause, marker in reports)
            for execution in (env.cold, env.daemon):
                assert env.cxx(arguments, scope, execution) == (int(promoted), b'', expected.encode())
                status, out, trace = env.cxx(['--trace-engine=json', *arguments], scope, execution)
                events = [json.loads(line) for line in trace.splitlines()]
                [final] = [event for event in events if 'exit_status' in event]
                assert status == final['exit_status'] == int(promoted) and not out and final['diagnostics'] == expected, final
                origins = [event for event in events if event.get('error_here')]
                if promoted:
                    [origin] = origins
                    owner = 'Preprocess' if front == '-E' else ('TuFront' if execution == env.cold else 'Build')
                    assert origin['kind'] == owner and origin['errors'] == expected, origin
                else:
                    assert not origins, origins

            selected = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(54, 400),
                           command=['cxx', '--trace-engine=interactive', *arguments])
            selected_owner = 'Preprocess' if front == '-E' else 'TuFront'

            def shows_directive_reports(output):
                pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
                shown = [row.strip() for row in plain_lines(pane)]
                return selected_owner in shown and all(
                    any(f'{directive.name}:{line}:{column + 1}: error: {cause}' in row and '\x1b[1;31m' in row
                        for row in pane)
                    and any(shown[i:i + 2] == [f'{line} | {source_row}', f'| {" " * column}{marker}']
                            and '\x1b[1;31m' in pane[i + 1] for i in range(len(pane) - 1))
                    for line, source_row, column, cause, marker in reports
                )

            try:
                assert selected.read_until(lambda output: b'the build has ended' in output, timeout=15)
                if promoted:
                    selected.send(b'x')
                    assert selected.read_until(shows_directive_reports, timeout=15), plain_lines(selected.last_frame())
            finally:
                selected.send(b'q')
                status, cooked = selected.wait()
                os.close(selected.fd)
            assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == int(promoted) and cooked, (status, cooked)
            _, restored, rendered = selected.out.rpartition(b'\x1b[?1049l')
            label = b'\x1b[1;31merror' if promoted else b'\x1b[1;33mwarning'
            assert restored and rendered.count(label) == len(cases) and b'\x1b[1;32mhelp' in rendered, rendered
            plain = re.sub(rb'\x1b\[[0-9;]*m', b'', rendered).replace(b'\r\n', b'\n')
            assert plain.startswith(expected.encode()), rendered

    repaired = source.replace('0x1p128f32', '0').replace('0x1p128f', '0').replace('1e309', '0')
    editor = Editor(env, scope)
    try:
        for promoted in (False, True):
            document = scope / f'editor-floating-directive-{int(promoted)}.cpp'
            document.write_text(source)
            controls = ['-Werror'] if promoted else []
            status, _, _ = env.cxx(['-fsyntax-only', *controls, document.name], scope, env.daemon)
            assert status == int(promoted)
            editor.open(document, source)
            published = editor.wait(lambda message: message.get('method') == 'textDocument/publishDiagnostics' and
                                    message['params']['uri'] == document.as_uri() and message['params'].get('version') == 1,
                                    'floating operands in preprocessor directives')
            warnings = published['params']['diagnostics']
            assert len(warnings) == len(reports), warnings
            for warning, (line, _, column, cause, marker) in zip(warnings, reports):
                assert warning['code'] == 'pp.float_operand_overflow' and warning['severity'] == (1 if promoted else 2), warning
                assert cause in warning['message'] and help_line in warning['message'], warning
                assert warning['range'] == {'start': {'line': line - 1, 'character': column},
                                            'end': {'line': line - 1, 'character': column + len(marker)}}, warning
            editor.change(document, repaired, 2)
            assert editor.diagnostics(document, 2, 'integer expressions in preprocessor directives') == []
    finally:
        assert editor.finish() == 0


def portable_variant_transfer_reports(env):
    from trace_tui import Tui, plain_lines

    scope = env.scope.resolve()
    include = scope / 'include'
    shutil.copytree(POLICIES_INCLUDE, include)
    header = include / 'ycxx' / 'ownership' / 'variant.hpp'
    declarations = header.read_text()
    fixture = Path(__file__).resolve().parents[1] / 'unit' / 'pipeline' / 'policies_variant_transfer.cpp'
    source = fixture.read_text()
    cases = (
        ('first', 'destructor', 'the first alternative of a YCXX Policies variant has a destructor that may throw'),
        ('first', 'transfer', 'constructing the first alternative of a YCXX Policies variant from an rvalue may throw'),
        ('second', 'destructor', 'the second alternative of a YCXX Policies variant has a destructor that may throw'),
        ('second', 'transfer', 'constructing the second alternative of a YCXX Policies variant from an rvalue may throw'),
    )
    for side, operation, explanation in cases:
        unit = scope / f'{side}-throwing-{operation}.cpp'
        unit.write_text(source)
        flags = ['-ffreestanding', '-I', str(include), '-fsyntax-only', '-DSELECT_' + side.upper() + '=1',
                 '-DTHROWING_' + operation.upper() + '=1', unit.name]
        (scope / 'compile_commands.json').write_text(json.dumps([{
            'directory': str(scope), 'file': unit.name, 'arguments': ['c++', *flags],
        }]))
        message = f'static assertion failed: {explanation}'
        [line] = [index for index, text in enumerate(declarations.splitlines()) if explanation in text]
        assertion = declarations.splitlines()[line - 1]
        predicate = assertion.partition('static_assert(')[2].removesuffix(',')
        assert predicate and assertion.endswith(','), assertion
        column = assertion.index(predicate)
        caret = '^' + '~' * (len(predicate) - 1)
        marker = '     | ' + ' ' * column + caret
        status, _, report = env.cxx(flags, scope, env.cold)
        assert status == 1 and (status, b'', report) == env.cxx(flags, scope, env.daemon), report
        assert report.count(b': error:') == 1 and f'variant.hpp:{line}:{column + 1}: error: {message}'.encode() in report, report
        assert assertion.encode() in report and marker.encode() in report, report
        status, styled = terminal(env, flags)
        assert status == 1 and b'\x1b[1;31merror' in styled and b'\x1b[1;31m' + caret.encode() in styled, styled
        assert re.sub(rb'\x1b\[[0-9;]*m', b'', styled) == report, styled

        for execution, owner in ((env.cold, 'TuFront'), (env.daemon, 'Build')):
            status, _, stderr = env.cxx(['--trace-engine=json', *flags], scope, execution)
            records = [json.loads(row) for row in stderr.splitlines()]
            [origin] = [record for record in records if record.get('error_here')]
            [result] = [record for record in records if 'exit_status' in record]
            assert status == 1 and origin['kind'] == owner and origin['errors'] == result['diagnostics'] == report.decode(), records
            if owner == 'Build':
                assert origin['outcome'] == 'reused', origin

        editor = Editor(env, scope)
        try:
            editor.open(header, declarations)
            editor.open(unit, source)
            published = editor.wait(lambda packet: packet.get('method') == 'textDocument/publishDiagnostics'
                                    and packet['params']['uri'] == header.as_uri()
                                    and any(item['message'] == message for item in packet['params']['diagnostics']),
                                    f'the portable variant reports the throwing {operation}')
            assert published is not None
            [error] = published['params']['diagnostics']
            assert error['message'] == message and error['severity'] == 1, error
            assert error['code'] == 'constant.static_assert_failed', error
            assert error['codeDescription']['href'].endswith('/dcl.pre'), error
            assert error['range'] == {'start': {'line': line - 1, 'character': column},
                                      'end': {'line': line - 1, 'character': column + len(predicate)}}, error
        finally:
            assert editor.finish() == 0

        trace = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(32, 380),
                    command=['cxx', '--trace-engine=interactive', *flags])

        def shows_transfer_error(output):
            pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
            primary = [row for row in pane if '\x1b[1;31m' in row]
            return (message in ' '.join(row.strip() for row in plain_lines(primary))
                    and any(assertion.strip() in row for row in plain_lines(pane))
                    and any(marker.strip() in row for row in plain_lines(primary)))

        try:
            assert trace.read_until(lambda output: b'the build has ended' in output, timeout=15)
            trace.send(b'x')
            assert trace.read_until(shows_transfer_error, timeout=15), plain_lines(trace.last_frame())
        finally:
            trace.send(b'q')
            status, cooked = trace.wait()
            os.close(trace.fd)
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)


def policy_budget(env):
    scope = env.scope.resolve()
    unit = scope / 'budget.cpp'
    flags = ['-fcheck-policies', '-I', str(POLICIES_INCLUDE)]

    (scope / 'compile_commands.json').write_text(json.dumps([{
        'directory': str(scope), 'file': unit.name,
        'arguments': ['c++', *flags, '-c', unit.name, '-o', 'budget.o'],
    }]))
    arithmetic_cases = (
        (POLICY_BUDGET, 'up to 2 times', 'budget.cpp:8:10',
         ('8 |   return send(n);', 'budget.cpp:7:3: note: this call may use the effect up to 1 time'),
         'reduce the effect uses along the path', '^~~~~~~'),
        (POLICY_BUDGET_LOOP, 'cannot establish a finite usage bound', 'budget.cpp:7:19',
         ('7 |   while (n-- > 0) send(n);',),
         'bound the number of effect uses on each path, including calls in loops', '^~~~~~~'),
    )
    for source, headline, location, evidence, help_text, underline in (*arithmetic_cases, *budget_control_reports()):
        unit.write_text(source)
        args = ['--trace-engine=json', '-fsyntax-only', *flags, unit.name]
        reports = []
        for mode, outcome in ((env.cold, 'executed'), (env.daemon, 'executed'), (env.daemon, 'reused')):
            status, _, stderr = env.cxx(args, scope, mode)
            assert status == 1, stderr
            [origin] = [event for event in map(json.loads, stderr.splitlines())
                        if event.get('kind') == 'Build' and event.get('errors')]
            assert origin['outcome'] == outcome, origin
            reports.append(origin['errors'])
        report = reports[0]
        assert all(result == report for result in reports), reports
        assert report.startswith(f'{location}: error: contract allows at most 1 use') and headline in report, report
        column = int(location.rsplit(':', 1)[1])
        marker = f'    | {" " * (column - 1)}{underline}'
        assert all(detail in report for detail in evidence) and marker in report.splitlines(), report
        assert 'budget.cpp:6:3: note: the limit comes from this effect contract' in report, report
        assert f'help: {help_text}' in report and '\x1b' not in report, report
        status, output = terminal(env, ['-fsyntax-only', *flags, unit.name])
        assert status == 1 and b'\x1b[1;31merror' in output and b'\x1b[1;31m' + underline.encode() in output, output
        assert b'\x1b[1;36mnote' in output and b'\x1b[1;32mhelp' in output, output
        assert re.sub(rb'\x1b\[[0-9;]*m', b'', output).decode() == report, (output, report)

    unit.write_text(POLICY_BUDGET)
    editor = Editor(env, scope)

    def diagnostics(version):
        report = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics' and
                             m['params']['uri'] == unit.as_uri() and m['params'].get('version') == version,
                             f'structured diagnostics for the effect budget at version {version}')
        return report['params']['diagnostics']

    editor.open(unit, POLICY_BUDGET)
    [diagnostic] = diagnostics(1)
    assert diagnostic['code'] == 'policy.effect_budget', diagnostic
    assert 'at most 1 use' in diagnostic['message'] and 'up to 2 times' in diagnostic['message'], diagnostic
    assert diagnostic['range'] == {'start': {'line': 7, 'character': 9}, 'end': {'line': 7, 'character': 16}}, diagnostic
    assert [note['location']['range']['start']['line'] for note in diagnostic['relatedInformation']] == [5, 6], diagnostic
    editor.change(unit, POLICY_BUDGET_LOOP, 2)
    [unbounded] = diagnostics(2)
    assert unbounded['code'] == 'policy.effect_budget', unbounded
    assert 'cannot establish a finite usage bound' in unbounded['message'], unbounded
    assert unbounded['range'] == {'start': {'line': 6, 'character': 18}, 'end': {'line': 6, 'character': 25}}, unbounded
    [contract] = unbounded['relatedInformation']
    assert contract['location']['range']['start'] == {'line': 5, 'character': 2}, contract
    for version, (keyword, statement, column, help_text) in enumerate(POLICY_BUDGET_CONTROL_CASES, 3):
        editor.change(unit, budget_control_source(statement, keyword), version)
        [blocked] = diagnostics(version)
        assert blocked['code'] == 'policy.effect_budget', blocked
        assert f"cannot verify that limit through '{keyword}'" in blocked['message'] and help_text in blocked['message'], blocked
        assert blocked['range'] == {'start': {'line': 6, 'character': column},
                                    'end': {'line': 6, 'character': column + len(keyword)}}, blocked
        [note] = blocked['relatedInformation']
        assert note['location']['uri'] == unit.as_uri(), note
        assert note['location']['range']['start'] == {'line': 5, 'character': 2}, note
        assert 'the limit comes from this effect contract' in note['message'], note
    editor.change(unit, POLICY_BUDGET.replace('  send(n);\n', ''), 5)
    assert diagnostics(5) == []
    assert editor.finish() == 0


def policy_effect_call_contracts(env):
    scope = env.scope.resolve()
    unit = scope / 'effect-calls.cpp'
    header = scope / 'effect-service.hpp'
    header.write_text(POLICY_EFFECT_CALL_DECLARATIONS)
    unit.write_text(POLICY_EFFECT_CALLS)
    flags = ['-ffreestanding', '-fcheck-policies', '-I', str(POLICIES_INCLUDE), '-fsyntax-only', unit.name]
    (scope / 'compile_commands.json').write_text(json.dumps([
        {'directory': str(scope), 'file': unit.name, 'arguments': ['c++', *flags]},
    ]))
    forbidden = "'publish' may use effect 'Send', which the caller's contract does not allow"
    missing = "cannot verify the effects of 'external' because it has no effect contract"
    cold = env.cxx(flags, scope, env.cold)
    assert cold[0] == 1 and not cold[1], cold
    report = cold[2].decode()
    assert f'{unit.name}:4:10: error: {forbidden}' in report, report
    assert f'{unit.name}:7:10: error: {missing}' in report, report
    assert '\n  4 |   return publish(42);\n    |          ^~~~~~~~~~~\n' in report, report
    assert '\n  7 |   return external(42);\n    |          ^~~~~~~~~~~~\n' in report, report
    assert 'effect-calls.cpp:3:3: note: this contract lists the effects the caller permits' in report, report
    assert "effect-service.hpp:5:3: note: the called function's contract permits 'Send'" in report, report
    assert "help: use a call within the declared effects, or allow the effect named by the callee's contract" in report, report
    assert "effect-calls.cpp:6:3: note: this contract requires each call's effects to be known" in report, report
    assert "help: declare the called function's effects" in report, report
    assert report.count('see: ' + POLICY_EFFECT_CALL_GUIDE) == 2, report

    for mode, outcome in ((env.cold, 'executed'), (env.daemon, 'executed'), (env.daemon, 'reused')):
        status, _, stderr = env.cxx(['--trace-engine=json', *flags], scope, mode)
        assert status == 1, stderr
        records = [json.loads(line) for line in stderr.splitlines()]
        [origin] = [record for record in records if record.get('error_here')]
        assert origin['kind'] == 'Build' and origin['outcome'] == outcome and origin['errors'] == report, origin
        [final] = [record for record in records if 'exit_status' in record]
        assert final['diagnostics'] == report and final['exit_status'] == 1, final

    status, colored = terminal(env, flags)
    assert status == 1 and colored.count(b'\x1b[1;31merror') == 2, colored
    assert b'\x1b[1;31m^~~~~~~~~~~' in colored and colored.count(b'\x1b[1;36mnote') == 3, colored
    assert colored.count(b'\x1b[1;32mhelp') == 2 and re.sub(rb'\x1b\[[0-9;]*m', b'', colored) == cold[2], colored

    editor = Editor(env, scope)

    def published(version):
        msg = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics'
                          and m['params']['uri'] == unit.as_uri() and m['params'].get('version') == version,
                          'the editor publishes effect call failures')
        assert msg is not None
        return msg['params']['diagnostics']

    editor.open(header, POLICY_EFFECT_CALL_DECLARATIONS)
    editor.open(unit, POLICY_EFFECT_CALLS)
    disallowed, unverified = published(1)
    for diagnostic, headline, (line, call) in ((disallowed, forbidden, (3, 'publish(42)')),
                                               (unverified, missing, (6, 'external(42)'))):
        assert diagnostic['severity'] == 1 and diagnostic['code'] == 'policy.effect_call', diagnostic
        assert diagnostic['codeDescription']['href'] == POLICY_EFFECT_CALL_GUIDE, diagnostic
        assert headline in diagnostic['message'] and '\nhelp: ' in diagnostic['message'], diagnostic
        assert diagnostic['range'] == {'start': {'line': line, 'character': 9},
                                       'end': {'line': line, 'character': 9 + len(call)}}, diagnostic
    caller, provider = [item['location'] for item in disallowed['relatedInformation']]
    assert caller['uri'] == unit.as_uri() and caller['range']['start'] == {'line': 2, 'character': 2}, caller
    assert provider['uri'] == header.as_uri() and provider['range']['start'] == {'line': 4, 'character': 2}, provider
    [caller] = [item['location'] for item in unverified['relatedInformation']]
    assert caller['uri'] == unit.as_uri() and caller['range']['start'] == {'line': 5, 'character': 2}, caller

    fixed_call = POLICY_EFFECT_CALLS.replace('contract<None>{}]] int without_effect',
                                             'contract<SendEffects>{}]] int without_effect')
    editor.change(unit, fixed_call, 2)
    [remaining] = published(2)
    assert missing in remaining['message'], remaining
    fixed_header = POLICY_EFFECT_CALL_DECLARATIONS.replace('int external(int)',
                                                            '[[=fx::trusted_contract<fx::set<>>{}]] int external(int)')
    editor.change(header, fixed_header, 2)
    editor.change(unit, fixed_call + '\n', 3)
    assert published(3) == []
    assert editor.finish() == 0
    unit.write_text(fixed_call)
    header.write_text(fixed_header)
    assert env.cxx(flags, scope, env.cold) == env.cxx(flags, scope, env.daemon) == (0, b'', b'')


def policy_checked_link_effect_modes(env):
    from trace_tui import Tui, plain_lines

    header = ('#include <ycxx/effects.hpp>\nnamespace fx = ycxx::effects;\n'
              'namespace disk { struct Read; struct Write; }\n'
              'using Read = fx::set<disk::Read>; using Write = fx::set<disk::Write>;\n')
    trusted = ('[[=fx::trusted_contract<Read>{}]] int adapter(int) noexcept;\n'
               '[[=fx::contract<Read>{}]] int run(int n) noexcept { return adapter(n); }\n'
               'int main() { return run(5) != 6; }\n')
    verified = '[[=fx::contract<Read>{}]] '
    provider = 'int adapter(int n) noexcept { return n + 1; }\n'
    caller = ('[[=fx::contract<Read>{}]] int adapter(int) noexcept;\n'
              '[[=fx::contract<Read>{}]] int run_other(int n) noexcept { return adapter(n); }\n')
    trusted_caller = caller.replace('contract<Read>', 'trusted_contract<Read>', 1)
    sources = {
        'trusted': trusted,
        'verified-provider': verified + provider,
        'verified-caller': caller,
        'trusted-write': trusted_caller.replace('<Read>', '<Write>'),
        'trusted-type': trusted_caller.replace('int adapter(', 'double adapter(').replace('int run_other(', 'double run_other('),
        'trusted-fixed': trusted.replace('trusted_contract', 'contract'),
        'trusted-read': trusted_caller,
        'unchecked-provider': provider,
    }
    verified_explanation = 'the trusted contract tells the caller to assume the bound without checking the definition'
    verified_repair = ('use the same function declaration and verified effect contract in both inputs, '
                       'then rebuild with -fcheck-policies')
    trusted_cause = "conflicting trusted effect contracts for 'adapter(int)'"
    trusted_explanation = 'the function declaration, effects and per-call limits must agree across callers'
    trusted_repair = ('use the same function declaration and trusted effect contract in both callers, '
                      'then rebuild with -fcheck-policies')
    guide = 'https://ycxx.org/guides/editors/#resolve-checked-link-effect-conflicts'
    for suffix, target, options, header_bytes in (
        ('elf', 'x86_64-linux-gnu', ('-nostdlib',), b'\x7fELF'),
        ('macho', 'arm64-apple-darwin', (), b'\xcf\xfa\xed\xfe'),
    ):
        flags = [f'--target={target}', *options, '-fcheck-policies', '-I', str(POLICIES_INCLUDE)]
        objects = {}
        for name, body in sources.items():
            source = env.scope / f'{name}-{suffix}.cpp'
            source.write_text(header + body)
            objects[name] = f'{name}-{suffix}.o'
            assert env.cxx([*flags, '-c', source.name, '-o', objects[name]], env.scope, env.cold) == (0, b'', b'')

        mixed_cause = "trusted effect bound for 'adapter(int)' conflicts with a verified bound"
        trusted_note = f"'{objects['trusted']}' was compiled with a different function type or trusted effect bound"
        cases = (
            (('trusted', 'verified-provider'), ('trusted-fixed', 'verified-provider'), 'trusted', mixed_cause,
             f"'{objects['verified-provider']}' records a verified effect guarantee for this function",
             verified_explanation, verified_repair),
            (('trusted', 'verified-caller', 'verified-provider'), ('trusted-fixed', 'verified-caller', 'verified-provider'),
             'trusted', mixed_cause, f"'{objects['verified-caller']}' requires a definition checked against its effect bound",
             verified_explanation, verified_repair),
            (('trusted', 'trusted-write', 'unchecked-provider'), ('trusted', 'trusted-read', 'unchecked-provider'), 'trusted-write',
             trusted_cause, trusted_note, trusted_explanation, trusted_repair),
            (('trusted', 'trusted-type', 'unchecked-provider'), ('trusted', 'trusted-read', 'unchecked-provider'), 'trusted-type',
             trusted_cause, trusted_note, trusted_explanation, trusted_repair),
        )
        for index, (inputs, repair_inputs, highlighted, cause, note, explanation, help_text) in enumerate(cases):
            rejected = f'policy-trust-{suffix}-{index}'
            args = [*flags, *(objects[name] for name in inputs), '-o', rejected]
            expected = (f'ycxx: error: {objects[highlighted]}: {cause}\n'
                        f'note: {note}\nnote: {explanation}\nhelp: {help_text}\nsee: {guide}\n')
            for execution, owner, outcome in ((env.cold, 'Link', 'executed'), (env.daemon, 'Link', 'executed'),
                                              (env.daemon, 'Build', 'reused')):
                status, stdout, report = env.cxx(['--trace-engine=json', *args], env.scope, execution)
                assert (status, stdout) == (1, b''), report
                events = [json.loads(line) for line in report.splitlines()]
                [origin] = [event for event in events if event.get('error_here')]
                [final] = [event for event in events if 'exit_status' in event]
                assert (origin['kind'], origin['outcome']) == (owner, outcome) and not origin.get('span'), origin
                assert origin['errors'] == final['diagnostics'] == expected and final['exit_status'] == 1, events
            for execution in (env.cold, env.daemon):
                assert env.cxx(args, env.scope, execution) == (1, b'', expected.encode())
            status, rendered = terminal(env, args)
            assert (status, re.sub(rb'\x1b\[[0-9;]*m', b'', rendered)) == (1, expected.encode()), rendered
            assert all(color in rendered for color in (b'\x1b[1;31merror', b'\x1b[1;36mnote', b'\x1b[1;32mhelp')), rendered

            for execution, owner, outcome in ((env.cold, 'Link', '● executed'), (env.daemon, 'Build', '○ reused')):
                view = Tui(env.ycxx, env.scope, dict(execution, TERM='xterm-256color', NO_COLOR=''), size=(38, 380),
                           command=['cxx', '--trace-engine=interactive', *args])

                def selected(output):
                    pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
                    shown = [row.strip() for row in plain_lines(pane)]
                    colored = zip(('31', '36', '36', '32'), expected.splitlines()[:4], strict=True)
                    return (owner in shown and outcome in shown and f'see: {guide}' in shown
                            and all(any(re.search(rf'\x1b\[1;{color}m[^\x1b]*' + re.escape(line), row) for row in pane)
                                    for color, line in colored))

                try:
                    assert view.read_until(lambda out: b'the build has ended' in out, timeout=15)
                    view.send(b'x')
                    assert view.read_until(selected, timeout=15), plain_lines(view.last_frame())
                finally:
                    view.send(b'q')
                    status, cooked = view.wait()
                    os.close(view.fd)
                assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)
            assert not (env.scope / rejected).exists()

            repaired = env.scope / f'{rejected}-repaired'
            fixed = [*flags, *(objects[name] for name in repair_inputs), '-o', repaired.name]
            assert env.cxx(fixed, env.scope, env.cold) == (0, b'', b'')
            assert repaired.read_bytes().startswith(header_bytes)
            if suffix == 'elf' and sys.platform.startswith('linux') and os.uname().machine == 'x86_64':
                subprocess.run([repaired], check=True, timeout=10)


def policy_scoped_effect_handlers(env):
    from trace_tui import Tui, plain_lines

    scope = env.scope.resolve()
    header = scope / 'scoped-effect-types.hpp'
    header.write_text('''#include <ycxx/effects.hpp>
namespace fx = ycxx::effects;
namespace net { struct Send; struct Read; }
using Empty = fx::set<>;
using Send = fx::set<net::Send>;
''', encoding='utf-8')
    source = '''#include "scoped-effect-types.hpp"
#include <ycxx/effects/handler.hpp>
@CONTRACT@int publish(int n) noexcept { return n; }
[[=fx::contract<Empty>{}]] int quiet(int n) noexcept { return n; }
using Scope = fx::scoped_handler<net::Read, decltype(publish)>;
[[=fx::contract<Empty>{}]] int forward(int n) {
  Scope outer(quiet);
  int result = outer.perform(n);
  {
    Scope selected(publish);
    result += selected.perform(n);
  }
  return result + outer.perform(n);
}
'''
    cases = (
        ('handler-forbidden.cpp', '[[=fx::trusted_contract<Send>{}]] ',
         "scoped handler implementation 'publish' may use effect 'net::Send', which the caller's contract does not allow",
         "bind an implementation within the declared effects, or allow this effect in the caller's contract",
         'this contract lists the effects the caller permits'),
        ('handler-unverified.cpp', '',
         "cannot verify scoped handler implementation 'publish' because it has no effect contract",
         "declare the implementation's effects, or bind a function with a known effect contract",
         "this contract requires each call's effects to be known"),
    )
    flags = ['--target=x86_64-linux-gnu', '-ffreestanding', '-fcheck-policies', '-I', str(POLICIES_INCLUDE), '-fsyntax-only']
    (scope / 'compile_commands.json').write_text(json.dumps([
        {'directory': str(scope), 'file': name, 'arguments': ['c++', *flags, name]} for name, *_ in cases
    ]), encoding='utf-8')
    binding_note = "this argument binds the handler to 'publish'"
    call = 'selected.perform(n)'
    binding = 'publish'

    for name, contract, cause, repair, obligation in cases:
        unit = scope / name
        contents = source.replace('@CONTRACT@', contract)
        unit.write_text(contents, encoding='utf-8')
        args = [*flags, name]
        headline = f'{name}:11:15: error: {cause}'
        bound = f'{name}:10:20: note: {binding_note}'
        help_line = 'help: ' + repair
        call_caret = '^' + '~' * (len(call) - 1)
        binding_caret = '^' + '~' * (len(binding) - 1)
        status, stdout, stderr = env.cxx(args, scope, env.cold)
        report = stderr.decode()
        assert status == 1 and not stdout and report.count('error:') == 1, report
        assert f'{headline}\n  11 |     result += {call};\n     | {" " * 14}{call_caret}\n' in report, report
        assert f'{bound}\n  10 |     Scope selected({binding});\n     | {" " * 19}{binding_caret}\n' in report, report
        assert f'{name}:6:3: note: {obligation}' in report and help_line in report, report
        assert f'see: {POLICY_EFFECT_CALL_GUIDE}' in report, report
        callee_note = "the called function's contract permits 'net::Send'"
        assert (f'{name}:3:3: note: {callee_note}' in report) == bool(contract), report
        for execution, outcome in ((env.cold, 'executed'), (env.daemon, 'executed'), (env.daemon, 'reused')):
            status, _, encoded = env.cxx(['--trace-engine=json', *args], scope, execution)
            records = [json.loads(row) for row in encoded.splitlines()]
            [origin] = [record for record in records if record.get('error_here')]
            [result] = [record for record in records if 'exit_status' in record]
            assert status == result['exit_status'] == 1 and result['diagnostics'] == report, result
            assert (origin['kind'], origin['outcome'], origin['errors']) == ('Build', outcome, report), origin

        status, ansi = terminal(env, args)
        assert status == 1 and re.sub(rb'\x1b\[[0-9;]*m', b'', ansi) == stderr, ansi
        assert b'\x1b[1;31m' + call_caret.encode() in ansi and b'\x1b[1;36m' + binding_caret.encode() in ansi, ansi
        assert b'\x1b[1;32mhelp' in ansi, ansi

        trace = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(44, 420),
                    command=['cxx', '--trace-engine=interactive', *args])

        def shows_binding(output):
            pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
            visible = [row.strip() for row in plain_lines(pane)]
            return ('Build' in visible and '10 |     Scope selected(publish);' in visible
                    and any(headline in row and '\x1b[1;31m' in row for row in pane)
                    and any(bound in row and '\x1b[1;36m' in row for row in pane)
                    and any(call_caret in row and '\x1b[1;31m' in row for row in pane)
                    and any(binding_caret + '\x1b[0m' in row and '\x1b[1;36m' in row for row in pane)
                    and any(help_line in row and '\x1b[1;32m' in row for row in pane))

        try:
            assert trace.read_until(lambda out: b'the build has ended' in out, timeout=15)
            trace.send(b'x')
            assert trace.read_until(shows_binding, timeout=15), plain_lines(trace.last_frame())
        finally:
            trace.send(b'q')
            status, cooked = trace.wait()
            os.close(trace.fd)
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

        fixed = contents.replace('Scope selected(publish)', 'Scope selected(quiet)')
        editor = Editor(env, scope)
        try:
            editor.open(unit, contents)
            packet = editor.wait(lambda row: row.get('method') == 'textDocument/publishDiagnostics'
                                 and row['params']['uri'] == unit.as_uri() and row['params'].get('version') == 1,
                                 'the scoped-handler implementation failure')
            assert packet is not None
            [diagnostic] = packet['params']['diagnostics']
            assert diagnostic['code'] == 'policy.effect_call' and diagnostic['severity'] == 1, diagnostic
            assert diagnostic['codeDescription'] == {'href': POLICY_EFFECT_CALL_GUIDE}, diagnostic
            assert cause in diagnostic['message'] and help_line in diagnostic['message'], diagnostic
            assert diagnostic['range'] == {'start': {'line': 10, 'character': 14},
                                           'end': {'line': 10, 'character': 14 + len(call)}}, diagnostic
            [note] = [note for note in diagnostic['relatedInformation'] if note['message'] == binding_note]
            assert note['location'] == {'uri': unit.as_uri(), 'range': {
                'start': {'line': 9, 'character': 19}, 'end': {'line': 9, 'character': 19 + len(binding)},
            }}, note
            editor.change(unit, fixed, 2)
            assert editor.diagnostics(unit, 2, 'bind a verified implementation') == []
        finally:
            assert editor.finish() == 0
        unit.write_text(fixed, encoding='utf-8')
        assert env.cxx(args, scope, env.cold) == env.cxx(args, scope, env.daemon) == (0, b'', b'')


def policy_scoped_handler_restrictions(env):
    from trace_tui import Tui, plain_lines

    scope = env.scope.resolve()
    header = scope / 'altered-handler.hpp'
    wrapper = (POLICIES_INCLUDE / 'ycxx/effects/handler.hpp').read_text()
    altered = wrapper.replace('namespace ycxx::effects {', 'void extra() noexcept;\nnamespace ycxx::effects {')
    altered = altered.replace('    return implementation_', '    extra();\n    return implementation_')
    header.write_text(altered)
    cleanup = scope / 'cleanup-handler.hpp'
    cleanup.write_text(wrapper.replace('  scoped_handler(const scoped_handler&)',
                                      '  ~scoped_handler() {}\n  scoped_handler(const scoped_handler&)'))
    good = '''#include <ycxx/effects.hpp>
#include <ycxx/effects/handler.hpp>
namespace fx = ycxx::effects;
struct Read;
using Empty = fx::set<>;
[[=fx::trusted_contract<Empty>{}]] int pure(int n) noexcept { return n; }
using Scope = fx::scoped_handler<Read, decltype(pure)>;
[[=fx::contract<Empty>{}]] int check(int n) {
  Scope handler(pure);
  return handler.perform(n);
}
'''
    unused = good.replace('return handler.perform(n);', 'return n;')
    callable = unused.replace('using Scope = fx::scoped_handler<Read, decltype(pure)>;',
        'struct Callable { int operator()(int n) { return n; } };\nCallable callback;\n'
        'using Scope = fx::scoped_handler<Read, Callable>;').replace('handler(pure)', 'handler(callback)')
    cases = (
        ('indirect.cpp', good.replace('  Scope handler(pure);', '  auto& target = pure;\n  Scope handler(target);'),
         '  Scope handler(target);', 'target', 'a checked scoped handler must bind directly to a named function',
         "pass a named function of the handler's implementation type with a declared effect contract"),
        ('escape.cpp', good.replace('  return handler.perform(n);', '  auto& alias = handler;\n  return alias.perform(n);'),
         '  auto& alias = handler;', 'handler', "checked scoped handler 'handler' can only be used through a direct 'perform' call",
         "call 'perform' directly on the handler variable in this scope"),
        ('wrapper.cpp', good.replace('<ycxx/effects/handler.hpp>', '"altered-handler.hpp"'),
         '  return handler.perform(n);', 'handler.perform(n)',
         'scoped handler wrapper must bind and forward to its function without other operations',
         'use the YCXX Policies scoped handler, or keep other operations outside the wrapper'),
        ('qualified.cpp', unused.replace('  Scope handler', '  const Scope handler'),
         '  const Scope handler(pure);', 'const Scope', 'a checked scoped handler cannot be const or volatile',
         "declare a non-const, non-volatile local handler and call its 'perform' member directly"),
        ('cleanup.cpp', good.replace('<ycxx/effects/handler.hpp>', '"cleanup-handler.hpp"'),
         '  Scope handler(pure);', 'handler(pure)', 'a checked scoped handler cannot require destructor cleanup',
         'use the YCXX Policies scoped handler and perform other cleanup outside the wrapper'),
        ('implementation-type.cpp', callable,
         '  Scope handler(callback);', 'Scope', 'a checked scoped handler requires a function type as its implementation',
         'use the type of a directly named function with a declared effect contract'),
    )
    flags = ['--target=x86_64-linux-gnu', '-ffreestanding', '-fcheck-policies', '-I', str(POLICIES_INCLUDE), '-fsyntax-only']
    (scope / 'compile_commands.json').write_text(json.dumps([
        {'directory': str(scope), 'file': name, 'arguments': ['c++', *flags, name]} for name, *_ in cases
    ]))
    binding_note = 'this argument binds the local handler to its implementation'
    wrapper_note = 'this extra operation prevents verification of the wrapper'
    wrapper_excerpt = '    extra();'
    wrapper_line = altered.splitlines().index(wrapper_excerpt) + 1
    notes = {
        'escape.cpp': ('escape.cpp', 9, '  Scope handler(pure);', 'pure', binding_note),
        'wrapper.cpp': (header.name, wrapper_line, wrapper_excerpt, 'extra()', wrapper_note),
    }

    for name, source, excerpt, span, cause, help_text in cases:
        unit = scope / name
        unit.write_text(source)
        args = [*flags, name]
        line = source.splitlines().index(excerpt) + 1
        column = excerpt.index(span) + 1
        help_line = 'help: ' + help_text
        headline = f'{name}:{line}:{column}: error: {cause}'
        caret = '^' + '~' * (len(span) - 1)
        status, stdout, stderr = env.cxx(args, scope, env.cold)
        report = stderr.decode()
        assert status == 1 and not stdout and report.count('error:') == 1, report
        rows = report.splitlines()
        assert rows[0] == headline and rows[1].strip() == f'{line} | {excerpt}', report
        assert rows[2].partition('|')[2] == ' ' * column + caret, report
        assert help_line in report and f'see: {POLICY_EFFECT_CALL_GUIDE}' in report, report
        note = notes.get(name)
        if note:
            note_file, note_line, note_excerpt, note_span, note_text = note
            note_column = note_excerpt.index(note_span) + 1
            note_headline = f'{note_file}:{note_line}:{note_column}: note: {note_text}'
            note_caret = '^' + '~' * (len(note_span) - 1)
            index = rows.index(note_headline)
            assert rows[index + 1].strip() == f'{note_line} | {note_excerpt}', report
            assert rows[index + 2].partition('|')[2] == ' ' * note_column + note_caret, report
        for execution, outcome in ((env.cold, 'executed'), (env.daemon, 'executed'), (env.daemon, 'reused')):
            status, _, encoded = env.cxx(['--trace-engine=json', *args], scope, execution)
            records = [json.loads(row) for row in encoded.splitlines()]
            [origin] = [record for record in records if record.get('error_here')]
            [result] = [record for record in records if 'exit_status' in record]
            assert status == result['exit_status'] == 1 and result['diagnostics'] == report, result
            assert (origin['kind'], origin['outcome'], origin['errors']) == ('Build', outcome, report), origin

        status, ansi = terminal(env, args)
        assert status == 1 and re.sub(rb'\x1b\[[0-9;]*m', b'', ansi) == stderr, ansi
        assert b'\x1b[1;31m' + caret.encode() in ansi and b'\x1b[1;32mhelp' in ansi, ansi
        trace = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(44, 420),
                    command=['cxx', '--trace-engine=interactive', *args])

        def selected(output):
            pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
            expected = [(headline, '\x1b[1;31m'), (caret + '\x1b[0m', '\x1b[1;31m'), (help_line, '\x1b[1;32m')]
            visible = [row.strip() for row in plain_lines(pane)]
            if note:
                if f'{note_line} | {note_excerpt}' not in visible:
                    return False
                expected.extend(((note_headline, '\x1b[1;36m'), (note_caret + '\x1b[0m', '\x1b[1;36m')))
            return ('Build' in visible
                    and all(any(text in row and color in row for row in pane) for text, color in expected))

        try:
            assert trace.read_until(lambda out: b'the build has ended' in out, timeout=15)
            trace.send(b'x')
            assert trace.read_until(selected, timeout=15), plain_lines(trace.last_frame())
        finally:
            trace.send(b'q')
            status, cooked = trace.wait()
            os.close(trace.fd)
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

        editor = Editor(env, scope)
        try:
            editor.open(unit, source)
            for version, shift in ((1, 0), (2, 1)):
                if shift:
                    editor.change(unit, '\n' + source, version)
                published = editor.wait(lambda item: item.get('method') == 'textDocument/publishDiagnostics'
                                        and item['params']['uri'] == unit.as_uri()
                                        and item['params'].get('version') == version, cause)
                assert published is not None
                [diagnostic] = published['params']['diagnostics']
                assert diagnostic['code'] == 'policy.effect_handler' and diagnostic['severity'] == 1, diagnostic
                assert diagnostic['codeDescription'] == {'href': POLICY_EFFECT_CALL_GUIDE}, diagnostic
                assert diagnostic['range'] == ownership_source_range(line - 1 + shift, column - 1, span), diagnostic
                assert cause in diagnostic['message'] and help_line in diagnostic['message'], diagnostic
                if note:
                    [related] = diagnostic['relatedInformation']
                    note_shift = shift if note_file == name else 0
                    assert related == {'message': note_text, 'location': {
                        'uri': (scope / note_file).as_uri(),
                        'range': ownership_source_range(note_line - 1 + note_shift, note_column - 1, note_span),
                    }}, related
            editor.change(unit, good, 3)
            assert editor.diagnostics(unit, 3, 'direct local handler') == []
        finally:
            assert editor.finish() == 0
        unit.write_text(good)
        assert env.cxx(args, scope, env.cold) == env.cxx(args, scope, env.daemon) == (0, b'', b'')

        if name == 'wrapper.cpp':
            header.write_text('\n\n' + altered)
            unit.write_text(source)
            status, _, stderr = env.cxx(args, scope, env.daemon)
            assert status == 1 and headline.encode() in stderr, stderr
            assert f'{header.name}:{wrapper_line + 2}:{note_column}: note: {wrapper_note}'.encode() in stderr, stderr
            assert note_headline.encode() not in stderr, stderr


def policy_ownership_control(env):
    scope = env.scope.resolve()
    unit = scope / 'ownership-control.cpp'
    arguments = ['-fsyntax-only', *OWNERSHIP_CONTROL_FLAGS, unit.name]
    (scope / 'compile_commands.json').write_text(json.dumps([{
        'directory': str(scope), 'file': unit.name, 'arguments': ['c++', *arguments],
    }]))
    editor = Editor(env, scope)

    def diagnostics(version):
        report = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics' and
                             m['params']['uri'] == unit.as_uri() and m['params'].get('version') == version,
                             f'ownership control-flow diagnostic at version {version}')
        return report['params']['diagnostics']

    owner = "affine resource 'p' may still be live when verification stops"

    def editor_report(version, text, headline, shift=0):
        [finding] = diagnostics(version)
        assert finding['code'] == 'policy.ownership' and headline in finding['message'], finding
        assert finding['range'] == {
            'start': {'line': 4 + shift, 'character': 2},
            'end': {'line': 4 + shift, 'character': 2 + len(text)},
        }, finding
        [note] = finding['relatedInformation']
        assert note['message'] == owner and note['location']['uri'] == unit.as_uri(), note
        assert note['location']['range']['start']['line'] == 3 + shift, note

    for version, (text, construct, statement) in enumerate(OWNERSHIP_CONTROL_CASES, 1):
        source = ownership_control_source(statement)
        unit.write_text(source)
        headline = f'ownership checking cannot verify resource lifetimes across {construct}'
        status, _, stderr = env.cxx(['--trace-engine=json', *arguments], scope, env.cold)
        assert status == 1, stderr
        [build] = [event for event in map(json.loads, stderr.splitlines())
                   if event.get('kind') == 'Build' and event.get('errors')]
        report = build['errors']
        marker = '^' + '~' * (len(text) - 1)
        assert f'ownership-control.cpp:5:3: error: {headline}' in report, report
        assert f'|   {marker}\n' in report and owner in report and 'help: ' in report, report
        assert '\x1b' not in report, report
        status, colored = terminal(env, arguments)
        assert status == 1 and f'\x1b[1;31m{marker}'.encode() in colored, colored
        assert b'\x1b[1;36mnote' in colored and b'\x1b[1;32mhelp' in colored, colored
        assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored).decode() == report, (colored, report)

        if version == 1:
            editor.open(unit, source)
        else:
            editor.change(unit, source, version)
        editor_report(version, text, headline)

    # A layout-only edit moves both ranges without changing the finding.
    editor.change(unit, '\n' + source, version + 1)
    editor_report(version + 1, text, headline, shift=1)
    cleared = version + 2
    editor.change(unit, ownership_control_source('if (n) inspect(p);'), cleared)
    assert diagnostics(cleared) == []
    assert editor.finish() == 0

    spent = ownership_control_source(OWNERSHIP_CONTROL_CASES[0][2]).replace('  inspect(p);\n', '')
    spent = spent.replace('  auto p = issue();\n', '  auto p = issue();\n  redeem(static_cast<Permit&&>(p));\n')
    with_live = spent.replace('  switch (n)', '  auto q = issue();\n  switch (n)')
    for source, expected_owner in ((spent, b''), (with_live, owner.replace("'p'", "'q'").encode())):
        unit.write_text(source)
        status, _, report = env.cxx(arguments, scope, env.cold)
        assert status == 1 and b"across a 'switch' statement" in report, report
        assert b"affine resource 'p'" not in report, report
        if expected_owner:
            assert b'ownership-control.cpp:6:' in report and expected_owner in report, report
        else:
            assert b'note:' not in report, report


def policy_borrow_bindings(env):
    from trace_tui import Tui, plain_lines

    scope = env.scope.resolve()
    prelude = ('#include "permit.hpp"\nusing namespace ycxx_affine;\n'
               'const Permit& unchecked_view(const Permit&) noexcept;\n'
               'void borrow(bool pick) {\n  auto p = issue();\n  auto q = issue();\n')
    cases = (
        ('borrow-temporary.cpp', '  const Permit& view = issue();', 'issue()',
         "this temporary cannot be the source of shared borrow 'view' during ownership checking",
         'give the result a local owner name first',
         '  auto owned = issue();\n  const Permit& view = owned;\n  inspect(view);', False),
        ('borrow-conditional.cpp', '  const Permit& view = pick ? p : q;', 'pick ? p : q',
         'ownership checking cannot use a conditional expression as the source of a shared borrow',
         'branch first and bind the reference to the selected owner inside each branch',
         '  if (pick) { const Permit& view = p; inspect(view); }\n'
         '  else { const Permit& view = q; inspect(view); }', False),
        ('borrow-self.cpp', '  const Permit& view = view;', 'view',
         "shared borrow 'view' names itself in its initializer",
         'initialize the reference from a live named owner',
         '  const Permit& view = p;\n  const Permit& alias = view;\n  inspect(alias);', True),
        ('borrow-shadow.cpp', '  const Permit& view = p;\n  { const Permit& view = view; inspect(view); }', 'view',
         "shared borrow 'view' names itself in its initializer",
         'initialize the reference from a live named owner',
         '  const Permit& view = p;\n  { const Permit& alias = view; inspect(alias); }', True),
        ('borrow-array-index.cpp',
         '  Permit permits[2]{issue(), issue()};\n  const Permit& view = permits[pick];', 'pick',
         "ownership checking needs an integer literal to identify the array element for shared borrow 'view'",
         'choose a valid element first, then borrow it using its literal index inside that branch',
         '  Permit permits[2]{issue(), issue()};\n'
         '  if (pick) { const Permit& view = permits[1]; inspect(view); }\n'
         '  else { const Permit& view = permits[0]; inspect(view); }', False),
        ('borrow-array-constexpr.cpp',
         '  Permit permits[2]{issue(), issue()};\n  constexpr unsigned selected = 1;\n'
         '  const Permit& view = permits[selected];', 'selected',
         "ownership checking needs an integer literal to identify the array element for shared borrow 'view'",
         'choose a valid element first, then borrow it using its literal index inside that branch',
         '  Permit permits[2]{issue(), issue()};\n  const Permit& view = permits[1];\n  inspect(view);', False),
        ('borrow-array-bounds.cpp',
         '  Permit permits[2]{issue(), issue()};\n  const Permit& view = permits[2];', '2',
         "this index is outside the array's 2 elements when binding shared borrow 'view'",
         'use an integer literal that selects an element within the array',
         '  Permit permits[2]{issue(), issue()};\n  const Permit& view = permits[0];\n  inspect(view);', False),
        ('borrow-unknown-owner.cpp', '  const Permit& view = unchecked_view(p);',
         'unchecked_view(p)', "ownership checking cannot trace the initializer of shared borrow 'view' to a named owner",
         'bind the reference to a live named owner or to a local shared reference already bound to one',
         '  const Permit& view = p;\n  inspect(view);', False),
    )
    flags = ('-ffreestanding', '-fsyntax-only', *OWNERSHIP_CONTROL_FLAGS)
    (scope / 'compile_commands.json').write_text(json.dumps([
        {'directory': str(scope), 'file': name, 'arguments': ['c++', *flags, name]} for name, *_ in cases
    ]))
    note_text = 'this declares the same reference named in the initializer'
    guide = 'https://ycxx.org/guides/editors/#check-ycxx-policies'
    editor = Editor(env, scope)
    try:
        for name, statement, expression, cause, help_text, repair, self_reference in cases:
            unit = scope / name
            text = prelude + statement + '\n}\n'
            unit.write_text(text)
            args = [*flags, name]
            line = prelude.count('\n') + statement.count('\n')
            written = statement.splitlines()[-1]
            column = written.index(expression, written.index(' = ') + len(' = '))
            assert written[column:column + len(expression)] == expression
            underline = '^' + '~' * (len(expression) - 1)
            source_row = f'{line + 1} | {written}'
            primary_row = f'| {" " * column}{underline}'
            binding_column = written.index('view')
            binding_row = f'| {" " * binding_column}^~~~'
            status, stdout, raw = env.cxx(args, scope, env.cold)
            report = raw.decode()
            assert status == 1 and not stdout, report
            assert f'{name}:{line + 1}:{column + 1}: error: {cause}' in report, report
            assert f'{source_row}\n    {primary_row}\n' in report, report
            assert f'help: {help_text}' in report and f'see: {guide}' in report, report
            if self_reference:
                assert f'{name}:{line + 1}:{binding_column + 1}: note: {note_text}' in report, report
                assert f'{source_row}\n    {binding_row}\n' in report, report
            else:
                assert note_text not in report, report

            for mode, outcome in ((env.cold, 'executed'), (env.daemon, 'executed'), (env.daemon, 'reused')):
                status, stdout, trace = env.cxx(['--trace-engine=json', *args], scope, mode)
                records = [json.loads(row) for row in trace.splitlines()]
                [origin] = [event for event in records if event.get('error_here')]
                [final] = [event for event in records if 'exit_status' in event]
                assert (status, stdout, origin['kind'], origin['outcome']) == (1, b'', 'Build', outcome), origin
                assert origin['errors'] == final['diagnostics'] == report and final['exit_status'] == 1, final

            status, colored = terminal(env, args)
            assert status == 1 and b'\x1b[1;31m' + underline.encode() in colored and b'\x1b[1;32mhelp' in colored, colored
            assert (b'\x1b[1;36mnote' in colored) == self_reference, colored
            assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored) == raw, colored

            def selected(output):
                pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
                rows = [row.strip() for row in plain_lines(pane)]
                binding_visible = any(rows[i:i + 2] == [source_row, binding_row] and '\x1b[1;36m' in pane[i + 1]
                                      for i in range(len(rows) - 1))
                note_visible = any(note_text in row and '\x1b[1;36m' in row for row in pane)
                return ('Build' in rows
                        and any(rows[i:i + 2] == [source_row, primary_row] and '\x1b[1;31m' in pane[i + 1]
                                for i in range(len(rows) - 1))
                        and any(cause in row and '\x1b[1;31m' in row for row in pane)
                        and any(help_text in row and '\x1b[1;32m' in row for row in pane)
                        and (not self_reference or (binding_visible and note_visible)))

            tty = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(39, 400),
                      command=['cxx', '--trace-engine=interactive', *args])
            try:
                assert tty.read_until(lambda output: b'the build has ended' in output, timeout=15)
                tty.send(b'x')
                assert tty.read_until(selected, timeout=15), plain_lines(tty.last_frame())
            finally:
                tty.send(b'q')
                wait_status, cooked = tty.wait()
                os.close(tty.fd)
            assert os.WIFEXITED(wait_status) and os.WEXITSTATUS(wait_status) == 1 and cooked, (wait_status, cooked)

            editor.open(unit, text)
            result = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics'
                                 and m['params']['uri'] == unit.as_uri() and m['params'].get('version') == 1,
                                 f'the checked binding in {name}')
            [diagnostic] = result['params']['diagnostics']
            assert diagnostic['code'] == 'policy.ownership.borrow_binding', diagnostic
            assert diagnostic['codeDescription']['href'] == guide and help_text in diagnostic['message'], diagnostic
            assert diagnostic['range'] == {'start': {'line': line, 'character': column},
                                           'end': {'line': line, 'character': column + len(expression)}}, diagnostic
            if self_reference:
                [note] = diagnostic['relatedInformation']
                assert note['message'] == note_text and note['location']['uri'] == unit.as_uri(), note
                assert note['location']['range'] == {'start': {'line': line, 'character': binding_column},
                                                      'end': {'line': line, 'character': binding_column + 4}}, note
            repaired = prelude + repair + '\n}\n'
            editor.change(unit, repaired, 2)
            assert editor.diagnostics(unit, 2, f'the repaired borrow in {name}') == []
            unit.write_text(repaired)
            assert env.cxx(args, scope, env.cold) == env.cxx(args, scope, env.daemon) == (0, b'', b'')
    finally:
        assert editor.finish() == 0


def policy_resource_signatures(env):
    from trace_tui import Tui, plain_lines

    scope = env.scope.resolve()
    prelude = '#include "permit.hpp"\nusing namespace ycxx_affine;\n'
    cases = (
        ('reference', 'void read(const Permit& request) noexcept', 'request', 'resource_parameter',
         "cannot accept parameter 'request'", 'because it aliases a resource',
         'take the resource by value if this function should own it',
         'void read(Permit request) noexcept { inspect(request); }'),
        ('wrapper', 'void read(Bundle input)', 'input', 'resource_parameter',
         "cannot accept parameter 'input'", 'because its type uses a resource indirectly',
         'pass the registered resource itself by value', 'void read(Permit input) { inspect(input); }'),
        ('unnamed', 'void read(int, const Permit&)', 'void read(int, const Permit&)', 'resource_parameter',
         'cannot accept parameter 2', 'because it aliases a resource',
         'take the resource by value if this function should own it', 'void read(int, Permit) {}'),
        ('result', 'const Permit& escape()', 'const Permit&', 'resource_return',
         'cannot return a resource through result type', 'Permit',
         'return a non-resource result', 'int escape() { return 42; }'),
        ('trailing', 'auto escape() -> const Permit&', 'auto escape() -> const Permit&', 'resource_return',
         'cannot return a resource through result type', 'Permit',
         'return a non-resource result', 'auto escape() -> int { return 42; }'),
        ('factory', 'Permit issue_another() noexcept', 'Permit', 'resource_return',
         'cannot return a resource through result type', 'Permit', 'use a registered factory',
         'Permit issue_another() noexcept { return issue(); }\n'
         'namespace own = ycxx::ownership;\n'
         'using IssueAnother = own::use_policy<own::creates<decltype(&issue_another), &issue_another>>;'),
        ('callback', 'Callback get_callback()', 'Callback', 'resource_return',
         'cannot use result type', 'because it uses a resource indirectly',
         'use a callback signature that takes and returns non-resource types',
         'using SafeCallback = void (*)(int);\nSafeCallback get_callback() { return nullptr; }'),
        ('member-pointer-parameter', 'void use_member(Member method)', 'method', 'resource_parameter',
         "cannot accept parameter 'method'", 'because its type uses a resource indirectly',
         'use a member pointer whose class and member type do not refer to a checked resource',
         'struct Reader {};\nvoid use_member(int (Reader::*method)()) {}'),
        ('member-pointer-result', 'Member get_member()', 'Member', 'resource_return',
         'cannot use result type', 'because it uses a resource indirectly',
         'use a member pointer whose class and member type do not refer to a checked resource',
         'struct Reader {};\nusing SafeMember = int (Reader::*)();\nSafeMember get_member() { for (;;) {} }'),
        ('conversion', 'explicit operator Permit()', 'explicit operator Permit()', 'resource_return',
         'cannot return a resource through result type', 'Permit', 'use a registered factory',
         'explicit operator int() { return 42; }'),
    )
    flags = ('-ffreestanding', '-fsyntax-only', *OWNERSHIP_CONTROL_FLAGS)
    (scope / 'compile_commands.json').write_text(json.dumps([
        {'directory': str(scope), 'file': f'signature-{name}.cpp',
         'arguments': ['c++', *flags, f'signature-{name}.cpp']} for name, *_ in cases
    ]))
    guide = 'https://ycxx.org/guides/editors/#check-ycxx-policies'
    editor = Editor(env, scope)
    try:
        for name, declaration, span, code, cause, evidence, help_text, repair in cases:
            unit = scope / f'signature-{name}.cpp'
            args = [*flags, unit.name]
            context = {'wrapper': 'struct Bundle { Permit owner; };\n',
                       'callback': 'using Callback = void (*)(Permit&);\n',
                       'member-pointer-parameter': 'using Member = int (Permit::*)();\n',
                       'member-pointer-result': 'using Member = int (Permit::*)();\n',
                       'conversion': 'struct Maker {\n'}
            prefix = prelude + context.get(name, '')
            suffix = '};\n' if name == 'conversion' else ''
            line = prefix.count('\n')
            if name in ('factory', 'conversion'):
                body = ' { return issue(); }'
            elif name == 'callback':
                body = ' { return nullptr; }'
            elif name == 'member-pointer-result':
                body = ' { for (;;) {} }'
            elif code == 'resource_return':
                body = ' { auto p = issue(); const Permit& view = p; return view; }'
            else:
                body = ' {}'
            text = prefix + declaration + body + '\n' + suffix
            unit.write_text(text)
            column = declaration.index(span)
            excerpt = f'{line + 1} | {declaration}{body}'
            underline = '^' + '~' * (len(span) - 1)
            marker = f'| {" " * column}{underline}'
            status, out, raw = env.cxx(args, scope, env.cold)
            report = raw.decode()
            assert (status, out) == (1, b'') and report.count(': error:') == 1, report
            assert f'{unit.name}:{line + 1}:{column + 1}: error: ownership checking {cause}' in report, report
            assert evidence in report and help_text in report and f'see: {guide}' in report, report
            assert f'{excerpt}\n    {marker}\n' in report, report

            for mode, outcome in ((env.cold, 'executed'), (env.daemon, 'executed'), (env.daemon, 'reused')):
                status, out, trace = env.cxx(['--trace-engine=json', *args], scope, mode)
                records = [json.loads(row) for row in trace.splitlines()]
                [origin] = [event for event in records if event.get('error_here')]
                [final] = [event for event in records if 'exit_status' in event]
                assert (status, out, origin['kind'], origin['outcome']) == (1, b'', 'Build', outcome), origin
                assert origin['errors'] == final['diagnostics'] == report and final['exit_status'] == 1, final
            status, styled = terminal(env, args)
            assert status == 1 and b'\x1b[1;31m' + underline.encode() in styled and b'\x1b[1;32mhelp' in styled, styled
            assert re.sub(rb'\x1b\[[0-9;]*m', b'', styled) == raw, styled

            def selected(output):
                pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
                rows = [row.strip() for row in plain_lines(pane)]
                return ('Build' in rows
                        and any(rows[i:i + 2] == [excerpt, marker] and '\x1b[1;31m' in pane[i + 1]
                                for i in range(len(rows) - 1))
                        and any(cause in row and '\x1b[1;31m' in row for row in pane)
                        and any(help_text in row and '\x1b[1;32m' in row for row in pane))

            tty = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(39, 350),
                      command=['cxx', '--trace-engine=interactive', *args])
            try:
                assert tty.read_until(lambda output: b'the build has ended' in output, timeout=15)
                tty.send(b'x')
                assert tty.read_until(selected, timeout=15), plain_lines(tty.last_frame())
            finally:
                tty.send(b'q')
                wait_status, cooked = tty.wait()
                os.close(tty.fd)
            assert os.WIFEXITED(wait_status) and os.WEXITSTATUS(wait_status) == 1 and cooked, (wait_status, cooked)

            editor.open(unit, text)
            published = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics'
                                    and m['params']['uri'] == unit.as_uri() and m['params'].get('version') == 1,
                                    f'ownership signature in {unit.name}')
            [diagnostic] = published['params']['diagnostics']
            assert diagnostic['code'] == f'policy.ownership.{code}', diagnostic
            assert diagnostic['codeDescription']['href'] == guide and help_text in diagnostic['message'], diagnostic
            assert diagnostic['range'] == {'start': {'line': line, 'character': column},
                                           'end': {'line': line, 'character': column + len(span)}}, diagnostic
            repaired = prefix + repair + '\n' + suffix
            editor.change(unit, repaired, 2)
            assert editor.diagnostics(unit, 2, f'repaired ownership signature in {unit.name}') == []
            unit.write_text(repaired)
            assert env.cxx(args, scope, env.cold) == env.cxx(args, scope, env.daemon) == (0, b'', b'')
    finally:
        assert editor.finish() == 0


def policy_ownership_exit(env):
    scope = env.scope.resolve()
    unit = scope / 'linear-ownership.cpp'
    arguments = ['-fsyntax-only', *OWNERSHIP_CONTROL_FLAGS, unit.name]
    (scope / 'compile_commands.json').write_text(json.dumps([{
        'directory': str(scope), 'file': unit.name, 'arguments': ['c++', *arguments],
    }]))
    editor = Editor(env, scope)

    def diagnostics(version):
        report = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics' and
                             m['params']['uri'] == unit.as_uri() and m['params'].get('version') == version,
                             f'linear ownership diagnostic at version {version}')
        return report['params']['diagnostics']

    for index, case in enumerate(OWNERSHIP_EXIT_CASES):
        version = 2 * index + 1
        unit.write_text(case.source)
        start = case.source_range['start']
        line, column = start['line'], start['character']
        owner_line = case.source.splitlines().index(case.owner_line)
        owner_column = case.owner_line.index(case.owner_span)
        status, _, stderr = env.cxx(['--trace-engine=json', *arguments], scope, env.cold)
        assert status == 1, stderr
        records = [json.loads(row) for row in stderr.splitlines()]
        [build] = [event for event in records if event.get('error_here')]
        [summary] = [record for record in records if 'exit_status' in record]
        assert build['kind'] == 'Build' and build['outcome'] == 'executed', build
        report = build['errors']
        assert summary == {'exit_status': 1, 'diagnostics': report}, summary
        marker = '^' + '~' * (len(case.span) - 1)
        owner_marker = '^' + '~' * (len(case.owner_span) - 1)
        assert f'{unit.name}:{line + 1}:{column + 1}: error: {case.headline}' in report, report
        assert f'| {" " * column}{marker}\n' in report, report
        assert f'{unit.name}:{owner_line + 1}:{owner_column + 1}: note: {case.owner_note}' in report, report
        assert f'| {" " * owner_column}{owner_marker}\n' in report and f'help: {case.help}' in report, report
        assert not case.clause or f'https://eel.is/c++draft/{case.clause}' in report, report
        assert '\x1b' not in report, report
        status, colored = terminal(env, arguments)
        assert status == 1 and f'\x1b[1;31m{marker}'.encode() in colored, colored
        assert b'\x1b[1;36mnote' in colored and b'\x1b[1;32mhelp' in colored, colored
        assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored).decode() == report, (colored, report)
        status, _, encoded = env.cxx(['--trace-engine=json', *arguments], scope, env.daemon)
        events = [json.loads(row) for row in encoded.splitlines()]
        [reused] = [event for event in events if event.get('error_here')]
        [final] = [record for record in events if 'exit_status' in record]
        assert status == final['exit_status'] == 1 and reused['kind'] == 'Build' and reused['outcome'] == 'reused', events
        assert reused['errors'] == final['diagnostics'] == report, final

        if index == 0:
            editor.open(unit, case.source)
        else:
            editor.change(unit, case.source, version)
        [finding] = diagnostics(version)
        assert finding['code'] == 'policy.ownership' and case.headline in finding['message'], finding
        assert case.help in finding['message'] and finding['range'] == case.source_range, finding
        [note] = finding['relatedInformation']
        assert note['message'] == case.owner_note and note['location'] == {
            'uri': unit.as_uri(), 'range': ownership_source_range(owner_line, owner_column, case.owner_span),
        }, note

        repaired = case.source.replace(*case.repair)
        assert repaired != case.source
        editor.change(unit, repaired, version + 1)
        assert diagnostics(version + 1) == []
    assert editor.finish() == 0


def policy_variant_selection(env):
    scope = env.scope.resolve()
    unit = scope / 'owner-variant.cpp'
    arguments = ['-fsyntax-only', *OWNERSHIP_CONTROL_FLAGS, unit.name]
    (scope / 'compile_commands.json').write_text(json.dumps([{
        'directory': str(scope), 'file': unit.name, 'arguments': ['c++', *arguments],
    }]))
    editor = Editor(env, scope)

    def diagnostics(version):
        report = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics' and
                             m['params']['uri'] == unit.as_uri() and m['params'].get('version') == version,
                             f'variant selection diagnostic at version {version}')
        return report['params']['diagnostics']

    repaired, cases = ownership_variant_cases()
    for version, case in enumerate(cases, 1):
        unit.write_text(case.source)
        status, _, trace = env.cxx(['--trace-engine=json', *arguments], scope, env.cold)
        assert status == 1, trace
        [origin] = [event for event in map(json.loads, trace.splitlines()) if event.get('error_here')]
        assert origin['kind'] == 'Build' and origin['outcome'] == 'executed', origin
        report = origin['errors']
        start = case.source_range['start']
        line, column = start['line'], start['character']
        marker = '^' + '~' * (len(case.expression) - 1)
        related_start = case.related_start
        assert f'{unit.name}:{line + 1}:{column + 1}: error: {case.headline}' in report, report
        assert f'| {" " * column}{marker}\n' in report and f'help: {case.help}' in report, report
        if case.evidence:
            assert f'note: {case.evidence}' in report, report
        if related_start:
            previous_line, previous_column = related_start
            assert f'{unit.name}:{previous_line + 1}:{previous_column + 1}: note: {case.related}' in report, report
        else:
            assert 'help: guard this use' not in report, report

        status, styled = terminal(env, arguments)
        assert status == 1 and f'\x1b[1;31m{marker}'.encode() in styled, styled
        assert b'\x1b[1;36mnote' in styled and b'\x1b[1;32mhelp' in styled, styled
        assert re.sub(rb'\x1b\[[0-9;]*m', b'', styled).decode() == report, (styled, report)

        if version == 1:
            editor.open(unit, case.source)
        else:
            editor.change(unit, case.source, version)
        [finding] = diagnostics(version)
        assert finding['code'] == 'policy.ownership' and finding['range'] == case.source_range, finding
        assert case.headline in finding['message'] and case.help in finding['message'], finding
        if case.evidence:
            assert case.evidence in finding['message'], finding
        if related_start:
            [note] = finding['relatedInformation']
            assert note['message'] == case.related and note['location']['uri'] == unit.as_uri(), note
            assert note['location']['range']['start'] == {'line': previous_line, 'character': previous_column}, note
            if not case.evidence:
                assert note['location']['range'] == ownership_source_range(previous_line, previous_column, case.expression), note
        else:
            assert not finding.get('relatedInformation'), finding

    editor.change(unit, repaired, len(cases) + 1)
    assert diagnostics(len(cases) + 1) == []
    assert editor.finish() == 0


def policy_budget_missing_limit(env):
    scope = env.scope.resolve()
    unit = scope / 'missing-limit.cpp'
    header = scope / 'uncapped.hpp'
    declaration = POLICY_BUDGET_UNCAPPED_DECLARATION
    body = POLICY_BUDGET_UNCAPPED_CALL
    unit.write_text(body)
    flags = ['-fcheck-policies', '-I', str(POLICIES_INCLUDE)]
    (scope / 'compile_commands.json').write_text(json.dumps([{
        'directory': str(scope), 'file': unit.name,
        'arguments': ['c++', *flags, '-c', unit.name, '-o', 'missing-limit.o'],
    }]))
    header_line = declaration.count('\n')
    for blank_lines in (0, 2):
        header.write_text('\n' * blank_lines + declaration)
        args = ['--trace-engine=json', '-fsyntax-only', *flags, unit.name]
        details = []
        for mode in (env.cold, env.daemon):
            status, _, stderr = env.cxx(args, scope, mode)
            assert status == 1, stderr
            [origin] = [event for event in map(json.loads, stderr.splitlines())
                        if event.get('kind') == 'Build' and event.get('errors')]
            details.append(origin['errors'])
        cold, resident = details
        assert cold == resident, details
        assert 'missing-limit.cpp:3:10: error:' in cold and '^~~~~~~' in cold, cold
        assert f'uncapped.hpp:{header_line + blank_lines}:3: note:' in cold, cold
        assert '\x1b' not in cold, cold

    editor = Editor(env, scope)
    editor.open(header, declaration)
    editor.open(unit, body)

    def diagnostic(version, callee_line):
        report = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics' and
                             m['params']['uri'] == unit.as_uri() and m['params'].get('version') == version,
                             'effect budget diagnostic with a related callee contract')
        [finding] = report['params']['diagnostics']
        assert finding['code'] == 'policy.effect_budget' and "'send' declares no limit" in finding['message'], finding
        assert finding['range'] == {'start': {'line': 2, 'character': 9}, 'end': {'line': 2, 'character': 16}}, finding
        caller, callee = [note['location'] for note in finding['relatedInformation']]
        assert caller['uri'] == unit.as_uri() and caller['range']['start'] == {'line': 1, 'character': 2}, caller
        assert callee['uri'] == header.as_uri() and callee['range']['start'] == {'line': callee_line, 'character': 2}, callee

    diagnostic(1, header_line - 1)
    editor.change(header, '\n\n' + declaration, 2)
    editor.change(unit, body + '\n', 2)
    diagnostic(2, header_line + 1)
    assert editor.finish() == 0


def editor_quick_fix(env):
    scope = env.scope.resolve()
    editor = Editor(env, scope, capabilities={
        'workspace': {'workspaceEdit': {'documentChanges': True}},
        'textDocument': {'codeAction': {'codeActionLiteralSupport': {'codeActionKind': {'valueSet': ['quickfix']}}}},
    })
    assert editor.capabilities.get('codeActionProvider'), editor.capabilities
    unit = scope / 'repair.cpp'

    def diagnostics(version):
        message = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics' and
                              m['params']['uri'] == unit.as_uri() and m['params']['version'] == version,
                              'diagnostics for the current edit')
        return message['params']['diagnostics']

    def actions(diagnostic, kind='quickfix'):
        request = editor.request('textDocument/codeAction', {
            'textDocument': {'uri': unit.as_uri()}, 'range': diagnostic['range'],
            'context': {'diagnostics': [diagnostic], 'only': [kind]},
        })
        reply = editor.wait(lambda m: m.get('id') == request, 'quick fixes for the selected diagnostic')
        return reply['result']

    line = 'struct Record { /* 🌱 */ int value; }'
    editor.open(unit, line + '\r\n')
    [original] = diagnostics(1)
    assert actions(original, kind='source.fixAll') == []

    changed = '\r\n' + line + '\r\n'
    editor.change(unit, changed, 2)
    [moved] = diagnostics(2)
    assert actions(original) == []
    [action] = actions(moved)
    assert action['kind'] == 'quickfix' and action['diagnostics'] == [moved], action
    [document] = action['edit']['documentChanges']
    assert document['textDocument'] == {'uri': unit.as_uri(), 'version': 2}, document
    [edit] = document['edits']
    at = {'line': 1, 'character': len(line.encode('utf-16-le')) // 2}
    assert edit == {'range': {'start': at, 'end': at}, 'newText': ';'}, edit
    source = changed.splitlines(keepends=True)
    position = edit['range']['start']
    row = position['line']
    offset = position['character'] * 2
    encoded = source[row].encode('utf-16-le')
    source[row] = (encoded[:offset] + edit['newText'].encode('utf-16-le') + encoded[offset:]).decode('utf-16-le')
    editor.change(unit, ''.join(source), 3)
    assert diagnostics(3) == []
    assert actions(moved) == []

    editor.change(unit, MISSING_MACRO_SEMICOLON, 4)
    [macro] = diagnostics(4)
    assert macro['code'] == 'syntax.missing_class_semicolon' and macro['message'] == "expected ';'", macro
    assert macro['range'] == {'start': {'line': 1, 'character': 0}, 'end': {'line': 1, 'character': 6}}, macro
    assert actions(macro) == []

    # The real path's unsaved text wins in the shared overlay. Its edit cannot target the
    # alias's differently edited buffer, even though both have the same document version.
    real = scope / 'z-source.cpp'
    real.write_text('int saved;\n')
    unit = scope / 'a-alias.cpp'
    unit.symlink_to(real.name)
    editor.open(real, line + '\n')
    editor.open(unit, 'int unrelated_identifier = 3;\n')
    [conflicting] = diagnostics(1)
    assert actions(conflicting) == []

    editor.change(unit, line + '\n', 2)
    [reconciled] = diagnostics(2)
    [action] = actions(reconciled)
    [document] = action['edit']['documentChanges']
    assert document['textDocument'] == {'uri': unit.as_uri(), 'version': 2}, document

    # A remembered command can compile another spelling of a file for which only the real path
    # is open. The source of that diagnostic is the saved file, though its URI is the buffer's.
    unit = scope / 'remembered.cpp'
    unit.write_text('struct Saved {}\n')
    alias = scope / 'build-name.cpp'
    alias.symlink_to(unit.name)
    status, _, error = env.cxx(['-ffreestanding', '-fsyntax-only', alias.name], scope, env.daemon)
    assert status == 1 and b"expected ';'" in error, error
    editor.open(unit, 'int unrelated_identifier = 3;\n')
    [saved] = diagnostics(1)
    assert actions(saved) == []
    assert editor.finish() == 0


def editor_policy_composition(env):
    scope = env.scope.resolve()
    unit = scope / 'composition.cpp'
    header = scope / 'ticket.hpp'
    declaration = ('#pragma once\n#include <ycxx/ownership.hpp>\nnamespace own = ycxx::ownership;\n'
                   'struct Ticket {};\nusing TicketRules = own::policy<own::linear<Ticket>>;\n')
    source = ('#include "ticket.hpp"\n'
              'using ActiveRules = own::use_policy<TicketRules, own::affine<Ticket>>;\n')
    header.write_text(declaration)
    unit.write_text(source)
    include = Path(__file__).resolve().parents[2] / 'packages' / 'ycxx-policies' / 'include'
    flags = ['-fcheck-policies', '-I', str(include)]
    status, report = terminal(env, ['-fsyntax-only', *flags, unit.name])
    assert status == 1 and b'\x1b[1;31merror' in report and b'declared affine and linear' in report, report
    assert b'ticket.hpp:5:1: \x1b[1;36mnote' in report and b'\x1b[1;32mhelp' in report, report

    (scope / 'compile_commands.json').write_text(json.dumps([{
        'directory': str(scope), 'file': unit.name,
        'arguments': ['c++', *flags, '-c', unit.name, '-o', 'composition.o'],
    }]))
    editor = Editor(env, scope)
    editor.open(header, declaration)
    editor.open(unit, source)

    def token_range(line):
        return {'start': {'line': line, 'character': 0}, 'end': {'line': line, 'character': 5}}

    def check_report(version, primary, earlier):
        report = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics' and
                             m['params']['uri'] == unit.as_uri() and m['params'].get('version') == version,
                             'policy composition and the preceding declaration')
        [diagnostic] = report['params']['diagnostics']
        assert diagnostic['code'] == 'policy.ownership_conflict', diagnostic
        assert diagnostic['range'] == token_range(primary), diagnostic
        assert 'activate only one ownership mode' in diagnostic['message'], diagnostic
        [note] = diagnostic['relatedInformation']
        assert note['location'] == {'uri': header.as_uri(), 'range': token_range(earlier)}, note
        assert 'a linear owner must be consumed' in note['message'], note

    check_report(1, 1, 4)
    editor.change(header, '\n' + declaration, 2)
    editor.change(unit, '\n' + source, 2)
    check_report(2, 2, 5)
    editor.change(unit, source.replace('own::affine<Ticket>', 'own::linear<Ticket>'), 3)
    assert editor.diagnostics(unit, 3, 'agreeing ownership declarations') == []
    assert editor.finish() == 0


def evaluated_constraint_operands(env):
    scope = env.scope.resolve()
    unit = scope / 'comparison.cpp'
    flags = ['--target=x86_64-linux-gnu', '-ffreestanding', '-fsyntax-only', unit.name]
    source = ('constexpr int doubled(int n) { return n * 2; }\n'
              'template<int N> requires (doubled(N) >= 2) constexpr int choose() { return N; }\n'
              'static_assert(choose<-3>() == -3);\n')
    unit.write_text(source)
    status, stdout, rejected = env.cxx(flags, scope, env.cold)
    assert status == 1 and not stdout, rejected
    assert b"this constraint evaluated to false with '-6 >= 2'" in rejected, rejected
    unit.write_text(source.replace('choose<-3>() == -3', 'choose<1>() == 1'))
    assert env.cxx(flags, scope, env.cold) == (0, b'', b'')

    for comparison in ('constexpr bool operator<(Item, Item) { return 4 < 3; }',
                       'constexpr int operator<=>(Item, Item) { return 7; }'):
        unit.write_text('struct Item {};\n' + comparison + '\n'
                        'template<class T> requires (T{} < T{}) void select() {}\n'
                        'void use() { select<Item>(); }\n')
        status, stdout, rejected = env.cxx(flags, scope, env.cold)
        assert status == 1 and not stdout, rejected
        assert b'this constraint evaluated to false\n' in rejected, rejected
        assert b'this constraint evaluated to false with' not in rejected, rejected
    unit.write_text('struct Item { constexpr int operator<=>(int) { return -7; } };\n'
                    'constexpr int operator<=>(long, Item) { return 1; }\n'
                    'template<class T> requires (1 < T{}) void select() {}\n'
                    'void use() { select<Item>(); }\n')
    status, stdout, rejected = env.cxx(flags, scope, env.cold)
    assert status == 1 and not stdout, rejected
    assert b'this constraint evaluated to false\n' in rejected, rejected
    assert b'this constraint evaluated to false with' not in rejected, rejected


def policy_capability_rights(env):
    from trace_tui import Tui, plain_lines

    scope = env.scope.resolve()
    unit = scope / 'rights.cpp'
    relative_header = Path('ycxx') / 'capabilities.hpp'
    # A 139-character header path makes the related note wrap at 380 columns.
    unpadded_length = len(str(scope / 'p' / 'include' / relative_header))
    padding = max(8, 139 - unpadded_length + 1)
    include = scope / ('p' * padding) / 'include'
    shutil.copytree(POLICIES_INCLUDE, include)
    header = include / relative_header
    source = ('#include <ycxx/capabilities.hpp>\nnamespace caps = ycxx::capabilities;\nstruct Store;\n'
              'void publish(const caps::token<Store, 1>& reader) {\n  reader.require<2>(1);\n}\n')
    unit.write_text(source)
    flags = ['--target=x86_64-linux-gnu', '-ffreestanding', '-I', str(include), '-fsyntax-only', unit.name]
    (scope / 'compile_commands.json').write_text(json.dumps([{
        'directory': str(scope), 'file': unit.name, 'arguments': ['c++', *flags],
    }]))
    cause = "no matching function for call to 'require'"
    requirement = 'missing_requested_rights(Granted, Required) == 0'
    declarations = header.read_text().splitlines()
    [rights_line] = [line for line, text in enumerate(declarations, 1) if requirement in text]
    [zero_line] = [line for line, text in enumerate(declarations, 1) if 'Required != 0' in text]
    rights_note = f'capabilities.hpp:{rights_line}:5: note:'

    status, _, report = env.cxx(flags, scope, env.daemon)
    assert status == 1 and cause.encode() in report and rights_note.encode() in report, report
    assert requirement.encode() in report and f'capabilities.hpp:{zero_line}:5: note:'.encode() not in report, report
    comparison = "this constraint evaluated to false with '2 == 0'"
    assert comparison.encode() in report, report
    bindings = ('this specialization supplies Granted = 1', 'this specialization supplies Required = 2')
    assert all(report.count(binding.encode()) == 1 for binding in bindings), report
    status, colored = terminal(env, flags)
    assert status == 1 and b'\x1b[1;31merror' in colored and b'\x1b[1;36mnote' in colored, colored
    assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored) == report, colored
    for execution, kind in ((env.cold, 'TuFront'), (env.daemon, 'Build')):
        status, _, stderr = env.cxx(['--trace-engine=json', *flags], scope, execution)
        records = [json.loads(line) for line in stderr.splitlines()]
        [origin] = [record for record in records if record.get('error_here')]
        assert status == 1 and origin['kind'] == kind and origin['errors'] == report.decode(), origin
        if kind == 'Build':
            assert origin['outcome'] == 'reused', origin

    trace = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(43, 380),
                command=['cxx', '--trace-engine=interactive', *flags])
    constraint_note = f'{header}:{rights_line}:5: note: {comparison}'
    cyan_span = re.compile(r'^(?:\x1b\[0m)? \x1b\[1;36m([^\x1b]*)\x1b\[0m')

    def shows_requirement(output):
        pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
        # Reassemble consecutive colored fragments while retaining the original note's spacing.
        cyan_rows = [match.group(1) if (match := cyan_span.match(row)) else '\n' for row in pane]
        return ('TuFront' in [row.strip() for row in plain_lines(pane)]
                and any(cause in row and '\x1b[1;31m' in row for row in pane)
                and constraint_note in ''.join(cyan_rows)
                and all(constraint_note not in row for row in cyan_rows)
                and all(binding in ''.join(cyan_rows) for binding in bindings)
                and any(requirement in row for row in plain_lines(pane)))

    try:
        assert trace.read_until(lambda output: b'the build has ended' in output, timeout=15)
        trace.send(b'x')
        assert trace.read_until(shows_requirement, timeout=15), plain_lines(trace.last_frame())
    finally:
        trace.send(b'q')
        status, cooked = trace.wait()
        os.close(trace.fd)
    assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

    editor = Editor(env, scope)
    editor.open(unit, source)
    message = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics' and
                          m['params']['uri'] == unit.as_uri() and m['params'].get('version') == 1,
                          'the capability requirement and related source')
    assert message is not None
    [diagnostic] = message['params']['diagnostics']
    assert diagnostic['code'] == 'overload.no_viable' and cause in diagnostic['message'], diagnostic
    assert diagnostic['range']['start'] == {'line': 4, 'character': 2}, diagnostic
    [note] = [note for note in diagnostic['relatedInformation'] if 'this constraint evaluated to false' in note['message']]
    assert note['message'] == comparison, note
    assert note['location']['uri'] == header.as_uri(), note
    assert note['location']['range']['start'] == {'line': rights_line - 1, 'character': 4}, note
    supplied = [item for item in diagnostic['relatedInformation'] if item['message'].startswith('this specialization supplies ')]
    assert [item['message'] for item in supplied] == list(bindings), diagnostic
    assert all(item['location'] == note['location'] for item in supplied), diagnostic
    editor.change(unit, source.replace('require<2>', 'require<1>'), 2)
    assert editor.diagnostics(unit, 2, 'the token grants the corrected requirement') == []
    assert editor.finish() == 0

    unit.write_text(source.replace('require<2>', 'require<3>'))
    status, _, partial = env.cxx(flags, scope, env.daemon)
    assert status == 1 and partial.count(b'this specialization supplies ') == 2, partial
    assert b'this specialization supplies Granted = 1' in partial and b'this specialization supplies Required = 3' in partial, partial
    assert comparison.encode() in partial, partial

    unit.write_text(source.replace('require<2>', 'require<0x8000000000000000ULL>'))
    status, _, high_bit = env.cxx(flags, scope, env.daemon)
    assert status == 1 and b"this constraint evaluated to false with '9223372036854775808 == 0'" in high_bit, high_bit

    unit.write_text(source.replace('require<2>', 'require<0>'))
    status, colored = terminal(env, flags)
    assert status == 1 and b'\x1b[1;31merror' in colored and b'\x1b[1;36mnote' in colored, colored
    assert f'capabilities.hpp:{zero_line}:5: \x1b[1;36mnote'.encode() in colored and cause.encode() in colored, colored
    assert requirement.encode() not in colored, colored
    assert colored.count(b'this specialization supplies ') == 1, colored
    assert b'this specialization supplies Required = 0' in colored, colored
    assert b"this constraint evaluated to false with '0 != 0'" in colored, colored


def policy_capability_constraint_cases(env):
    from trace_tui import Tui, plain_lines

    scope = env.scope.resolve()
    header = POLICIES_INCLUDE / 'ycxx' / 'capabilities.hpp'
    declarations = header.read_text().splitlines()
    prefix = '#include <ycxx/capabilities.hpp>\nnamespace caps = ycxx::capabilities;\n'
    cases = (
        ('empty-rights.cpp', 'require', 'reader.require<0>(1)', 'reader.require<1>(1)',
         'struct Store;\nvoid use(const caps::token<Store, 1>& reader) {\n  reader.require<0>(1);\n}\n',
         'Required != 0', ('Required = 0',)),
        ('consumer-grants.cpp', 'publish', 'publish<2>()', 'publish<1>()',
         'template<caps::rights_mask Required> requires caps::grants<1, Required>\n'
         'void publish() {}\nvoid use() { publish<2>(); }\n',
         'detail::missing_requested_rights(Granted, Required) == 0', ('Granted = 1', 'Required = 2')),
    )
    comparisons = {'empty-rights.cpp': '0 != 0', 'consumer-grants.cpp': '2 == 0'}
    flags = ['--target=x86_64-linux-gnu', '-ffreestanding', '-I', str(POLICIES_INCLUDE), '-fsyntax-only']
    cyan_span = re.compile(r'^(?:\x1b\[0m)? \x1b\[1;36m([^\x1b]*)\x1b\[0m')
    (scope / 'compile_commands.json').write_text(json.dumps([
        {'directory': str(scope), 'file': name, 'arguments': ['c++', *flags, name]} for name, *_ in cases
    ]))

    for name, function, call, repaired, body, requirement, values in cases:
        unit = scope / name
        source = prefix + body
        unit.write_text(source)
        options = [*flags, name]
        [line] = [line for line, text in enumerate(declarations) if requirement in text]
        column = declarations[line].index(requirement)
        headline = f"no matching function for call to '{function}'"
        note = f"this constraint evaluated to false with '{comparisons[name]}'"
        bindings = ['this specialization supplies ' + value for value in values]

        status, stdout, report = env.cxx(options, scope, env.daemon)
        assert status == 1 and not stdout and headline.encode() in report, report
        assert f'{header}:{line + 1}:{column + 1}: note: {note}'.encode() in report, report
        assert report.count(b'this specialization supplies ') == len(bindings), report
        assert all(report.count(binding.encode()) == 1 for binding in bindings), report
        status, colored = terminal(env, options)
        assert status == 1 and b'\x1b[1;31merror' in colored and b'\x1b[1;36mnote' in colored, colored
        assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored) == report, colored

        for execution, kind, outcome in ((env.cold, 'TuFront', 'executed'), (env.daemon, 'Build', 'reused')):
            status, stdout, encoded = env.cxx(['--trace-engine=json', *options], scope, execution)
            records = [json.loads(row) for row in encoded.splitlines()]
            [origin] = [record for record in records if record.get('error_here')]
            [final] = [record for record in records if 'exit_status' in record]
            assert status == final['exit_status'] == 1 and not stdout, final
            assert origin['kind'] == kind and origin['outcome'] == outcome, origin
            assert origin['errors'] == final['diagnostics'] == report.decode(), final

        trace = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(52, 380),
                    command=['cxx', '--trace-engine=interactive', *options])

        def selected_constraint(out):
            pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
            cyan = ''.join(match.group(1) if (match := cyan_span.match(row)) else '\n' for row in pane)
            return ('TuFront' in [row.strip() for row in plain_lines(pane)]
                    and any('\x1b[1;31m' in row and headline in row for row in pane)
                    and all('note: ' + message in cyan for message in [note, *bindings])
                    and any(requirement in row for row in plain_lines(pane)))

        try:
            assert trace.read_until(lambda out: b'the build has ended' in out, timeout=15)
            trace.send(b'x')
            assert trace.read_until(selected_constraint, timeout=15), plain_lines(trace.last_frame())
        finally:
            trace.send(b'q')
            status, cooked = trace.wait()
            os.close(trace.fd)
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

        editor = Editor(env, scope)
        try:
            editor.open(unit, source)
            message = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics' and
                                  m['params']['uri'] == unit.as_uri() and m['params'].get('version') == 1, headline)
            [diagnostic] = message['params']['diagnostics']
            assert diagnostic['code'] == 'overload.no_viable' and headline in diagnostic['message'], diagnostic
            [call_site] = [i for i, text in enumerate(source.splitlines()) if call in text]
            start = source.splitlines()[call_site].index(call)
            assert diagnostic['range'] == {'start': {'line': call_site, 'character': start},
                                           'end': {'line': call_site, 'character': start + len(call)}}, diagnostic
            evidence = [item for item in diagnostic['relatedInformation'] if item['message'] in (note, *bindings)]
            assert sorted(item['message'] for item in evidence) == sorted([note, *bindings]), diagnostic
            expected_location = {'uri': header.as_uri(), 'range': {'start': {'line': line, 'character': column},
                                  'end': {'line': line, 'character': column + len(requirement)}}}
            assert all(item['location'] == expected_location for item in evidence), evidence
            editor.change(unit, source.replace(call, repaired), 2)
            assert editor.diagnostics(unit, 2, 'the supplied right is granted') == []
        finally:
            assert editor.finish() == 0


def primary_once_warning(env):
    from trace_tui import Tui, plain_lines

    scope = env.scope.resolve()
    headline = "'#pragma once' is ignored in the primary source file"
    repair = 'remove it if this file is never included. It takes effect when another file includes it'
    cases = (
        ('once-directive.cpp', '#pragma once', 1, 8, 4),
        ('once-operator.cpp', '_Pragma("once")', 1, 0, 7),
        ('once-macro.cpp', '#define ONCE _Pragma("once")\nONCE', 2, 0, 4),
    )
    sources = {name: directive + '\nint result;\n' for name, directive, *_ in cases}
    target = '--target=x86_64-linux-gnu'
    for name, directive, line, column, width in cases:
        (scope / name).write_text(sources[name])
        written_line = directive.splitlines()[line - 1]
        report = (f'{name}:{line}:{column + 1}: warning: {headline}\n'
                  f'  {line} | {written_line}\n    | {" " * column}^{"~" * (width - 1)}\nhelp: {repair}\n')
        for front in ('-E', '-fsyntax-only'):
            for execution in (env.cold, env.daemon):
                status, stdout, stderr = env.cxx([target, front, name], scope, execution)
                assert status == 0 and stderr.decode() == report, (front, status, stdout, stderr)
                status, _, stderr = env.cxx(['--trace-engine=json', target, front, name], scope, execution)
                records = [json.loads(row) for row in stderr.splitlines()]
                [result] = [record for record in records if 'exit_status' in record]
                assert status == result['exit_status'] == 0 and result['diagnostics'] == report, result
        status, colored = terminal(env, [target, '-fsyntax-only', name])
        assert status == 0 and b'\x1b[1;33mwarning' in colored and b'\x1b[1;32mhelp' in colored, colored
        assert re.sub(rb'\x1b\[[0-9;]*m', b'', colored).decode() == report, colored
        assert env.cxx([target, '-w', '-fsyntax-only', name], scope, env.cold) == (0, b'', b'')

        promoted = [target, '-Werror', '-fsyntax-only', name]
        expected_error = report.replace(': warning:', ': error:', 1)
        assert env.cxx(promoted, scope, env.daemon) == (1, b'', expected_error.encode())
        for execution, owner in ((env.cold, 'TuFront'), (env.daemon, 'Build')):
            status, stdout, stderr = env.cxx(['--trace-engine=json', *promoted], scope, execution)
            records = [json.loads(row) for row in stderr.splitlines()]
            [origin] = [event for event in records if event.get('error_here')]
            [result] = [record for record in records if 'exit_status' in record]
            assert status == 1 and not stdout and origin['kind'] == owner, (origin, result)
            assert origin['errors'] == result['diagnostics'] == expected_error, (origin, result)

            status, stdout, stderr = env.cxx(['--trace-engine=json', target, '-Werror', '-E', name], scope, execution)
            records = [json.loads(row) for row in stderr.splitlines()]
            [result] = [record for record in records if 'exit_status' in record]
            assert status == result['exit_status'] == 1 and b'int result;' in stdout, result
            [preprocess] = [record for record in records if record.get('error_here')]
            assert preprocess['kind'] == 'Preprocess' and preprocess['key'] == name, preprocess
            assert preprocess['errors'] == result['diagnostics'] == expected_error, (preprocess, result)

        # The editor reuses the last resident compile options for this file.
        assert env.cxx([target, '-fsyntax-only', name], scope, env.daemon) == (0, b'', report.encode())

    for name, directive, line, column, width in cases:
        underline = '^' + '~' * (width - 1)
        selected_headline = f'{name}:{line}:{column + 1}: error: {headline}'
        selected_caret = f'    | {" " * column}{underline}'
        written = directive.splitlines()[line - 1]

        def promoted_once_is_visible(out):
            pane = [row.partition('│')[2] for row in Tui.frame_of(out)]
            visible = [row.strip() for row in plain_lines(pane)]
            return (owner in visible and f'{line} | {written}' in visible
                    and any(f'\x1b[1;31m{selected_headline}\x1b[0m' in row for row in pane)
                    and any(f'\x1b[1;31m{selected_caret}\x1b[0m' in row for row in pane)
                    and any(f'\x1b[1;32mhelp: {repair}\x1b[0m' in row for row in pane))

        for front in ('-E', '-fsyntax-only'):
            owner = 'Preprocess' if front == '-E' else 'TuFront'
            for promoted in (False, True):
                flags = ['-Werror'] if promoted else []
                trace = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(42, 320),
                            command=['cxx', '--trace-engine=interactive', target, *flags, front, name])
                try:
                    assert trace.read_until(lambda out: b'the build has ended' in out, timeout=15)
                    if promoted:
                        trace.send(b'x')
                        assert trace.read_until(promoted_once_is_visible, timeout=15), plain_lines(trace.last_frame())
                finally:
                    trace.send(b'q')
                    status, cooked = trace.wait()
                    os.close(trace.fd)
                assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == int(promoted) and cooked, (status, cooked)
                # The final diagnostic is also printed on the restored terminal after the browser closes.
                _, restored, final_report = trace.out.rpartition(b'\x1b[?1049l')
                color, label = (b'\x1b[1;31m', b'error') if promoted else (b'\x1b[1;33m', b'warning')
                assert restored and color + label in final_report and color + underline.encode() in final_report, final_report
                assert b'\x1b[1;32mhelp' in final_report and repair.encode() in final_report, final_report

    editor = Editor(env, scope)
    try:
        for name, _, line, column, width in cases:
            unit = scope / name
            editor.open(unit, sources[name])
            published = editor.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics'
                                    and m['params']['uri'] == unit.as_uri() and m['params'].get('version') == 1,
                                    'ignored directive in the primary source file')
            [diagnostic] = published['params']['diagnostics']
            assert diagnostic['code'] == 'pp.pragma_once_in_main' and diagnostic['severity'] == 2, diagnostic
            assert diagnostic['range'] == {'start': {'line': line - 1, 'character': column},
                                           'end': {'line': line - 1, 'character': column + width}}, diagnostic
            assert headline in diagnostic['message'] and f'help: {repair}' in diagnostic['message'], diagnostic
            editor.change(unit, 'int result;\n', 2)
            assert editor.diagnostics(unit, 2, 'remove the ignored directive') == []
    finally:
        assert editor.finish() == 0

    (scope / 'guarded.cpp').write_text('#pragma once\nstruct Guarded {};\n')
    (scope / 'unity.cpp').write_text('#include "guarded.cpp"\n#include "guarded.cpp"\nGuarded guarded;\n')
    status, _, report = env.cxx([target, '-fsyntax-only', 'guarded.cpp'], scope, env.daemon)
    assert status == 0 and headline.encode() in report and repair.encode() in report, report
    assert env.cxx([target, '-Werror', '-fsyntax-only', 'unity.cpp'], scope, env.daemon) == (0, b'', b'')


def immediate_runtime_call_diagnostics(env):
    from trace_tui import Tui, plain_lines

    scope = env.scope.resolve()
    unit = scope / 'sensor.cpp'
    written = 'int read() { return encode(read_sensor()); }'
    source = ('int read_sensor() { return 41; }\n'
              'consteval int encode(int value) { return value + 1; }\n' + written + '\n')
    primary, enclosing = 'read_sensor()', 'encode(read_sensor())'
    cause = "call to runtime function 'read_sensor' prevents compile-time evaluation"
    context = "this immediate call to 'encode' must be evaluated at compile time"
    help_text = "pass a constant argument to 'encode', or use a function that can accept runtime input"
    args = ['--target=x86_64-linux-gnu', '-ffreestanding', '-fsyntax-only', unit.name]
    unit.write_text(source)
    (scope / 'compile_commands.json').write_text(json.dumps([
        {'directory': str(scope), 'file': unit.name, 'arguments': ['c++', *args]},
    ]))
    status, stdout, raw = env.cxx(args, scope, env.cold)
    assert status == 1 and not stdout and (status, stdout, raw) == env.cxx(args, scope, env.daemon), raw
    report = raw.decode()
    first, outer = written.index(primary), written.index(enclosing)
    primary_mark, enclosing_mark = '^' + '~' * (len(primary) - 1), '^' + '~' * (len(enclosing) - 1)
    assert report.startswith(f'{unit.name}:3:{first + 1}: error: {cause}\n'), report
    assert f'{unit.name}:3:{outer + 1}: note: {context}\n' in report, report
    assert f'  3 | {written}\n    | {" " * first}{primary_mark}\n' in report, report
    assert f'  3 | {written}\n    | {" " * outer}{enclosing_mark}\n' in report, report
    assert f'help: {help_text}\n' in report and '/expr.const)' in report, report
    status, ansi = terminal(env, args)
    assert status == 1 and re.sub(rb'\x1b\[[0-9;]*m', b'', ansi) == raw, ansi
    assert b'\x1b[1;31m' + primary_mark.encode() in ansi and b'\x1b[1;36m' + enclosing_mark.encode() in ansi, ansi
    assert b'\x1b[1;32mhelp' in ansi, ansi

    for execution, owner, outcome in ((env.cold, 'TuFront', 'executed'), (env.daemon, 'Build', 'reused')):
        status, stdout, results = env.cxx(['--trace-engine=json', *args], scope, execution)
        events = [json.loads(line) for line in results.splitlines()]
        [origin] = [entry for entry in events if entry.get('error_here')]
        [final] = [entry for entry in events if 'exit_status' in entry]
        assert status == final['exit_status'] == 1 and not stdout, results
        assert origin['kind'] == owner and origin['outcome'] == outcome, origin
        assert origin['errors'] == final['diagnostics'] == report, (origin, final)

    view = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(42, 400),
               command=['cxx', '--trace-engine=interactive', *args])

    def selected_runtime_call(output):
        pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
        rows = [row.strip() for row in plain_lines(pane)]
        return ('TuFront' in rows
                and any(cause in row and '\x1b[1;31m' in row for row in pane)
                and any(context in row and '\x1b[1;36m' in row for row in pane)
                and any(help_text in row and '\x1b[1;32m' in row for row in pane)
                and any(marker == f'| {" " * first}{primary_mark}' and '\x1b[1;31m' in row
                        for marker, row in zip(rows, pane))
                and any(marker == f'| {" " * outer}{enclosing_mark}' and '\x1b[1;36m' in row
                        for marker, row in zip(rows, pane)))

    try:
        assert view.read_until(lambda out: b'the build has ended' in out, timeout=15)
        view.send(b'x')
        assert view.read_until(selected_runtime_call, timeout=15), plain_lines(view.last_frame())
    finally:
        view.send(b'q')
        state, cooked = view.wait()
        os.close(view.fd)
    assert os.WIFEXITED(state) and os.WEXITSTATUS(state) == 1 and cooked, (state, cooked)

    runtime = source.replace('consteval int encode', 'constexpr int encode')
    constant = source.replace(enclosing, 'encode(41)') + 'static_assert(encode(41) == 42);\n'
    editor = Editor(env, scope)
    try:
        def editor_report(version, line):
            published = editor.wait(lambda item: item.get('method') == 'textDocument/publishDiagnostics'
                                    and item['params']['uri'] == unit.as_uri()
                                    and item['params'].get('version') == version, 'runtime call in immediate invocation')
            [diagnostic] = published['params']['diagnostics']
            assert diagnostic['code'] == 'constant.not_constant' and cause in diagnostic['message'], diagnostic
            assert help_text in diagnostic['message'] and diagnostic['codeDescription']['href'].endswith('/expr.const'), diagnostic
            assert diagnostic['range'] == ownership_source_range(line, first, primary), diagnostic
            [related] = diagnostic['relatedInformation']
            assert related == {'message': context, 'location': {
                'uri': unit.as_uri(), 'range': ownership_source_range(line, outer, enclosing),
            }}, diagnostic

        editor.open(unit, source)
        editor_report(1, 2)
        editor.change(unit, '\n' + source, 2)
        editor_report(2, 3)
        for version, repaired in enumerate((runtime, constant), 3):
            editor.change(unit, repaired, version)
            assert editor.diagnostics(unit, version, 'valid immediate or runtime call') == []
            unit.write_text(repaired)
            assert env.cxx(args, scope, env.cold) == env.cxx(args, scope, env.daemon) == (0, b'', b'')
    finally:
        assert editor.finish() == 0

    def check_variant_terminal(report, name, outer_call, line, written):
        first = written.index(primary)
        outer = written.index(outer_call)
        outer_mark = '^' + '~' * (len(outer_call) - 1)
        headline = f'{unit.name}:{line}:{first + 1}: error: {cause}\n'
        note = (f"{unit.name}:{line}:{outer + 1}: note: this immediate call to '{name}' "
                "must be evaluated at compile time\n")
        help_line = f"help: pass a constant argument to '{name}', or use a function that can accept runtime input"
        assert report.startswith(headline.encode()) and note.encode() in report and help_line.encode() in report, report
        assert f'  {line} | {written}\n    | {" " * first}{primary_mark}\n'.encode() in report, report
        assert f'  {line} | {written}\n    | {" " * outer}{outer_mark}\n'.encode() in report, report
        status, styled = terminal(env, args)
        assert status == 1 and b'\x1b[1;31m' + primary_mark.encode() in styled, styled
        assert b'\x1b[1;36m' + outer_mark.encode() in styled and b'\x1b[1;32mhelp' in styled, styled
        assert re.sub(rb'\x1b\[[0-9;]*m', b'', styled) == report, styled

    unit.write_text(source.replace(written, 'int read(int value) { return encode(value); }'))
    status, stdout, fallback = env.cxx(args, scope, env.cold)
    assert status == 1 and not stdout and b'not a constant expression' in fallback, fallback
    assert cause.encode() not in fallback, fallback

    with_default = source.replace('encode(int value)', 'encode(int value = read_sensor())')
    unit.write_text(with_default.replace(enclosing, 'encode()'))
    status, stdout, fallback = env.cxx(args, scope, env.cold)
    assert status == 1 and not stdout and b'not a constant expression' in fallback, fallback
    assert cause.encode() not in fallback, fallback
    unit.write_text(with_default)
    status, stdout, explicit = env.cxx(args, scope, env.cold)
    assert status == 1 and not stdout, explicit
    check_variant_terminal(explicit, 'encode', enclosing, 3, written)

    escalated = ('consteval int inner(int x) { return x; }\n'
                 'template<class T> constexpr int wrap(T x) { return inner(x); }\n'
                 'int read_sensor() { return 41; }\n'
                 'int read() { return wrap(read_sensor()); }\n')
    unit.write_text(escalated)
    status, stdout, report = env.cxx(args, scope, env.cold)
    assert status == 1 and not stdout, report
    check_variant_terminal(report, 'wrap', 'wrap(read_sensor())', 4, escalated.splitlines()[-1])
    unit.write_text(escalated.replace('wrap(read_sensor())', 'wrap(41)') + 'static_assert(wrap(41) == 41);\n')
    assert env.cxx(args, scope, env.cold) == (0, b'', b'')


def openmp_ignored_suffix_diagnostics(env):
    from trace_tui import Tui, plain_lines

    class Sample(NamedTuple):
        directive_name: str
        filename: str
        prefix: str
        written: str
        highlighted: str
        fixed: str

    scope = env.scope.resolve()
    before, after = 'void run(int suffix) noexcept {\n', '  {}\n}\n'
    mode = ['--target=x86_64-linux-gnu', '-ffreestanding', '-fsyntax-only', '-fopenmp=experimental', '-fcompat=clang']
    cases = (
        ('flush', '#pragma omp flush seq_cst', '(suffix)'),
        ('taskyield', '#pragma omp taskyield', '(undeclared_name)'),
        ('assume', '#pragma omp assume no_openmp', '(suffix)'),
    )
    samples = []
    for name, prefix, ignored in cases:
        samples.append(Sample(name, f'{name}-suffix.cpp', before, prefix + ignored, ignored,
                              before + prefix + '\n' + after))
        content = prefix.removeprefix('#pragma ')
        operator = f'  _Pragma("{content}{ignored}")'
        fixed_operator = f'  _Pragma("{content}")'
        samples.append(Sample(name, f'{name}-operator-suffix.cpp', before, operator, '_Pragma',
                              before + fixed_operator + '\n' + after))
        macro = f'{name.upper()}_EXTRA'
        definition = f'#define {macro} _Pragma("{content}{ignored}")\n'
        fixed_definition = f'#define {macro} _Pragma("{content}")\n'
        invocation = f'  {macro}'
        samples.append(Sample(name, f'{name}-macro-suffix.cpp', definition + before, invocation, macro,
                              fixed_definition + before + invocation + '\n' + after))
        argument = ignored[1:-1]
        function_invocation = f'{macro}({argument})'
        function_definition = f'#define {macro}(ignored) _Pragma("{content}{ignored}")\n'
        fixed_function = f'#define {macro}(ignored) _Pragma("{content}")\n'
        samples.append(Sample(name, f'{name}-function-macro-suffix.cpp', function_definition + before,
                              f'  {function_invocation}', function_invocation,
                              fixed_function + before + f'  {function_invocation}\n' + after))

        operand = f'{name.upper()}_OPERAND'
        candidates = (
            ('object', f'#define {operand} {ignored}\n', operand),
            ('function', f'#define {operand}(arg) (arg)\n', f'{operand}({argument})'),
            ('mixed', f'#define {operand} {argument}\n', f'({operand})'),
        )
        for form, definition, expanded_operand in candidates:
            samples.append(Sample(name, f'{name}-{form}-operand-suffix.cpp', definition + before,
                                  f'{prefix} {expanded_operand}', expanded_operand,
                                  definition + before + prefix + '\n' + after))
    repair = 'remove the ignored tokens from the directive'
    (scope / 'compile_commands.json').write_text(json.dumps([
        {'directory': str(scope), 'file': sample.filename, 'arguments': ['c++', *mode, sample.filename]}
        for sample in samples
    ]))
    editor = Editor(env, scope)
    try:
        for sample in samples:
            unit = scope / sample.filename
            source = sample.prefix + sample.written + '\n' + after
            unit.write_text(source)
            flags = [*mode, unit.name]
            cause = f"extra tokens at the end of '#pragma omp {sample.directive_name}' are ignored"
            line = sample.prefix.count('\n')
            column = sample.written.index(sample.highlighted)
            caret = '^' + '~' * (len(sample.highlighted) - 1)
            warning = (f'{unit.name}:{line + 1}:{column + 1}: warning: {cause}\n'
                       f'  {line + 1} | {sample.written}\n    | {" " * column}{caret}\n'
                       f'help: {repair}\n')
            promoted = ['-Werror', *flags]
            error = warning.replace(': warning:', ': error:', 1)
            for execution, owner, outcome in ((env.cold, 'TuFront', 'executed'), (env.daemon, 'TuFront', 'executed'),
                                              (env.daemon, 'Build', 'reused')):
                status, stdout, trace = env.cxx(['--trace-engine=json', *promoted], scope, execution)
                events = [json.loads(payload) for payload in trace.splitlines()]
                [origin] = [entry for entry in events if entry.get('error_here')]
                [final] = [entry for entry in events if 'exit_status' in entry]
                assert status == 1 and not stdout and origin['kind'] == owner and origin['outcome'] == outcome, trace
                assert origin['errors'] == final['diagnostics'] == error, (origin, final)

            expected = (0, b'', warning.encode())
            cold = env.cxx(flags, scope, env.cold)
            assert cold == env.cxx(flags, scope, env.daemon) == expected, (cold, expected)
            assert env.cxx(['-w', *flags], scope, env.cold) == (0, b'', b'')
            for execution in (env.cold, env.daemon):
                status, stdout, trace = env.cxx(['--trace-engine=json', *flags], scope, execution)
                events = [json.loads(payload) for payload in trace.splitlines()]
                [final] = [entry for entry in events if 'exit_status' in entry]
                assert status == final['exit_status'] == 0 and not stdout, final
                assert final['diagnostics'] == warning and not any(entry.get('error_here') for entry in events), final

            status, styled = terminal(env, flags)
            assert status == 0 and b'\x1b[1;33mwarning' in styled and b'\x1b[1;33m' + caret.encode() in styled, styled
            assert b'\x1b[1;32mhelp' in styled and re.sub(rb'\x1b\[[0-9;]*m', b'', styled).decode() == warning, styled

            view = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(38, 340),
                       command=['cxx', '--trace-engine=interactive', *promoted])

            def selected_ignored_suffix(output):
                pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
                rows = [row.strip() for row in plain_lines(pane)]
                exact_span = any(excerpt == f'{line + 1} | {sample.written}' and marker == f'| {" " * column}{caret}'
                                 and '\x1b[1;31m' in styled_marker
                                 for excerpt, marker, styled_marker in zip(rows, rows[1:], pane[1:]))
                return ('TuFront' in rows and any(cause in row and '\x1b[1;31m' in row for row in pane)
                        and exact_span
                        and any(repair in row and '\x1b[1;32m' in row for row in pane))

            try:
                assert view.read_until(lambda out: b'the build has ended' in out, timeout=15)
                view.send(b'x')
                assert view.read_until(selected_ignored_suffix, timeout=15), plain_lines(view.last_frame())
            finally:
                view.send(b'q')
                state, cooked = view.wait()
                os.close(view.fd)
            assert os.WIFEXITED(state) and os.WEXITSTATUS(state) == 1 and cooked, (state, cooked)

            def verify_editor_range(version, line, start):
                notification = editor.wait(lambda item: item.get('method') == 'textDocument/publishDiagnostics'
                                           and item['params']['uri'] == unit.as_uri() and item['params'].get('version') == version,
                                           'OpenMP compatibility warning on the ignored suffix')
                [diagnostic] = notification['params']['diagnostics']
                assert diagnostic['severity'] == 2 and diagnostic['code'] == 'openmp.ignored_suffix', diagnostic
                assert diagnostic['range'] == ownership_source_range(line, start, sample.highlighted), diagnostic
                assert cause in diagnostic['message'] and repair in diagnostic['message'], diagnostic

            # LSP uses the most recent resident compile arguments for this file.
            assert env.cxx(flags, scope, env.daemon) == expected
            editor.open(unit, source)
            verify_editor_range(1, line, column)
            editor.change(unit, sample.prefix + '\n  ' + sample.written + '\n' + after, 2)
            verify_editor_range(2, line + 1, column + 2)
            editor.change(unit, sample.fixed, 3)
            assert editor.diagnostics(unit, 3, 'the ignored suffix was removed') == []
            unit.write_text(sample.fixed)
            assert env.cxx(promoted, scope, env.cold) == (0, b'', b'')
    finally:
        assert editor.finish() == 0


def openmp_aligned_diagnostics(env):
    from trace_tui import Tui, plain_lines

    class Case(NamedTuple):
        name: str
        directive: str
        highlight: str
        code: str
        cause: str
        help: str
        repaired: str

    type_cause = "'scalar' has type 'int'. OpenMP 'aligned' requires a pointer or array"
    type_help = 'name an aligned array or a pointer to aligned data'
    value_cause = "YCXX expects a positive decimal integer literal after ':' in OpenMP 'aligned'"
    value_help = 'write the intended alignment in bytes as a decimal integer from 1 to 2147483647'
    first_note = "the first alignment for 'data' is here"
    reference = 'https://www.openmp.org/spec-html/6.1/openmpse80.html#aligned-clause'
    cases = (
        Case('aligned-scalar', '#pragma omp simd aligned(scalar:64)', 'scalar', 'item_type',
             type_cause, type_help, '#pragma omp simd aligned(data:64)'),
        Case('aligned-repeat', '#pragma omp parallel for simd aligned(data:64) aligned(data:32)', 'data', 'repeat',
             "'data' appears more than once in OpenMP 'aligned' clauses",
             "keep one 'aligned' item for this variable", '#pragma omp parallel for simd aligned(data:64)'),
        Case('aligned-zero', '#pragma omp simd aligned(data:0)', '0', 'value',
             value_cause, value_help, '#pragma omp simd aligned(data:64)'),
        Case('aligned-too-large', '#pragma omp simd aligned(data:2147483648)', '2147483648', 'value',
             value_cause, value_help, '#pragma omp simd aligned(data:64)'),
        Case('aligned-no-value', '#pragma omp simd aligned(data:)', ':', 'value',
             value_cause, value_help, '#pragma omp simd aligned(data:64)'),
        Case('aligned-expression', '#pragma omp simd aligned(data:32 * (1 + 1))', '32 * (1 + 1)', 'value',
             value_cause, value_help, '#pragma omp simd aligned(data:64)'),
        Case('aligned-combined-expression', '#pragma omp parallel for simd aligned(data:(64))', '(64)', 'value',
             value_cause, value_help, '#pragma omp parallel for simd aligned(data:64)'),
        Case('aligned-pragma', '  _Pragma("omp simd aligned(scalar:64)")', '_Pragma', 'item_type',
             type_cause, type_help, '  _Pragma("omp simd aligned(data:64)")'),
    )
    scope = env.scope.resolve()
    mode = ['--target=x86_64-pc-linux-gnu', '-ffreestanding', '-fsyntax-only', '-fopenmp=experimental']
    prefix = 'void run(int* data, int scalar) noexcept {\n'
    suffix = '  for (int i = 0; i < 5; ++i) data[i]++;\n}\n'
    (scope / 'compile_commands.json').write_text(json.dumps([
        {'directory': str(scope), 'file': case.name + '.cpp', 'arguments': ['c++', *mode, case.name + '.cpp']}
        for case in cases
    ]))
    editor = Editor(env, scope)
    try:
        for case in cases:
            unit = scope / (case.name + '.cpp')
            source = prefix + case.directive + '\n' + suffix
            unit.write_text(source)
            flags = [*mode, unit.name]
            column = case.directive.rindex(case.highlight)
            primary = '^' + '~' * (len(case.highlight) - 1)
            previous = case.directive.index(case.highlight)
            repeated = case.code == 'repeat'
            status, stdout, raw = env.cxx(flags, scope, env.cold)
            assert status == 1 and not stdout and (status, stdout, raw) == env.cxx(flags, scope, env.daemon), raw
            report = raw.decode()
            assert report.count(': error:') == 1 and report.startswith(f'{unit.name}:2:{column + 1}: error: {case.cause}\n'), report
            assert f'  2 | {case.directive}\n    | {" " * column}{primary}\n' in report, report
            assert f'help: {case.help}\n' in report and f'see: {reference}\n' in report, report
            if repeated:
                assert f'{unit.name}:2:{previous + 1}: note: {first_note}\n' in report, report
                assert f'  2 | {case.directive}\n    | {" " * previous}{primary}\n' in report, report

            for execution, owner, outcome in ((env.cold, 'TuFront', 'executed'), (env.daemon, 'Build', 'reused')):
                status, stdout, trace = env.cxx(['--trace-engine=json', *flags], scope, execution)
                events = [json.loads(payload) for payload in trace.splitlines()]
                [origin] = [entry for entry in events if entry.get('error_here')]
                [final] = [entry for entry in events if 'exit_status' in entry]
                assert status == final['exit_status'] == 1 and not stdout, (origin, final)
                assert origin['kind'] == owner and origin['outcome'] == outcome, origin
                assert origin['errors'] == final['diagnostics'] == report, (origin, final)

            status, styled = terminal(env, flags)
            assert status == 1 and b'\x1b[1;31merror' in styled and b'\x1b[1;31m' + primary.encode() in styled, styled
            assert b'\x1b[1;32mhelp' in styled and re.sub(rb'\x1b\[[0-9;]*m', b'', styled) == raw, styled
            if repeated:
                assert b'\x1b[1;36mnote' in styled and b'\x1b[1;36m' + primary.encode() in styled, styled

            view = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(40, 340),
                       command=['cxx', '--trace-engine=interactive', *flags])

            def selected_alignment(output):
                pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
                rows = [row.strip() for row in plain_lines(pane)]

                def has_marker(at, color):
                    return any(excerpt == f'2 | {case.directive}' and marker == f'| {" " * at}{primary}'
                               and color in styled for excerpt, marker, styled in zip(rows, rows[1:], pane[1:]))

                return ('TuFront' in rows and any(case.cause in row and '\x1b[1;31m' in row for row in pane)
                        and any(case.help in row and '\x1b[1;32m' in row for row in pane)
                        and has_marker(column, '\x1b[1;31m')
                        and (not repeated or (has_marker(previous, '\x1b[1;36m')
                                              and any(first_note in row and '\x1b[1;36m' in row for row in pane))))

            try:
                assert view.read_until(lambda output: b'the build has ended' in output, timeout=15)
                view.send(b'x')
                assert view.read_until(selected_alignment, timeout=15), plain_lines(view.last_frame())
            finally:
                view.send(b'q')
                state, cooked = view.wait()
                os.close(view.fd)
            assert os.WIFEXITED(state) and os.WEXITSTATUS(state) == 1 and cooked, (state, cooked)

            def verify_editor(version, line, indent):
                published = editor.wait(lambda item: item.get('method') == 'textDocument/publishDiagnostics'
                                        and item['params']['uri'] == unit.as_uri()
                                        and item['params'].get('version') == version, case.name)
                [finding] = published['params']['diagnostics']
                assert finding['code'] == f'openmp.aligned.{case.code}' and finding['severity'] == 1, finding
                assert finding['codeDescription'] == {'href': reference}, finding
                assert finding['range'] == ownership_source_range(line, column + indent, case.highlight), finding
                assert case.cause in finding['message'] and case.help in finding['message'], finding
                if repeated:
                    [related] = finding['relatedInformation']
                    assert related['message'] == first_note and related['location'] == {
                        'uri': unit.as_uri(), 'range': ownership_source_range(line, previous + indent, case.highlight),
                    }, finding

            editor.open(unit, source)
            verify_editor(1, 1, 0)
            editor.change(unit, prefix + '\n  ' + case.directive + '\n' + suffix, 2)
            verify_editor(2, 2, 2)
            repaired = prefix + case.repaired + '\n' + suffix
            editor.change(unit, repaired, 3)
            assert editor.diagnostics(unit, 3, f'repair {case.name}') == []
            unit.write_text(repaired)
            assert env.cxx(flags, scope, env.cold) == env.cxx(flags, scope, env.daemon) == (0, b'', b'')
    finally:
        assert editor.finish() == 0


def conflicting_namespace_declarations(env):
    from trace_tui import Tui, plain_lines

    class Case(NamedTuple):
        name: str
        identifier: str
        earlier: str
        written: str
        repaired: str
        code: str
        clause: str
        cause: str

    cases = (
        Case('conflicting-object', 'count', 'extern int count;', 'extern double count;', 'extern int count;',
             'sema.conflicting_object_type', 'basic.link',
             "'count' has type 'double' here and type 'int' in its earlier declaration"),
        Case('conflicting-qualified', 'value', 'namespace A { struct S {}; }\nnamespace B { struct S {}; }\nextern A::S value;',
             'extern B::S value;', 'extern A::S value;', 'sema.conflicting_object_type', 'basic.link',
             "'value' has type 'B::S' here and type 'A::S' in its earlier declaration"),
        Case('conflicting-qualified-pointer', 'value',
             'namespace A { struct S {}; }\nnamespace B { struct S {}; }\nextern A::S *value;',
             'extern B::S *value;', 'extern A::S *value;', 'sema.conflicting_object_type', 'basic.link',
             "'value' has type 'B::S *' here and type 'A::S *' in its earlier declaration"),
        Case('conflicting-specialization', 'value', 'template<int N> struct Buffer {};\nextern Buffer<1> value;',
             'extern Buffer<2> value;', 'extern Buffer<1> value;', 'sema.conflicting_object_type', 'basic.link',
             "'value' has a different type from its earlier declaration"),
        Case('conflicting-array', 'count', 'extern int count[], count[2];',
             'extern int count[3];', 'extern int count[2];', 'sema.conflicting_object_type', 'basic.link',
             "'count' has type"),
        Case('conflicting-return', 'status', 'int status();', 'double status();', 'int status();',
             'sema.conflicting_function_return', 'over.load',
             "'status' returns 'double' here and 'int' in its earlier declaration"),
        Case('conflicting-qualified-return', 'reading', 'namespace metrics { int reading(); }',
             'long metrics::reading() { return 42; }', 'int metrics::reading() { return 42; }',
             'sema.conflicting_function_return', 'over.load',
             "'reading' returns 'long' here and 'int' in its earlier declaration"),
        Case('conflicting-alias', 'Count', 'using Count = int;', 'using Count = double;', 'using Count = int;',
             'sema.conflicting_alias_type', 'dcl.typedef',
             "'Count' aliases 'double' here and 'int' in its earlier declaration"),
    )
    scope = env.scope.resolve()
    options = ['-ffreestanding', '-fsyntax-only']
    (scope / 'compile_commands.json').write_text(json.dumps([
        {'directory': str(scope), 'file': f'{case.name}.cpp', 'arguments': ['c++', *options, f'{case.name}.cpp']}
        for case in cases
    ]))
    editor = Editor(env, scope)
    try:
        for case in cases:
            header = scope / f'{case.name}.hpp'
            unit = scope / f'{case.name}.cpp'
            including = f'#include "{header.name}"\n'
            source = including + case.written + '\n'
            header.write_text(case.earlier + '\n')
            unit.write_text(source)
            args = [*options, unit.name]
            line = len(case.earlier.splitlines())
            previous = case.earlier.splitlines()[-1]
            first = previous.rindex(case.identifier)
            column = case.written.index(case.identifier)
            width = len(case.identifier)
            cause = f'{unit.name}:2:{column + 1}: error: {case.cause}'
            note = f'{header.name}:{line}:{first + 1}: note: the earlier declaration is here'
            status, stdout, raw = env.cxx(args, scope, env.cold)
            assert (status, stdout, raw) == env.cxx(args, scope, env.daemon) and status == 1 and not stdout, raw
            report = raw.decode()
            assert report.count(': error:') == 1 and report.startswith(cause), report
            assert note in report and previous in report and f'https://eel.is/c++draft/{case.clause}' in report, report
            assert f'| {" " * first}^{"~" * (width - 1)}' in report and 'help:' in report, report
            if case.name == 'conflicting-array':
                assert re.search(r"type 'int *\[3\]'", report) and re.search(r"type 'int *\[2\]'", report), report
            if case.name == 'conflicting-qualified-return':
                underline = '^' + '~' * (width - 1)
                assert f'  2 | {case.written}\n    | {" " * column}{underline}\n' in report, report
                assert 'help: use the same return type on both declarations of this function\n' in report, report

            status, styled = terminal(env, args)
            assert status == 1 and all(marker in styled for marker in (b'\x1b[1;31merror', b'\x1b[1;31m^',
                                                                        b'\x1b[1;36mnote', b'\x1b[1;36m^',
                                                                        b'\x1b[1;32mhelp')), styled
            assert re.sub(rb'\x1b\[[0-9;]*m', b'', styled) == raw, styled
            for execution, outcome in ((env.cold, 'executed'), (env.daemon, 'reused')):
                status, stdout, trace = env.cxx(['--trace-engine=json', *args], scope, execution)
                events = [json.loads(payload) for payload in trace.splitlines()]
                [origin] = [entry for entry in events if entry.get('error_here')]
                [final] = [entry for entry in events if 'exit_status' in entry]
                assert status == 1 and not stdout and origin['outcome'] == outcome, (origin, final)
                assert origin['errors'] == final['diagnostics'] == report, (origin, final)

            editor.open(unit, source)
            published = editor.wait(lambda item: item.get('method') == 'textDocument/publishDiagnostics'
                                    and item['params']['uri'] == unit.as_uri() and item['params'].get('version') == 1,
                                    case.name)
            [diagnostic] = published['params']['diagnostics']
            assert diagnostic['code'] == case.code and case.cause in diagnostic['message'], diagnostic
            assert diagnostic['range'] == ownership_source_range(1, column, case.identifier), diagnostic
            [related] = diagnostic['relatedInformation']
            assert related['message'] == 'the earlier declaration is here' and related['location'] == {
                'uri': header.as_uri(), 'range': ownership_source_range(line - 1, first, case.identifier),
            }, diagnostic

            if case.name in ('conflicting-object', 'conflicting-return', 'conflicting-qualified-return', 'conflicting-alias'):
                view = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(43, 340),
                           command=['cxx', '--trace-engine=interactive', *args])

                def selected(output):
                    pane = [row.partition('│')[2] for row in Tui.frame_of(output)]
                    rows = list(zip(plain_lines(pane), pane))
                    plain = [text.strip() for text, _ in rows]
                    underline = f'^{"~" * (width - 1)}'
                    return ('TuFront' in plain
                            and any(cause in text and '\x1b[1;31m' in styled for text, styled in rows)
                            and any(note in text and '\x1b[1;36m' in styled for text, styled in rows)
                            and any('help:' in text and '\x1b[1;32m' in styled for text, styled in rows)
                            and any(plain[i:i + 2] == [f'{line} | {previous}', f'| {" " * first}{underline}']
                                    and '\x1b[1;36m' in pane[i + 1] for i in range(len(pane) - 1)))

                try:
                    assert view.read_until(lambda out: b'the build has ended' in out, timeout=15), plain_lines(view.last_frame())
                    view.send(b'x')
                    assert view.read_until(selected, timeout=15), plain_lines(view.last_frame())
                finally:
                    view.send(b'q')
                    state, cooked = view.wait()
                    os.close(view.fd)
                assert os.WIFEXITED(state) and os.WEXITSTATUS(state) == 1 and cooked, (state, cooked)

            repaired = including + case.repaired + '\n'
            editor.change(unit, repaired, 2)
            assert editor.diagnostics(unit, 2, f'repair {case.name}') == []
            unit.write_text(repaired)
            assert env.cxx(args, scope, env.cold) == env.cxx(args, scope, env.daemon) == (0, b'', b'')

        control = scope / 'qualified-return-controls.cpp'
        for text, spelling in (
            ('namespace metrics { int reading(); }\nlong metrics::reading(double);\n', 'reading'),
            ('namespace metrics { int reading(); }\nlong metrics::missing();\n', 'missing'),
            ('namespace outside { int reading(); }\nnamespace metrics { using outside::reading; }\n'
             'long metrics::reading();\n', 'reading'),
            ('namespace metrics { inline namespace A { int reading(); } '
             'inline namespace B { double reading(); } }\nlong metrics::reading();\n', 'reading'),
        ):
            control.write_text(text)
            status, output, report = env.cxx([*options, control.name], scope, env.cold)
            assert status == 1 and not output and f"no member named '{spelling}' in the namespace".encode() in report, report
            assert b'returns' not in report and b'the earlier declaration is here' not in report, report

        control.write_text('namespace metrics { int reading(int); long reading(double); }\n'
                           'long metrics::reading(double) { return 42; }\n')
        assert env.cxx([*options, control.name], scope, env.cold) == (0, b'', b'')
    finally:
        assert editor.finish() == 0


def policy_verified_effect_definition(env):
    from trace_tui import Tui, plain_lines

    scope = env.scope.resolve()
    header = scope / 'bounded.hpp'
    unit = scope / 'caller.cpp'
    prefix = ('#include <ycxx/effects.hpp>\nnamespace fx = ycxx::effects;\nstruct Send;\n'
              'using One = fx::set<fx::at_most<Send, 1>>;\n'
              '[[=fx::trusted_contract<One>{}]] int transmit(int) noexcept;\n'
              '[[=fx::contract<One>{}]] int send(int) noexcept;\n')
    body = 'int send(int n) noexcept { return transmit(n); }\n'
    caller = ('#include "bounded.hpp"\n[[=fx::contract<One>{}]] int run(int n) noexcept {\n'
              '  return send(n);\n}\n')
    guide = 'https://ycxx.org/guides/editors/#resolve-checked-link-effect-conflicts'
    args = ['-fcheck-policies', '-I', str(POLICIES_INCLUDE), '-fsyntax-only', unit.name]
    (scope / 'compile_commands.json').write_text(json.dumps([{
        'directory': str(scope), 'file': unit.name, 'arguments': ['c++', *args],
    }]))
    inline = 'inline ' + body
    header.write_text(prefix)
    for name, contents, reason, advice in (
        ('missing', caller, 'the checked inputs have no supported definition',
         'if its definition is in another source file, include that file in the checked invocation'),
        ('inline', caller + inline, 'its externally linked definition is inline',
         "keep the effect contract on the declaration and provide one non-inline definition in a checked source file. "
         "Remove any written 'inline' specifier"),
    ):
        unit.write_text(contents)
        cause = f"cannot verify the effect contract for 'send' because {reason}"
        status, stdout, raw = env.cxx(args, scope, env.cold)
        assert status == 1 and not stdout and cause.encode() in raw and guide.encode() in raw, raw
        assert advice.encode() in raw and b'bounded.hpp:6:3: error:' in raw, raw
        if name == 'inline':
            assert b'caller.cpp:5:12: note: the inline definition is here' in raw and b'    |            ^~~~\n' in raw, raw
        else:
            assert b'the inline definition is here' not in raw, raw

        status, styled = terminal(env, args)
        assert status == 1 and b'\x1b[1;31merror' in styled and b'\x1b[1;32mhelp' in styled, styled
        assert re.sub(rb'\x1b\[[0-9;]*m', b'', styled) == raw, styled
        for execution, outcome in ((env.cold, 'executed'), (env.daemon, 'reused')):
            assert env.cxx(args, scope, execution) == (1, b'', raw)
            status, stdout, stream = env.cxx(['--trace-engine=json', *args], scope, execution)
            records = [json.loads(line) for line in stream.splitlines()]
            [owner] = [record for record in records if record.get('error_here')]
            [final] = [record for record in records if 'exit_status' in record]
            assert status == 1 and not stdout and owner['kind'] == 'Build' and owner['outcome'] == outcome, records
            assert owner['errors'] == final['diagnostics'] == raw.decode(), records

        trace = Tui(env.ycxx, scope, dict(env.cold, TERM='xterm-256color', NO_COLOR=''), size=(44, 385),
                    command=['cxx', '--trace-engine=interactive', *args])

        def selected(output):
            pane = [line.partition('│')[2] for line in Tui.frame_of(output)]
            shown = [line.strip() for line in plain_lines(pane)]
            return ('Build' in shown
                    and any(cause in row and '\x1b[1;31m' in row for row in pane)
                    and any(advice in row and '\x1b[1;32m' in row for row in pane)
                    and (name == 'missing'
                         or any(shown[i:i + 2] == [f'5 | {inline.rstrip()}', '|            ^~~~']
                                and '\x1b[1;36m' in pane[i + 1] for i in range(len(pane) - 1))))

        try:
            assert trace.read_until(lambda out: b'the build has ended' in out, timeout=15)
            trace.send(b'x')
            assert trace.read_until(selected, timeout=15), plain_lines(trace.last_frame())
        finally:
            trace.send(b'q')
            status, cooked = trace.wait()
            os.close(trace.fd)
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 1 and cooked, (status, cooked)

    immediate = scope / 'consteval.cpp'
    immediate.write_text(prefix.rsplit('\n', 2)[0] + '\n'
                         '[[=fx::contract<One>{}]] consteval int immediate_send(int n) noexcept { return n; }\n')
    status, stdout, report = env.cxx([*args[:-1], immediate.name], scope, env.cold)
    assert status == 1 and not stdout and b"'immediate_send' because the checked inputs have no supported definition" in report, report

    provider = scope / 'provider.cpp'
    include = '#include "bounded.hpp"\n'
    unit.write_text(caller)
    assert env.cxx(args, scope, env.cold)[0] == 1
    for blanks in (0, 2):
        provider.write_text('\n' * blanks + include + inline)
        for execution in (env.cold, env.daemon):
            status, stdout, report = env.cxx([*args, provider.name], scope, execution)
            assert status == 1 and not stdout and b'its externally linked definition is inline' in report, report
            assert f'provider.cpp:{2 + blanks}:12: note: the inline definition is here'.encode() in report, report
            assert b'    |            ^~~~\n' in report, report
    provider.write_text(include + body)
    header.write_text(prefix.replace(']] int send(', ']] inline int send('))
    for execution in (env.cold, env.daemon):
        status, stdout, report = env.cxx([*args, provider.name], scope, execution)
        assert status == 1 and not stdout and b'its externally linked definition is inline' in report, report
        assert b'provider.cpp:2:5: note: the inline definition is here' in report, report
        assert b"Remove any written 'inline' specifier" in report, report
    header.write_text(prefix)
    for execution in (env.cold, env.daemon):
        assert env.cxx([*args, provider.name], scope, execution) == (0, b'', b'')

    unit.write_text(caller + inline)
    editor = Editor(env, scope)
    try:
        editor.open(header, prefix)
        editor.open(unit, caller)
        missing = editor.wait(lambda message: message.get('method') == 'textDocument/publishDiagnostics'
                              and message['params']['uri'] == header.as_uri()
                              and any('the checked inputs have no supported definition' in report['message']
                                      for report in message['params']['diagnostics']),
                              'the effect declaration needs a supported definition')
        [missing_diagnostic] = missing['params']['diagnostics']
        assert missing_diagnostic['code'] == 'policy.effect_definition'
        assert missing_diagnostic['codeDescription'] == {'href': guide}
        assert missing_diagnostic['range'] == ownership_source_range(5, 2, '='), missing_diagnostic
        assert 'include that file in the checked invocation' in missing_diagnostic['message'], missing_diagnostic
        assert not missing_diagnostic.get('relatedInformation'), missing_diagnostic

        editor.change(unit, caller + inline, 2)
        publication = editor.wait(lambda message: message.get('method') == 'textDocument/publishDiagnostics'
                                  and message['params']['uri'] == header.as_uri()
                                  and any('externally linked definition is inline' in report['message']
                                          for report in message['params']['diagnostics']),
                                  'the effect declaration points to an inline definition')
        [diagnostic] = publication['params']['diagnostics']
        assert diagnostic['code'] == 'policy.effect_definition'
        [definition] = diagnostic['relatedInformation']
        assert definition['message'] == 'the inline definition is here' and definition['location'] == {
            'uri': unit.as_uri(), 'range': ownership_source_range(4, 11, 'send'),
        }, diagnostic
        repaired = caller + body
        editor.change(unit, repaired, 3)
        editor.change(header, prefix + '\n', 2)
        assert editor.diagnostics(header, 2, 'single supported effect definition') == []
        unit.write_text(repaired)
        assert env.cxx(args, scope, env.cold) == env.cxx(args, scope, env.daemon) == (0, b'', b'')
    finally:
        assert editor.finish() == 0


def main():
    env = Env(os.path.abspath(sys.argv[1]))
    try:
        for name, source in (('number.hpp', HEADER), ('call.cpp', CALL), ('fallback.cpp', FALLBACK),
                             ('ambiguous.cpp', AMBIGUOUS), ('syntax.cpp', SYNTAX)):
            (env.scope / name).write_text(source, encoding='utf-8')
        if sys.argv[2:] == ['instantiations']:
            instantiation_paths(env)
        elif sys.argv[2:] == ['deduction-guides']:
            deduction_guide_reports(env)
        elif sys.argv[2:] == ['function-deduction']:
            function_deduction_reports(env)
        elif sys.argv[2:] == ['borrow-bindings']:
            policy_borrow_bindings(env)
        elif sys.argv[2:] == ['verified-effect-definitions']:
            policy_verified_effect_definition(env)
        elif sys.argv[2:] == ['resource-signatures']:
            policy_resource_signatures(env)
        elif sys.argv[2:] == ['conflicting-namespace-declarations']:
            conflicting_namespace_declarations(env)
        elif sys.argv[2:] == ['openmp-aligned']:
            openmp_aligned_diagnostics(env)
        elif sys.argv[2:] == ['constraint-comparisons']:
            evaluated_constraint_operands(env)
            policy_capability_rights(env)
            policy_capability_constraint_cases(env)
        elif sys.argv[2:] == ['immediate-runtime-call']:
            immediate_runtime_call_diagnostics(env)
        else:
            command_line(env)
            class_semicolon_trace(env)
            member_constraint_arguments(env)
            named_class_constraints(env)
            explicit_template_argument(env)
            template_template_arguments(env)
            driver_invocations(env)
            unreadable_link_inputs(env)
            archive_invocation(env)
            rewrite_invocation(env)
            editor_snapshot(env)
            instantiation_paths(env)
            editor_quick_fix(env)
            editor_policy_composition(env)
            policy_budget(env)
            policy_effect_call_contracts(env)
            policy_checked_link_effect_modes(env)
            policy_scoped_effect_handlers(env)
            policy_scoped_handler_restrictions(env)
            policy_ownership_control(env)
            policy_borrow_bindings(env)
            policy_ownership_exit(env)
            policy_variant_selection(env)
            policy_resource_signatures(env)
            editor_multicharacter_literal(env)
            floating_literal_reports(env)
            floating_preprocessor_reports(env)
            policy_budget_missing_limit(env)
            policy_verified_effect_definition(env)
            policy_runtime_budget_constraint(env)
            policy_runtime_mode_reports(env)
            portable_variant_transfer_reports(env)
            immediate_runtime_call_diagnostics(env)
            primary_once_warning(env)
            openmp_aligned_diagnostics(env)
            openmp_ignored_suffix_diagnostics(env)
            evaluated_constraint_operands(env)
            policy_capability_rights(env)
            policy_capability_constraint_cases(env)
            conflicting_namespace_declarations(env)
    finally:
        env.close()


if __name__ == '__main__':
    main()

"""Immediate evaluation reports the failed call and the operation that caused it."""
import json
import os
import sys

from process import Env


HEADER = 'consteval int quotient(int x) { return 32 / x; }\n'
SOURCE = '#include "quotient.hpp"\nint value = quotient(0);\n'
FLAGS = ['-ffreestanding', '-fsyntax-only', 'constant.cpp']


def main():
    env = Env(os.path.abspath(sys.argv[1]))
    try:
        header = env.scope / 'quotient.hpp'
        unit = env.scope / 'constant.cpp'
        unit.write_text(SOURCE)

        for line in (1, 3):
            header.write_text('\n' * (line - 1) + HEADER)
            cold = env.cxx(FLAGS, env.scope, env.cold)
            warm = env.cxx(FLAGS, env.scope, env.daemon)
            assert cold == warm and cold[0] == 1, (cold, warm)
            report = cold[2].decode()
            assert 'not a constant expression: division by zero' in report, report
            assert 'quotient(0)' in report and '^~~~~~~~~~~' in report, report
            assert f'quotient.hpp:{line}:' in report and 'constant evaluation failed here' in report, report
            assert 'return 32 / x;' in report and '[expr.const]' in report, report

        trace = env.cxx(['--trace-engine=json', *FLAGS], env.scope, env.cold)
        events = [json.loads(line) for line in trace[2].splitlines()]
        assert any(event.get('kind') == 'TuFront' and
                   'constant evaluation failed here' in event.get('errors', '') for event in events), events

        unit.write_text(SOURCE.replace('quotient(0)', 'quotient(2)'))
        assert env.cxx(FLAGS, env.scope, env.daemon) == (0, b'', b'')
    finally:
        env.close()


if __name__ == '__main__':
    main()

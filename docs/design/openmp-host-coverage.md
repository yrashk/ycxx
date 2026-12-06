# OpenMP 6.1 host coverage

The baseline is the [OpenMP 6.1 specification](https://www.openmp.org/spec-html/6.1/openmp.html).
[#2723](https://github.com/yrashk/ycxx/issues/2723) tracks host conformance, including
implementation-defined behavior and tooling. The experimental mode currently targets hosted
x86-64 Linux. The target milestone tracks device constructs, mapping, execution and fallback.
[#2724](https://github.com/yrashk/ycxx/issues/2724) · [#2725](https://github.com/yrashk/ycxx/issues/2725) · [#2726](https://github.com/yrashk/ycxx/issues/2726)

| Requirement | Experimental host coverage | Evidence and tracking |
| --- | --- | --- |
| §5.1 Directive format | Expand `#pragma omp` and `_Pragma` operands. Include expanded operands in the function body identity. | [Preprocessing fixture](../../tests/own/openmp/pragma-expansion.pp.cpp) · [Resident clause edits](../../tests/daemon/openmp_cpu.py) |
| §6.4.1 Canonical loops | The initial combined loop uses an `int` induction variable, zero initialization, a strict upper bound and a unit increment. | [Static loop and visits](../../tests/own/openmp/static-reduction.run.cpp) · [Rejections](../../tests/own/openmp/loop-restrictions.reject.cpp) · [#2722](https://github.com/yrashk/ycxx/issues/2722) |
| Chapters 7 and 8. Storage and reductions | Capture enclosing shared variables through their addresses. Each loop participant has a private induction variable and one private integer addition accumulator. Combine partial results after joining. | [Named reduction checks](../../tests/own/openmp/static-reduction.run.cpp) · [#2722](https://github.com/yrashk/ycxx/issues/2722) |
| §7.3.1–7.3.2 Explicit data attributes | Accept named automatic objects in `shared` and unqualified `int` objects in `private` on standalone parallel regions. Preserve original shared object identity and give private variables independent storage. | [Shared and private identities](../../tests/own/openmp/data-clauses.run.cpp) · [Conflicts and malformed lists](../../tests/own/openmp/data-clauses.reject.cpp) · [#2753](https://github.com/yrashk/ycxx/issues/2753) |
| §18.1 Parallel regions | Support the combined loop and standalone `parallel` in an ordinary free function. Standalone regions accept compound, expression, iteration and selection statement bodies and a positive decimal `num_threads` literal. Form and join a POSIX thread team. | [Team queries and captures](../../tests/own/openmp/parallel-region.run.cpp) · [Unbraced statements](../../tests/own/openmp/structured-statements.run.cpp) · [Rejections](../../tests/own/openmp/parallel-region.reject.cpp) · [Physical workers and artifact parity](../../tests/daemon/openmp_cpu.py) · [#2739](https://github.com/yrashk/ycxx/issues/2739) · [#2755](https://github.com/yrashk/ycxx/issues/2755) |
| §6.3 Calls in structured blocks | Lower directly resolved calls to supported free functions using the native function ABI. | [Arguments, return values and shared writes](../../tests/own/openmp/ordinary-calls.run.cpp) · [Separate linking](../../tests/daemon/openmp_cpu.py) · [#2757](https://github.com/yrashk/ycxx/issues/2757) |
| Chapters 3 and 4. Team controls | Parse the numeric `OMP_NUM_THREADS` list and `OMP_MAX_ACTIVE_LEVELS`. Give each implicit task an independent copy of its inherited request and limit. Serialize nested entry when the active level reaches the limit. | [Nested execution and restoration](../../tests/own/openmp/parallel-nesting.run.cpp) · [Environment lists](../../tests/daemon/openmp_cpu.py) · [#2741](https://github.com/yrashk/ycxx/issues/2741) |
| §4.1.2, §4.1.4 and §18.1.1. Dynamic adjustment and contention-group limits | Read `OMP_DYNAMIC` and `OMP_THREAD_LIMIT`. Inherit the dynamic setting per task and cap dynamic teams by online processors. Reserve available workers within the contention group until team join. | [Named runtime checks](../../tests/own/openmp/team-dynamic.run.cpp) · [Overlapping nested teams and independent groups](../../tests/daemon/openmp_cpu.py) · [#2747](https://github.com/yrashk/ycxx/issues/2747) |
| §19.6 Worksharing loops | The canonical combined loop accepts omitted schedules and reductions. An omitted schedule or `schedule(static)` without a size assigns at most one contiguous chunk per thread. An explicit positive decimal size assigns contiguous chunks to the team in cyclic thread order. | [Uneven ranges and macro-edited schedules](../../tests/daemon/openmp_cpu.py) · [Worksharing without reduction](../../tests/own/openmp/worksharing-no-reduction.run.cpp) · [#2746](https://github.com/yrashk/ycxx/issues/2746) · [#2752](https://github.com/yrashk/ycxx/issues/2752) |
| §23.3.1 Explicit barriers | Synchronize the binding team at an unassociated `barrier`. A helper called inside a team uses the same barrier as its callers. Each nested team has its own barrier. | [Repeated synchronization](../../tests/own/openmp/barrier.run.cpp) · [Rejections](../../tests/own/openmp/barrier.reject.cpp) · [Resident barrier edits](../../tests/daemon/openmp_cpu.py) · [#2748](https://github.com/yrashk/ycxx/issues/2748) |
| Chapters 26 and 27. Runtime interface | Provide `<omp.h>` for rank, team size, parallel level, active level and `omp_in_parallel`, plus inquiries and setters for the requested team size and active-level limit. The standalone runtime archive links under `-nostdlib++`. | [Public declarations](../../resources/linux/include/omp.h) · [Team controls](../../tests/own/openmp/team-controls.run.cpp) · [Separate linking](../../tests/daemon/openmp_cpu.py) · [#2741](https://github.com/yrashk/ycxx/issues/2741) |

## Remaining host requirements

- Complete the directive and clause forms, C++ placement and nesting, canonical loop forms,
  data environments, general reductions, worksharing and scheduling.
- Add host synchronization, atomics and memory ordering, tasking, dependencies and
  cancellation. Cover SIMD, loop transforms, teams, allocators and the remaining host routines.
- Cover host runtime interoperability, OMPT, OMPD and the applicable implementation-defined
  decisions. Record the supported host and the conformance tests before advertising the version.

The remaining requirements belong to [#2723](https://github.com/yrashk/ycxx/issues/2723).

"""Exercise OpenMP CPU teams, worksharing and their resident inputs."""

import json
import os
from pathlib import Path
import re
import subprocess
import sys

from process import Env, failures
from system_includes import LINUX, NATIVE_LINUX


DEFAULT_HOSTED = (LINUX, '-std=c++26')
HOSTED = (*DEFAULT_HOSTED, '-nostdlib++')
OPENMP = '-fopenmp=experimental'

POSIX_PROBE = '''\
#include <pthread.h>
#include <stdlib.h>

static pthread_t encountering_thread;
static pthread_t threads[2];
static bool arrived[2];
static int different_threads;
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ready = PTHREAD_COND_INITIALIZER;
static pthread_barrier_t group_rendezvous;

extern "C" void begin_thread_check() noexcept {
    encountering_thread = pthread_self();
    arrived[0] = false;
    arrived[1] = false;
    different_threads = 0;
}

extern "C" int check_thread(int rank, int team_size) noexcept {
    if (rank < 0 || rank >= team_size)
        return 0;
    pthread_t self = pthread_self();
    if (bool(pthread_equal(self, encountering_thread)) != (rank == 0))
        return 0;
    if (team_size == 1 || rank >= 2)
        return 1;

    pthread_mutex_lock(&mutex);
    if (!arrived[rank]) {
        threads[rank] = self;
        arrived[rank] = true;
        if (arrived[1 - rank]) {
            // The first participant is still in this rendezvous at comparison time.
            different_threads = !pthread_equal(threads[0], threads[1]);
            pthread_cond_broadcast(&ready);
        }
    }
    while (!arrived[1 - rank])
        pthread_cond_wait(&ready, &mutex);
    int result = different_threads;
    pthread_mutex_unlock(&mutex);
    return result;
}

extern "C" void begin_group_check() noexcept {
    if (pthread_barrier_init(&group_rendezvous, nullptr, 2) != 0)
        abort();
}

extern "C" void wait_for_other_group() noexcept {
    const int result = pthread_barrier_wait(&group_rendezvous);
    if (result != 0 && result != PTHREAD_BARRIER_SERIAL_THREAD)
        abort();
}

extern "C" void end_group_check() noexcept {
    if (pthread_barrier_destroy(&group_rendezvous) != 0)
        abort();
}

extern "C" {
using GroupWork = void(int*) noexcept;
}

struct GroupCall {
    GroupWork* worker;
    int* output;
};

extern "C" {
static void* run_group(void* opaque) noexcept {
    const auto* call = static_cast<const GroupCall*>(opaque);
    call->worker(call->output);
    return nullptr;
}
}

extern "C" void run_independent_groups(GroupWork* worker, int* outputs) noexcept {
    pthread_t thread;
    GroupCall call{worker, outputs + 1};
    if (pthread_create(&thread, nullptr, run_group, &call) != 0)
        abort();
    worker(outputs);
    if (pthread_join(thread, nullptr) != 0)
        abort();
}
'''

WORKERS = '''\
#include <omp.h>
extern "C" void begin_thread_check() noexcept;
extern "C" int check_thread(int rank, int team_size) noexcept;

int check_loop(int bound, int expected_team, int expected_total) {
    begin_thread_check();
    int visits[7] = {-1, -1, -1, -1, -1, -1, -1};
    int total = 11;
#pragma omp parallel for schedule(static) reduction(+:total)
    for (int i = 0; i < bound; ++i) {
        int rank = omp_get_thread_num();
        int team = omp_get_num_threads();
        visits[i] = -2;
        if (team == expected_team && check_thread(rank, team))
            visits[i] = rank;
        total += i + 1;
    }
    if (total != expected_total)
        return 0;

    int iteration = 0;
    for (int rank = 0; rank < expected_team; ++rank) {
        int chunk = bound / expected_team;
        if (rank < bound % expected_team)
            ++chunk;
        for (int offset = 0; offset < chunk; ++offset) {
            if (visits[iteration] != rank)
                return 0;
            ++iteration;
        }
    }
    for (int i = bound; i < 7; ++i) {
        if (visits[i] != -1)
            return 0;
    }
    return 1;
}

int main(int argc, char** argv) {
    if (argc != 2 || omp_get_thread_num() != 0 || omp_get_num_threads() != 1)
        return 1;
    int team = argv[1][0] - '0';
    if (!check_loop(7, team, 39))
        return 2;
    if (!check_loop(0, team, 11))
        return 3;
    if (!check_loop(3, team, 17))
        return 4;
    return omp_get_thread_num() != 0 || omp_get_num_threads() != 1;
}
'''

PARALLEL_SOURCE = '''\
#include <omp.h>
#include "team.h"

extern "C" void begin_thread_check() noexcept;
extern "C" int check_thread(int rank, int team_size) noexcept;

int unchanged_parallel_neighbor(int x) { return x * 2 + 1; }

int main() {
    if (unchanged_parallel_neighbor(2) != 5)
        return 7;
    begin_thread_check();
    int observed[2] = {};
#pragma omp parallel num_threads(REQUEST)
    {
        int rank = omp_get_thread_num();
        int size = omp_get_num_threads();
        if (rank >= 0 && rank < 2 && size <= 2 && omp_get_level() == 1 &&
            omp_get_active_level() == (size > 1) && (omp_in_parallel() != 0) == (size > 1) &&
            check_thread(rank, size))
            observed[rank] = size;
    }
    if (omp_get_level() != 0 || omp_in_parallel())
        return 8;
    if (observed[0] == 2 && observed[1] == 2)
        return 2;
    if (observed[0] == 1 && observed[1] == 0)
        return 1;
    if (observed[0] == 0 && observed[1] == 0)
        return 0;
    return 9;
}
'''

MACRO_SOURCE = '''\
#include "result.h"

int unchanged_neighbor(int x) { return x * 3 + 1; }

int changed_region(int bound) {
    int first = 7;
    int second = 19;
    int values[7] = {};
#pragma omp parallel for schedule(static) reduction(+:RESULT)
    for (int i = 0; i < bound; ++i) {
        values[i] = first + 100 * second;
    }
    for (int i = 1; i < bound; ++i) {
        if (values[i] != values[0])
            return -1;
    }
    if (first != 7 || second != 19)
        return -1;
    return values[0];
}

int main() {
    if (unchanged_neighbor(2) != 7)
        return 1;
    int value = changed_region(7);
    if (value == 1900)
        return 19;
    if (value == 7)
        return 7;
    if (value == 1907)
        return 17;
    return 2;
}
'''

BAD_DIRECTIVE = '''\
void diagnose(int bound) {
    int total = 0;
#pragma omp parallel for schedule(dynamic,) reduction(+:total)
    for (int i = 0; i < bound; ++i) {
        total += i;
    }
}
'''

TEAM_CONTROLS = '''\
#include <omp.h>

void inner(int* observed) noexcept {
    int visited[3] = {};
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 3)
            visited[rank] = 1;
        if (rank == 0) {
            observed[4] = omp_get_num_threads();
            observed[5] = omp_get_max_threads();
            observed[6] = omp_get_active_level();
        }
    }
    observed[7] = visited[0] + visited[1] + visited[2];
}

int main(int argc, char** argv) {
    if (argc != 2)
        return 1;
    int observed[8] = {};
    observed[0] = omp_get_max_threads();
    int cap = omp_get_max_active_levels();
    observed[1] = cap == omp_get_supported_active_levels() ? 9 : cap;
#pragma omp parallel
    {
        if (omp_get_thread_num() == 0) {
            observed[2] = omp_get_num_threads();
            observed[3] = omp_get_max_threads();
            inner(observed);
        }
    }
    if (omp_get_level() != 0 || omp_get_max_threads() != observed[0] || omp_get_max_active_levels() != cap)
        return 2;
    for (int i = 0; i < 8; ++i)
        if (observed[i] != argv[1][i] - '0')
            return 3 + i;
    return 0;
}
'''

DEFAULT_CONTROLS = '''\
#include <omp.h>

int main(int argc, char** argv) {
    if (argc != 2)
        return 1;
    int processors = 0;
    for (const char* digit = argv[1]; *digit; ++digit)
        processors = processors * 10 + *digit - '0';
    return omp_get_max_threads() != processors || omp_get_max_active_levels() != 1 ||
           omp_get_thread_limit() != __INT_MAX__ || omp_get_dynamic() != 0;
}
'''

CONTENTION_GROUP = '''\
#include <omp.h>

extern "C" void begin_group_check() noexcept;
extern "C" void wait_for_other_group() noexcept;
extern "C" void end_group_check() noexcept;
extern "C" {
using GroupWork = void(int*) noexcept;
void run_independent_groups(GroupWork* worker, int* outputs) noexcept;
}

void nested_team(int* size, int* level) noexcept {
#pragma omp parallel num_threads(3)
    {
        if (omp_get_thread_num() == 0) {
            *size = omp_get_num_threads();
            *level = omp_get_active_level();
            // Keep the reservation alive until the sibling team has joined the check.
            wait_for_other_group();
        }
    }
}

extern "C" void independent_team(int* size) noexcept {
    omp_set_dynamic(0);
#pragma omp parallel num_threads(4)
    {
        if (omp_get_thread_num() == 0) {
            *size = omp_get_num_threads();
            wait_for_other_group();
        }
    }
}

int main(int argc, char** argv) {
    if (argc != 2 || omp_get_thread_limit() != 4 || (omp_get_dynamic() != 0) != (argv[1][0] == '1'))
        return 1;
    omp_set_dynamic(0);
    int teams[2] = {};
    int active[2] = {};
    begin_group_check();
#pragma omp parallel num_threads(2)
    {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 2)
            nested_team(teams + rank, active + rank);
    }
    end_group_check();
    if (!((teams[0] == 3 && teams[1] == 1 && active[0] == 2 && active[1] == 1) ||
          (teams[1] == 3 && teams[0] == 1 && active[1] == 2 && active[0] == 1)))
        return 2;

    // The encounters overlap. The first team can only return the full count if the earlier
    // reservations were released. The other team needs a separate contention group.
    int independent[2] = {};
    begin_group_check();
    run_independent_groups(independent_team, independent);
    end_group_check();
    return independent[0] != 4 || independent[1] != 4 || omp_get_dynamic() != 0 ? 3 : 0;
}
'''

CHUNK_SOURCE = '''\
#include <omp.h>
#include "chunk.h"

int unchanged_chunk_neighbor(int x) { return x + 2; }

int chunk_owners(int bound) {
    int owner[7] = {-1, -1, -1, -1, -1, -1, -1};
    int total = 7;
#pragma omp parallel for schedule(static, CHUNK) reduction(+:total)
    for (int i = 0; i < bound; ++i) {
        owner[i] = omp_get_thread_num();
        total += i;
    }
    if (total != 28)
        return 8;
    int signature = 0;
    for (int i = 0; i < 7; ++i) {
        if (owner[i] < 0 || owner[i] >= 2)
            return 9;
        signature = signature * 2 + owner[i];
    }
    return signature;
}

int main() {
    if (unchanged_chunk_neighbor(1) != 3)
        return 7;
    return chunk_owners(7);
}
'''

BARRIER_SOURCE = '''\
#include <omp.h>
#include "barrier-config.h"

void rendezvous() noexcept {
#pragma omp barrier
    EXTRA_BARRIER
}

int unchanged_barrier_neighbor() noexcept {
    return 19;
}

int main() {
    rendezvous();
    int arrival[2] = {};
    int compared[2] = {};
#pragma omp parallel num_threads(2)
    {
        int rank = omp_get_thread_num();
        arrival[rank] = rank + 3;
        rendezvous();
        compared[rank] = arrival[1 - rank];
#pragma omp barrier
        arrival[rank] = -1;
    }
    return compared[0] != 4 || compared[1] != 3 || unchanged_barrier_neighbor() != 19;
}
'''

DATA_CLAUSE_SOURCE = '''\
#include "attribute-config.h"

int unchanged_data_neighbor() noexcept { return 11; }

int main() {
    int subject = 5;
#pragma omp parallel num_threads(1) ATTRIBUTE(subject)
    { subject = 9; }
    return subject + unchanged_data_neighbor();
}
'''

WORKSHARING_SOURCE = '''\
#include <omp.h>
#include "schedule-config.h"

int unchanged_schedule_neighbor() noexcept { return 1; }

int main() {
    int owner[7] = {-1, -1, -1, -1, -1, -1, -1};
#pragma omp parallel for PARTITION
    for (int i = 0; i < 7; ++i) {
        owner[i] = omp_get_thread_num();
    }
    int total = 0;
#pragma omp parallel for reduction(+:total)
    for (int i = 0; i < 7; ++i) {
        total += i;
    }
    if (total != 21)
        return 99;
    int signature = unchanged_schedule_neighbor();
    for (int i = 0; i < 7; ++i) {
        if (owner[i] < 0 || owner[i] > 1)
            return 98;
        signature += owner[i] << i;
    }
    return signature;
}
'''

ORDINARY_CALL_SOURCE = '''\
#include <omp.h>

int adjust_for_rank(int rank);

int main() {
    int results[2] = {-1, -1};
#pragma omp parallel num_threads(2)
    {
        int rank = omp_get_thread_num();
        results[rank] = adjust_for_rank(rank);
    }
    return results[0] != 9 || results[1] != 10;
}
'''

ATOMIC_DEFAULT_SOURCE = '''\
#include "atomic-default.h"

int default_read(int* p) {
    int value;
#pragma omp atomic read
    value = *p;
    return value;
}

void default_write(int* p) {
#pragma omp atomic write
    *p = 11;
}

void default_update(int* p) {
#pragma omp atomic update
    ++*p;
}

int explicit_read(int* p) {
    int value;
#pragma omp atomic read relaxed
    value = *p;
    return value;
}
'''


def build(world, env, *args, host_flags=HOSTED):
    result = world.cxx([*host_flags, *args], world.scope, env, timeout=60)
    assert result[0] == 0, (args, result)
    return result[2]


def run_program(world, output, workers, expected, *args, max_active_levels=None, thread_limit=None, dynamic=None):
    env = dict(world.cold)
    for name, value in (('OMP_NUM_THREADS', workers), ('OMP_MAX_ACTIVE_LEVELS', max_active_levels),
                        ('OMP_THREAD_LIMIT', thread_limit), ('OMP_DYNAMIC', dynamic)):
        if value is None:
            env.pop(name, None)
        else:
            env[name] = str(value)
    result = subprocess.run([world.scope / output, *args], cwd=world.scope, env=env,
                            capture_output=True, timeout=15)
    assert result.returncode == expected, (output, workers, expected, result)


def check_workers(world, host):
    (world.scope / 'probe.cpp').write_text(POSIX_PROBE)
    (world.scope / 'workers.cpp').write_text(WORKERS)
    peer = subprocess.run([host, '-std=c++26', '-pthread', '-fno-exceptions', '-fno-lto',
                           '-c', 'probe.cpp', '-o', 'probe.o'], cwd=world.scope, env=world.cold,
                          capture_output=True, timeout=60)
    assert peer.returncode == 0, peer

    build(world, world.cold, OPENMP, 'workers.cpp', 'probe.o', '-o', 'workers')
    build(world, world.cold, OPENMP, '-c', 'workers.cpp', '-o', 'workers.o')
    build(world, world.cold, OPENMP, 'workers.o', 'probe.o', '-o', 'split-workers')
    for executable in ('workers', 'split-workers'):
        for size in (1, 3, 8):
            # The process timeout bounds the rendezvous if a required worker never arrives.
            run_program(world, executable, size, 0, str(size))


def codegen_outcomes(trace, function):
    events = [json.loads(line) for line in trace.splitlines() if line]
    return {event['outcome'] for event in events
            if event.get('kind') == 'Codegen' and event.get('key') == function}


def check_macro_edit(world):
    (world.scope / 'macro.cpp').write_text(MACRO_SOURCE)
    header = world.scope / 'result.h'
    output = world.scope / 'macro-program'
    args = ('macro.cpp', '-o', output.name)

    def compile_macro(env, *flags):
        output.unlink(missing_ok=True)
        return build(world, env, *flags, *args)

    header.write_text('#define RESULT first\n')
    first_trace = compile_macro(world.daemon, OPENMP, '--trace-engine=json')
    assert 'executed' in codegen_outcomes(first_trace, 'unchanged_neighbor'), first_trace
    run_program(world, output.name, 3, 19)
    pid = world.pid()

    header.write_text('#define RESULT second\n')
    edited_trace = compile_macro(world.daemon, OPENMP, '--trace-engine=json')
    neighbor = codegen_outcomes(edited_trace, 'unchanged_neighbor')
    assert neighbor and neighbor <= {'reused', 'verified', 'durable'}, neighbor
    run_program(world, output.name, 3, 7)
    warm = output.read_bytes()
    compile_macro(world.cold, OPENMP)
    assert output.read_bytes() == warm, 'the macro edit produced different warm and cold executables'

    compile_macro(world.daemon, OPENMP, '-fno-openmp')
    run_program(world, output.name, 3, 17)
    compile_macro(world.daemon, OPENMP)
    run_program(world, output.name, 3, 7)
    assert output.read_bytes() == warm, 'restoring the experimental mode changed the edited executable'
    return pid


def check_parallel_macro_edit(world):
    (world.scope / 'parallel.cpp').write_text(PARALLEL_SOURCE)
    header = world.scope / 'team.h'
    output = world.scope / 'parallel-program'

    def compile_parallel(env, *flags):
        output.unlink(missing_ok=True)
        return build(world, env, OPENMP, *flags, 'parallel.cpp', 'probe.o', '-o', output.name)

    header.write_text('#define REQUEST 2\n')
    first_trace = compile_parallel(world.daemon, '--trace-engine=json')
    assert 'executed' in codegen_outcomes(first_trace, 'unchanged_parallel_neighbor'), first_trace
    # Two workers must form even when the environment requests one. The POSIX helper
    # checks that both ranks are live on distinct threads before either can report success.
    run_program(world, output.name, 1, 2)
    build(world, world.cold, OPENMP, '-c', 'parallel.cpp', '-o', 'parallel.o')
    build(world, world.cold, OPENMP, 'parallel.o', 'probe.o', '-o', 'split-parallel')
    run_program(world, 'split-parallel', 1, 2)

    header.write_text('#define REQUEST 1\n')
    edited_trace = compile_parallel(world.daemon, '--trace-engine=json')
    neighbor = codegen_outcomes(edited_trace, 'unchanged_parallel_neighbor')
    assert neighbor and neighbor <= {'reused', 'verified', 'durable'}, neighbor
    run_program(world, output.name, 3, 1)
    warm = output.read_bytes()
    compile_parallel(world.cold)
    assert output.read_bytes() == warm, 'the team request produced different warm and cold executables'

    # The linked program can call the inquiry routines even when this object was compiled
    # with its pragma ignored. Select the runtime at the separate link.
    build(world, world.daemon, OPENMP, '-fno-openmp', '-c', 'parallel.cpp', '-o', 'serial.o')
    build(world, world.daemon, OPENMP, 'serial.o', 'probe.o', '-o', 'serial-parallel')
    run_program(world, 'serial-parallel', 3, 0)
    compile_parallel(world.daemon)
    run_program(world, output.name, 3, 1)
    assert output.read_bytes() == warm, 'restoring the experimental mode changed the team executable'


def check_diagnostic_range(world):
    source = world.scope / 'diagnose.cpp'
    args = (*HOSTED, OPENMP, '-fsyntax-only', source.name)
    expected_column = None
    for extra_lines in (0, 2):
        source.write_text(BAD_DIRECTIVE.replace('#pragma', '\n' * extra_lines + '#pragma'))
        cold = world.cxx(args, world.scope, world.cold, timeout=60)
        warm = world.cxx(args, world.scope, world.daemon, timeout=60)
        assert cold == warm and warm[0] == 1, (cold, warm)
        sites = re.findall(rb'diagnose\.cpp:(\d+):(\d+): error:', warm[2])
        assert len(sites) == 1, warm
        line, column = map(int, sites[0])
        assert line == 3 + extra_lines, warm
        if expected_column is None:
            expected_column = column
        assert column == expected_column, warm


def check_team_controls(world):
    (world.scope / 'team-controls.cpp').write_text(TEAM_CONTROLS)
    build(world, world.cold, OPENMP, 'team-controls.cpp', '-o', 'team-controls')
    # Observations encode the initial request and cap, the outer size and next request,
    # and the inner size, next request, active depth and visited ranks.
    run_program(world, 'team-controls', ' 2 , 3 , 4 ', 0, '29233423')
    run_program(world, 'team-controls', '2,3,4', 0, '21231411', max_active_levels=1)
    run_program(world, 'team-controls', '1,2,4', 0, '11122412', max_active_levels=1)
    run_program(world, 'team-controls', '2,3', 0, '29233323')
    run_program(world, 'team-controls', '2,3,4', 0, '20131401', max_active_levels=0)
    (world.scope / 'default-controls.cpp').write_text(DEFAULT_CONTROLS)
    build(world, world.cold, OPENMP, 'default-controls.cpp', '-o', 'default-controls')
    processors = str(max(1, os.sysconf('SC_NPROCESSORS_ONLN')))
    run_program(world, 'default-controls', None, 0, processors)
    run_program(world, 'default-controls', '3,0', 0, processors, max_active_levels=-1)
    run_program(world, 'default-controls', '3,', 0, processors)


def check_chunk_macro_edit(world):
    (world.scope / 'chunk.cpp').write_text(CHUNK_SOURCE)
    header = world.scope / 'chunk.h'
    output = world.scope / 'chunk-program'

    def compile_chunk(env, *flags):
        output.unlink(missing_ok=True)
        return build(world, env, OPENMP, *flags, 'chunk.cpp', '-o', output.name)

    header.write_text('#define CHUNK 1\n')
    trace = compile_chunk(world.daemon, '--trace-engine=json')
    assert 'executed' in codegen_outcomes(trace, 'unchanged_chunk_neighbor'), trace
    run_program(world, output.name, 2, 42)  # Owners are 0101010.

    header.write_text('#define CHUNK 3\n')
    trace = compile_chunk(world.daemon, '--trace-engine=json')
    neighbor = codegen_outcomes(trace, 'unchanged_chunk_neighbor')
    assert neighbor and neighbor <= {'reused', 'verified', 'durable'}, neighbor
    run_program(world, output.name, 2, 14)  # Owners are 0001110.
    warm = output.read_bytes()
    compile_chunk(world.cold)
    assert output.read_bytes() == warm, 'the chunk size produced different warm and cold executables'


def check_contention_groups(world):
    (world.scope / 'contention-group.cpp').write_text(CONTENTION_GROUP)
    build(world, world.cold, OPENMP, 'contention-group.cpp', 'probe.o', '-o', 'contention-group')
    for dynamic, expected in (('FaLsE', '0'), ('TrUe', '1'), ('invalid', '0')):
        run_program(world, 'contention-group', 1, 0, expected,
                    max_active_levels=2, thread_limit=4, dynamic=dynamic)
    processors = str(max(1, os.sysconf('SC_NPROCESSORS_ONLN')))
    run_program(world, 'default-controls', None, 0, processors, thread_limit=0, dynamic='invalid')


def check_barrier_edit(world):
    source = world.scope / 'barrier.cpp'
    source.write_text(BARRIER_SOURCE)
    header = world.scope / 'barrier-config.h'
    output = world.scope / 'barrier-program'

    def compile_barrier(env, *flags):
        output.unlink(missing_ok=True)
        return build(world, env, OPENMP, *flags, source.name, '-o', output.name)

    header.write_text('#define EXTRA_BARRIER\n')
    compile_barrier(world.daemon)
    run_program(world, output.name, 1, 0)
    initial = output.read_bytes()
    build(world, world.cold, OPENMP, '-c', source.name, '-o', 'barrier.o')
    build(world, world.cold, OPENMP, 'barrier.o', '-o', 'split-barrier')
    run_program(world, 'split-barrier', 1, 0)

    header.write_text('#define EXTRA_BARRIER _Pragma("omp barrier")\n')
    trace = compile_barrier(world.daemon, '--trace-engine=json')
    assert 'executed' in codegen_outcomes(trace, 'rendezvous'), trace
    neighbor = codegen_outcomes(trace, 'unchanged_barrier_neighbor')
    assert neighbor and neighbor <= {'reused', 'verified', 'durable'}, neighbor
    run_program(world, output.name, 1, 0)
    edited = output.read_bytes()
    assert edited != initial, 'adding a barrier left the executable unchanged'
    compile_barrier(world.cold)
    assert output.read_bytes() == edited, 'adding a barrier produced different warm and cold executables'


def check_data_clause_edit(world):
    source = world.scope / 'data-clause.cpp'
    source.write_text(DATA_CLAUSE_SOURCE)
    header = world.scope / 'attribute-config.h'
    output = world.scope / 'data-clause-program'

    def compile_data(env, *flags):
        output.unlink(missing_ok=True)
        return build(world, env, OPENMP, *flags, source.name, '-o', output.name)

    header.write_text('#define ATTRIBUTE shared\n')
    compile_data(world.daemon)
    run_program(world, output.name, 1, 20)
    header.write_text('#define ATTRIBUTE private\n')
    trace = compile_data(world.daemon, '--trace-engine=json')
    neighbor = codegen_outcomes(trace, 'unchanged_data_neighbor')
    assert neighbor and neighbor <= {'reused', 'verified', 'durable'}, neighbor
    run_program(world, output.name, 1, 16)
    private = output.read_bytes()
    compile_data(world.cold)
    assert output.read_bytes() == private, 'the private data clause produced different warm and cold executables'


def check_schedule_edit(world):
    source = world.scope / 'worksharing.cpp'
    source.write_text(WORKSHARING_SOURCE)
    header = world.scope / 'schedule-config.h'
    output = world.scope / 'worksharing-program'

    def compile_schedule(env, *flags):
        output.unlink(missing_ok=True)
        return build(world, env, OPENMP, *flags, source.name, '-o', output.name)

    header.write_text('#define PARTITION\n')
    compile_schedule(world.daemon)
    run_program(world, output.name, 2, 113)  # Owners are 0000111.
    build(world, world.cold, OPENMP, '-c', source.name, '-o', 'worksharing.o')
    build(world, world.cold, OPENMP, 'worksharing.o', '-o', 'split-worksharing')
    run_program(world, 'split-worksharing', 2, 113)

    header.write_text('#define PARTITION schedule(static, 3)\n')
    trace = compile_schedule(world.daemon, '--trace-engine=json')
    neighbor = codegen_outcomes(trace, 'unchanged_schedule_neighbor')
    assert neighbor and neighbor <= {'reused', 'verified', 'durable'}, neighbor
    run_program(world, output.name, 2, 57)  # Owners are 0001110.
    edited = output.read_bytes()
    compile_schedule(world.cold)
    assert output.read_bytes() == edited, 'the schedule edit produced different warm and cold executables'


def check_ordinary_call_link(world):
    (world.scope / 'ordinary-callee.cpp').write_text('int adjust_for_rank(int rank) { return rank + 9; }\n')
    (world.scope / 'ordinary-caller.cpp').write_text(ORDINARY_CALL_SOURCE)
    build(world, world.cold, '-c', 'ordinary-callee.cpp', '-o', 'ordinary-callee.o')
    for profile, flags, exceptions in (('default', DEFAULT_HOSTED, ()), ('no-cxx-runtime', HOSTED, ('-fno-exceptions',))):
        artifacts = {}
        for env, mode in ((world.cold, 'cold'), (world.daemon, 'resident')):
            obj = f'ordinary-caller-{profile}-{mode}.o'
            output = f'ordinary-call-{profile}-{mode}'
            build(world, env, OPENMP, *exceptions, '-c', 'ordinary-caller.cpp', '-o', obj, host_flags=flags)
            build(world, env, OPENMP, obj, 'ordinary-callee.o', '-o', output, host_flags=flags)
            run_program(world, output, 1, 0)
            artifacts[mode] = ((world.scope / obj).read_bytes(), (world.scope / output).read_bytes())
        assert artifacts['cold'] == artifacts['resident'], profile


def check_atomic_default_edit(world):
    (world.scope / 'atomic-default.cpp').write_text(ATOMIC_DEFAULT_SOURCE)
    header = world.scope / 'atomic-default.h'
    cases = (
        ('relaxed', 'relaxed', 'relaxed'),
        ('acq_rel', 'acquire', 'release'),
        ('seq_cst', 'seq_cst', 'seq_cst'),
        ('release', 'relaxed', 'release'),
        ('acquire', 'acquire', 'relaxed'),
    )
    for default_order, read, write in cases:
        header.write_text(f'#pragma omp requires atomic_default_mem_order({default_order})\n')
        args = (OPENMP, '--trace-engine=json', '-c', 'atomic-default.cpp')
        expected = {'default_read': ('load', read), 'default_write': ('store', write),
                    'default_update': ('rmw', default_order)}
        for env, lane in ((world.cold, 'cold'), (world.daemon, 'resident')):
            log = build(world, env, *args, '-o', f'atomic-default-{lane}.o')
            functions = {}
            for line in log.splitlines():
                if line.startswith(b'{'):
                    event = json.loads(line)
                    if event.get('kind') == 'FunctionIr' and event.get('value'):
                        functions[event['key']] = event['value']
            for name, (operation, order) in expected.items():
                pattern = rf'\batomic\.{operation}\b[^\n]*\b{order}\]'
                assert re.search(pattern, functions.get(name, '')), (default_order, lane, name, functions)
            if lane == 'cold' or 'explicit_read' in functions:
                assert re.search(r'\batomic\.load\b[^\n]*\brelaxed\]', functions['explicit_read']), functions
        cold = world.scope / 'atomic-default-cold.o'
        resident = world.scope / 'atomic-default-resident.o'
        assert cold.read_bytes() == resident.read_bytes(), default_order


def check_taskloop_nogroup_edit(world):
    (world.scope / 'taskloop-nogroup.cpp').write_text('''\
#include "taskloop-nogroup.h"

void run_taskloop(int* values) {
#pragma omp taskloop num_tasks(2) shared(values) GROUP_CLAUSE
    for (int i = 0; i < 4; ++i) ++values[i];
}
''')
    header = world.scope / 'taskloop-nogroup.h'
    group_symbols = (b'__ycxx_omp_taskgroup_begin_v1\0', b'__ycxx_omp_taskgroup_end_v1\0')
    for clause in ('', 'nogroup', ''):
        header.write_text(f'#define GROUP_CLAUSE {clause}\n')
        objects = []
        for env, lane in ((world.cold, 'cold'), (world.daemon, 'resident')):
            output = f'taskloop-nogroup-{lane}.o'
            build(world, env, OPENMP, '-c', 'taskloop-nogroup.cpp', '-o', output)
            content = (world.scope / output).read_bytes()
            assert b'__ycxx_omp_task_submit_v1\0' in content, (clause, lane)
            for symbol in group_symbols:
                assert (symbol in content) == (clause == ''), (clause, lane, symbol)
            objects.append(content)
        assert objects[0] == objects[1], clause


def main(ycxx, host):
    # PARITY: #2723. The first OpenMP CPU slice runs on hosted x86-64 Linux.
    if not NATIVE_LINUX:
        return 0
    world = Env(str(Path(ycxx).resolve()))
    for env in (world.base, world.cold, world.daemon):
        env.update(LC_ALL='C', YCXX_THREADS='2')
    try:
        check_workers(world, host)
        pid = check_macro_edit(world)
        check_parallel_macro_edit(world)
        check_team_controls(world)
        check_chunk_macro_edit(world)
        check_contention_groups(world)
        check_barrier_edit(world)
        check_data_clause_edit(world)
        check_schedule_edit(world)
        check_ordinary_call_link(world)
        check_atomic_default_edit(world)
        check_taskloop_nogroup_edit(world)
        check_diagnostic_range(world)
        world.same_daemon('OpenMP macro edit and diagnostics', pid)
    finally:
        world.close()
    return bool(failures)


if __name__ == '__main__':
    sys.exit(main(*sys.argv[1:]))

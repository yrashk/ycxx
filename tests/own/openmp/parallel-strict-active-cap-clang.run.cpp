// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// CHECKS: strict-cap-serialized strict-cap-exact strict-cap-active-fatal strict-cap-active-warning strict-cap-warning-quiet

#include <omp.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../coverage-checks.h"

struct Result {
    bool success;
    bool aborted;
    bool custom_warning;
};

int run_region(int expected, bool warn) {
    int actual = 0;
    if (warn) {
#pragma omp parallel num_threads(strict:4) severity(warning) message("active strict test warning")
        if (omp_get_thread_num() == 0) actual = omp_get_num_threads();
    } else {
#pragma omp parallel num_threads(strict:4)
        if (omp_get_thread_num() == 0) actual = omp_get_num_threads();
    }
    return actual == expected ? 0 : 1;
}

Result run(char cap, bool warn) {
    int descriptors[2];
    if (pipe(descriptors) != 0) return {};
    const auto pid = fork();
    if (pid == 0) {
        close(descriptors[0]);
        if (dup2(descriptors[1], STDERR_FILENO) < 0) _exit(1);
        close(descriptors[1]);
        char limit[] = {cap, '\0'};
        if (setenv("OMP_THREAD_LIMIT", limit, 1) != 0 || setenv("OMP_DYNAMIC", "FALSE", 1) != 0) _exit(1);
        char self[] = "/proc/self/exe";
        char mode[] = {warn ? 'w' : 'f', '\0'};
        char* args[] = {self, mode, limit, nullptr};
        execv(self, args);
        _exit(1);
    }
    close(descriptors[1]);
    int status = 0;
    const bool waited = pid > 0 && waitpid(pid, &status, 0) == pid;
    char output[2048]{};
    const auto size = read(descriptors[0], output, sizeof(output) - 1);
    close(descriptors[0]);
    return {waited && WIFEXITED(status) && WEXITSTATUS(status) == 0,
            waited && WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT,
            size > 0 && strstr(output, "active strict test warning") != nullptr};
}

int main(int argc, char** argv) {
    if (argc == 3) return run_region(argv[2][0] - '0', argv[1][0] == 'w');
    ycxx_test::Checks<5> checks;
    checks.check("strict-cap-serialized", run('1', false).success);
    checks.check("strict-cap-exact", run('4', false).success);
    checks.check("strict-cap-active-fatal", run('2', false).aborted);
    const auto warning = run('2', true);
    checks.check("strict-cap-active-warning", warning.success && warning.custom_warning);
    const auto serialized = run('1', true);
    const auto exact = run('4', true);
    checks.check("strict-cap-warning-quiet", serialized.success && !serialized.custom_warning &&
                 exact.success && !exact.custom_warning);
    checks.report();
    return checks.passed() ? 0 : 1;
}

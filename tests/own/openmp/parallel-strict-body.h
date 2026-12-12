#include <omp.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<4> checks;
    int actual = 0;
#pragma omp parallel num_threads(strict:1)
    {
        if (omp_get_thread_num() == 0) actual = omp_get_num_threads();
    }
    checks.check("strict-exact-size", actual == 1);

    omp_set_max_active_levels(0);
    actual = 0;
#ifdef STRICT_CLANG
#pragma omp parallel num_threads(strict:4)
#else
#pragma omp parallel num_threads(relaxed:4)
#endif
    {
        if (omp_get_thread_num() == 0) actual = omp_get_num_threads();
    }
    checks.check("strict-compat-capped-size", actual == 1);

    actual = 0;
#ifdef STRICT_CLANG
#pragma omp parallel if(0) num_threads(strict:1)
#else
#pragma omp parallel if(0) num_threads(strict:4)
#endif
    {
        if (omp_get_thread_num() == 0) actual = omp_get_num_threads();
    }
    checks.check("strict-serialized-if", actual == 1);

    const auto pid = fork();
    if (pid == 0) {
#ifdef STRICT_CLANG
#pragma omp parallel if(0) num_threads(strict:2)
#else
#pragma omp parallel num_threads(strict:2)
#endif
        {}
        _exit(0);
    }
    int status = 0;
    const bool terminated = pid > 0 && waitpid(pid, &status, 0) == pid &&
                            WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT;
    checks.check("strict-unsatisfied-request", terminated);
    checks.report();
    return checks.passed() ? 0 : 1;
}

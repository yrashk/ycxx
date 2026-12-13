#include <omp.h>
#include <signal.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<4> checks;
    int descriptors[2];
    if (pipe(descriptors) != 0) return 1;
    const int saved = dup(STDERR_FILENO);
    if (saved < 0 || dup2(descriptors[1], STDERR_FILENO) < 0) return 1;
    close(descriptors[1]);

    int exact = 0;
#pragma omp parallel num_threads(strict:1) severity(warning) message("unexpected exact diagnostic")
    {
        if (omp_get_thread_num() == 0) exact = omp_get_num_threads();
    }

    omp_set_max_active_levels(0);
    int relaxed = 0;
#pragma omp parallel num_threads(4) message("unexpected relaxed diagnostic")
    {
        if (omp_get_thread_num() == 0) relaxed = omp_get_num_threads();
    }

    int warning = 0;
#ifdef PARALLEL_MESSAGE_CLANG
#pragma omp parallel if(0) num_threads(strict:4) severity(warning) message("checked warning % complete")
#else
#pragma omp parallel num_threads(strict:4) severity(warning) message("checked warning % complete")
#endif
    {
        if (omp_get_thread_num() == 0) warning = omp_get_num_threads();
    }

    const auto pid = fork();
    if (pid == 0) {
#ifdef PARALLEL_MESSAGE_CLANG
#pragma omp parallel if(0) num_threads(strict:4) severity(fatal) message("checked fatal diagnostic")
#else
#pragma omp parallel num_threads(strict:4) severity(fatal) message("checked fatal diagnostic")
#endif
        {}
        _exit(0);
    }
    int status = 0;
    const bool aborted = pid > 0 && waitpid(pid, &status, 0) == pid &&
                         WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT;
    if (dup2(saved, STDERR_FILENO) < 0) return 1;
    close(saved);
    char output[2048]{};
    const auto size = read(descriptors[0], output, sizeof(output) - 1);
    close(descriptors[0]);

    checks.check("parallel-message-exact-quiet", exact == 1 && size > 0 &&
                 strstr(output, "unexpected exact diagnostic") == nullptr);
    checks.check("parallel-message-relaxed-quiet", relaxed == 1 &&
                 strstr(output, "unexpected relaxed diagnostic") == nullptr);
    checks.check("parallel-message-warning", warning == 1 && strstr(output, "checked warning % complete"));
    checks.check("parallel-message-fatal", aborted && strstr(output, "checked fatal diagnostic"));
    checks.report();
    return checks.passed() ? 0 : 1;
}

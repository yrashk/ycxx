#include "api.h"

void forward(struct Transfer *job) {
    transfer(job->source, job->target);
}

int compare(const struct Transfer *job) {
    return compare_bytes(job->source, job->target);
}

int finish(const struct Transfer *job) {
    Result outcome;
    outcome = confirm(job->source, job->target);
    return outcome;
}

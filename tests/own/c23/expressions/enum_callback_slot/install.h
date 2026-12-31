#include "api.h"

Result install(struct Filter *filter, Hook callback) {
    filter->action = callback;
    return Installed;
}

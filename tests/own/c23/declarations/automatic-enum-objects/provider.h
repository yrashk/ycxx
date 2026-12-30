#include "api.h"

Status initial(void) {
    Status status = Failed;
    return status;
}

Status classify(int input) {
#ifdef __cplusplus
    Result status = static_cast<Result>(input);
#else
    Result status = input;
#endif
    return status;
}

int literal(void) {
#ifdef __cplusplus
    Level current = static_cast<Level>(37);
#else
    Level current = 37;
#endif
    return current;
}

int compare(int input) {
    Result status = Ready;
    return status == input;
}

int shadow(int input) {
    Status status = Failed;
    {
#ifdef __cplusplus
        Result Failed = static_cast<Result>(input);
#else
        Result Failed = input;
#endif
        if (Failed != input) return 1;
    }
    return status != Failed;
}

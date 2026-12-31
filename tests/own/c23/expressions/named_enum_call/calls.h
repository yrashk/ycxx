#include "api.h"

enum Outcome forward(int code) {
    return classify(code);
}

int initialize(int code) {
    enum Outcome result = classify(code);
    return result;
}

void save(struct Report *p, int code) {
    p->status = classify(code);
}

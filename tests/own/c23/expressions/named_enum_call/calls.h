#include "api.h"

enum Outcome forward(int code) {
    return classify(code);
}


void save(struct Report *p, int code) {
    p->status = classify(code);
}

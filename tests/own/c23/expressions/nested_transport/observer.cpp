extern "C" {
#include "api.h"
}

static_assert(sizeof(Label) == 12 && sizeof(Choice) == 8);
static_assert(sizeof(Payload) == 24 && sizeof(Envelope) == 24);

extern "C" int check_small(Label label, Choice choice) {
    if (label.key != 29 || label.point.x != -11 || label.point.y != 47) return 1;
    if (choice.point.x != 61 || choice.point.y != -83) return 2;
    label.point.x = 7;
    choice.point.y = 53;
    return label.point.x != 7 || choice.point.y != 53;
}

extern "C" int check_large(Payload payload, Envelope envelope) {
    for (int i = 0; i < 6; ++i) {
        if (payload.row.lane[i] != 51 - 13 * i) return 1;
        if (envelope.data.row.lane[i] != 17 * i - 31) return 2;
    }
    payload.row.lane[0] = -19;
    envelope.data.row.lane[5] = 43;
    return payload.row.lane[0] != -19 || envelope.data.row.lane[5] != 43;
}

int main() {
    Label label{29, {-11, 47}};
    Choice choice{{61, -83}};
    Label a = copy_label(label);
    Choice b = copy_choice(choice);
    if (check_small(a, b)) return 1;
    if (relay_small(label, choice)) return 2;
    if (label.point.x != -11 || choice.point.y != -83) return 3;

    Payload payload;
    Envelope envelope;
    for (int i = 0; i < 6; ++i) {
        payload.row.lane[i] = 51 - 13 * i;
        envelope.data.row.lane[i] = 17 * i - 31;
    }
    Payload c = copy_payload(payload);
    Envelope d = copy_envelope(envelope);
    if (check_large(c, d)) return 4;
    if (relay_large(payload, envelope)) return 5;
    if (payload.row.lane[0] != 51 || envelope.data.row.lane[5] != 54) return 6;

    Payload scalar;
    scalar.number = -733;
    Payload e = copy_payload(scalar);
    return e.number != -733;
}

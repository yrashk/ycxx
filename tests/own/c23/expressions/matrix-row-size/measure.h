#include "api.h"

void send_row(struct Sheet *sheet) {
    short *data;
    data = sheet->rows[sheet->active];
    measure(data, sizeof(sheet->rows[0]));
}

void send_grouped(struct Sheet *sheet) {
    short *data;
    data = sheet->rows[sheet->active];
    measure(data, sizeof((sheet->rows[next_row()])));
}

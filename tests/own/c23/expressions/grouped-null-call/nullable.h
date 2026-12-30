#ifndef C23_GROUPED_NULL_CALL_NULLABLE_H
#define C23_GROUPED_NULL_CALL_NULLABLE_H

#define CALL_NULL ((void *)0x0UL)

typedef int (*Action)(int);
struct Marker {
    int code;
};

int inspect_nulls(Action, const struct Marker *, volatile unsigned char *, const void *, int);

#endif

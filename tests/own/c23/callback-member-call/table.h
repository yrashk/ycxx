#ifndef CALLBACK_MEMBER_CALL_TABLE_H
#define CALLBACK_MEMBER_CALL_TABLE_H

typedef int (*Operation)(int);
typedef struct Table {
    int value;
    Operation callback;
} Table;

int invoke(const struct Table *table, int input);

#endif

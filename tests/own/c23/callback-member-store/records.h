#ifndef CALLBACK_MEMBER_STORE_RECORDS_H
#define CALLBACK_MEMBER_STORE_RECORDS_H

typedef int (*StoreCallback)(const unsigned char bytes[], int count, int scale);

typedef struct CallbackSlot {
    int marker;
    StoreCallback alloc;
    StoreCallback spare;
} CallbackSlot;
typedef CallbackSlot *SlotRef;
typedef const CallbackSlot *ReadSlotRef;

int default_alloc(const unsigned char *bytes, const int count, int scale);
int replacement_alloc(const unsigned char *bytes, int count, int scale);
int install_callback(SlotRef slot);

#endif

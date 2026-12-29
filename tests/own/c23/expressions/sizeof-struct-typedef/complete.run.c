// N3096 6.2.1, 6.5.3.4, 6.7.2.1 and 6.7.8.
// PEER: observer.cpp
// EXIT: 0

typedef struct Parcel {
    unsigned char tag;
    unsigned long span;
    unsigned short count;
} Parcel;
typedef Parcel StoredParcel;

static_assert(sizeof(Parcel) == 3 * sizeof(unsigned long));
static_assert(sizeof(StoredParcel) == sizeof(Parcel));

int parcel_size(void)
{
    return sizeof(Parcel);
}

int parcel_mismatch(int size)
{
    return size != sizeof(StoredParcel);
}

int parcel_parameter(int StoredParcel)
{
    return sizeof(StoredParcel);
}

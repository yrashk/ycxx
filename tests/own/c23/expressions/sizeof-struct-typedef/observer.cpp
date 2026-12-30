extern "C" {
int parcel_size(void);
int parcel_mismatch(int);
int parcel_parameter(int);
}

struct Parcel {
    unsigned char tag;
    unsigned long span;
    unsigned short count;
};
using StoredParcel = Parcel;

int main()
{
    static_assert(sizeof(StoredParcel) == 3 * sizeof(unsigned long));
    const int expected_size = sizeof(StoredParcel);
    if (parcel_size() != expected_size)
        return 1;
    if (parcel_mismatch(expected_size) != 0 || parcel_mismatch(expected_size - 1) != 1)
        return 2;
    return parcel_parameter(91) != sizeof(int);
}

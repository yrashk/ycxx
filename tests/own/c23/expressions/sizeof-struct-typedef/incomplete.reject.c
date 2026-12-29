// N3096 6.5.3.4p1 and 6.7.8p3. The typedef is visible before the structure is complete.
typedef struct Parcel Parcel;
typedef Parcel StoredParcel;
int premature(void) {
    return sizeof(StoredParcel);
}
struct Parcel { int tag; };
//! error[ycxx]@5:19
//! error[gcc]@5:19
//! error[clang]@5:12

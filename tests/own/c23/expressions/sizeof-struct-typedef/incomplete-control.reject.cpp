// [expr.sizeof] and [dcl.typedef]. An alias does not complete the class.
struct Parcel;
using StoredParcel = Parcel;
int premature() {
    return sizeof(StoredParcel); //! error
}
struct Parcel { int tag; };

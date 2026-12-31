// [class.bit]. Only an unnamed bit-field can have zero width.
enum { Limit = 7 };
struct Entry {
    unsigned int code : Limit - 7; //! error
};

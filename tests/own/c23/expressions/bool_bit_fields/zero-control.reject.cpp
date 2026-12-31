// [class.bit]. Only an unnamed field may have width zero.
struct Flags {
    unsigned int active : 0; //! error
};

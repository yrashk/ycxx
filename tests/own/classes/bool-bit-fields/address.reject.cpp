// [class.bit]. A bit-field has no address.
struct Flag { bool value : 1; };
bool *address(Flag *p) {
    return &p->value; //! error
}

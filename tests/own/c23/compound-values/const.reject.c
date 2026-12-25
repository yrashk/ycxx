// N3096 §6.5.16p2. The pointed-to object must be modifiable.
void modify(const int *p) {
    *p ^= 3; //! error@3:8
}

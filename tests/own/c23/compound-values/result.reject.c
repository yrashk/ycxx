// N3096 §6.5.16p2–3. A compound assignment does not yield an lvalue in C.
void update(int x) {
    (x += 2) = 7; //! error@3:14
}

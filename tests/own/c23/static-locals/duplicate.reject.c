// N3096 §§6.2.2p6, 6.7p3. These block declarations have no linkage.
void reset(void) {
    static int value;
    static int value; //! error@4:16
}

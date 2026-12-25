// N3096 6.5.16. The initialized pointer is not modifiable.
int target;
int *const fixed = &target;
void reset(void) {
    fixed = nullptr; //! error
}

// N3220 §§6.6p3, 6.8.5.3p3. The label would evaluate a call.
int next(void);
void check(int n) {
    switch (n) {
    case 2 * next(): break; //! error
    }
}

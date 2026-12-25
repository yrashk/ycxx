// N3220 §6.5.5p2. A cast to an integer type requires a scalar operand.
typedef int Number;
void action(void);
int invalid(void) {
    return (Number)action(); //! error
}

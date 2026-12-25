// N3096 6.5.16. The pointer itself is const.
int data[2][2];
int (*const p)[2] = data;
void change(void) {
    p = data; //! error
}

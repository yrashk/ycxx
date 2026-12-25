// N3096 6.3.2.3p3. A null pointer value of type const void * still carries const.
int *empty(void) {
    return (const void *)0; //! error
}

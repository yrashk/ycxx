// N3096 6.3.2.3. A typed null pointer cannot initialize an unrelated pointer.
short *p = (int *)0; //! error

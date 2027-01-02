// [dcl.fct] and [dcl.init]. The nested parameter lists differ.
void notify(int poll(void));
void (*address)(int (*)(int)) = &notify; //! error

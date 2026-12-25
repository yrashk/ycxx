// [over.load]. Return types alone cannot distinguish the declarations.
extern "C" char *reserve_text(int) __attribute__((malloc));
extern "C" int *reserve_text(int); //! error

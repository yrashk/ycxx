// [dcl.link], [dcl.fct] and [dcl.typedef].
extern "C" {
typedef int Poll(void);
typedef int (*Poll)(void); //! error:15
}

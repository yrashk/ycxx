// N3220 6.2.3. The member name space belongs to the structure.
typedef int Check(int);
typedef int Close(void);
struct Hooks {
    Check *start;
    Close *start; //! error:12
};

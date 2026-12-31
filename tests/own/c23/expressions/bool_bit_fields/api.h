struct Switches {
    bool guard : 1;
#ifdef __cplusplus
    bool active : 1;
    bool : 0;
#else
    _Bool active : 1;
    _Bool : 0;
#endif
    bool armed : 1;
    bool sticky : 1;
};

unsigned long switches_size(void);
int read_active(const struct Switches *p);
int promoted(const struct Switches *p);
void change(struct Switches *p, int active, int armed);

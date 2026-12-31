typedef int (*Operation)(int);

int advance(int n);
Operation keep(Operation fn);
Operation pick(void);
Operation zero_result(void);
Operation null_result(void);

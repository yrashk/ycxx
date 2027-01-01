typedef enum Answer { Denied = -3, Pending = 0, Ready = 11 } Reply;
Reply echo(enum Answer value);

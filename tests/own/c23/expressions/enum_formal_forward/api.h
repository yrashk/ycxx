typedef enum { Stop = -11, Go = 31 } Command;
typedef Command Request;
typedef enum { Slow = 2, Fast = 19 } Speed;

int accept_command(Request);
void record_speed(Speed);
int relay(Command);
void announce(Speed);

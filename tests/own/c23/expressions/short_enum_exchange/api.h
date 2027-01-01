enum Level : short;
typedef enum Level : short {
    Bottom = -32768, Low = -7, Zero = 0, High = 13, Top = 32767
} Reading;

Reading echo(enum Level value);
enum Level echo(Reading value);
int widen(Reading value);
int via_peer(enum Level value);
enum Level mirror(Reading value);

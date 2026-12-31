struct Grid { char lead; int count; };
struct Reading { int status; int count; };
struct Site { int number; Grid grid; Reading reading; };
struct Details { char lead; int count; };
union Payload { int code; long raw; };
struct Header { char tag; Site site; Details details; Payload payload; };

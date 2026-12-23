// N3220 6.7.3.3p10,12,15. Implicit values restart in each tagless definition.
typedef enum { Failed = -2, Pending, Ready, Done } Status;
typedef enum { Idle, Partial, Full = 4, Final } Flush;
typedef enum { Codes, Lengths, Distances } Kind;
static_assert(Failed == -2 && Pending == -1 && Ready == 0 && Done == 1);
static_assert(Idle == 0 && Partial == 1 && Full == 4 && Final == 5);
static_assert(Codes == 0 && Lengths == 1 && Distances == 2);

// [dcl.link] and [dcl.fct]. The compiler-provided type follows the target ABI.
extern "C" {
typedef __builtin_va_list FlightCursor;
typedef FlightCursor Destination;
extern int route_flight(unsigned zone, Destination state);
extern int route_flight(unsigned zone, int state);  //! error:12
}

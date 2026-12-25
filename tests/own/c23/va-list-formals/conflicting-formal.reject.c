// REQUIRES: linux
// PARITY: #3424 tracks native C va_list integration on other targets.
typedef __builtin_va_list FlightCursor;
typedef FlightCursor Destination;
extern int route_flight(unsigned zone, Destination state);
extern int route_flight(unsigned zone, int state);  //! error:12

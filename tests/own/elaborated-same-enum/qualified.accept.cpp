// [basic.lookup.qual]. A local namesake cannot change the qualified return type.
namespace wire {
typedef enum Code { Ack, Nack } Code;
}
namespace client {
enum Code { Local };
enum wire::Code reply(wire::Code value) { return value; }
}

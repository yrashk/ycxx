// [basic.lookup.qual]. The enum belongs to wire, even when the alias has the same spelling.
namespace wire { enum Code { Ack, Nack }; }
namespace local { typedef wire::Code Code; }
enum local::Code reply(); //! error

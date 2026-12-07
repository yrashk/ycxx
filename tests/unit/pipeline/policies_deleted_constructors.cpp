#include <ycxx/capabilities.hpp>
#include <ycxx/effects/handler.hpp>
#include <ycxx/effects/runtime.hpp>
#include <ycxx/ownership/variant.hpp>

namespace caps = ycxx::capabilities;
namespace effects = ycxx::effects;
namespace ownership = ycxx::ownership;

struct Store;
struct Write;
struct Implementation { void operator()() noexcept {} };
using Token = caps::token<Store, 1>;
using Owner = ownership::linear_state;
using Handler = effects::scoped_handler<Write, Implementation>;
using Budget = effects::budget<Write, 2>;
using Choice = ownership::variant<int, long>;

#ifdef SHARE_OR_TRANSFER
void share(const Token&, const Owner&, Handler&, Budget&, const Choice&) {}

void use(Token& token, Owner& owner, Handler& handler, Budget& budget, Choice& choice) {
  share(token, owner, handler, budget, choice);
  Token moved_token(static_cast<Token&&>(token));
  Owner moved_owner(static_cast<Owner&&>(owner));
  moved_token.release();
  moved_owner.consume();
}
#else
void copy_token(Token& token) { Token copied(token); }
void copy_owner(Owner& owner) { Owner copied(owner); }
void copy_handler(Handler& handler) { Handler copied(handler); }
void move_handler(Handler& handler) { Handler moved(static_cast<Handler&&>(handler)); }
void copy_budget(Budget& budget) { Budget copied(budget); }
void move_budget(Budget& budget) { Budget moved(static_cast<Budget&&>(budget)); }
void copy_choice(Choice& choice) { Choice copied(choice); }
void move_choice(Choice& choice) { Choice moved(static_cast<Choice&&>(choice)); }
#endif

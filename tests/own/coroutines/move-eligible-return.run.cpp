#include <coroutine>

struct Item { int value; };

struct MoveTask {
  struct promise_type {
    int result = 0;
    MoveTask get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_value(Item& item) { result = item.value; }
    void return_value(Item&& item) { result = -item.value; }
    void unhandled_exception() {}
  };
  std::coroutine_handle<promise_type> handle;
};

MoveTask local() {
  Item item{1};
  co_return (item);
}

MoveTask parameter(Item item) { co_return item; }
MoveTask reference(Item& item) { co_return item; }

MoveTask static_local() {
  static Item item{4};
  co_return item;
}

int result(MoveTask task) {
  task.handle.resume();
  int value = task.handle.promise().result;
  task.handle.destroy();
  return value;
}

int main() {
  Item item{3};
  if (result(local()) != -1) return 1;
  if (result(parameter(Item{2})) != -2) return 2;
  if (result(reference(item)) != 3) return 3;
  if (result(static_local()) != 4) return 4;
  return 0;
}

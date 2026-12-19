// Run with clang++ -std=c++17 -Iinclude tests/feeding.cpp -o .device/feeding-test
#include "feeding.h"
#include <cassert>
#include <cstring>

struct Store {
  bool saved = false;
  bool writable = true;
  int writes = 0;
  int putBool(const char *key, bool value) {
    assert(std::strcmp(key, "nurseFirst") == 0);
    if (!writable) return 0;
    ++writes;
    saved = value;
    return 1;
  }
};

int main() {
  Store store;
  FeedingView view;
  assert(!view.nursing());
  assert(!view.promote(store));
  view.secondary = true;
  assert(view.nursing());
  view.home();
  assert(!view.nursing() && store.writes == 0);
  view.secondary = true;
  assert(view.promote(store));
  assert(view.nursing() && !view.secondary && store.saved);
  FeedingView restored;
  restored.preferNursing = store.saved;
  assert(restored.nursing());
  restored.secondary = true;
  assert(!restored.nursing());
  store.writable = false;
  assert(!restored.promote(store));
  assert(restored.secondary && restored.preferNursing);
  store.writable = true;
  assert(restored.promote(store));
  assert(!restored.nursing() && !restored.secondary);
  assert(!store.saved && store.writes == 2);
}

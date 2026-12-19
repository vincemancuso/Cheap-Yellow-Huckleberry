#pragma once

struct FeedingView {
  bool preferNursing = false;
  bool secondary = false;

  bool nursing() const { return preferNursing != secondary; }
  void home() { secondary = false; }

  template <typename Store>
  bool promote(Store &storage) {
    if (!secondary) return false;
    const bool next = nursing();
    if (!storage.putBool("nurseFirst", next)) return false;
    preferNursing = next;
    home();
    return true;
  }
};

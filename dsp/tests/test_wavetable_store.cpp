#include <doctest/doctest.h>
#include <moire/sine_table.hpp>
#include <moire/wavetable_store.hpp>

#include <atomic>
#include <thread>
#include <vector>

TEST_CASE("WavetableStore: default has zero frames") {
  moire::WavetableStore store;
  CHECK(store.numFrames() == 0);
}

TEST_CASE("WavetableStore: loadWavetable publishes the new snapshot") {
  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  store.loadWavetable(sine, 1);
  CHECK(store.numFrames() == 1);
  const auto i = store.activeIndex();
  CHECK(store.snapshot(i).num_frames == 1);
  CHECK(store.snapshot(i).frames.size() == 1);
}

TEST_CASE("WavetableStore: invalid load clears any previously loaded snapshot") {
  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  store.loadWavetable(sine, 1);
  REQUIRE(store.numFrames() == 1);

  std::vector<float> tiny(10, 0.0f);  // データが足りない
  store.loadWavetable(tiny, 1);
  CHECK(store.numFrames() == 0);
}

TEST_CASE("WavetableStore: concurrent loadWavetable vs reader stays consistent") {
  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  std::vector<float> two(2 * moire::kFrameSize);
  for (std::size_t i = 0; i < moire::kFrameSize; ++i) {
    two[i] = 0.5f;
    two[moire::kFrameSize + i] = -0.5f;
  }
  store.loadWavetable(sine, 1);

  std::atomic<bool> stop{false};
  std::thread loader([&] {
    int i = 0;
    while (!stop.load(std::memory_order_relaxed)) {
      if (i % 2 == 0) store.loadWavetable(sine, 1);
      else store.loadWavetable(two, 2);
      ++i;
    }
  });

  bool ok = true;
  for (int i = 0; i < 100000; ++i) {
    const auto idx = store.activeIndex();
    const auto& snap = store.snapshot(idx);
    if (snap.num_frames != 0 && snap.frames.size() != snap.num_frames) {
      ok = false;
      break;
    }
  }
  stop.store(true, std::memory_order_relaxed);
  loader.join();
  CHECK(ok);
}

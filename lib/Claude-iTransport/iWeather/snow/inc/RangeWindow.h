#pragma once
// The last N readings of a rangefinder looking down at the snow (or the
// ground), and their median.
//
// One reading can hit a falling flake, a leaf or a passing cat, or find no
// target at all: the median of a minute's readings doesn't move for a few
// of those, where a mean would. A reading without a valid target is kept
// as "missing", so the window stays true to time (N slots are always N
// periods) and validPct() says how well the target is seen.
//
// The median needs at least minValid valid readings in the window; with
// fewer there is none, rather than a number from a few odd readings.
//
// Plain logic: no clock, no allocation, one thread. RAM: 2 bytes a slot
// and two counters. median() sorts a copy on the stack (2 bytes a slot,
// O(n^2) insertion sort: call it when a value is wanted, not every pass).
#include <stddef.h>
#include <stdint.h>

namespace snow {

template <size_t N>
class RangeWindow {
	static_assert(N > 0 && N <= 1024, "RangeWindow: 1..1024 slots");
public:
	static constexpr uint16_t kMissing = 0xFFFF;

	// minValid 0 is taken as 1: a median of nothing doesn't exist.
	explicit RangeWindow(size_t minValid = N / 2) : _minValid(minValid == 0 ? 1 : minValid) {}

	// One period's reading: a valid distance in mm, or addMissing().
	void add(uint16_t mm) { put(mm); }
	void addMissing() { put(kMissing); }
	void clear() { _next = 0; _count = 0; }

	size_t size() const { return _count; }      // slots filled, 0..N
	size_t valid() const {
		size_t n = 0;
		for (size_t i = 0; i < _count; ++i) n += _mm[i] != kMissing;
		return n;
	}
	// Valid readings of those in the window, 0..100 (0 when empty).
	uint8_t validPct() const { return _count == 0 ? 0 : static_cast<uint8_t>(valid() * 100u / _count); }

	// The median in mm; the lower of the middle two for an even number.
	// false (mm untouched) with fewer than minValid valid readings.
	bool median(uint16_t *mm) const {
		uint16_t s[N];
		size_t n = 0;
		for (size_t i = 0; i < _count; ++i) {
			const uint16_t v = _mm[i];
			if (v == kMissing) continue;
			size_t j = n++;
			for (; j > 0 && s[j - 1] > v; --j) s[j] = s[j - 1];
			s[j] = v;
		}
		if (n < _minValid) return false;
		*mm = s[(n - 1) / 2];
		return true;
	}

private:
	void put(uint16_t v) {
		_mm[_next] = v;
		_next = _next + 1 == N ? 0 : _next + 1;
		if (_count < N) ++_count;
	}

	uint16_t _mm[N] = {};
	size_t _next = 0, _count = 0;
	size_t _minValid;
};

} // namespace snow

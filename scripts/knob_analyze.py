#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Analyse a session of the channel knob logger.

The input is the CSV written by scripts/knob_capture.py. The ENTER key presses
in the session are marks made by the person turning the knob, and what they
mean depends on the mode:

  seat    Every mark is made when the knob rests in a detent, so there must be
          exactly one tick between two marks. The closing three quick presses
          that end a session are ignored.
  rev     Every mark is made at the end of a full revolution, 20 ticks.
  pushes  The marks are in pairs, before and after a group of slight pushes on
          the knob that spring back to the same detent: the ticks inside a pair
          must add up to zero. Between two pairs the knob is moved one click.

The pin states of the session are replayed through several decoders, including
the firmware one, so that a decoder can be evaluated on a recording without a
radio. To try another decoder add a function to DECODERS, it gets the list of
pin states, (B << 1) | A, and the initial state, and returns the tick for each
state: 1 clockwise, -1 counter-clockwise, 0 for no tick.
"""

import argparse
import csv
from collections import Counter

GRAY_CW = [3, 1, 0, 2]  # pin states in clockwise order


def gray_step(a, b):
    """+1 clockwise, -1 counter-clockwise, 0 no move, 2 a state was missed."""
    if a == b:
        return 0
    d = (GRAY_CW.index(b) - GRAY_CW.index(a)) % 4
    return 1 if d == 1 else -1 if d == 3 else 2


# ----------------------------------------------------------------------------
# Decoders that can be replayed on the pin states
# ----------------------------------------------------------------------------
def dec_b_edge(states, init):
    """Firmware decoder: a tick for each change of pin B, direction from A."""
    prev, direction, out = init, 0, []
    for p in states:
        changed = p ^ prev
        tick = 0
        if changed & 2:
            if changed != 3:
                direction = 1 if (((p >> 1) ^ p) & 1) else -1
            tick = direction
        out.append(tick)
        prev = p
    return out


# Half step state machine of lib/qdec, used by the firmware before
_S, _CWA, _CWB, _CWC, _MID, _CCWA, _CCWB, _CCWC = range(8)
_CW, _CCW = 0x80, 0x40
_HALF = [
    [_MID, _CWA, _CCWA, _S],
    [_CW | _MID, _CWA, _S, _S],
    [_S, _S, _S, _S],
    [_MID, _MID, _CWC, _S | _CW],
    [_MID, _CCWC, _CWC, _S],
    [_CCW | _MID, _S, _CCWA, _S],
    [_S, _S, _S, _S],
    [_MID, _CCWC, _MID, _S | _CCW],
]


def dec_half_step(states, init):
    """The half step table of lib/qdec."""
    st, out = _S, []
    for p in states:
        n = _HALF[st][p]
        st = n & 7
        ev = n & 0xC0
        out.append(1 if ev == _CW else -1 if ev == _CCW else 0)
    return out


def dec_window(up, down):
    """Count the steps of the Gray code q and the ticks n: tick clockwise when
    q >= 2n + up and counter-clockwise when q <= 2n - down."""

    def decode(states, init):
        prev, q, n, d, out = init, 0, 0, 0, []
        for p in states:
            s = gray_step(prev, p)
            prev = p
            if s in (1, -1):
                d = s
                q += s
            elif s == 2:
                q += 2 * d
            tick = 0
            if q >= 2 * n + up:
                n += 1
                tick = 1
            elif q <= 2 * n - down:
                n -= 1
                tick = -1
            out.append(tick)
        return out

    return decode


DECODERS = {
    "B edge (firmware)": dec_b_edge,
    "half step table": dec_half_step,
    "window 2/2": dec_window(2, 2),
    "window 2/1": dec_window(2, 1),
}


# ----------------------------------------------------------------------------
def load(path):
    """Return the events of a session as (seconds, type, a, b)."""
    events = []
    with open(path, encoding="utf-8") as f:
        for t, kind, a, b, _x in csv.reader(f):
            events.append((float(t) / 1e6, kind, int(a), int(b)))
    return events


def split_marks(events):
    """ENTER presses of a session without the closing three quick ones."""
    presses = [t for t, kind, a, _ in events if kind == "K" and a == 1]
    if len(presses) >= 3 and presses[-1] - presses[-3] < 1.5:
        return presses[:-3], 3
    return presses, 0


class Session:
    def __init__(self, events):
        self.events = events
        self.init = next(e[2] for e in events if e[1] == "H")
        self.edges = [(t, a) for t, kind, a, _ in events if kind == "E"]
        self.ticks = [(t, a) for t, kind, a, _ in events if kind == "T"]
        self.marks, self.closing = split_marks(events)
        self.times = [t for t, _ in self.edges]
        self.states = [s for _, s in self.edges]

    def state_at(self, t):
        state = self.init
        for tt, s in self.edges:
            if tt > t:
                break
            state = s
        return state

    def replay(self, decoder):
        return decoder(self.states, self.init)

    def net(self, out, t0, t1):
        return sum(o for t, o in zip(self.times, out) if t0 < t <= t1)

    def count(self, out, t0, t1):
        return sum(abs(o) for t, o in zip(self.times, out) if t0 < t <= t1)


def print_overview(s):
    total = sum(a for _, a in s.ticks)
    print(
        f"{ s.events[-1][0]:.1f} s, {len(s.edges)} edges, {len(s.ticks)} ticks "
        f"(+{sum(1 for _, a in s.ticks if a > 0)} -{sum(1 for _, a in s.ticks if a < 0)}), "
        f"{len(s.marks)} marks (+{s.closing} closing), start state {s.init}"
    )
    if any(e[1] == "O" for e in s.events):
        print("WARNING: the radio reported an overflow, records were lost")

    jumps, prev, gaps, pt = 0, s.init, [], 0.0
    for t, st in s.edges:
        if gray_step(prev, st) == 2:
            jumps += 1
        gaps.append((t - pt) * 1000)
        prev, pt = st, t
    a_edges = b_edges = 0
    prev = s.init
    for _, st in s.edges:
        a_edges += (st ^ prev) & 1
        b_edges += ((st ^ prev) >> 1) & 1
        prev = st
    print(
        f"missed states: {jumps}; edges on pin A: {a_edges}, on pin B: {b_edges}; "
        f"edges less than 1 ms / 20 ms after the previous one: "
        f"{sum(1 for g in gaps[1:] if g < 1)} / {sum(1 for g in gaps[1:] if g < 20)}"
    )
    return total


def report_seat(s, expected, details):
    bounds = [0.0] + s.marks
    total = sum(a for _, a in s.ticks)
    sign = 1 if total >= 0 else -1
    print(f"\nTicks between marks, expected {expected * sign:+d} for each:")
    for name, fn in list(DECODERS.items()) + [("firmware (T records)", None)]:
        if fn is None:
            out = None
            per = [
                sum(a for t, a in s.ticks if t0 < t <= t1)
                for t0, t1 in zip(bounds[:-1], bounds[1:])
            ]
        else:
            out = s.replay(fn)
            per = [s.net(out, t0, t1) for t0, t1 in zip(bounds[:-1], bounds[1:])]
        body = per[1:]  # before the first mark is not a full interval
        late = sum(1 for n in body if abs(n) < abs(expected))
        extra = sum(1 for n in body if abs(n) > abs(expected))
        if out is None:
            tk = list(s.ticks)
        else:
            tk = [(t, o) for t, o in zip(s.times, out) if o]
        # A tick followed by the opposite one less than 300 ms later
        flicker = sum(1 for (t0, x), (t1, y) in zip(tk, tk[1:]) if x != y and t1 - t0 < 0.3)
        print(
            f"  {name:22s} total {sum(per):+4d}  late {late:3d}  extra {extra:3d}  "
            f"flicker {flicker:3d}  per interval {dict(sorted(Counter(body).items()))}"
        )

    if details:
        print("\n  mark  time(s)  seat  ticks  edges  last edge->mark(ms)")
        for i, m in enumerate(s.marks):
            t0 = s.marks[i - 1] if i else 0.0
            nt = sum(1 for t, _ in s.ticks if t0 < t <= m)
            ne = sum(1 for t, _ in s.edges if t0 < t <= m)
            last = max([t for t, _ in s.edges if t <= m] or [0])
            print(f"  {i:4d} {m:8.1f}  {s.state_at(m)}   {nt:5d} {ne:6d}  {(m - last) * 1000:10.0f}")
    seats = Counter(s.state_at(m) for m in s.marks)
    print(f"\nPin state at the marks: {dict(sorted(seats.items()))}")


def report_pushes(s):
    groups = [(s.marks[i], s.marks[i + 1]) for i in range(0, len(s.marks) - 1, 2)]
    print(f"\n{len(groups)} groups of pushes")
    for name, fn in list(DECODERS.items()) + [("firmware (T records)", None)]:
        if fn is None:
            inside = [sum(abs(x) for t, x in s.ticks if a < t <= b) for a, b in groups]
            nets = [sum(x for t, x in s.ticks if a < t <= b) for a, b in groups]
            moves = [
                sum(x for t, x in s.ticks if b0 < t <= a1)
                for (_, b0), (a1, _) in zip(groups, groups[1:])
            ]
        else:
            out = s.replay(fn)
            inside = [s.count(out, a, b) for a, b in groups]
            nets = [s.net(out, a, b) for a, b in groups]
            moves = [s.net(out, b0, a1) for (_, b0), (a1, _) in zip(groups, groups[1:])]
        print(
            f"  {name:22s} ticks inside groups {sum(inside):4d}, groups left with a net tick "
            f"{sum(1 for n in nets if n):3d}, ticks per click between groups "
            f"{dict(sorted(Counter(moves).items()))}"
        )


def main():
    ap = argparse.ArgumentParser(description="Analyse a channel knob log")
    ap.add_argument("session", help="CSV written by knob_capture.py")
    ap.add_argument("--mode", choices=["seat", "rev", "pushes"], default="seat")
    ap.add_argument("--details", action="store_true", help="list every mark")
    args = ap.parse_args()

    s = Session(load(args.session))
    print_overview(s)
    if args.mode == "pushes":
        report_pushes(s)
    else:
        report_seat(s, 20 if args.mode == "rev" else 1, args.details)


if __name__ == "__main__":
    main()

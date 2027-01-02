"""Packs a picture of up to 16 flat colors into the bytes app/packed.h draws. The same file in every
Sample Found firmware for the FM-1.

The bytes are read as bits, the high one first. Four bits are the bits in a color (its depth), and four
the order the lengths are written in. Then each row is runs, none past the row's end: a 1 copies the row
above (the row over the first is all color 0) and a 0 is followed by a color. A run's length less one is
in Exp-Golomb code of that order. The shortest runs for each row are found by trying them all."""


def length(n, order):
    v = n - 1 + (1 << order)
    return "0" * (v.bit_length() - 1 - order) + format(v, "b")


def bits(w, h, values, depth, order):
    above, out = [0] * w, []
    for y in range(h):
        row = values[y * w:(y + 1) * w]
        best = [None] * w + [(0, None, None)]           # from each column: bits to the end, this run, the next column
        for x in range(w - 1, -1, -1):
            for lead, same in (("1", lambda c: row[c] == above[c]), ("0" + format(row[x], "0%db" % depth), lambda c: row[c] == row[x])):
                end = x
                while end < w and same(end):
                    end += 1
                    run = lead + length(end - x, order)
                    total = len(run) + best[end][0]
                    if best[x] is None or total < best[x][0]:
                        best[x] = (total, run, end)
        x = 0
        while x < w:
            out.append(best[x][1])
            x = best[x][2]
        above = row
    return "".join(out)


def pack(w, h, values):
    """The picture's color numbers, row after row, as bytes: the order that packs it smallest."""
    values = list(values)
    depth = max(1, max(values).bit_length())
    if w > 240 or depth > 4 or len(values) != w * h:
        raise ValueError("a packed picture is 240 wide at most, in 16 colors at most")
    text = min((format(depth, "04b") + format(k, "04b") + bits(w, h, values, depth, k) for k in range(6)), key=len)
    text += "0" * (-len(text) % 8)
    return [int(text[i:i + 8], 2) for i in range(0, len(text), 8)]

"""One-off: builds OEncounters.esp from the OMania encounter plugins (no OMania master).
usage: python -I build_esp.py <OManiaEncounters.esp> <WakeUpInJail.esp> <OMania.esp> <out.esp> <out.seq>"""
import struct
import sys


def parse(buf, p, end):
    out = []
    while p < end:
        tag = buf[p:p + 4]
        if tag == b"GRUP":
            size, label, gtype = struct.unpack("<I4si", buf[p + 4:p + 16])
            out.append(["GRUP", label, gtype, buf[p + 16:p + 24], parse(buf, p + 24, p + size)])
            p += size
        else:
            size, flags, fid = struct.unpack("<III", buf[p + 4:p + 16])
            if flags & 0x40000:  # compressed: not one of ours
                p += 24 + size
                continue
            subs, q, stop = [], p + 24, p + 24 + size
            while q < stop:
                n = struct.unpack("<H", buf[q + 4:q + 6])[0]
                subs.append([buf[q:q + 4], buf[q + 6:q + 6 + n]])
                q += 6 + n
            out.append([tag, flags, fid, buf[p + 16:p + 24], subs])
            p = stop
    return out


def emit(nodes):
    out = b""
    for n in nodes:
        if n[0] == "GRUP":
            body = emit(n[4])
            out += b"GRUP" + struct.pack("<I4si", len(body) + 24, n[1], n[2]) + n[3] + body
        else:
            body = b"".join(t + struct.pack("<H", len(d)) + d for t, d in n[4])
            out += n[0] + struct.pack("<III", len(body), n[1], n[2]) + n[3] + body
    return out


def load(path):
    b = open(path, "rb").read()
    return b, parse(b, 24 + struct.unpack("<I", b[4:8])[0], len(b))


def walk(nodes):
    for n in nodes:
        if n[0] == "GRUP":
            yield from walk(n[4])
        else:
            yield n


def remap(nodes, idmap):
    """idmap: full old id -> full new id, replaced wherever the 4 bytes occur."""
    pairs = [(struct.pack("<I", a), struct.pack("<I", b)) for a, b in idmap.items()]

    def fix(d):
        out, i = bytearray(d), 0
        while i <= len(out) - 4:
            for a, b in pairs:
                if out[i:i + 4] == a:
                    out[i:i + 4] = b
                    i += 3
                    break
            i += 1
        return bytes(out)

    for n in nodes:
        if n[0] == "GRUP":
            if n[2] != 0:
                n[1] = fix(n[1])
            remap(n[4], idmap)
        else:
            n[2] = idmap.get(n[2], n[2])
            for s in n[4]:
                if s[0] not in (b"EDID", b"NAM1", b"FULL", b"RNAM") or len(s[1]) == 4:
                    s[1] = fix(s[1])


def rename(nodes, pairs):
    for n in walk(nodes):
        for s in n[4]:
            for a, b in pairs:
                if s[0] in (b"VMAD",):
                    s[1] = s[1].replace(struct.pack("<H", len(a)) + a, struct.pack("<H", len(b)) + b)
                elif s[0] in (b"EDID", b"FULL", b"ALID"):
                    s[1] = s[1].replace(a, b)


def main():
    enc, wake, om, out, seq = sys.argv[1:6]
    _, e = load(enc)
    _, w = load(wake)
    _, o = load(om)

    ids = {n[2] for n in walk(e)}
    print("encounter ids use index", {i >> 24 for i in ids}, "count", len(ids))
    remap(e, {i: 0x01000000 | (i & 0xFFFFFF) for i in ids})
    rename(e, [(b"OManiaDrunkTIF", b"OEDrunkTIF"), (b"OManiaDrunk", b"OEDrunk"), (b"OMania ", b"OEncounters ")])

    ids = {n[2] for n in walk(w)}
    print("wake ids", [hex(i) for i in ids])
    remap(w, {i: 0x01000800 for i in ids})
    rename(w, [(b"QF_AF_WakeUpInJailQuest_01", b"QF_OEWakeUpInJailQuest_01"),
               (b"AF_WakeUpInJailQuest", b"OEWakeUpInJailQuest"), (b"AF Wake Up In Jail", b"Wake Up in Jail")])

    drug = [n for n in walk(o) if (n[2] & 0xFFFFFF) in (0x9E8, 0x9E9)]
    assert len(drug) == 2
    remap(drug, {n[2]: 0x01000801 if (n[2] & 0xFFFFFF) == 0x9E8 else 0x01000802 for n in drug})
    rename(drug, [(b"OManiaDrugged", b"OEDrugged")])

    stamp = b"\0" * 8
    tops = {n[1]: n for n in e}
    tops[b"QUST"][4] += w[0][4]
    for n in drug:
        e.append(["GRUP", n[0], 0, stamp, [n]])
    order = [b"GLOB", b"MGEF", b"SPEL", b"DIAL", b"QUST", b"PACK", b"DLBR"]
    e.sort(key=lambda n: order.index(n[1]))

    count = sum(1 for _ in walk(e))

    def groups(nodes):
        return sum(1 + groups(n[4]) for n in nodes if n[0] == "GRUP")

    hi = max(n[2] & 0xFFFFFF for n in walk(e))
    subs = [(b"HEDR", struct.pack("<fII", 1.71, count + groups(e), hi + 1)), (b"CNAM", b"\0"),
            (b"MAST", b"Skyrim.esm\0"), (b"DATA", b"\0" * 8)]
    body = b"".join(t + struct.pack("<H", len(d)) + d for t, d in subs)
    head = b"TES4" + struct.pack("<III", len(body), 0x200, 0) + struct.pack("<IHH", 0, 44, 0) + body
    data = head + emit(e)
    for n in walk(e):
        for t, d in n[4]:
            if b"OMania" in d:
                print("OMania name left:", n[0], hex(n[2]), t, d[:120])
    assert b"OMania" not in data
    open(out, "wb").write(data)
    open(seq, "wb").write(struct.pack("<I", 0x01000F18))
    print("wrote", out, len(data), "records", count, "next id", hex(hi + 1))


main()

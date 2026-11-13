"""Minimal reader/writer for flattened device trees (dtb), without dtc.

    python3 fdt.py dump  <in.dtb>
    python3 fdt.py gicv2 <in.dtb> <out.dtb>

`gicv2` rewrites the interrupt controller node that `qvm` generates (compatible "arm,gic-v3") so that it declares
a GICv2 (compatible "arm,gic-400"). The addresses come from the node's own `reg` list: the first region is the
distributor, the 8 KB region is the memory-mapped CPU interface (docs/studies/S05). Everything else is copied
unchanged. Written for this project."""
import struct, sys

FDT_MAGIC, BEGIN, END, PROP, NOP, ENDTREE = 0xD00DFEED, 1, 2, 3, 4, 9

class Node:
    def __init__(self, name):
        self.name, self.props, self.children = name, [], []      # props: list of [name, bytes]
    def prop(self, name):
        return next((p for p in self.props if p[0] == name), None)

def parse(blob):
    (magic, total, off_struct, off_strings, off_rsv, ver, _lc, boot_cpu, size_strings, size_struct) = struct.unpack(">10I", blob[:40])
    if magic != FDT_MAGIC:
        raise ValueError("not a dtb")
    strings = blob[off_strings:off_strings + size_strings]
    rsv = blob[off_rsv:off_struct]
    pos, stack, root = off_struct, [], None
    while True:
        tok = struct.unpack(">I", blob[pos:pos + 4])[0]; pos += 4
        if tok == BEGIN:
            end = blob.index(b"\0", pos); node = Node(blob[pos:end].decode()); pos = (end + 4) & ~3
            if stack: stack[-1].children.append(node)
            else: root = node
            stack.append(node)
        elif tok == END:
            stack.pop()
        elif tok == PROP:
            length, noff = struct.unpack(">II", blob[pos:pos + 8]); pos += 8
            name = strings[noff:strings.index(b"\0", noff)].decode()
            stack[-1].props.append([name, bytes(blob[pos:pos + length])]); pos = (pos + length + 3) & ~3
        elif tok == ENDTREE:
            break
    return dict(root=root, rsv=rsv, boot_cpu=boot_cpu, version=ver)

def serialize(tree):
    strtab, offs = bytearray(), {}
    def sname(n):
        if n not in offs:
            offs[n] = len(strtab); strtab.extend(n.encode() + b"\0")
        return offs[n]
    out = bytearray()
    def emit(node):
        out.extend(struct.pack(">I", BEGIN)); out.extend(node.name.encode() + b"\0"); out.extend(b"\0" * (-len(out) % 4))
        for name, val in node.props:
            out.extend(struct.pack(">III", PROP, len(val), sname(name))); out.extend(val); out.extend(b"\0" * (-len(out) % 4))
        for c in node.children: emit(c)
        out.extend(struct.pack(">I", END))
    emit(tree["root"]); out.extend(struct.pack(">I", ENDTREE))
    rsv = tree["rsv"]
    off_rsv = 40; off_struct = off_rsv + len(rsv); off_strings = off_struct + len(out); total = off_strings + len(strtab)
    hdr = struct.pack(">10I", FDT_MAGIC, total, off_struct, off_strings, off_rsv, tree["version"], 16, tree["boot_cpu"], len(strtab), len(out))
    return hdr + rsv + bytes(out) + bytes(strtab)

def walk(node, path="/"):
    yield path, node
    for c in node.children:
        yield from walk(c, path + ("" if path == "/" else "/") + c.name)

def dump(tree):
    for path, n in walk(tree["root"]):
        print(path)
        for name, val in n.props:
            shown = val.decode(errors="replace").replace("\0", "|") if val and all(32 <= b < 127 or b == 0 for b in val) else val.hex()
            print("    %s = %s" % (name, shown))

def regions(val):
    """(address, size) pairs of a reg property with two address cells and two size cells."""
    cells = struct.unpack(">%dI" % (len(val) // 4), val)
    return [((cells[i] << 32) | cells[i + 1], (cells[i + 2] << 32) | cells[i + 3]) for i in range(0, len(cells), 4)]

def gicv2(tree):
    hits = [n for _, n in walk(tree["root"]) if n.name.startswith("interrupt-controller@") and n.prop("compatible") and b"arm,gic-v3" in n.prop("compatible")[1]]
    if len(hits) != 1:
        raise SystemExit("expected one arm,gic-v3 interrupt controller node, found %d" % len(hits))
    n = hits[0]
    regs = regions(n.prop("reg")[1])
    gicd = regs[0][0]
    gicc = [a for a, size in regs[1:] if size == 0x2000]           # a GICv2 CPU interface is 8 KB
    if len(gicc) != 1:
        raise SystemExit("no single 8 KB CPU interface region in %s" % regs)
    n.prop("compatible")[1] = b"arm,gic-400\0"
    n.prop("reg")[1] = struct.pack(">8I", 0, gicd, 0, 0x1000, 0, gicc[0], 0, 0x2000)     # GICD (4 KB) and GICC (8 KB)
    n.props = [p for p in n.props if p[0] not in ("#redistributor-regions", "redistributor-stride")]
    return "%s: distributor 0x%x, CPU interface 0x%x" % (n.name, gicd, gicc[0])

if __name__ == "__main__":
    if len(sys.argv) >= 3 and sys.argv[1] == "dump":
        dump(parse(open(sys.argv[2], "rb").read()))
    elif len(sys.argv) == 4 and sys.argv[1] == "gicv2":
        t = parse(open(sys.argv[2], "rb").read()); msg = gicv2(t)
        open(sys.argv[3], "wb").write(serialize(t)); print("rewrote", msg)
    else:
        sys.exit(__doc__)

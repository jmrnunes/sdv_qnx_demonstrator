/* Rewrite the interrupt controller node of the device tree that qvm generates for a guest: from a GICv3 (compatible
 * "arm,gic-v3") to the GICv2 (compatible "arm,gic-400") that the Pi 4 has (docs/studies/S05).
 *   fdt_gicv2 <in.dtb> <out.dtb>
 * The distributor address is the first region of the node's `reg`, the CPU interface the region of 8 KB (the other regions,
 * the redistributor, are dropped); `#redistributor-regions` and `redistributor-stride` are removed. Everything else is
 * copied unchanged. This is the same rewrite as fdt.py gicv2, but it runs on the Pi (no Python there), so the guest can
 * start at boot without the laptop. Plain C with no operating-system calls, so it can be tested on the laptop.
 * Written for this project. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BEGIN 1
#define END 2
#define PROP 3
#define NOP 4
#define ENDTREE 9

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void wr32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static uint32_t up4(uint32_t n) { return (n + 3) & ~3u; }

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); if (!f) { perror(path); exit(1); }
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc((size_t)len); if (!b || fread(b, 1, (size_t)len, f) != (size_t)len) { perror("read"); exit(1); }
    fclose(f); *n = (size_t)len; return b;
}

int main(int argc, char **argv)
{
    if (argc != 3) { fprintf(stderr, "usage: %s in.dtb out.dtb\n", argv[0]); return 2; }
    size_t n; uint8_t *d = slurp(argv[1], &n);
    if (n < 40 || rd32(d) != 0xD00DFEED) { fprintf(stderr, "not a dtb\n"); return 1; }
    uint32_t off_struct = rd32(d + 8), off_strings = rd32(d + 12), size_strings = rd32(d + 32), size_struct = rd32(d + 36);
    const uint8_t *st = d + off_struct; const char *strs = (const char *)d + off_strings;
    uint8_t *out = calloc(1, n + 64); size_t hdr_len = off_struct;               /* header and reservation map, copied as they are */
    memcpy(out, d, hdr_len);
    uint8_t *os = out + off_struct; uint32_t o = 0;

    /* Pass over the structure block, copying it; inside the interrupt controller node, rewrite or drop properties. */
    int depth = 0, gic_depth = -1, found = 0; uint32_t p = 0;
    /* A node is the GICv3 one if its `compatible` says so; compatible may come after reg, so look ahead in the node. */
    for (;;) {
        uint32_t tok = rd32(st + p); p += 4;
        if (tok == BEGIN) {
            const char *name = (const char *)st + p; uint32_t nl = (uint32_t)strlen(name) + 1;
            int is_gic = strncmp(name, "interrupt-controller@", 21) == 0, v3 = 0;
            if (is_gic) {                                                       /* scan this node's own properties */
                uint32_t q = p + up4(nl); int dd = 0;
                for (;;) {
                    uint32_t t = rd32(st + q); q += 4;
                    if (t == PROP) {
                        uint32_t len = rd32(st + q), no = rd32(st + q + 4); q += 8;
                        if (dd == 0 && strcmp(strs + no, "compatible") == 0 && memmem(st + q, len, "arm,gic-v3", 10)) v3 = 1;
                        q += up4(len);
                    } else if (t == BEGIN) { dd++; q += up4((uint32_t)strlen((const char *)st + q) + 1); }
                    else if (t == END) { if (dd == 0) break; dd--; }
                    else if (t == ENDTREE) break;
                }
            }
            depth++; if (v3) { gic_depth = depth; found++; }
            wr32(os + o, BEGIN); o += 4; memcpy(os + o, name, nl); memset(os + o + nl, 0, up4(nl) - nl); o += up4(nl); p += up4(nl);
        } else if (tok == END) {
            if (depth == gic_depth) gic_depth = -1;
            depth--; wr32(os + o, END); o += 4;
        } else if (tok == PROP) {
            uint32_t len = rd32(st + p), no = rd32(st + p + 4); const uint8_t *val = st + p + 8; p += 8 + up4(len);
            const char *pn = strs + no;
            if (depth == gic_depth && gic_depth > 0) {
                if (strcmp(pn, "#redistributor-regions") == 0 || strcmp(pn, "redistributor-stride") == 0) continue;     /* dropped */
                if (strcmp(pn, "compatible") == 0) {
                    static const char v2[] = "arm,gic-400"; wr32(os + o, PROP); wr32(os + o + 4, sizeof v2); wr32(os + o + 8, no);
                    memcpy(os + o + 12, v2, sizeof v2); memset(os + o + 12 + sizeof v2, 0, up4(sizeof v2) - sizeof v2); o += 12 + up4(sizeof v2); continue;
                }
                if (strcmp(pn, "reg") == 0) {
                    if (len % 16) { fprintf(stderr, "reg is not 2+2 cells per region\n"); return 1; }
                    uint64_t gicd = (uint64_t)rd32(val) << 32 | rd32(val + 4), gicc = 0; int ncc = 0;
                    for (uint32_t r = 1; r < len / 16; r++) {
                        uint64_t size = (uint64_t)rd32(val + 16 * r + 8) << 32 | rd32(val + 16 * r + 12);
                        if (size == 0x2000) { gicc = (uint64_t)rd32(val + 16 * r) << 32 | rd32(val + 16 * r + 4); ncc++; }
                    }
                    if (ncc != 1) { fprintf(stderr, "no single 8 KB CPU interface region\n"); return 1; }
                    wr32(os + o, PROP); wr32(os + o + 4, 32); wr32(os + o + 8, no);
                    wr32(os + o + 12, (uint32_t)(gicd >> 32)); wr32(os + o + 16, (uint32_t)gicd); wr32(os + o + 20, 0); wr32(os + o + 24, 0x1000);
                    wr32(os + o + 28, (uint32_t)(gicc >> 32)); wr32(os + o + 32, (uint32_t)gicc); wr32(os + o + 36, 0); wr32(os + o + 40, 0x2000);
                    o += 44; printf("fdt_gicv2: distributor 0x%llx, CPU interface 0x%llx\n", (unsigned long long)gicd, (unsigned long long)gicc); continue;
                }
            }
            wr32(os + o, PROP); wr32(os + o + 4, len); wr32(os + o + 8, no); memcpy(os + o + 12, val, len); memset(os + o + 12 + len, 0, up4(len) - len); o += 12 + up4(len);
        } else if (tok == NOP) { wr32(os + o, NOP); o += 4; }
        else if (tok == ENDTREE) { wr32(os + o, ENDTREE); o += 4; break; }
        else { fprintf(stderr, "bad token %u\n", tok); return 1; }
    }
    if (found != 1) { fprintf(stderr, "expected one arm,gic-v3 interrupt controller node, found %d\n", found); return 1; }
    (void)size_struct;
    /* strings follow the structure block unchanged; fix the header */
    memcpy(out + off_struct + o, d + off_strings, size_strings);
    wr32(out + 4, off_struct + o + size_strings); wr32(out + 12, off_struct + o); wr32(out + 36, o);
    FILE *f = fopen(argv[2], "wb"); if (!f || fwrite(out, 1, off_struct + o + size_strings, f) != off_struct + o + size_strings) { perror(argv[2]); return 1; }
    fclose(f); return 0;
}

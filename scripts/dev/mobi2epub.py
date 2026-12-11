"""Reference MOBI (KF7) / AZW3 (KF8) -> EPUB converter, the prototype of lib/Mobi.

usage: mobi2epub.py <in.mobi|azw3|azw|prc> <out.epub>

Formats followed from public descriptions (MobileRead wiki) and the open readers (calibre's mobi reader,
foliate-js mobi.js); written from scratch. No DRM: an encrypted file is refused.
"""
import html
import re
import struct
import sys
import zipfile
from html.parser import HTMLParser

NULL = 0xFFFFFFFF
B32 = "0123456789ABCDEFGHIJKLMNOPQRSTUV"


class MobiError(Exception):
    pass


def u16(b, o):
    return struct.unpack_from(">H", b, o)[0]


def u32(b, o):
    return struct.unpack_from(">I", b, o)[0]


# ---------------------------------------------------------------- PDB, headers

class Pdb:
    def __init__(self, data):
        if len(data) < 78:
            raise MobiError("too short")
        self.data = data
        self.type = data[60:68]
        n = u16(data, 76)
        offs = [u32(data, 78 + 8 * i) for i in range(n)] + [len(data)]
        self.records = [data[offs[i]:offs[i + 1]] for i in range(n)]


class Header:
    """PalmDOC + MOBI + EXTH headers of one book part (record `base`)."""

    def __init__(self, pdb, base):
        r0 = pdb.records[base]
        self.base = base
        self.compression, _, self.text_length, self.text_records, self.record_size, self.encryption = \
            struct.unpack_from(">HHIHHH", r0, 0)
        if r0[16:20] != b"MOBI":
            raise MobiError("no MOBI header")
        self.length = u32(r0, 20)
        self.encoding = u32(r0, 28)
        self.version = u32(r0, 0x24)
        self.first_nonbook = u32(r0, 0x50)
        fn_off, fn_len = u32(r0, 0x54), u32(r0, 0x58)
        self.title = r0[fn_off:fn_off + fn_len]
        self.language_code = u32(r0, 0x5C)
        self.first_image = u32(r0, 0x6C)
        exth_flags = u32(r0, 0x80)
        self.extra_flags = u16(r0, 0xF2) if self.length >= 0xE4 else 0
        self.ncx = u32(r0, 0xF4) if self.length >= 0xE8 else NULL
        self.kf8 = self.version >= 8
        if self.kf8:
            self.fdst = u32(r0, 0xC0)
            self.frag = u32(r0, 0xF8)
            self.skel = u32(r0, 0xFC)
            self.guide = u32(r0, 0x104)
        self.exth = {}
        if exth_flags & 0x40:
            e = 16 + self.length
            if r0[e:e + 4] == b"EXTH":
                count = u32(r0, e + 8)
                p = e + 12
                for _ in range(count):
                    t, ln = u32(r0, p), u32(r0, p + 4)
                    self.exth.setdefault(t, []).append(r0[p + 8:p + ln])
                    p += ln
        self.codec = "utf-8" if self.encoding == 65001 else "cp1252"

    def exth_int(self, t):
        v = self.exth.get(t)
        return u32(v[0], 0) if v and len(v[0]) >= 4 else None

    def exth_str(self, t):
        v = self.exth.get(t)
        return v[0].decode(self.codec, "replace") if v else None


# ---------------------------------------------------------------- text records

def trailing_size(rec, flags):
    """Bytes of trailing entries at the end of a text record (extra data flags)."""
    size = len(rec)
    f = flags >> 1
    while f:
        if f & 1:
            # a backward variable-width integer: the entry's own size
            val, shift, pos = 0, 0, size - 1
            while pos >= 0:
                b = rec[pos]
                val |= (b & 0x7F) << shift
                shift += 7
                if b & 0x80 or shift >= 28:
                    break
                pos -= 1
            size -= val
        f >>= 1
    if flags & 1:
        size -= (rec[size - 1] & 3) + 1
    return max(0, size)


def palmdoc(data):
    out = bytearray()
    i = 0
    n = len(data)
    while i < n:
        c = data[i]
        i += 1
        if c == 0 or 9 <= c <= 0x7F:
            out.append(c)
        elif c <= 8:
            out += data[i:i + c]
            i += c
        elif c >= 0xC0:
            out.append(0x20)
            out.append(c ^ 0x80)
        else:
            pair = (c << 8) | data[i]
            i += 1
            dist = (pair >> 3) & 0x7FF
            length = (pair & 7) + 3
            if dist == 0 or dist > len(out):
                raise MobiError("bad PalmDOC distance")
            for _ in range(length):
                out.append(out[-dist])
    return bytes(out)


class Huffcdic:
    """HUFF/CDIC compression (MobiPocket Creator / some publishers)."""

    def __init__(self, pdb, hdr):
        r0 = pdb.records[hdr.base]
        huff_rec, huff_count = u32(r0, 0x70), u32(r0, 0x74)
        huff = pdb.records[hdr.base + huff_rec] if False else pdb.records[huff_rec + (hdr.base if hdr.kf8 and hdr.base else 0)]
        if huff[:4] != b"HUFF":
            raise MobiError("no HUFF record")
        off1, off2 = u32(huff, 8), u32(huff, 12)
        self.dict1 = [struct.unpack_from(">I", huff, off1 + 4 * i)[0] for i in range(256)]
        self.mincode = [0] * 33
        self.maxcode = [0] * 33
        for i in range(32):
            lo, hi = struct.unpack_from(">II", huff, off2 + 8 * i)
            self.mincode[i + 1] = lo << (32 - (i + 1))
            self.maxcode[i + 1] = ((hi + 1) << (32 - (i + 1))) - 1
        self.dictionary = []
        base = huff_rec + (hdr.base if hdr.kf8 and hdr.base else 0)
        for k in range(1, huff_count):
            cdic = pdb.records[base + k]
            if cdic[:4] != b"CDIC":
                raise MobiError("no CDIC record")
            phrases, bits = u32(cdic, 8), u32(cdic, 12)
            n = min(1 << bits, phrases - len(self.dictionary))
            for j in range(n):
                off = u16(cdic, 16 + 2 * j)
                blen = u16(cdic, 16 + off)
                self.dictionary.append([cdic[18 + off:18 + off + (blen & 0x7FFF)], bool(blen & 0x8000)])

    def unpack(self, data):
        bitsleft = len(data) * 8
        data = data + b"\0" * 8
        pos = 0
        x = struct.unpack_from(">Q", data, 0)[0]
        n = 32
        out = bytearray()
        while True:
            if n <= 0:
                pos += 4
                x = struct.unpack_from(">Q", data, pos)[0]
                n += 32
            code = (x >> n) & 0xFFFFFFFF
            v = self.dict1[code >> 24]
            codelen = v & 0x1F
            maxcode = (((v >> 8) + 1) << (32 - codelen)) - 1
            if not (v & 0x80):
                while code < self.mincode[codelen]:
                    codelen += 1
                maxcode = self.maxcode[codelen]
            n -= codelen
            bitsleft -= codelen
            if bitsleft < 0:
                break
            r = (maxcode - code) >> (32 - codelen)
            entry = self.dictionary[r]
            if not entry[1]:
                entry[0] = self.unpack(entry[0])
                entry[1] = True
            out += entry[0]
        return bytes(out)


def book_text(pdb, hdr):
    if hdr.encryption != 0:
        raise MobiError("DRM: this book is encrypted")
    decoder = None
    if hdr.compression == 1:
        decoder = lambda b: b
    elif hdr.compression == 2:
        decoder = palmdoc
    elif hdr.compression == 17480:
        decoder = Huffcdic(pdb, hdr).unpack
    else:
        raise MobiError(f"unknown compression {hdr.compression}")
    out = bytearray()
    for i in range(1, hdr.text_records + 1):
        rec = pdb.records[hdr.base + i]
        out += decoder(rec[:trailing_size(rec, hdr.extra_flags)])
    return bytes(out[:hdr.text_length]) if len(out) > hdr.text_length else bytes(out)


# ---------------------------------------------------------------- INDX tables

def decint(b, pos):
    val = 0
    start = pos
    while True:
        c = b[pos]
        pos += 1
        val = (val << 7) | (c & 0x7F)
        if c & 0x80:
            break
    return val, pos - start


def indx_header(rec):
    if rec[:4] != b"INDX":
        raise MobiError("no INDX record")
    words = struct.unpack_from(">" + "I" * 45, rec, 4)
    return {"len": words[0], "type": words[2], "start": words[4], "count": words[5], "code": words[6],
            "total": words[8], "ncncx": words[12], "tagx": words[44]}


def read_index(pdb, idx, codec):
    """Entries {label: {tag: [values]}} in order, and the CNCX strings by offset."""
    rec = pdb.records[idx]
    h = indx_header(rec)
    count = h["count"]
    cncx = {}
    for k in range(h["ncncx"]):
        raw = pdb.records[idx + count + 1 + k]
        pos = 0
        while pos < len(raw):
            ln, used = decint(raw, pos)
            if ln:
                cncx[pos + k * 0x10000] = raw[pos + used:pos + used + ln].decode(codec, "replace")
            pos += used + ln
    t = h["tagx"]
    if rec[t:t + 4] != b"TAGX":
        raise MobiError("no TAGX")
    first, cb_count = u32(rec, t + 4), u32(rec, t + 8)
    tags = [tuple(rec[t + i:t + i + 4]) for i in range(12, first, 4)]
    table = []
    for r in range(idx + 1, idx + 1 + count):
        data = pdb.records[r]
        hh = indx_header(data)
        idxt = hh["start"]
        n = hh["count"]
        positions = [u16(data, idxt + 4 + 2 * j) for j in range(n)] + [idxt]
        for j in range(n):
            e = data[positions[j]:positions[j + 1]]
            ln = e[0]
            label = e[1:1 + ln]
            p = 1 + ln
            control = list(e[p:p + cb_count])
            p += cb_count
            ptags = []
            for tag, nvals, mask, eof in tags:
                if eof == 1:
                    control = control[1:]
                    continue
                value = control[0] & mask
                if value == 0:
                    continue
                if value == mask:
                    if bin(mask).count("1") > 1:
                        vbytes, used = decint(e, p)
                        p += used
                        ptags.append((tag, None, vbytes, nvals))
                    else:
                        ptags.append((tag, 1, None, nvals))
                else:
                    m = mask
                    while not m & 1:
                        m >>= 1
                        value >>= 1
                    ptags.append((tag, value, None, nvals))
            values = {}
            for tag, vcount, vbytes, nvals in ptags:
                vals = []
                if vcount is not None:
                    for _ in range(vcount * nvals):
                        v, used = decint(e, p)
                        p += used
                        vals.append(v)
                else:
                    consumed = 0
                    while consumed < vbytes:
                        v, used = decint(e, p)
                        p += used
                        consumed += used
                        vals.append(v)
                values[tag] = vals
            table.append((label, values))
    return table, cncx


# ---------------------------------------------------------------- resources

def resource_kind(rec):
    if rec[:3] == b"\xff\xd8\xff":
        return "jpg", "image/jpeg"
    if rec[:8] == b"\x89PNG\r\n\x1a\n":
        return "png", "image/png"
    if rec[:4] in (b"GIF8",):
        return "gif", "image/gif"
    if rec[:2] == b"BM":
        return "bmp", "image/bmp"
    return None, None


# ---------------------------------------------------------------- HTML tidy (KF7)

VOID = {"br", "img", "hr", "meta", "link", "input", "col", "area", "base", "param", "wbr"}
DROP = {"guide", "reference", "mbp:pagebreak", "mbp:nu", "mbp:section", "mbp:frameset", "mbp:slave-frame",
        "head", "title", "meta", "style", "script", "html", "body"}
BLOCK_CLOSES_P = {"p", "div", "h1", "h2", "h3", "h4", "h5", "h6", "ul", "ol", "table", "blockquote", "pre",
                  "hr", "dl"}
ATTR_OK = re.compile(r"^[a-zA-Z_][-a-zA-Z0-9_.]*$")


class Tidy(HTMLParser):
    """Lenient HTML -> well-formed XHTML body markup."""

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.out = []
        self.stack = []

    def _close_to(self, tag):
        while self.stack:
            t = self.stack.pop()
            self.out.append(f"</{t}>")
            if t == tag:
                return

    def handle_starttag(self, tag, attrs):
        tag = tag.lower()
        if tag in DROP:
            return
        if tag in BLOCK_CLOSES_P and "p" in self.stack:
            self._close_to("p")
        if tag == "li" and "li" in self.stack:
            self._close_to("li")
        parts = []
        seen = set()
        for k, v in attrs:
            k = k.lower()
            if not ATTR_OK.match(k) or k in seen or ":" in k:
                continue
            seen.add(k)
            parts.append(f' {k}="{html.escape(v if v is not None else k, quote=True)}"')
        a = "".join(parts)
        if tag in VOID:
            self.out.append(f"<{tag}{a}/>")
        else:
            self.out.append(f"<{tag}{a}>")
            self.stack.append(tag)

    def handle_startendtag(self, tag, attrs):
        tag = tag.lower()
        if tag in DROP:
            return
        if tag in VOID:
            self.handle_starttag(tag, attrs)
        else:
            self.handle_starttag(tag, attrs)
            self.handle_endtag(tag)

    def handle_endtag(self, tag):
        tag = tag.lower()
        if tag in DROP or tag in VOID:
            return
        if tag in self.stack:
            self._close_to(tag)

    def handle_data(self, data):
        self.out.append(html.escape(data, quote=False))

    def result(self):
        while self.stack:
            self.out.append(f"</{self.stack.pop()}>")
        return "".join(self.out)


def xhtml(title, body, css_links=()):
    links = "".join(f'<link rel="stylesheet" type="text/css" href="{c}"/>' for c in css_links)
    return ('<?xml version="1.0" encoding="utf-8"?>\n<html xmlns="http://www.w3.org/1999/xhtml">\n<head><title>'
            + html.escape(title) + "</title>" + links + "</head>\n<body>\n" + body + "\n</body>\n</html>\n")


# ---------------------------------------------------------------- KF7 -> EPUB parts

def convert_kf7(pdb, hdr, text, images):
    raw = text.decode(hdr.codec, "replace").encode("utf-8")
    targets = set(int(m.group(1)) for m in re.finditer(rb'filepos=["\']?0*(\d+)', raw))
    toc = []
    if hdr.ncx != NULL and hdr.ncx < len(pdb.records):
        try:
            table, cncx = read_index(pdb, hdr.ncx, hdr.codec)
            for label, tags in table:
                if 1 in tags and 3 in tags:
                    pos = tags[1][0]
                    targets.add(pos)
                    toc.append((tags.get(4, [0])[0], cncx.get(tags[3][0], ""), pos))
        except (MobiError, IndexError, struct.error):
            toc = []
    # anchors at every target, from the end so offsets stay right (raw is still the original byte layout:
    # filepos counts bytes of the decoded text, so insert into `text` itself when it is UTF-8)
    base = text if hdr.codec == "utf-8" else raw
    pieces = []
    last = len(base)
    for pos in sorted(targets, reverse=True):
        if pos > len(base):
            continue
        # into the start of the tag that holds `pos`
        p = pos
        lt = base.rfind(b"<", 0, p + 1)
        gt = base.rfind(b">", 0, p + 1)
        if lt > gt:
            p = lt
        pieces.append(base[p:last])
        pieces.append(b'<a id="filepos%d"></a>' % pos)
        last = p
    pieces.append(base[:last])
    marked = b"".join(reversed(pieces))
    marked = re.sub(rb'filepos=["\']?0*(\d+)["\']?', rb'href="#filepos\1"', marked)
    marked = re.sub(rb'recindex=["\']?0*(\d+)["\']?', lambda m: b'src="images/img%05d.%s"' % (
        int(m.group(1)), images.get(int(m.group(1)), ("jpg",))[0].encode()), marked)
    chunks = re.split(rb"<mbp:pagebreak\s*/?>", marked, flags=re.I)
    parts = []
    anchor_file = {}
    for i, chunk in enumerate(chunks):
        t = Tidy()
        t.feed(chunk.decode("utf-8", "replace"))
        body = t.result()
        if not re.search(r"\S", re.sub(r"<[^>]+>", "", body)) and "<img" not in body:
            continue
        name = f"part{len(parts):04d}.xhtml"
        for m in re.finditer(r'id="(filepos\d+)"', body):
            anchor_file[m.group(1)] = name
        parts.append([name, body])
    for p in parts:
        p[1] = re.sub(r'href="#(filepos\d+)"', lambda m: f'href="{anchor_file.get(m.group(1), "")}#{m.group(1)}"', p[1])
    title = hdr.exth_str(503) or hdr.title.decode(hdr.codec, "replace")
    parts = [(n, xhtml(title, b)) for n, b in parts]
    navs = [(depth, label, f"{anchor_file.get(f'filepos{pos}', parts[0][0])}#filepos{pos}") for depth, label, pos in toc]
    return parts, [], navs


# ---------------------------------------------------------------- KF8 -> EPUB parts

def b32(s):
    return int(s, 32)


def convert_kf8(pdb, hdr, text, images):
    flows = []
    if hdr.fdst != NULL:
        f = pdb.records[hdr.base + hdr.fdst]
        if f[:4] != b"FDST":
            raise MobiError("no FDST")
        start, count = u32(f, 4), u32(f, 8)
        secs = struct.unpack_from(">" + "I" * (2 * count), f, start)
        flows = [text[secs[2 * i]:secs[2 * i + 1]] for i in range(count)]
    else:
        flows = [text]
    main = flows[0]
    skels = read_index(pdb, hdr.base + hdr.skel, hdr.codec)[0]
    frag_table, frag_cncx = read_index(pdb, hdr.base + hdr.frag, hdr.codec)
    frags = []
    for label, tags in frag_table:
        frags.append((int(label), frag_cncx.get(tags[2][0], ""), tags[3][0], tags[4][0], tags[6][0], tags[6][1]))
    parts = []      # [name, bytes]
    partinfo = []   # (start, stop) in raw coordinates
    fi = 0
    for snum, (label, tags) in enumerate(skels):
        fcount = tags[1][0]
        spos, slen = tags[6][0], tags[6][1]
        base = spos + slen
        skeleton = main[spos:base]
        for _ in range(fcount):
            insert, _sel, _file, _seq, _fstart, flen = frags[fi]
            piece = main[base:base + flen]
            at = insert - spos
            skeleton = skeleton[:at] + piece + skeleton[at:]
            base += flen
            fi += 1
        parts.append([f"part{snum:04d}.xhtml", skeleton])
        partinfo.append((spos, base))

    def part_of(pos):
        for i, (a, b) in enumerate(partinfo):
            if a <= pos < b:
                return i
        return None

    tag_pat = re.compile(rb'<[A-Za-z][^>]*>')
    attr_pat = {k: re.compile(rb'\s' + k + rb'\s*=\s*["\']([^"\']+)["\']') for k in (b"id", b"name", b"aid")}
    needed_aids = {}  # part index -> set of aid values to give an id

    def target(fid, off):
        insert = frags[fid][0]
        pos = insert + off
        i = part_of(pos)
        if i is None:
            return parts[0][0], ""
        block = parts[i][1]
        npos = pos - partinfo[i][0]
        gt = block.find(b">", npos)
        lt = block.find(b"<", npos)
        if lt == npos or (gt != -1 and (lt == -1 or gt < lt)):
            npos = gt + 1
        # the last tag before npos that carries an id, a name or Amazon's aid
        anchor = ""
        for tm in reversed(list(tag_pat.finditer(block[:npos]))):
            tag = tm.group(0)
            m = attr_pat[b"id"].search(tag) or attr_pat[b"name"].search(tag)
            if m:
                anchor = m.group(1).decode()
                break
            m = attr_pat[b"aid"].search(tag)
            if m:
                anchor = m.group(1).decode()
                needed_aids.setdefault(i, set()).add(m.group(1))
                break
        return parts[i][0], anchor

    # CSS (and other) flows
    css = []
    for j in range(1, len(flows)):
        name = f"styles/flow{j:04d}.css"
        css.append((name, flows[j]))

    def rewrite(m):
        kind = m.group(1)
        if kind == b"pos":
            name, anchor = target(b32(m.group(2).decode()), b32(m.group(3).decode()))
            return (name + ("#" + anchor if anchor else "")).encode()
        if kind == b"embed":
            idx = b32(m.group(2).decode())
            ext = images.get(idx, ("jpg",))[0]
            return b"images/img%05d.%s" % (idx, ext.encode())
        if kind == b"flow":
            return b"styles/flow%04d.css" % b32(m.group(2).decode())
        return m.group(0)

    pat = re.compile(rb"kindle:(pos):fid:([0-9A-V]+):off:([0-9A-V]+)|kindle:(embed):([0-9A-V]+)(?:\?mime=[^\"')]*)?|"
                     rb"kindle:(flow):([0-9A-V]+)(?:\?mime=[^\"')]*)?")

    def sub(m):
        if m.group(1):
            return rewrite(re.match(rb"kindle:(pos):fid:([0-9A-V]+):off:([0-9A-V]+)", m.group(0)))
        if m.group(4):
            return rewrite(re.match(rb"kindle:(embed):([0-9A-V]+)", m.group(0)))
        return rewrite(re.match(rb"kindle:(flow):([0-9A-V]+)", m.group(0)))

    bodies = [pat.sub(sub, body) for name, body in parts]
    navs_raw = []
    if hdr.ncx != NULL:
        try:
            table, cncx = read_index(pdb, hdr.base + hdr.ncx, hdr.codec)
            for label, tags in table:
                if 6 in tags and 3 in tags:
                    name, anchor = target(tags[6][0], tags[6][1])
                    navs_raw.append((tags.get(4, [0])[0], cncx.get(tags[3][0], ""), name + ("#" + anchor if anchor else "")))
        except (MobiError, IndexError, struct.error, KeyError):
            navs_raw = []
    # an aid used as an anchor becomes the tag's id (tags reached through an aid have no id of their own)
    out = []
    for i, (name, _) in enumerate(parts):
        body = bodies[i]
        for aid in needed_aids.get(i, ()):
            body = re.sub(rb'(<[A-Za-z][^>]*?)\said\s*=\s*(["\'])' + re.escape(aid) + rb'\2',
                          lambda m: m.group(1) + b' id="' + aid + b'" aid="' + aid + b'"', body, count=1)
        out.append((name, body))
    css = [(n, pat.sub(sub, b)) for n, b in css]

    return out, css, navs_raw


# ---------------------------------------------------------------- EPUB

def write_epub(path, hdr, parts, css, navs, images, cover):
    title = hdr.exth_str(503) or hdr.title.decode(hdr.codec, "replace")
    author = hdr.exth_str(100) or ""
    lang = hdr.exth_str(524) or "en"
    z = zipfile.ZipFile(path, "w", zipfile.ZIP_STORED)
    z.writestr("mimetype", "application/epub+zip")
    z.writestr("META-INF/container.xml",
               '<?xml version="1.0"?>\n<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">'
               '<rootfiles><rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/>'
               "</rootfiles></container>\n")
    manifest = []
    spine = []
    for i, (name, body) in enumerate(parts):
        z.writestr("OEBPS/" + name, body)
        manifest.append(f'<item id="p{i}" href="{name}" media-type="application/xhtml+xml"/>')
        spine.append(f'<itemref idref="p{i}"/>')
    for i, (name, body) in enumerate(css):
        z.writestr("OEBPS/" + name, body)
        manifest.append(f'<item id="c{i}" href="{name}" media-type="text/css"/>')
    cover_id = ""
    for idx, (ext, mime, data) in sorted(images.items()):
        name = f"images/img{idx:05d}.{ext}"
        z.writestr("OEBPS/" + name, data)
        iid = f"i{idx}"
        if cover is not None and idx == cover:
            cover_id = iid
        manifest.append(f'<item id="{iid}" href="{name}" media-type="{mime}"/>')
    manifest.append('<item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>')
    e = html.escape
    meta = (f"<dc:title>{e(title)}</dc:title><dc:creator>{e(author)}</dc:creator><dc:language>{e(lang)}</dc:language>"
            f'<dc:identifier id="uid">mobi-{abs(hash(title)) % 10**12}</dc:identifier>')
    if cover_id:
        meta += f'<meta name="cover" content="{cover_id}"/>'
    opf = ('<?xml version="1.0" encoding="utf-8"?>\n<package xmlns="http://www.idpf.org/2007/opf" version="2.0" '
           'unique-identifier="uid"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/">' + meta + "</metadata>"
           "<manifest>" + "".join(manifest) + '</manifest><spine toc="ncx">' + "".join(spine) + "</spine></package>\n")
    z.writestr("OEBPS/content.opf", opf)
    points = []
    if not navs:
        navs = [(0, title, parts[0][0])]
    # nested by depth
    stack = []
    out = []
    for n, (depth, label, href) in enumerate(navs):
        while stack and stack[-1] >= depth:
            out.append("</navPoint>")
            stack.pop()
        out.append(f'<navPoint id="n{n}" playOrder="{n + 1}"><navLabel><text>{e(label)}</text></navLabel>'
                   f'<content src="{e(href)}"/>')
        stack.append(depth)
    out += ["</navPoint>"] * len(stack)
    ncx = ('<?xml version="1.0" encoding="utf-8"?>\n<ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1">'
           '<head><meta name="dtb:uid" content="x"/></head><docTitle><text>' + e(title) + "</text></docTitle><navMap>"
           + "".join(out) + "</navMap></ncx>\n")
    z.writestr("OEBPS/toc.ncx", ncx)
    z.close()


def convert(src, dst):
    pdb = Pdb(open(src, "rb").read())
    if pdb.type not in (b"BOOKMOBI", b"TEXtREAd"):
        raise MobiError(f"not a MOBI book ({pdb.type!r})")
    hdr0 = Header(pdb, 0)
    hdr = hdr0
    boundary = hdr0.exth_int(121)
    if boundary is not None and boundary != NULL and boundary < len(pdb.records):
        hdr = Header(pdb, boundary)  # the KF8 part of a combined file
    text = book_text(pdb, hdr)
    # resources (images): from the first image record of the first header
    images = {}
    first = hdr0.first_image if hdr0.first_image != NULL else hdr0.first_nonbook
    for k, rec in enumerate(pdb.records[first:], start=1):
        ext, mime = resource_kind(rec)
        if ext:
            images[k] = (ext, mime, rec)
    if hdr.kf8:
        parts, css, navs = convert_kf8(pdb, hdr, text, images)
    else:
        parts, css, navs = convert_kf7(pdb, hdr, text, images)
    cover = hdr0.exth_int(201)
    write_epub(dst, hdr, parts, css, navs, images, None if cover is None else cover + 1)
    return hdr, len(parts), len(images), len(navs)


if __name__ == "__main__":
    h, np_, ni, nn = convert(sys.argv[1], sys.argv[2])
    print(f"{sys.argv[1]}: {'KF8' if h.kf8 else 'KF7'} -> {np_} parts, {ni} images, {nn} toc entries")

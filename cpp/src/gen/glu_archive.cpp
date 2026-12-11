// gen/glu_archive.cpp — Glu resource loader. See glu_archive.h.
#include "gen/glu_archive.h"

#include <cstdio>
#include <fstream>

namespace aow {

// --- BigEndianReader -------------------------------------------------------

bool BigEndianReader::u8(uint8_t& out) {
    if (remaining() < 1) return false;
    out = data_[pos_++];
    return true;
}

bool BigEndianReader::i8(int8_t& out) {
    uint8_t v = 0;
    if (!u8(v)) return false;
    out = static_cast<int8_t>(v);
    return true;
}

bool BigEndianReader::u16(uint16_t& out) {
    if (remaining() < 2) return false;
    out = static_cast<uint16_t>((data_[pos_] << 8) | data_[pos_ + 1]);
    pos_ += 2;
    return true;
}

bool BigEndianReader::i16(int16_t& out) {
    uint16_t v = 0;
    if (!u16(v)) return false;
    out = static_cast<int16_t>(v);
    return true;
}

bool BigEndianReader::u32(uint32_t& out) {
    if (remaining() < 4) return false;
    out = (static_cast<uint32_t>(data_[pos_]) << 24) |
          (static_cast<uint32_t>(data_[pos_ + 1]) << 16) |
          (static_cast<uint32_t>(data_[pos_ + 2]) << 8) |
          static_cast<uint32_t>(data_[pos_ + 3]);
    pos_ += 4;
    return true;
}

bool BigEndianReader::i32(int32_t& out) {
    uint32_t v = 0;
    if (!u32(v)) return false;
    out = static_cast<int32_t>(v);
    return true;
}

bool BigEndianReader::bytes(uint8_t* out, size_t n) {
    if (remaining() < n) return false;
    for (size_t i = 0; i < n; ++i) out[i] = data_[pos_++];
    return true;
}

bool BigEndianReader::skip(size_t n) {
    if (remaining() < n) return false;
    pos_ += n;
    return true;
}

bool BigEndianReader::utf(std::string& out) {
    uint16_t len = 0;
    if (!u16(len)) return false;
    out.clear();
    size_t end = pos_ + len;
    if (end > size_) return false;
    while (pos_ < end) {
        uint8_t c = data_[pos_++];
        if (c == 0) {
            // Modified UTF-8: 0xC0 0x80 encodes NUL.
            if (pos_ >= end || data_[pos_] != 0x80) return false;
            ++pos_;
            out += '\0';
        } else if (c < 0x80) {
            out += static_cast<char>(c);
        } else if ((c & 0xE0) == 0xC0) {
            if (pos_ >= end) return false;
            uint8_t c2 = data_[pos_++];
            out += static_cast<char>(((c & 0x1F) << 6) | (c2 & 0x3F));
        } else if ((c & 0xF0) == 0xE0) {
            if (pos_ + 1 >= end) return false;
            uint8_t c2 = data_[pos_++];
            uint8_t c3 = data_[pos_++];
            uint32_t cp = ((c & 0x0F) << 12) | ((c2 & 0x3F) << 6) | (c3 & 0x3F);
            // Re-encode as plain UTF-8.
            if (cp < 0x800) {
                out += static_cast<char>(0xC0 | (cp >> 6));
                out += static_cast<char>(0x80 | (cp & 0x3F));
            } else {
                out += static_cast<char>(0xE0 | (cp >> 12));
                out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                out += static_cast<char>(0x80 | (cp & 0x3F));
            }
        } else {
            return false;
        }
    }
    return pos_ == end;
}

void BigEndianWriter::u16(uint16_t v) {
    buf_.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    buf_.push_back(static_cast<uint8_t>(v & 0xFF));
}

void BigEndianWriter::u32(uint32_t v) {
    buf_.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
    buf_.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
    buf_.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    buf_.push_back(static_cast<uint8_t>(v & 0xFF));
}

// --- GluArchive ------------------------------------------------------------

bool GluArchive::load(const std::string& path, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "cannot open file: " + path;
        return false;
    }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
    return loadBytes(bytes, error);
}

bool GluArchive::loadBytes(const std::vector<uint8_t>& bytes, std::string& error) {
    raw_ = bytes;
    fileSize_ = bytes.size();
    entries_.clear();
    isAggregate_ = false;
    headerSize_ = 0;
    endOffset_ = 0;
    if (raw_.size() < 4) {
        // Too small for a TOC header: a raw stream (e.g. 6.glu, 10 bytes).
        return true;
    }
    return parseToc(error);
}

bool GluArchive::parseToc(std::string& error) {
    // NOTE: this function never fails — a file that is not a plausible
    // aggregate is a raw stream, not an error. `error` is unused by
    // design (kept for signature symmetry with the other loaders).
    (void)error;
    BigEndianReader r(raw_);
    uint16_t flag = 0, count = 0;
    if (!r.u16(flag) || !r.u16(count)) return true;  // raw stream
    // A plausible aggregate: flag only has bits 0x8000/0x4000 and count is
    // sane for the file size. Everything else is a raw stream that merely
    // starts with header-like bytes (e.g. 119.glu, 188.glu).
    if ((flag & 0x3FFF) != 0 || count == 0 || count > 10000) return true;

    uint16_t startId = 0;
    if (flag & 0x8000) {
        if (!r.u16(startId)) return true;
    }
    bool wide = (flag & 0x4000) != 0;
    std::vector<std::pair<uint16_t, uint32_t>> pairs;
    pairs.reserve(count);
    for (uint16_t i = 0; i < count; ++i) {
        uint16_t id = 0;
        uint32_t off = 0;
        if (flag & 0x8000) {
            id = static_cast<uint16_t>(startId + i);
        } else if (!r.u16(id)) {
            return true;
        }
        if (wide) {
            if (!r.u32(off)) return true;
        } else {
            uint16_t o16 = 0;
            if (!r.u16(o16)) return true;
            off = o16;
        }
        pairs.emplace_back(id, off);
    }
    uint32_t endOff = 0;
    if (!r.u32(endOff)) return true;
    headerSize_ = static_cast<uint32_t>(r.pos());

    // Validate: offsets monotonic, within file, end == file size.
    // Files failing this are raw streams, not aggregates.
    uint32_t prev = 0;
    for (const auto& p : pairs) {
        if (p.second < prev || p.second > raw_.size()) return true;
        prev = p.second;
    }
    if (endOff != raw_.size()) return true;

    isAggregate_ = true;
    endOffset_ = endOff;
    for (size_t i = 0; i < pairs.size(); ++i) {
        GluEntry e;
        e.id = pairs[i].first;
        e.offset = pairs[i].second;
        uint32_t next = (i + 1 < pairs.size()) ? pairs[i + 1].second : endOff;
        e.size = next - pairs[i].second;
        entries_.push_back(e);
    }
    return true;
}

bool GluArchive::readEntry(uint16_t id, std::vector<uint8_t>& out) const {
    for (const auto& e : entries_) {
        if (e.id == id) {
            if (static_cast<size_t>(e.offset) + e.size > raw_.size()) return false;
            out.assign(raw_.begin() + static_cast<ptrdiff_t>(e.offset),
                       raw_.begin() + static_cast<ptrdiff_t>(e.offset + e.size));
            return true;
        }
    }
    return false;
}

bool GluArchive::readWhole(uint16_t id, std::vector<uint8_t>& out) const {
    if (isAggregate_) return readEntry(id, out);
    out = raw_;
    return true;
}

bool GluArchive::tocIsMonotonic() const {
    uint32_t prev = 0;
    for (const auto& e : entries_) {
        if (e.offset < prev) return false;
        prev = e.offset;
    }
    return true;
}

bool GluArchive::tocWithinFile() const {
    for (const auto& e : entries_) {
        if (static_cast<size_t>(e.offset) + e.size > raw_.size()) return false;
    }
    return endOffset_ == raw_.size();
}

// --- Resource-id decoding --------------------------------------------------

std::string resourceExtension(int32_t id) {
    switch (id & 0x1F000000) {
        case 0x0A000000: return ".mp3";
        case 0x0B000000: return ".mid";
        case 0x0C000000: return ".mmf";
        case 0x0D000000: return ".wav";
        case 0x0E000000: return ".qcp";
        case 0x0F000000: return ".ott";
        default: return ".glu";
    }
}

ResourceRef decodeResourceId(int32_t id, const std::vector<int32_t>& remap,
                             int activeLanguageAggregate) {
    ResourceRef ref;
    if (id == 0x02000000) {
        ref.kind = ResourceRef::Kind::Null;
        return ref;
    }
    // h.X/W prologue: (id & 0x1F000000) == 0x06000000 -> remap via dq[].
    if ((id & 0x1F000000) == 0x06000000) {
        int idx = id & 32767;
        if (idx >= 0 && idx < static_cast<int>(remap.size())) {
            return decodeResourceId(remap[idx], remap, activeLanguageAggregate);
        }
        ref.kind = ResourceRef::Kind::Remapped;
        return ref;
    }
    if ((id & 0x20000000) != 0) {
        // Aggregate member.
        int agg = (id & 0xFF0000) >> 16;
        if (agg == 255) agg = activeLanguageAggregate;
        ref.kind = ResourceRef::Kind::AggregateMember;
        ref.aggregate = agg;
        ref.entry = static_cast<uint16_t>(id & 32767);
        return ref;
    }
    // Direct file: "/<hex(id & 32767)><ext>".
    char name[32];
    std::snprintf(name, sizeof(name), "/%x", id & 32767);
    ref.kind = ResourceRef::Kind::DirectFile;
    ref.extension = resourceExtension(id);
    ref.fileName = std::string(name) + ref.extension;
    return ref;
}

// --- Map-stream readers (o.a / o.c / o.g) ----------------------------------

bool readWidgetStream(const std::vector<uint8_t>& bytes,
                      std::vector<WidgetRecord>& out, std::string& error) {
    BigEndianReader r(bytes);
    int32_t count = 0;
    if (!r.i32(count)) {
        error = "119.glu: cannot read count";
        return false;
    }
    if (count < 0 || count > 1000) {
        error = "119.glu: implausible territory count";
        return false;
    }
    out.clear();
    for (int32_t i = 0; i < count; ++i) {
        WidgetRecord rec;
        uint8_t idx = 0, cont = 0, z = 0, jlen = 0;
        int32_t x = 0, y = 0;
        if (!r.u8(idx) || !r.u8(cont) || !r.u8(z) || !r.i32(x) || !r.i32(y) ||
            !r.u8(jlen)) {
            error = "119.glu: truncated record " + std::to_string(i);
            return false;
        }
        rec.index = idx;
        rec.continent = cont;
        rec.z = z;
        rec.x = x;
        rec.y = y;
        for (int j = 0; j < jlen; ++j) {
            int32_t nb = 0;
            if (!r.i32(nb)) {
                error = "119.glu: truncated neighbor list in record " + std::to_string(i);
                return false;
            }
            rec.neighbors.push_back(nb);
        }
        out.push_back(std::move(rec));
    }
    if (!r.eof()) {
        error = "119.glu: " + std::to_string(r.remaining()) +
                " trailing bytes (expected exact consumption)";
        return false;
    }
    return true;
}

bool readMarkerStream(const std::vector<uint8_t>& bytes, MapHeader& header,
                      std::vector<std::pair<int, int>>& markers,
                      std::string& error) {
    BigEndianReader r(bytes);
    if (!r.i32(header.width) || !r.i32(header.height) || !r.i32(header.i) ||
        !r.i32(header.j) || !r.i32(header.k)) {
        error = "187.glu: cannot read header";
        return false;
    }
    uint8_t count = 0;
    if (!r.u8(count)) {
        error = "187.glu: cannot read marker count";
        return false;
    }
    markers.clear();
    for (int i = 0; i < count; ++i) {
        int32_t x = 0, y = 0;
        if (!r.i32(x) || !r.i32(y)) {
            error = "187.glu: truncated marker " + std::to_string(i);
            return false;
        }
        markers.emplace_back(x, y);
    }
    if (!r.eof()) {
        error = "187.glu: " + std::to_string(r.remaining()) + " trailing bytes";
        return false;
    }
    return true;
}

bool readBadgeStream(const std::vector<uint8_t>& bytes,
                     std::vector<std::pair<int, int>>& badges,
                     std::string& error) {
    BigEndianReader r(bytes);
    uint8_t count = 0;
    if (!r.u8(count)) {
        error = "185.glu: cannot read count";
        return false;
    }
    badges.clear();
    for (int i = 0; i < count; ++i) {
        int32_t x = 0, y = 0;
        if (!r.i32(x) || !r.i32(y)) {
            error = "185.glu: truncated badge " + std::to_string(i);
            return false;
        }
        badges.emplace_back(x, y);
    }
    if (!r.eof()) {
        error = "185.glu: " + std::to_string(r.remaining()) + " trailing bytes";
        return false;
    }
    return true;
}

}  // namespace aow

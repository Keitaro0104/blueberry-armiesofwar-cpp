// gen/glu_archive.h — Mechanical C++ translation of the Glu resource loader.
//
// Sources: h.java X() / Y() / W() (h.java:10832-11040), INIT_DATA loader
// (h.java:11117), and the map-stream readers o.a() / o.c() / o.g()
// (o.java:571, o.java:673, o.java:772).
//
// Format facts (verified against bytes, see MAP-DATA-FINDINGS.md §2):
//   * Resource IDs: bit 0x20000000 = member of an aggregate; byte 2
//     (bits 16-23) = aggregate number (0xFF = active language aggregate
//     dp[dr]); low 15 bits = entry id inside the aggregate. Bit clear =
//     direct file "/<hex(id & 32767)><ext>", ext from (id & 0x1F000000):
//     0x0A=.mp3 0x0B=.mid 0x0C=.mmf 0x0D=.wav 0x0E=.qcp 0x0F=.ott,
//     default .glu. (id & 0x1F000000)==0x06000000 = remap via dq[].
//     ID 0x02000000 = null/empty resource sentinel.
//   * Aggregate TOC = INTERLEAVED (id, offset) pairs, not two blocks:
//     u16 flag, u16 count, [u16 start_id if flag 0x8000],
//     count x (u16 id + (u16|u32) offset), u32 end_offset.
//     flag 0x8000 = sequential ids; flag 0x4000 = 32-bit offsets.
//   * All reads are big-endian (Java DataInputStream).
//
// This file is the foundation slice of h.java. The rest of h.java
// (state machine, render, audio, input) is Fase 2b — see TODO.md.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace aow {

// ---------------------------------------------------------------------------
// Big-endian byte reader (Java DataInputStream semantics).
// ---------------------------------------------------------------------------
class BigEndianReader {
   public:
    BigEndianReader(const uint8_t* data, size_t size) : data_(data), size_(size) {}
    explicit BigEndianReader(const std::vector<uint8_t>& bytes)
        : data_(bytes.data()), size_(bytes.size()) {}

    bool eof() const { return pos_ >= size_; }
    size_t pos() const { return pos_; }
    size_t remaining() const { return size_ - pos_; }

    bool u8(uint8_t& out);
    bool i8(int8_t& out);
    // Java readBoolean: one byte, nonzero = true.
    bool boolean(bool& out) {
        uint8_t v = 0;
        if (!u8(v)) return false;
        out = v != 0;
        return true;
    }
    bool u16(uint16_t& out);
    bool i16(int16_t& out);
    bool u32(uint32_t& out);
    bool i32(int32_t& out);
    bool bytes(uint8_t* out, size_t n);
    bool skip(size_t n);
    // Java readUTF: u16 length + modified UTF-8.
    bool utf(std::string& out);

   private:
    const uint8_t* data_;
    size_t size_;
    size_t pos_ = 0;
};

class BigEndianWriter {
   public:
    void u8(uint8_t v) { buf_.push_back(v); }
    void i8(int8_t v) { buf_.push_back(static_cast<uint8_t>(v)); }
    void u16(uint16_t v);
    void i16(int16_t v) { u16(static_cast<uint16_t>(v)); }
    void u32(uint32_t v);
    void i32(int32_t v) { u32(static_cast<uint32_t>(v)); }
    void boolean(bool v) { u8(v ? 1 : 0); }
    const std::vector<uint8_t>& bytes() const { return buf_; }

   private:
    std::vector<uint8_t> buf_;
};

// ---------------------------------------------------------------------------
// One aggregate file (a .glu with a TOC). Mirrors h.Y()'s di[]/dj[]/dh.
// ---------------------------------------------------------------------------
struct GluEntry {
    uint16_t id = 0;       // entry id inside the aggregate
    uint32_t offset = 0;   // offset of the entry payload (after header)
    uint32_t size = 0;     // payload size (next offset - offset)
};

class GluArchive {
   public:
    // Loads and parses the TOC. Returns false with `error` set on failure.
    // A non-aggregate file (raw PNG / raw stream) loads as an archive with
    // zero entries; isAggregate() distinguishes the two.
    bool load(const std::string& path, std::string& error);
    bool loadBytes(const std::vector<uint8_t>& bytes, std::string& error);

    bool isAggregate() const { return isAggregate_; }
    const std::vector<GluEntry>& entries() const { return entries_; }
    size_t fileSize() const { return fileSize_; }
    const std::vector<uint8_t>& rawBytes() const { return raw_; }

    // h.X(): read one entry by id. Returns false if the id is absent.
    bool readEntry(uint16_t id, std::vector<uint8_t>& out) const;
    // h.W(): read a whole resource (entry bytes, or whole file when the
    // resource is a direct file, not an aggregate member).
    bool readWhole(uint16_t id, std::vector<uint8_t>& out) const;

    // TOC validation used by the converter (mono / within / end==size).
    bool tocIsMonotonic() const;
    bool tocWithinFile() const;

   private:
    bool parseToc(std::string& error);

    std::vector<uint8_t> raw_;
    std::vector<GluEntry> entries_;
    bool isAggregate_ = false;
    size_t fileSize_ = 0;
    uint32_t headerSize_ = 0;
    uint32_t endOffset_ = 0;
};

// ---------------------------------------------------------------------------
// Resource-id decoding (h.X / h.W prologue). No file access.
// ---------------------------------------------------------------------------
struct ResourceRef {
    enum class Kind { Null, DirectFile, AggregateMember, Remapped };
    Kind kind = Kind::Null;
    int aggregate = -1;     // aggregate number, or -1 for direct file
    uint16_t entry = 0;     // entry id inside the aggregate
    std::string fileName;   // for DirectFile: "/<hex>.<ext>"
    std::string extension;  // .glu / .mid / .mp3 / ...
};

// Decodes a 32-bit resource id. `remap` is the dq[] table (empty = no
// remap table loaded); `activeLanguageAggregate` is dp[dr] (0xFF means
// "use the active language aggregate").
ResourceRef decodeResourceId(int32_t id, const std::vector<int32_t>& remap,
                             int activeLanguageAggregate);

// Extension for the (id & 0x1F000000) type bits (h.X switch).
std::string resourceExtension(int32_t id);

// ---------------------------------------------------------------------------
// Map-stream readers — mechanical translations of o.a() / o.c() / o.g().
// These read the RAW .glu streams (119.glu / 187.glu / 185.glu) and are
// used by the --verify-glu check to cross-check data/map.json.
// ---------------------------------------------------------------------------
struct WidgetRecord {
    int index = -1;      // territory index (record i == territory i)
    int continent = -1;  // o.d continent index
    int z = 0;           // type byte 0-3 (meaning unmapped, see findings §7.3)
    int x = 0, y = 0;    // widget position in 2608x1121 map space
    std::vector<int> neighbors;  // adjacency (r.j[])
};

struct MapHeader {
    int width = 0;   // g = 2608
    int height = 0;  // h = 1121
    int i = 0, j = 0, k = 0;  // scroll params
};

// o.a() — reads /119.glu: int32 count, then per record
// [u8 idx, u8 continent, u8 z, i32 x, i32 y, u8 jlen, jlen x i32 neighbors].
// Returns false if the stream does not consume exactly (error set).
bool readWidgetStream(const std::vector<uint8_t>& bytes,
                      std::vector<WidgetRecord>& out, std::string& error);

// o.c() — reads /187.glu: 5 x i32 header, u8 count, count x (i32, i32).
// Note the original quirk: the reader caps count at e.length (56), so the
// 57th pair is never read (MAP-DATA-FINDINGS.md §5).
bool readMarkerStream(const std::vector<uint8_t>& bytes, MapHeader& header,
                      std::vector<std::pair<int, int>>& markers,
                      std::string& error);

// o.g() — reads /185.glu: u8 count, count x (i32, i32) badge positions.
// The caller maps rows to territory indices via o.b (see game_data).
bool readBadgeStream(const std::vector<uint8_t>& bytes,
                     std::vector<std::pair<int, int>>& badges,
                     std::string& error);

}  // namespace aow

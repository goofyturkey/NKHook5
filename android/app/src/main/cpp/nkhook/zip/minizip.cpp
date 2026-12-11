#include "minizip.hpp"

#include <zlib.h>

#include <cstring>
#include <fstream>
#include <algorithm>

#include "../../log.hpp"

namespace nkhook::zip {

namespace {

inline std::uint16_t rd16(const std::uint8_t* p) {
    return (std::uint16_t)(p[0] | (p[1] << 8));
}
inline std::uint32_t rd32(const std::uint8_t* p) {
    return (std::uint32_t)p[0] | ((std::uint32_t)p[1] << 8) |
           ((std::uint32_t)p[2] << 16) | ((std::uint32_t)p[3] << 24);
}

// --- PKWARE traditional (ZipCrypto) ---------------------------------------
struct ZipCrypto {
    std::uint32_t key0 = 0x12345678u, key1 = 0x23456789u, key2 = 0x34567890u;

    static std::uint32_t crcByte(std::uint32_t c, std::uint8_t b) {
        c ^= b;
        for (int i = 0; i < 8; ++i)
            c = (c >> 1) ^ (0xEDB88320u & (std::uint32_t)(-(std::int32_t)(c & 1)));
        return c;
    }
    void init(const std::string& pw) {
        key0 = 0x12345678u; key1 = 0x23456789u; key2 = 0x34567890u;
        for (unsigned char ch : pw) update(ch);
    }
    void update(std::uint8_t b) {
        key0 = crcByte(key0, b);
        key1 = (key1 + (key0 & 0xFFu)) * 134775813u + 1u;
        key2 = crcByte(key2, (std::uint8_t)(key1 >> 24));
    }
    std::uint8_t streamByte() {
        std::uint16_t t = (std::uint16_t)(key2 | 2u);
        return (std::uint8_t)((t * (t ^ 1u)) >> 8);
    }
    std::uint8_t decryptByte(std::uint8_t cipher) {
        std::uint8_t p = cipher ^ streamByte();
        update(p);
        return p;
    }
};

bool inflateRaw(const std::uint8_t* src, std::size_t srcLen,
                std::uint8_t* dst, std::size_t dstLen) {
    z_stream zs{};
    // Call inflateInit2_ directly: `inflateInit2` is only a macro in zlib.h, so
    // the library exports no symbol by that name.
    if (inflateInit2_(&zs, -MAX_WBITS, ZLIB_VERSION,
                     (int)sizeof(z_stream)) != Z_OK)
        return false;
    zs.next_in = const_cast<std::uint8_t*>(src);
    zs.avail_in = (uInt)srcLen;
    zs.next_out = dst;
    zs.avail_out = (uInt)dstLen;
    int r = inflate(&zs, Z_FINISH);
    inflateEnd(&zs);
    return r == Z_STREAM_END || (r == Z_OK && zs.avail_out == 0);
}

} // namespace

// --- MemoryReader ---------------------------------------------------------
MemoryReader::MemoryReader(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return;
    data_.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}
bool MemoryReader::Read(std::uint64_t offset, void* dst, std::size_t len) {
    if (offset + len > data_.size()) return false;
    memcpy(dst, data_.data() + offset, len);
    return true;
}

// --- Archive --------------------------------------------------------------
Archive::~Archive() { Close(); }

bool Archive::OpenMemory(const std::vector<std::uint8_t>& data, std::string password) {
    return Open(new MemoryReader(data), std::move(password));
}

bool Archive::OpenFile(const std::string& path, std::string password) {
    auto* r = new MemoryReader(path);
    if (r->Size() == 0) { delete r; return false; }
    return Open(r, std::move(password));
}

// Takes ownership of `reader` (deleted on Close or on failure).
bool Archive::Open(Reader* reader, std::string password) {
    Close();
    reader_ = reader;
    owner_.reset(reader);
    password_ = std::move(password);
    if (!reader_ || reader_->Size() < 22) return false;

    std::uint64_t size = reader_->Size();

    // Locate the End Of Central Directory record.
    std::uint64_t eocd = 0;
    bool found = false;
    std::uint64_t start = size > 66000 ? size - 66000 : 0;
    for (std::uint64_t i = size - 22 + 1; i-- > start;) {
        std::uint8_t sig[4];
        if (!ReadAt(i, sig, 4)) break;
        if (rd32(sig) == 0x06054b50u) { eocd = i; found = true; break; }
    }
    if (!found) {
        NKH_LOGE("zip: no EOCD found");
        return false;
    }
    std::uint8_t tail[22];
    if (!ReadAt(eocd, tail, 22)) return false;
    std::uint32_t count = rd16(tail + 10);
    std::uint32_t cdSize = rd32(tail + 12);
    std::uint32_t cdOff  = rd32(tail + 16);
    if ((std::uint64_t)cdOff + cdSize > size) {
        NKH_LOGE("zip: central directory out of range");
        return false;
    }

    std::uint64_t p = cdOff;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uint8_t hdr[46];
        if (!ReadAt(p, hdr, 46)) break;
        if (rd32(hdr) != 0x02014b50u) break;
        Entry e;
        e.flags = rd16(hdr + 8);
        e.method = rd16(hdr + 10);
        e.crc = rd32(hdr + 16);
        e.compressedSize = rd32(hdr + 20);
        e.uncompressedSize = rd32(hdr + 24);
        std::uint16_t nameLen = rd16(hdr + 28);
        std::uint16_t extraLen = rd16(hdr + 30);
        std::uint16_t commentLen = rd16(hdr + 32);
        e.localHeaderOffset = rd32(hdr + 42);
        std::vector<std::uint8_t> nameBuf(nameLen);
        if (!ReadAt(p + 46, nameBuf.data(), nameLen)) break;
        e.name.assign(reinterpret_cast<const char*>(nameBuf.data()), nameLen);
        // Entry names are matched verbatim by HasEntry/Read, and the asset
        // server always builds `Assets/<Bin>/...` with forward slashes. The
        // Windows DevKit's ZipBase::WriteEntry does
        //   std::replace(entry.begin(), entry.end(), '/', '\\')
        // (Common/Files/ZipBase.cpp) because on Windows fs::path::operator/ also
        // yields a backslash -- so a .nkh built by it stores `Assets\JSON\...`.
        // Normalise to '/' so both separators resolve.
        std::replace(e.name.begin(), e.name.end(), '\\', '/');
        entries_[e.name] = e;
        p += 46 + nameLen + extraLen + commentLen;
    }
    NKH_LOGD("zip: parsed %zu entries (%u in central directory)", entries_.size(), count);
    return true;
}

void Archive::Close() {
    owner_.reset();
    reader_ = nullptr;
    entries_.clear();
}

bool Archive::HasEntry(const std::string& name) const {
    return entries_.find(name) != entries_.end();
}

std::vector<std::string> Archive::GetEntries() const {
    std::vector<std::string> out;
    out.reserve(entries_.size());
    for (auto& [k, v] : entries_) out.push_back(k);
    return out;
}

bool Archive::Read(const std::string& name, std::vector<std::uint8_t>& out) {
    auto it = entries_.find(name);
    if (it == entries_.end()) return false;
    const Entry& e = it->second;

    std::uint8_t lh[30];
    if (!ReadAt(e.localHeaderOffset, lh, 30)) return false;
    if (rd32(lh) != 0x04034b50u) return false;
    std::uint16_t nameLen = rd16(lh + 26);
    std::uint16_t extraLen = rd16(lh + 28);
    std::uint64_t dataOff = (std::uint64_t)e.localHeaderOffset + 30 + nameLen + extraLen;
    if (dataOff + e.compressedSize > reader_->Size()) return false;

    std::vector<std::uint8_t> cipher(e.compressedSize);
    if (!ReadAt(dataOff, cipher.data(), e.compressedSize)) return false;

    std::vector<std::uint8_t> plain;
    bool encrypted = (e.flags & 0x1u) != 0;
    std::uint32_t plainCompressed = e.compressedSize;
    if (encrypted) {
        if (password_.empty()) {
            NKH_LOGE("zip: entry '%s' is encrypted but no password set", name.c_str());
            return false;
        }
        ZipCrypto crypto;
        crypto.init(password_);
        std::uint8_t header[12];
        for (int i = 0; i < 12; ++i) header[i] = crypto.decryptByte(cipher[i]);
        (void)header; // check byte tolerated, matching ZipLib
        plainCompressed = e.compressedSize - 12;
        plain.resize(plainCompressed);
        for (std::uint32_t i = 0; i < plainCompressed; ++i)
            plain[i] = crypto.decryptByte(cipher[12 + i]);
    } else {
        plain = std::move(cipher);
    }

    out.resize(e.uncompressedSize);
    if (e.method == 0) {
        if (plain.size() < e.uncompressedSize) return false;
        memcpy(out.data(), plain.data(), e.uncompressedSize);
    } else if (e.method == 8) {
        if (!inflateRaw(plain.data(), plainCompressed, out.data(), out.size())) {
            NKH_LOGE("zip: inflate failed for '%s'", name.c_str());
            return false;
        }
    } else {
        NKH_LOGE("zip: unsupported method %u for '%s'", e.method, name.c_str());
        return false;
    }

    if (!(e.flags & 0x8u)) {
        uLong crc = crc32(0L, Z_NULL, 0);
        crc = crc32(crc, out.data(), (uInt)out.size());
        if ((std::uint32_t)crc != e.crc)
            NKH_LOGW("zip: CRC mismatch for '%s' (got %08lx want %08x)",
                     name.c_str(), (unsigned long)crc, e.crc);
    }
    return true;
}

} // namespace nkhook::zip

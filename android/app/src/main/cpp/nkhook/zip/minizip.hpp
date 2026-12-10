#pragma once
// minizip.hpp -- the slice of ZipLib the loader actually needs.
//
// The Windows loader links ZipLib (headers + prebuilt .lib). ZipLib is
// header-only but drags in zlib, bzip2 and lzma. On Android only zlib is
// available from the NDK, and neither the game archive nor the mods use bzip2
// or lzma: both are traditional ZIPs (deflate / store) with optional PKWARE
// ZipCrypto, which is what ZipLib's zip_cryptostream implements. This file
// reimplements exactly that slice so the loader has no external zip dependency
// beyond zlib.
//
// Entries are read through a Reader abstraction so the game's large BTD5.jet
// can be parsed without pulling the whole archive into memory.

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace nkhook::zip {

// A random-access byte source. Implementations: MemoryReader (mods),
// AAssetReader (the game's .jet inside the APK).
class Reader {
public:
    virtual ~Reader() = default;
    // Read exactly `len` bytes at `offset` into `dst`. Returns false on short
    // read / error.
    virtual bool Read(std::uint64_t offset, void* dst, std::size_t len) = 0;
    virtual std::uint64_t Size() = 0;
};

class MemoryReader : public Reader {
    std::vector<std::uint8_t> data_;
public:
    explicit MemoryReader(std::vector<std::uint8_t> data) : data_(std::move(data)) {}
    explicit MemoryReader(const std::string& path);
    bool Read(std::uint64_t offset, void* dst, std::size_t len) override;
    std::uint64_t Size() override { return data_.size(); }
};

class Archive {
public:
    Archive() = default;
    ~Archive();

    // Parse a zip through `reader`. `password` is used for ZipCrypto entries.
    bool Open(Reader* reader, std::string password);
    bool OpenMemory(const std::vector<std::uint8_t>& data, std::string password);
    bool OpenFile(const std::string& path, std::string password);

    void Close();

    bool HasEntry(const std::string& name) const;
    std::vector<std::string> GetEntries() const;

    // Read and decompress an entry. Returns false if missing/corrupt.
    bool Read(const std::string& name, std::vector<std::uint8_t>& out);

    const std::string& password() const { return password_; }

private:
    struct Entry {
        std::string name;
        std::uint16_t method = 0;
        std::uint32_t compressedSize = 0;
        std::uint32_t uncompressedSize = 0;
        std::uint32_t localHeaderOffset = 0;
        std::uint16_t flags = 0;
        std::uint32_t crc = 0;
    };

    bool ReadAt(std::uint64_t offset, void* dst, std::size_t len) {
        return reader_ && reader_->Read(offset, dst, len);
    }

    std::unique_ptr<Reader> owner_;   // set when this Archive created the reader
    Reader* reader_ = nullptr;
    std::string password_;
    std::unordered_map<std::string, Entry> entries_;
};

} // namespace nkhook::zip

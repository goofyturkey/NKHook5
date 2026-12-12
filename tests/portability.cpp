#include <Files/File.h>
#include <Files/JetFile.h>
#include <Files/JPngPhoto.h>
#include <Files/PngPhoto.h>
#include <Files/ZipBase.h>
#include <Logging/Logger.h>
#include <Sprites/Images/MTImage.h>
#include <Util/Json/MergedDocument.h>
#include <Util/Json/StrippedDocument.h>

#include <stb_image_write.h>

#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace Common::Files;
using namespace Common::Logging::Logger;
using namespace Common::Sprites::Images;
using namespace Common::Util::Json;

static void require(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}

int main() {
    const fs::path work = "devkit-portability-data";
    try {
        fs::create_directories(work);
        // Several different vararg register classes exercise ARM32 and ARM64
        // va_list handling. Check the formatted character count (plus NUL).
        require(Print("%s %d %.2f %zu", "arm", 64, 3.5, size_t(32)) == 15,
            "variadic formatting failed");
        Progress(1, 2, "Progress %s %d: ", "test", 42);
        require(GetCursor() != nullptr, "cursor storage is invalid");

        const std::vector<uint8_t> payload{'h', 'e', 'l', 'l', 'o', 0, 0xff};
        for (bool encrypted : {false, true}) {
            fs::path path = work / (encrypted ? "encrypted.jet" : "plain.zip");
            fs::remove(path);
            {
                ZipBase archive;
                require(archive.Open(path), "archive creation failed");
                archive.SetCompressionLevel(6);
                if (encrypted)
                    archive.SetPassword(JET_PASSWORD);
                require(archive.WriteEntry("Assets/JSON/nested/test.json", payload), "archive write failed");
                // Replacing nested entries must not create duplicates.
                require(archive.WriteEntry("Assets/JSON/nested/test.json", payload), "archive replacement failed");
                archive.Close();
            }
            {
                ZipBase archive;
                require(archive.Open(path), "archive reopen failed");
                if (encrypted)
                    archive.SetPassword(JET_PASSWORD);
                require(archive.GetSize() == 1, "duplicate archive entries");
                require(archive.HasEntry("Assets/JSON/nested/test.json"), "archive path separator mismatch");
                require(archive.ReadEntry("Assets/JSON/nested/test.json") == payload, "archive round trip failed");
                archive.Close();
            }
        }

        // Image copy/channel operations must return a defined value on Clang.
        MTImage image(std::vector<uint32_t>{0xff030201, 0xff060504}, 2, 1);
        MTImage other(std::vector<uint32_t>{0xaa332211, 0xbb665544}, 2, 1);
        require(image.PasteChannel(&other, 3), "channel copy failed");
        require(image.At(0, 0) == 0xaa030201, "channel copy changed RGB");
        const fs::path pngPath = work / "test.png";
        PngPhoto png;
        require(png.OpenWrite(pngPath), "PNG open failed");
        png.WriteImg(&image);
        png.Close();
        PngPhoto reader;
        require(reader.OpenRead(pngPath), "PNG read failed");
        MTImage* decoded = reader.ReadImg();
        require(decoded != nullptr && decoded->ColorBytes() == image.ColorBytes(), "PNG round trip failed");
        delete decoded;

        // Construct a valid JPNG with a deliberately unaligned footer, then
        // verify the PNG red channel was used as the JPEG alpha channel.
        const fs::path jpegPath = work / "test.jpg";
        const unsigned char rgb[] = {1, 2, 3, 4, 5, 6};
        require(stbi_write_jpg(jpegPath.string().c_str(), 2, 1, 3, rgb, 90) != 0, "JPEG fixture failed");
        File jpegFile(jpegPath);
        File pngFile(pngPath);
        std::vector<uint8_t> combined = jpegFile.ReadBytes();
        std::vector<uint8_t> alpha = pngFile.ReadBytes();
        jpegFile.Close();
        pngFile.Close();
        const uint32_t pngOffset = static_cast<uint32_t>(combined.size());
        combined.insert(combined.end(), alpha.begin(), alpha.end());
        if (combined.size() % 4 == 0)
            combined.push_back(0); // stb ignores bytes after PNG's IEND
        const size_t footer = combined.size();
        combined.resize(footer + 28, 0);
        for (unsigned i = 0; i < 4; ++i)
            combined[footer + 12 + i] = static_cast<uint8_t>(pngOffset >> (8 * i));
        const fs::path jpngPath = work / "unaligned.jpng";
        File jpngFile;
        require(jpngFile.OpenWrite(jpngPath), "JPNG fixture open failed");
        jpngFile.WriteBytes(combined);
        jpngFile.Close();
        JPngPhoto jpng;
        require(jpng.OpenRead(jpngPath), "unaligned JPNG read failed");
        MTImage* composite = jpng.ReadImg();
        require(composite != nullptr && composite->GetWidth() == 2 && composite->GetHeight() == 1,
            "JPNG dimensions mismatch");
        require((composite->At(0, 0) >> 24) == 1 && (composite->At(1, 0) >> 24) == 4,
            "JPNG alpha mismatch");
        delete composite;
        jpng.Close();

        // Short and malformed JPNG inputs previously dereferenced unaligned or
        // out-of-bounds footer pointers on ARM.
        for (size_t size : {size_t(0), size_t(3), size_t(29)}) {
            const fs::path badPath = work / "bad.jpng";
            File file;
            require(file.OpenWrite(badPath), "JPNG fixture creation failed");
            file.WriteBytes(std::vector<uint8_t>(size, 0xff));
            file.Close();
            JPngPhoto bad;
            require(!bad.OpenRead(badPath), "invalid JPNG was accepted");
        }

        nlohmann::ordered_json base = {{"value", 1}, {"array", {1, 2}}};
        nlohmann::ordered_json next = {{"value", 2}, {"array", {1, 3}}};
        StrippedDocument strip;
        strip.Add(base);
        strip.Add(next);
        MergedDocument merge;
        merge.Add(base);
        merge.Add(strip.GetStripped());
        require(merge.GetMerged() == next, "JSON strip/merge round trip failed");

        fs::remove_all(work);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        fs::remove_all(work);
        return 1;
    }
}

#include "JPngPhoto.h"

#include <stdexcept>

#include <Logging/Logger.h>

#include <stb_image.h>

#include <mutex>
#include <cstring>
#include <limits>

using namespace Common;
using namespace Common::Files;
using namespace Common::Logging::Logger;

constexpr int JPNG_JFIF_PTR = 0x1C;
constexpr int JPNG_PNG_PTR = 0x10;

static std::mutex openmtx;

JPngPhoto::JPngPhoto()
{
}

JPngPhoto::JPngPhoto(std::filesystem::path path)
{
}

bool JPngPhoto::Open(std::filesystem::path path)
{
	IFile::Open(path);
	return this->OpenRead(path);
}

bool JPngPhoto::OpenRead(std::filesystem::path path)
{
	std::lock_guard<std::mutex> lock(openmtx);
	File::OpenRead(path);
	std::ifstream imageStream;
	imageStream.open(this->GetPath(), std::ios::in | std::ios::binary);
	if (!imageStream.is_open())
		return false;
	std::vector<uint8_t> imageBytes((std::istreambuf_iterator<char>(imageStream)), std::istreambuf_iterator<char>());
    const uint8_t* imageRaw = imageBytes.data();
    const size_t imageSize = imageBytes.size();
    if (imageSize < JPNG_JFIF_PTR || imageSize > static_cast<size_t>(std::numeric_limits<int>::max()))
        return false;
    if (std::memcmp(imageRaw, "\x89\x50\x4E\x47", 4) == 0)
        return false;

    // File offsets are little-endian 32-bit integers, not native pointers.
    // The trailer is not necessarily aligned: ARMv7 must not dereference a
    // uint32_t* into this byte buffer.
    auto readOffset = [imageRaw](size_t pos) -> uint32_t {
        return uint32_t(imageRaw[pos]) | (uint32_t(imageRaw[pos + 1]) << 8) |
            (uint32_t(imageRaw[pos + 2]) << 16) | (uint32_t(imageRaw[pos + 3]) << 24);
    };
    uint32_t jfifOffset = readOffset(imageSize - JPNG_JFIF_PTR);
    uint32_t pngOffset = readOffset(imageSize - JPNG_PNG_PTR);
    if (jfifOffset >= pngOffset || pngOffset >= imageSize - JPNG_PNG_PTR)
        return false;
    const uint8_t* jfifData = imageRaw + jfifOffset;
    const uint8_t* pngData = imageRaw + pngOffset;
    size_t jfifSize = pngOffset - jfifOffset;
    size_t pngSize = imageSize - pngOffset - JPNG_PNG_PTR;

	//Reconstruct vectors to make my life easier (vector of file bytes, not colors)
	std::vector<uint8_t> jfifVec(jfifData, jfifData + jfifSize);
	std::vector<uint8_t> pngVec(pngData,pngData + pngSize);

	int jfifWidth = 0;
	int jfifHeight = 0;
	int jfifChannels = 0;
	uint32_t* jfifColors = (uint32_t*)stbi_load_from_memory(jfifVec.data(), jfifVec.size(), &jfifWidth, &jfifHeight, &jfifChannels, STBI_rgb_alpha);
	if (!jfifColors)
		return false;
	std::vector<uint32_t> jfifColorVec(jfifColors, jfifColors + (jfifWidth * jfifHeight));

	int pngWidth = 0;
	int pngHeight = 0;
	int pngChannels = 0;
	uint32_t* pngColors = (uint32_t*)stbi_load_from_memory(pngVec.data(), pngVec.size(), &pngWidth, &pngHeight, &pngChannels, STBI_rgb_alpha);
	if (!pngColors) {
		stbi_image_free(jfifColors);
		return false;
	}
	std::vector<uint32_t> pngColorVec(pngColors, pngColors + (pngWidth * pngHeight));

    if (jfifWidth != pngWidth || jfifHeight != pngHeight) {
        stbi_image_free(jfifColors);
        stbi_image_free(pngColors);
        throw std::runtime_error("JPEG and PNG dimensions do not match in JPNG image");
    }

	std::vector<uint32_t> jpngColors(jfifColorVec.size());
#pragma omp parallel for
	for (int64_t i = 0; i < jfifColorVec.size(); i++)
	{
		uint32_t color = jfifColorVec[i];
		((uint8_t*)&color)[3] = ((uint8_t*)&(pngColorVec[i]))[0];
		jpngColors[i] = color;
	}

	this->jpngImage = new MTImage(jpngColors, jfifWidth, jfifHeight);

	/*MTImage* jpegImage = new MTImage(jfifColorVec, jfifWidth, jfifHeight);
	MTImage* pngImage = new MTImage(pngColorVec, pngWidth, pngHeight);

	this->jpngImage = jpegImage->CopyImage();
	this->jpngImage->PasteChannel(pngImage, 1);*/

	stbi_image_free(jfifColors);
	stbi_image_free(pngColors);
	/*delete jpegImage;
	delete pngImage;*/

	return true;
}

bool JPngPhoto::OpenWrite(std::filesystem::path)
{
	std::lock_guard<std::mutex> lock(openmtx);
	return false;
}

MTImage* JPngPhoto::ReadImg()
{
	return this->jpngImage;
}

void JPngPhoto::WriteImg(MTImage*)
{
}

#include "mc_MeshCodec.h"

#include <cstring>
#include <fstream>
#include <iostream>
#include <span>
#include <string>
#include <vector>
#include <filesystem>

namespace fs = std::filesystem;

static constexpr std::size_t WORK_BUFFER_SIZE = 0x10000000;

static auto ParseInput(int argc, const char** argv, int index) -> std::string_view {
    if (argc < 2 + index) {
        return "";
    }

    const auto size = std::strlen(argv[1 + index]);
    return { argv[1 + index], argv[1 + index] + size };
}

static auto ReadFile(const std::string& path, std::vector<std::uint8_t>& data) -> bool {
    auto file = std::ifstream(path, std::ios::ate | std::ios::binary);

    if (!file.is_open()) {
        return false;
    }
    
    data.resize(file.tellg());
    file.seekg(0);

    file.read(reinterpret_cast<char*>(data.data()), data.size());

    return true;
}

static auto SaveFile(const fs::path& outputPath, const fs::path& filepath, std::span<const std::uint8_t> data) -> void {
    std::cout << filepath.filename().string() << "\n";
    fs::create_directories(outputPath);
    auto file = std::ofstream(outputPath / filepath.stem(), std::ios::binary);
    file.write(reinterpret_cast<const char*>(data.data()), data.size());
    file.close();
}

static auto Decompress(const fs::path& compressedPath, void* workMem, const fs::path& outputPath) -> bool {
    auto data = std::vector<std::uint8_t>{};
    if (!ReadFile(compressedPath.string(), data)) {
        std::cerr << "Failed to read file: " << compressedPath.string() << "\n";
        return false;
    }

    const auto decompressedSize = mc::GetMeshCodecPackageDecompressedSize(data.data(), data.size());
    if (decompressedSize == 0) {
        std::cerr << "Invalid input file: " << compressedPath.string() << "\n";
        return false;
    }

    auto outputBuffer = std::vector<std::uint8_t>(decompressedSize);

    if (mc::DecompressMeshCodecPackage(outputBuffer.data(), outputBuffer.size(), data.data(), data.size(), workMem, WORK_BUFFER_SIZE)) {
        SaveFile(outputPath, compressedPath, outputBuffer);
        return true;
    }

    return false;
}

static auto DecompressCave(const fs::path& compressedPath, void* workMem, const fs::path& outputPath) -> bool {
    auto data = std::vector<std::uint8_t>{};
    if (!ReadFile(compressedPath.string(), data)) {
        std::cerr << "Failed to read file: " << compressedPath.string() << "\n";
        return false;
    }

    const auto decompressedSize = mc::GetChunkDecompressedSize(data.data(), data.size());
    if (decompressedSize == 0) {
        std::cerr << "Invalid input file: " << compressedPath.string() << "\n";
        return false;
    }

    auto outputBuffer = std::vector<std::uint8_t>(decompressedSize);

    if (mc::DecompressChunk(outputBuffer.data(), outputBuffer.size(), data.data(), data.size(), workMem, WORK_BUFFER_SIZE)) {
        SaveFile(outputPath, compressedPath, outputBuffer);
        return true;
    }

    return false;
}

static auto DecompressQuad(const fs::path& compressedPath, void* workMem, const fs::path& outputPath) -> bool {
    auto data = std::vector<std::uint8_t>{};
    if (!ReadFile(compressedPath.string(), data)) {
        std::cerr << "Failed to read file: " << compressedPath.string() << "\n";
        return false;
    }

    const auto decompressedSize = mc::GetQuadDecompressedSize(data.data(), data.size());
    if (decompressedSize == 0) {
        std::cerr << "Invalid input file: " << compressedPath.string() << "\n";
        return false;
    }
    auto outputBuffer = std::vector<std::uint8_t>(decompressedSize);

    if (mc::DecompressChunk(outputBuffer.data(), outputBuffer.size(), data.data(), data.size(), workMem, WORK_BUFFER_SIZE)) {
        SaveFile(outputPath, compressedPath, outputBuffer);
        return true;
    }

    return false;
}

int main(int argc, const char** argv) {
    if (argc < 2) {
        std::cerr << "Too few input arguments\n";
        return 1;
    }

    // 0x12ac10 is needed for StackAllocator initialization in game
    // you can get away with around 0x120000 here since ZSTD_DCtx is smaller than in game
    // allocate at least as much specified in the header - this includes the amount needed for StackAllocator + any additional buffers used for decompression
    // I'm just allocating an absurdly high amount here to be safe
#if defined(WIN32)
    auto workMem = _aligned_malloc(WORK_BUFFER_SIZE, 8);
#else
    auto workMem = std::aligned_alloc(8, WORK_BUFFER_SIZE);
#endif

    const auto dirPath = fs::path(ParseInput(argc, argv, 0));
    const auto outputPath = fs::path(ParseInput(argc, argv, 1));

    const auto handleEntry = [workMem](const fs::path& path, const fs::path& outpath) -> void {
        using DecompFunc = bool (*)(const fs::path&, void*, const fs::path&);
        DecompFunc decompFunc;
        if (path.extension() == ".mc") {
            decompFunc = Decompress;
        } else if (path.extension() == ".chunk") {
            decompFunc = DecompressCave;
        } else if (path.extension() == ".quad") {
            decompFunc = DecompressQuad;
        } else {
            std::cerr << "Unsupported file: " << path.string() << "\n";
            return;
        }

        if (!decompFunc(path.string(), workMem, outpath)) {
            std::cerr << "Failed to decompress " << path.string() << "\n";
            return;
        }
    };

    if (fs::is_directory(dirPath)) {
        for (const auto& entry : fs::recursive_directory_iterator(dirPath)) {
            handleEntry(entry.path(), outputPath / fs::relative(entry.path().parent_path(), dirPath));
        }
    } else {
        handleEntry(dirPath, outputPath);
    }

#if defined(WIN32)
    _aligned_free(workMem);
#else
    std::free(workMem);
#endif

    return 0;
}
#include "mc_MeshCodec.h"

#include "BS_thread_pool.hpp"
#include "picosha2.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <mutex>
#include <string>
#include <vector>

using namespace std::string_view_literals;
namespace fs = std::filesystem;

using Hash = std::array<std::uint8_t, 0x20>;

template <>
struct std::formatter<Hash> {
    template <typename ParseContext>
    constexpr auto parse(ParseContext& ctx) -> ParseContext::iterator {
        return ctx.begin();
    }

    template <typename FmtContext>
    auto format(const Hash& hash, FmtContext& ctx) const -> FmtContext::iterator {
        for (const auto e : hash) {
            std::format_to(ctx.out(), "{:02x}", e);
        }
        return ctx.out();
    };
};

struct TestResult {
    enum Status {
        Ok,
        Error,
    };

    Status status;
    std::string msg;
};

enum class FileType {
    BFRES,
    CHUNK,
    QUAD,

    FileType_Count,
};

template <FileType TYPE>
[[nodiscard]] static auto TestDecompression(const fs::path& path, const Hash& hash) -> TestResult {
    auto file = std::ifstream(path, std::ios::ate | std::ios::binary);
    if (!file.is_open()) {
        return {
            TestResult::Error,
            "File not found",
        };
    }

    auto data = std::vector<std::uint8_t>(file.tellg());
    file.seekg(0);

    file.read(reinterpret_cast<char*>(data.data()), data.size());
    file.close();

    auto outputBuffer = std::vector<std::uint8_t>{};
    if constexpr (TYPE == FileType::BFRES) {
        if (data.size() < sizeof(mc::ResMeshCodecPackageHeader)) {
            return {
                TestResult::Error,
                "Invalid input file",
            };
        }

        const auto header = reinterpret_cast<const mc::ResMeshCodecPackageHeader*>(data.data());
        const auto decompressedSize = header->GetDecompressedSize();
        outputBuffer = std::vector<std::uint8_t>(decompressedSize);

        if (!mc::DecompressMC(outputBuffer.data(), outputBuffer.size(), data.data(), data.size())) {
            return {
                TestResult::Error,
                "Failed to decompress",
            };
        }
    } else if constexpr (TYPE == FileType::CHUNK) {
        if (data.size() < sizeof(mc::ResChunkHeader)) {
            return {
                TestResult::Error,
                "Invalid input file",
            };
        }

        const auto header = reinterpret_cast<const mc::ResChunkHeader*>(data.data());
        const auto decompressedSize = header->decompressedSize;
        outputBuffer = std::vector<std::uint8_t>(decompressedSize);

        if (!mc::DecompressChunk(outputBuffer.data(), outputBuffer.size(), data.data(), data.size())) {
            return {
                TestResult::Error,
                "Failed to decompress",
            };
        }
    } else if constexpr (TYPE == FileType::QUAD) {
        const auto decompressedSize = mc::GetQuadDecompressedSize(data.data(), data.size());
        if (decompressedSize == 0) {
            return {
                TestResult::Error,
                "Invalid input file",
            };
        }

        outputBuffer = std::vector<std::uint8_t>(decompressedSize);

        if (!mc::DecompressQuad(outputBuffer.data(), outputBuffer.size(), data.data(), data.size())) {
            return {
                TestResult::Error,
                "Failed to decompress",
            };
        }
    } else {
        static_assert(false, "Invalid file type");
    }

    auto decompressedHash = Hash{};
    picosha2::hash256(outputBuffer, decompressedHash);

    if (decompressedHash != hash) {
        return {
            TestResult::Error,
            std::format("Decompressed hash does not match: {} vs. {}", decompressedHash, hash),
        };
    }

    return {
        TestResult::Ok,
        "",
    };
}

[[nodiscard]] static auto IsHexString(std::string_view str) -> bool {
    return std::all_of(str.begin(), str.end(), [](char c) -> bool { return std::isxdigit(static_cast<std::uint8_t>(c)); });
}

[[nodiscard]] static auto ParseHash(Hash& hash, std::string_view hex) -> bool {
    constexpr auto toByte = [](const char c) -> std::uint8_t {
        if ('a' <= c && c <= 'f') return c - 'a' + 0xa;
        if ('A' <= c && c <= 'F') return c - 'A' + 0xa;
        if ('0' <= c && c <= '9') return c - '0';
        return 0;
    };

    if (hex.size() != hash.size() * 2) {
        return false;
    }

    if (!IsHexString(hex)) {
        return false;
    }

    for (std::size_t i = 0; i < hash.size(); ++i) {
        hash[i] = toByte(hex[i * 2 + 1]) | toByte(hex[i * 2 + 0]) << 4;
    }
    
    return true;
}

[[nodiscard]] static auto ParseHashes(std::string_view path) -> std::vector<std::pair<std::string, Hash>> {
    constexpr auto delimiter = " - "sv;
    
    auto file = std::ifstream(std::string(path));
    auto hashes = std::vector<std::pair<std::string, Hash>>{};

    auto line = std::string{};
    while (std::getline(file, line)) {
        if (line.empty()) {
            continue;
        }

        const auto pos = line.find(delimiter);
        if (pos == std::string::npos || pos + delimiter.size() >= line.size()) {
            std::cerr << "Failed to parse line: " << line << "\n";
            continue;
        }

        const auto path = std::string_view{ line.begin(), line.begin() + pos };
        const auto hashStr = std::string_view{ line.begin() + pos + delimiter.size(), line.end() };

        auto hash = Hash{};
        if (!ParseHash(hash, hashStr)) {
            std::cerr << "Failed to parse hash: " << hashStr << "\n";
            continue;
        }

        hashes.emplace_back(path, hash);
    }

    return hashes;
}

static auto ParseInput(int argc, const char** argv, int index) -> std::string_view {
    if (argc < 2 + index) {
        return "";
    }

    const auto size = std::strlen(argv[1 + index]);
    return { argv[1 + index], argv[1 + index] + size };
}

template <typename T>
static auto Contains(std::span<const T> range, const T& value) -> bool {
    return std::find(range.begin(), range.end(), value) != range.end();
}

int main(int argc, const char** argv) {
    if (argc < 3) {
        std::cerr << "Please provide a romfs directory path and a hash file\n";
        return 1;
    }

    const auto romfs = fs::path(argv[1]);
    const auto hashFile = std::string_view(argv[2]);

    auto includeTypes = std::vector<FileType>{};
    includeTypes.reserve(static_cast<std::size_t>(FileType::FileType_Count));
    if (argc > 3) {
        for (auto argp = argv + 3; argp < argv + argc; ++argp) {
            const auto arg = std::string_view(*argp);
            if (arg == "bfres" || arg == "BFRES") {
                if (Contains({ includeTypes }, FileType::BFRES)) {
                    continue;
                }
                includeTypes.emplace_back(FileType::BFRES);
            } else if (arg == "chunk" || arg == "CHUNK") {
                if (Contains({ includeTypes }, FileType::CHUNK)) {
                    continue;
                }
                includeTypes.emplace_back(FileType::CHUNK);
            } else if (arg == "quad" || arg == "QUAD") {
                if (Contains({ includeTypes }, FileType::QUAD)) {
                    continue;
                }
                includeTypes.emplace_back(FileType::QUAD);
            } else {
                std::cerr << "Unknown file type: " << arg << "\n";
            }
        }
    }

    const auto hashes = ParseHashes(hashFile);

    auto ioMutex = std::mutex{};

    struct {
        std::size_t success = 0;
        std::size_t failure = 0;
    } stats;

    auto pool = BS::thread_pool{};

    const auto start = std::chrono::steady_clock::now();
    using Iterator = decltype(hashes)::const_iterator;
    pool.detach_loop(
        0, hashes.size(),
        [&hashes, &includeTypes, &romfs, &ioMutex, &stats](std::size_t i) -> void {
            const auto& path = hashes[i].first;

            FileType type;
            if (path.ends_with(".bfres.mc")) {
                type = FileType::BFRES;
            } else if (path.ends_with(".chunk")) {
                type = FileType::CHUNK;
            } else if (path.ends_with(".quad")) {
                type = FileType::QUAD;
            } else {
                return;
            }

            if (!includeTypes.empty()) {
                if (!Contains({ includeTypes }, type)) {
                    return;
                }
            }

            const auto& hash = hashes[i].second;
            const auto fullpath = romfs / path;

            TestResult result;
            switch (type) {
                case FileType::BFRES:
                    result = TestDecompression<FileType::BFRES>(fullpath, hash);
                    break;
                case FileType::CHUNK:
                    result = TestDecompression<FileType::CHUNK>(fullpath, hash);
                    break;
                case FileType::QUAD:
                    result = TestDecompression<FileType::QUAD>(fullpath, hash);
                    break;
                default:
                    return;
            }

            auto msg = std::string{};
            switch (result.status) {
                case TestResult::Ok:
#if defined(PRINT_SUCCESSES)
                    msg = std::format("[SUCCESS] {}\n", path);
                    break;
#endif
                case TestResult::Error:
                    msg = std::format("[FAILURE] {}: {}\n", path, result.msg);
                    break;
                default:
                    return;
            }
            const auto lock = std::unique_lock(ioMutex);
            if (result.status == TestResult::Ok) {
#if defined(PRINT_SUCCESSES)
                std::cout << msg;
#endif
                ++stats.success;
            } else {
                std::cerr << msg;
                ++stats.failure;
            }
        }
    );

    pool.wait();

    const auto end = std::chrono::steady_clock::now();
    const auto duration = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start);

    const auto total = stats.success + stats.failure;
    std::cout
        << "Ran " << total << " cases in " << static_cast<double>(duration.count()) / 1e9 << " seconds\n"
        << "  Succeeded: " << stats.success << "\n"
        << "     Failed: " << stats.failure << "\n";

    return 0;
}
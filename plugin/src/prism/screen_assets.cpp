#include "screen_assets.h"
#include "../scs_logging.h"
#include <Windows.h>
#include <ShlObj.h>
#include <vector>
#include <string>
#include <cstdio>
#include <cstring>

using namespace scs_logging;

namespace mmi {
namespace {

void Put32(std::vector<uint8_t>& v, size_t at, uint32_t value)
{
    memcpy(&v[at], &value, 4);
}

bool WriteIfDifferent(const std::wstring& path, const std::vector<uint8_t>& data)
{
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (f)
    {
        fseek(f, 0, SEEK_END);
        long sz = ftell(f);
        if (sz == (long)data.size())
        {
            fseek(f, 0, SEEK_SET);
            std::vector<uint8_t> current(data.size());
            size_t read = fread(current.data(), 1, data.size(), f);
            fclose(f);
            if (read == data.size() && memcmp(current.data(), data.data(), data.size()) == 0)
            {
                // File on disk is already identical to our pure-black asset
                return true;
            }
        }
        else
        {
            fclose(f);
        }
    }

    // Overwrite or create new asset
    f = _wfopen(path.c_str(), L"wb");
    if (!f) return false;
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    fclose(f);
    return ok;
}

std::vector<uint8_t> GeneratePureBlackDds()
{
    // DDS: 64x2048, BC3 (DXT5), 1 mip level
    // 128 bytes header + 131,072 bytes data (131,200 bytes total)
    const uint32_t dataSize = kPlaceholderWidth / 4 * (kPlaceholderHeight / 4) * 16;
    std::vector<uint8_t> dds(128 + dataSize, 0);

    memcpy(&dds[0], "DDS ", 4);
    Put32(dds, 4, 124);                 // Header size
    Put32(dds, 8, 0x000A1007);          // DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH | DDSD_PIXELFORMAT | DDSD_MIPMAPCOUNT | DDSD_LINEARSIZE
    Put32(dds, 12, kPlaceholderHeight);
    Put32(dds, 16, kPlaceholderWidth);
    Put32(dds, 20, dataSize);           // Pitch / LinearSize
    Put32(dds, 28, 1);                  // Mip levels
    Put32(dds, 76, 32);                 // Pixel format struct size
    Put32(dds, 80, 4);                  // DDPF_FOURCC
    memcpy(&dds[84], "DXT5", 4);
    Put32(dds, 108, 0x1000);            // DDSCAPS_TEXTURE

    // BC3 blocks:
    // Bytes 0..1: alpha0 = 0xFF, alpha1 = 0xFF (fully opaque 255 alpha)
    // Bytes 2..7: alpha indices (0 = alpha0)
    // Bytes 8..15: Color block (c0 = 0x0000, c1 = 0x0000, indices = 0 -> Pure inky OLED Black #000000)
    // Setting all blocks to 0xFF for alpha and 0x00 for color guarantees 100% black emission.
    for (size_t o = 128; o + 16 <= dds.size(); o += 16)
    {
        dds[o] = 0xFF;
        dds[o + 1] = 0xFF;
    }

    return dds;
}

std::vector<uint8_t> GenerateTobj(const std::string& ddsPath)
{
    // TOBJ 0x28-byte header (2D texture, linear filtering, clamped)
    static const uint8_t header[0x28] = {
        0x01, 0x0A, 0xB1, 0x70, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0,    0,    0,    0,    1, 0, 0, 0, 2, 0, 3, 3, 2, 0, 2, 2,
        0,    1,    0,    0,    0, 1, 1, 0
    };

    uint64_t len = (uint64_t)ddsPath.length();
    std::vector<uint8_t> tobj(sizeof(header) + 8 + len);
    memcpy(&tobj[0], header, sizeof(header));
    memcpy(&tobj[sizeof(header)], &len, 8);
    memcpy(&tobj[sizeof(header) + 8], ddsPath.data(), len);
    return tobj;
}

} // namespace

bool EnsureScreenAssets()
{
    std::wstring docsDir;
    PWSTR pDocs = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &pDocs)) && pDocs)
    {
        docsDir = pDocs;
        CoTaskMemFree(pDocs);
    }
    else
    {
        wchar_t buf[MAX_PATH]{};
        if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_MYDOCUMENTS, NULL, 0, buf)))
        {
            docsDir = buf;
        }
    }

    if (docsDir.empty())
    {
        scs_log(0, "[screen_assets] WARNING: Could not resolve Documents folder.");
        return false;
    }

    std::vector<uint8_t> dds = GeneratePureBlackDds();
    std::vector<uint8_t> tobjMmi = GenerateTobj("/home/ETS_MMI/gps.dds");

    const wchar_t* games[] = {
        L"\\Euro Truck Simulator 2",
        L"\\American Truck Simulator"
    };

    bool allOk = true;

    for (const wchar_t* game : games)
    {
        std::wstring gameDir = docsDir + game;
        // Check if game document folder exists
        DWORD attr = GetFileAttributesW(gameDir.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY))
            continue;

        std::wstring mmiDir = gameDir + L"\\ETS_MMI";
        CreateDirectoryW(mmiDir.c_str(), NULL);
        bool mmiDdsOk = WriteIfDifferent(mmiDir + L"\\gps.dds", dds);
        bool mmiTobjOk = WriteIfDifferent(mmiDir + L"\\gps.tobj", tobjMmi);

        if (mmiDdsOk && mmiTobjOk)
        {
            scs_log(0, "[screen_assets] Ensured pure-black GPS screen assets at: %ls\\ETS_MMI", game);
        }
        else
        {
            scs_log(0, "[screen_assets] ERROR: Failed writing assets into %ls\\ETS_MMI", game);
            allOk = false;
        }
    }

    return allOk;
}

} // namespace mmi

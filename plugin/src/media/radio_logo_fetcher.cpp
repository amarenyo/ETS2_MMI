#include "radio_logo_fetcher.h"
#include "../scs_logging.h"
#include <Windows.h>
#include <ShlObj.h>
#include <winhttp.h>
#include <wincodec.h>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cmath>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "windowscodecs.lib")

using namespace scs_logging;

static std::wstring Utf8ToWideStr(const std::string& str)
{
    if (str.empty()) return L"";
    int sz = MultiByteToWideChar(CP_UTF8, 0, str.data(), (int)str.size(), nullptr, 0);
    std::wstring res(sz, 0);
    MultiByteToWideChar(CP_UTF8, 0, str.data(), (int)str.size(), &res[0], sz);
    return res;
}

static std::string UrlEncodeUtf8(const std::string& value)
{
    std::ostringstream escaped;
    escaped.fill('0');
    escaped << std::hex;

    for (unsigned char c : value)
    {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
        {
            escaped << c;
        }
        else if (c == ' ')
        {
            escaped << '+';
        }
        else
        {
            escaped << '%' << std::uppercase << std::setw(2) << int(c) << std::nouppercase;
        }
    }
    return escaped.str();
}

static bool HttpGetBytes(const std::string& url, std::vector<uint8_t>& outData, size_t maxBytes = 4 * 1024 * 1024)
{
    std::wstring wurl = Utf8ToWideStr(url);
    URL_COMPONENTS urlComp{};
    urlComp.dwStructSize = sizeof(urlComp);
    wchar_t hostName[256]{};
    wchar_t urlPath[2048]{};
    urlComp.lpszHostName = hostName;
    urlComp.dwHostNameLength = _countof(hostName);
    urlComp.lpszUrlPath = urlPath;
    urlComp.dwUrlPathLength = _countof(urlPath);

    if (!WinHttpCrackUrl(wurl.c_str(), (DWORD)wurl.size(), 0, &urlComp))
        return false;

    HINTERNET hSession = WinHttpOpen(L"ETS2_MMI_Plugin/2.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return false;

    WinHttpSetTimeouts(hSession, 4000, 4000, 4000, 4000);
    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hSession, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    HINTERNET hConnect = WinHttpConnect(hSession, hostName, urlComp.nPort, 0);
    if (!hConnect)
    {
        WinHttpCloseHandle(hSession);
        return false;
    }

    DWORD flags = (urlComp.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", urlPath, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest)
    {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    bool ok = false;
    if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(hRequest, nullptr))
    {
        DWORD statusCode = 0;
        DWORD statusLen = sizeof(statusCode);
        WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusLen, WINHTTP_NO_HEADER_INDEX);

        if (statusCode >= 200 && statusCode < 300)
        {
            DWORD dwSize = 0;
            do
            {
                dwSize = 0;
                if (!WinHttpQueryDataAvailable(hRequest, &dwSize) || dwSize == 0) break;
                size_t oldSize = outData.size();
                outData.resize(oldSize + dwSize);
                DWORD dwDownloaded = 0;
                WinHttpReadData(hRequest, outData.data() + oldSize, dwSize, &dwDownloaded);
                outData.resize(oldSize + dwDownloaded);
                if (outData.size() >= maxBytes) break;
            } while (dwSize > 0);
            ok = !outData.empty();
        }
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return ok;
}

static bool DecodeImageWic(const uint8_t* data, size_t size, DecodedImage& outImg)
{
    if (!data || size < 16) return false;

    IWICImagingFactory* pFactory = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pFactory));
    if (FAILED(hr) || !pFactory) return false;

    IWICStream* pStream = nullptr;
    pFactory->CreateStream(&pStream);
    if (!pStream)
    {
        pFactory->Release();
        return false;
    }
    pStream->InitializeFromMemory(const_cast<BYTE*>(data), static_cast<DWORD>(size));

    IWICBitmapDecoder* pDecoder = nullptr;
    pFactory->CreateDecoderFromStream(pStream, nullptr, WICDecodeMetadataCacheOnDemand, &pDecoder);

    IWICBitmapFrameDecode* pFrame = nullptr;
    if (pDecoder) pDecoder->GetFrame(0, &pFrame);

    IWICFormatConverter* pConverter = nullptr;
    if (pFrame)
    {
        pFactory->CreateFormatConverter(&pConverter);
        if (pConverter)
        {
            hr = pConverter->Initialize(pFrame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom);
            if (SUCCEEDED(hr))
            {
                UINT w = 0, h = 0;
                pConverter->GetSize(&w, &h);
                if (w > 0 && h > 0 && w <= 2048 && h <= 2048)
                {
                    outImg.width = w;
                    outImg.height = h;
                    outImg.rgba.resize((size_t)w * h * 4);
                    if (SUCCEEDED(pConverter->CopyPixels(nullptr, w * 4, (UINT)outImg.rgba.size(), outImg.rgba.data())))
                    {
                        outImg.isValid = true;
                    }
                }
            }
        }
    }

    if (pConverter) pConverter->Release();
    if (pFrame) pFrame->Release();
    if (pDecoder) pDecoder->Release();
    if (pStream) pStream->Release();
    pFactory->Release();
    return outImg.isValid;
}

static std::string ExtractJsonStringField(const std::string& json, const std::string& key)
{
    std::string pattern = "\"" + key + "\"";
    size_t pos = json.find(pattern);
    while (pos != std::string::npos)
    {
        size_t colon = json.find(':', pos + pattern.size());
        if (colon == std::string::npos) break;
        size_t firstQuote = json.find('"', colon + 1);
        if (firstQuote == std::string::npos) break;

        std::string val;
        for (size_t i = firstQuote + 1; i < json.size(); ++i)
        {
            if (json[i] == '\\' && i + 1 < json.size())
            {
                char next = json[i + 1];
                if (next == '/' || next == '"' || next == '\\')
                {
                    val.push_back(next);
                    ++i;
                    continue;
                }
            }
            if (json[i] == '"') break;
            val.push_back(json[i]);
        }

        if (!val.empty() && (val.rfind("http://", 0) == 0 || val.rfind("https://", 0) == 0))
            return val;

        pos = json.find(pattern, firstQuote + 1);
    }
    return "";
}

RadioLogoFetcher& RadioLogoFetcher::Instance()
{
    static RadioLogoFetcher instance;
    return instance;
}

RadioLogoFetcher::RadioLogoFetcher()
{
}

RadioLogoFetcher::~RadioLogoFetcher()
{
    Shutdown();
}

void RadioLogoFetcher::Init()
{
    char docPath[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_MYDOCUMENTS, NULL, 0, docPath)))
    {
        std::string baseDir = std::string(docPath) + "\\Euro Truck Simulator 2\\ETS_MMI";
        CreateDirectoryA(baseDir.c_str(), NULL);
        std::string cacheBase = baseDir + "\\cache";
        CreateDirectoryA(cacheBase.c_str(), NULL);
        m_cacheDir = cacheBase + "\\logos";
        CreateDirectoryA(m_cacheDir.c_str(), NULL);
    }
    else
    {
        m_cacheDir = "cache\\logos";
        CreateDirectoryA("cache", NULL);
        CreateDirectoryA(m_cacheDir.c_str(), NULL);
    }
    m_running.store(true);
}

void RadioLogoFetcher::Shutdown()
{
    m_running.store(false);
}

std::string RadioLogoFetcher::GetCacheDirectory()
{
    return m_cacheDir;
}

std::string RadioLogoFetcher::SanitizeFilename(const std::string& name)
{
    std::string safe = name;
    for (char& c : safe)
    {
        if (c == '\\' || c == '/' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|' || (unsigned char)c < 32)
        {
            c = '_';
        }
    }
    return safe;
}

DecodedImage RadioLogoFetcher::GenerateProceduralBadge(const std::string& stationName, uint32_t size)
{
    DecodedImage img;
    img.width = size;
    img.height = size;
    img.rgba.resize(size * size * 4, 0);

    uint32_t hash = 5381;
    for (unsigned char c : stationName) hash = ((hash << 5) + hash) + c;
    uint8_t r = 45 + (hash & 0x7F);
    uint8_t g = 55 + ((hash >> 7) & 0x7F);
    uint8_t b = 95 + ((hash >> 14) & 0x7F);

    for (uint32_t y = 0; y < size; ++y)
    {
        for (uint32_t x = 0; x < size; ++x)
        {
            size_t idx = (y * size + x) * 4;
            float dx = (float)x - size * 0.5f;
            float dy = (float)y - size * 0.5f;
            float dist = sqrtf(dx * dx + dy * dy) / (size * 0.707f);
            dist = (dist > 1.0f) ? 1.0f : dist;

            img.rgba[idx + 0] = static_cast<uint8_t>(r * (1.0f - dist * 0.5f));
            img.rgba[idx + 1] = static_cast<uint8_t>(g * (1.0f - dist * 0.5f));
            img.rgba[idx + 2] = static_cast<uint8_t>(b * (1.0f - dist * 0.35f));
            img.rgba[idx + 3] = 0xFF;
        }
    }

    int cx = size / 2;
    int cy = size / 2;
    for (int radius = 28; radius <= 76; radius += 16)
    {
        for (float angle = -2.2f; angle <= -0.9f; angle += 0.015f)
        {
            int px = cx + static_cast<int>(radius * cosf(angle));
            int py = cy + static_cast<int>(radius * sinf(angle));
            for (int oy = -2; oy <= 2; ++oy)
            {
                for (int ox = -2; ox <= 2; ++ox)
                {
                    int nx = px + ox, ny = py + oy;
                    if (nx >= 0 && nx < (int)size && ny >= 0 && ny < (int)size)
                    {
                        size_t idx = (ny * size + nx) * 4;
                        img.rgba[idx + 0] = 240;
                        img.rgba[idx + 1] = 248;
                        img.rgba[idx + 2] = 255;
                        img.rgba[idx + 3] = 255;
                    }
                }
            }
        }
    }

    img.isValid = true;
    return img;
}

bool RadioLogoFetcher::GetStationLogo(const std::string& stationName, DecodedImage& outImage)
{
    if (stationName.empty()) return false;
    std::string cacheKey = "station:" + stationName;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it = m_memoryCache.find(cacheKey);
        if (it != m_memoryCache.end() && it->second.isValid)
        {
            outImage = it->second;
            return true;
        }
    }

    // Check disk cache
    std::string safeName = SanitizeFilename(stationName);
    std::string cachedPath = m_cacheDir + "\\station_" + safeName + ".img";
    std::ifstream inFile(cachedPath, std::ios::binary);
    if (inFile.is_open())
    {
        std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(inFile)), std::istreambuf_iterator<char>());
        inFile.close();
        DecodedImage decoded;
        if (DecodeImageWic(bytes.data(), bytes.size(), decoded))
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_memoryCache[cacheKey] = decoded;
            outImage = decoded;
            return true;
        }
    }

    // Trigger async background download if not already pending
    bool shouldLaunch = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_pendingFetches.find(cacheKey) == m_pendingFetches.end())
        {
            m_pendingFetches.insert(cacheKey);
            shouldLaunch = true;
        }
    }

    if (shouldLaunch)
    {
        std::thread(&RadioLogoFetcher::AsyncFetchStationLogo, this, stationName).detach();
    }

    outImage = GenerateProceduralBadge(stationName);
    return true;
}

bool RadioLogoFetcher::GetSongCoverArt(const std::string& songQuery, DecodedImage& outImage)
{
    if (songQuery.empty()) return false;
    std::string cacheKey = "song:" + songQuery;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it = m_memoryCache.find(cacheKey);
        if (it != m_memoryCache.end() && it->second.isValid)
        {
            outImage = it->second;
            return true;
        }
    }

    bool shouldLaunch = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_pendingFetches.find(cacheKey) == m_pendingFetches.end())
        {
            m_pendingFetches.insert(cacheKey);
            shouldLaunch = true;
        }
    }

    if (shouldLaunch)
    {
        std::thread(&RadioLogoFetcher::AsyncFetchSongCover, this, songQuery).detach();
    }

    return false;
}

void RadioLogoFetcher::AsyncFetchStationLogo(std::string stationName)
{
    CoInitialize(nullptr);
    std::string cacheKey = "station:" + stationName;

    // Strip parenthetical suffixes like "Radio Fresh (...)" for cleaner API search
    std::string cleanName = stationName;
    size_t parenPos = cleanName.find('(');
    if (parenPos != std::string::npos && parenPos > 2)
    {
        cleanName = cleanName.substr(0, parenPos);
        while (!cleanName.empty() && cleanName.back() == ' ') cleanName.pop_back();
    }

    std::string logoUrl;
    std::vector<uint8_t> jsonBytes;

    // 1. Query Radio-Browser API
    std::string rbUrl = "https://de1.api.radio-browser.info/json/stations/byname/" + UrlEncodeUtf8(cleanName) + "?limit=5&order=clickcount&reverse=true";
    if (HttpGetBytes(rbUrl, jsonBytes, 512 * 1024))
    {
        std::string jsonStr(jsonBytes.begin(), jsonBytes.end());
        logoUrl = ExtractJsonStringField(jsonStr, "favicon");
    }

    // 2. Fallback: iTunes Search API (podcast / station artwork)
    if (logoUrl.empty())
    {
        jsonBytes.clear();
        std::string itunesUrl = "https://itunes.apple.com/search?term=" + UrlEncodeUtf8(cleanName) + "&entity=podcast&limit=1";
        if (HttpGetBytes(itunesUrl, jsonBytes, 512 * 1024))
        {
            std::string jsonStr(jsonBytes.begin(), jsonBytes.end());
            logoUrl = ExtractJsonStringField(jsonStr, "artworkUrl600");
            if (logoUrl.empty()) logoUrl = ExtractJsonStringField(jsonStr, "artworkUrl100");
        }
    }

    bool fetchedOk = false;
    if (!logoUrl.empty())
    {
        std::vector<uint8_t> imgBytes;
        if (HttpGetBytes(logoUrl, imgBytes))
        {
            DecodedImage decoded;
            if (DecodeImageWic(imgBytes.data(), imgBytes.size(), decoded))
            {
                std::string safeName = SanitizeFilename(stationName);
                std::string cachedPath = m_cacheDir + "\\station_" + safeName + ".img";
                std::ofstream outFile(cachedPath, std::ios::binary);
                if (outFile.is_open())
                {
                    outFile.write(reinterpret_cast<const char*>(imgBytes.data()), imgBytes.size());
                    outFile.close();
                }

                std::lock_guard<std::mutex> lock(m_mutex);
                m_memoryCache[cacheKey] = std::move(decoded);
                fetchedOk = true;
                scs_log(0, "[RadioLogoFetcher] Downloaded online logo for '%s' from %s", stationName.c_str(), logoUrl.c_str());
            }
        }
    }

    if (!fetchedOk)
    {
        // Cache procedural badge in memory so we don't spam network requests for unknown stations
        DecodedImage fallback = GenerateProceduralBadge(stationName);
        std::lock_guard<std::mutex> lock(m_mutex);
        m_memoryCache[cacheKey] = std::move(fallback);
    }

    CoUninitialize();
}

void RadioLogoFetcher::AsyncFetchSongCover(std::string songQuery)
{
    CoInitialize(nullptr);
    std::string cacheKey = "song:" + songQuery;

    std::vector<uint8_t> jsonBytes;
    std::string itunesUrl = "https://itunes.apple.com/search?term=" + UrlEncodeUtf8(songQuery) + "&media=music&entity=song&limit=1";
    if (HttpGetBytes(itunesUrl, jsonBytes, 512 * 1024))
    {
        std::string jsonStr(jsonBytes.begin(), jsonBytes.end());
        std::string artUrl = ExtractJsonStringField(jsonStr, "artworkUrl100");
        if (!artUrl.empty())
        {
            // Upgrade 100x100bb to 400x400bb high-res cover art
            size_t pos = artUrl.find("100x100bb");
            if (pos != std::string::npos)
            {
                artUrl.replace(pos, 9, "400x400bb");
            }

            std::vector<uint8_t> imgBytes;
            if (HttpGetBytes(artUrl, imgBytes))
            {
                DecodedImage decoded;
                if (DecodeImageWic(imgBytes.data(), imgBytes.size(), decoded))
                {
                    std::lock_guard<std::mutex> lock(m_mutex);
                    m_memoryCache[cacheKey] = std::move(decoded);
                    scs_log(0, "[RadioLogoFetcher] Downloaded live radio song cover from iTunes for '%s'", songQuery.c_str());
                    CoUninitialize();
                    return;
                }
            }
        }
    }

    // 2. Fallback: Deezer Search API (provides great coverage for European and indie radio tracks)
    jsonBytes.clear();
    std::string deezerUrl = "https://api.deezer.com/search?limit=3&q=" + UrlEncodeUtf8(songQuery);
    if (HttpGetBytes(deezerUrl, jsonBytes, 512 * 1024))
    {
        std::string jsonStr(jsonBytes.begin(), jsonBytes.end());
        std::string artUrl = ExtractJsonStringField(jsonStr, "cover_big");
        if (artUrl.empty()) artUrl = ExtractJsonStringField(jsonStr, "cover_medium");
        if (artUrl.empty()) artUrl = ExtractJsonStringField(jsonStr, "cover_xl");

        if (!artUrl.empty())
        {
            // Unescape \/ in JSON if present
            std::string cleanUrl;
            for (size_t i = 0; i < artUrl.size(); ++i)
            {
                if (artUrl[i] == '\\' && i + 1 < artUrl.size() && artUrl[i + 1] == '/')
                {
                    cleanUrl.push_back('/');
                    ++i;
                }
                else
                {
                    cleanUrl.push_back(artUrl[i]);
                }
            }

            std::vector<uint8_t> imgBytes;
            if (HttpGetBytes(cleanUrl, imgBytes))
            {
                DecodedImage decoded;
                if (DecodeImageWic(imgBytes.data(), imgBytes.size(), decoded))
                {
                    std::lock_guard<std::mutex> lock(m_mutex);
                    m_memoryCache[cacheKey] = std::move(decoded);
                    scs_log(0, "[RadioLogoFetcher] Downloaded live radio song cover from Deezer for '%s'", songQuery.c_str());
                    CoUninitialize();
                    return;
                }
            }
        }
    }

    CoUninitialize();
}

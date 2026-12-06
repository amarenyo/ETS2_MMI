#include "windows_media.h"
#include <chrono>
#include <cmath>
#include <Windows.h>
#include <wincodec.h>
#include "../scs_logging.h"

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "windowsapp.lib")

// C++/WinRT headers
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

using namespace scs_logging;
using namespace winrt;
using namespace Windows::Media::Control;
using namespace Windows::Storage::Streams;

WindowsMediaReader& WindowsMediaReader::Instance()
{
    static WindowsMediaReader instance;
    return instance;
}

WindowsMediaReader::WindowsMediaReader()
{
    m_currentTrack.title = "Waiting for Media...";
    m_currentTrack.artist = "Windows Media / Spotify";
    m_currentTrack.album = "";
    m_currentTrack.isPlaying = false;
    m_currentTrack.positionSec = 0.0;
    m_currentTrack.durationSec = 0.0;
    m_currentTrack.hasThumbnail = false;
}

WindowsMediaReader::~WindowsMediaReader()
{
    Shutdown();
}

void WindowsMediaReader::Init()
{
    if (m_running.load()) return;
    m_running.store(true);
    m_workerThread = std::thread(&WindowsMediaReader::WorkerLoop, this);
}

void WindowsMediaReader::Shutdown()
{
    if (!m_running.load()) return;
    m_running.store(false);
    if (m_workerThread.joinable())
    {
        m_workerThread.join();
    }
}

MediaTrackInfo WindowsMediaReader::GetCurrentTrack()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_currentTrack;
}

static bool DecodeImageFromMemory(const uint8_t* data, size_t size, std::vector<uint8_t>& outRgba, uint32_t& outW, uint32_t& outH)
{
    if (!data || size == 0) return false;

    IWICImagingFactory* pFactory = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pFactory));
    if (FAILED(hr) || !pFactory) return false;

    IWICStream* pStream = nullptr;
    pFactory->CreateStream(&pStream);
    if (!pStream) { pFactory->Release(); return false; }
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
            pConverter->Initialize(pFrame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom);
            pConverter->GetSize(&outW, &outH);
            outRgba.resize(outW * outH * 4);
            pConverter->CopyPixels(nullptr, outW * 4, static_cast<UINT>(outRgba.size()), outRgba.data());
        }
    }

    if (pConverter) pConverter->Release();
    if (pFrame) pFrame->Release();
    if (pDecoder) pDecoder->Release();
    if (pStream) pStream->Release();
    pFactory->Release();
    return !outRgba.empty();
}

static std::string WStringToUtf8(const std::wstring& wstr)
{
    if (wstr.empty()) return std::string();
    int sizeNeeded = WideCharToMultiByte(CP_UTF8, 0, wstr.data(), (int)wstr.size(), NULL, 0, NULL, NULL);
    std::string str(sizeNeeded, 0);
    WideCharToMultiByte(CP_UTF8, 0, wstr.data(), (int)wstr.size(), &str[0], sizeNeeded, NULL, NULL);
    return str;
}

void WindowsMediaReader::TogglePlayPause()
{
    try
    {
        auto manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
        if (manager)
        {
            auto session = manager.GetCurrentSession();
            if (session) session.TryTogglePlayPauseAsync().get();
        }
    }
    catch (...) {}
}

void WindowsMediaReader::NextTrack()
{
    try
    {
        auto manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
        if (manager)
        {
            auto session = manager.GetCurrentSession();
            if (session) session.TrySkipNextAsync().get();
        }
    }
    catch (...) {}
}

void WindowsMediaReader::PreviousTrack()
{
    try
    {
        auto manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
        if (manager)
        {
            auto session = manager.GetCurrentSession();
            if (session) session.TrySkipPreviousAsync().get();
        }
    }
    catch (...) {}
}

void WindowsMediaReader::SetMockMode(bool enable)
{
    m_mockMode = enable;
}

void WindowsMediaReader::QueryWinRTMedia()
{
    try
    {
        auto manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
        if (!manager) return;

        GlobalSystemMediaTransportControlsSession session = nullptr;
        auto sessions = manager.GetSessions();

        // 1. Prioritize any session that is actively PLAYING (e.g. Spotify in background)
        for (auto s : sessions)
        {
            if (!s) continue;
            try
            {
                auto pb = s.GetPlaybackInfo();
                if (pb && pb.PlaybackStatus() == GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing)
                {
                    session = s;
                    break;
                }
            }
            catch (...) {}
        }

        // 2. Fallback to GetCurrentSession() or first available session (e.g. paused Spotify)
        if (!session)
        {
            try
            {
                session = manager.GetCurrentSession();
            }
            catch (...) {}
        }
        if (!session && sessions.Size() > 0)
        {
            session = sessions.GetAt(0);
        }

        if (!session)
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_currentTrack.isPlaying = false;
            return;
        }

        bool isPlaying = false;
        try
        {
            auto pbInfo = session.GetPlaybackInfo();
            if (pbInfo)
            {
                isPlaying = (pbInfo.PlaybackStatus() == GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing);
            }
        }
        catch (...) {}

        std::string title;
        std::string artist;
        std::string album;
        IRandomAccessStreamReference thumbRef = nullptr;

        try
        {
            auto mediaProps = session.TryGetMediaPropertiesAsync().get();
            if (mediaProps)
            {
                title = WStringToUtf8(mediaProps.Title().c_str());
                artist = WStringToUtf8(mediaProps.Artist().c_str());
                album = WStringToUtf8(mediaProps.AlbumTitle().c_str());
                thumbRef = mediaProps.Thumbnail();
            }
        }
        catch (...) {}

        double posSec = 0.0;
        double durSec = 0.0;
        try
        {
            auto timeline = session.GetTimelineProperties();
            if (timeline)
            {
                posSec = timeline.Position().count() / 10000000.0;
                durSec = timeline.EndTime().count() / 10000000.0;
            }
        }
        catch (...) {}

        static std::string lastTrackKey = "";
        std::string currentTrackKey = title + "|" + artist;

        std::vector<uint8_t> newThumb;
        uint32_t thumbW = 0, thumbH = 0;
        bool shouldUpdateThumb = (currentTrackKey != lastTrackKey);

        if (shouldUpdateThumb && thumbRef)
        {
            try
            {
                auto stream = thumbRef.OpenReadAsync().get();
                uint32_t size = static_cast<uint32_t>(stream.Size());
                if (size > 0 && size < 16 * 1024 * 1024)
                {
                    DataReader reader(stream);
                    reader.LoadAsync(size).get();
                    std::vector<uint8_t> bytes(size);
                    reader.ReadBytes(bytes);
                    DecodeImageFromMemory(bytes.data(), bytes.size(), newThumb, thumbW, thumbH);
                }
            }
            catch (...) {}
            lastTrackKey = currentTrackKey;
        }

        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (!title.empty()) m_currentTrack.title = title;
            if (!artist.empty()) m_currentTrack.artist = artist;
            m_currentTrack.album = album;
            m_currentTrack.isPlaying = isPlaying;
            m_currentTrack.positionSec = posSec;
            m_currentTrack.durationSec = durSec;

            if (shouldUpdateThumb && !newThumb.empty())
            {
                m_currentTrack.thumbnailRgba = std::move(newThumb);
                m_currentTrack.thumbWidth = thumbW;
                m_currentTrack.thumbHeight = thumbH;
                m_currentTrack.hasThumbnail = true;
            }
            m_currentTrack.lastUpdateMs = GetTickCount64();
        }
    }
    catch (...) {}
}

void WindowsMediaReader::WorkerLoop()
{
    try
    {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
    }
    catch (...) {}

    while (m_running.load())
    {
        QueryWinRTMedia();
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
}
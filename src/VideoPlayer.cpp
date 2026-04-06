#include "pch.h"
#include "Logger.h"
#include "VideoPlayer.h"
#include <thread>
#include <atomic>

#define CHECK_HR(hr) if(FAILED(hr)) { LOG_ERRORF("HRESULT 0x" << std::hex << (hr) << " at " << __FILE__ << ":" << __LINE__); return hr; }

#define WM_APP_PLAYBACK_END  (WM_APP + 2)

VideoPlayer::VideoPlayer() = default;
VideoPlayer::~VideoPlayer() { Shutdown(); }

HRESULT VideoPlayer::Initialize(HWND hwndVideo)
{
    m_hwndVideo = hwndVideo;
    m_hAsyncEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!m_hAsyncEvent)
    {
        LOG_ERROR("VideoPlayer: failed to create async event handle");
        return HRESULT_FROM_WIN32(GetLastError());
    }
    LOG_DEBUG("VideoPlayer: initialized");
    return S_OK;
}

HRESULT VideoPlayer::CreateSession()
{
    TearDownSession();

    HRESULT hr = MFCreateMediaSession(nullptr, &m_pSession);
    if (FAILED(hr)) { LOG_ERRORF("VideoPlayer: MFCreateMediaSession failed (0x" << std::hex << hr << ")"); return hr; }
    LOG_DEBUG("VideoPlayer: media session created");
    return S_OK;
}

HRESULT VideoPlayer::OpenFile(const std::wstring& path)
{
    LOG_INFOF("VideoPlayer: opening file '" << std::string(path.begin(), path.end()) << "'");

    HRESULT hr = CreateSession();
    CHECK_HR(hr);

    MF_OBJECT_TYPE objectType = MF_OBJECT_INVALID;
    IMFSourceResolver* pResolver = nullptr;
    IUnknown* pSourceUnk = nullptr;

    hr = MFCreateSourceResolver(&pResolver);
    CHECK_HR(hr);

    hr = pResolver->CreateObjectFromURL(path.c_str(), MF_RESOLUTION_MEDIASOURCE,
        nullptr, &objectType, &pSourceUnk);
    pResolver->Release();
    if (FAILED(hr))
    {
        LOG_ERRORF("VideoPlayer: CreateObjectFromURL failed (0x" << std::hex << hr << ") for '"
            << std::string(path.begin(), path.end()) << "'");
        return hr;
    }

    hr = pSourceUnk->QueryInterface(IID_PPV_ARGS(&m_pSource));
    pSourceUnk->Release();
    CHECK_HR(hr);

    LOG_DEBUG("VideoPlayer: media source created");

    hr = CreateTopology(path);
    CHECK_HR(hr);

    m_running = true;
    m_eventThread = std::thread(&VideoPlayer::EventLoop, this);
    LOG_DEBUG("VideoPlayer: event thread started");

    return S_OK;
}

HRESULT VideoPlayer::CreateTopology(const std::wstring& /*path*/)
{
    IMFTopology* pTopology = nullptr;
    HRESULT hr = MFCreateTopology(&pTopology);
    CHECK_HR(hr);

    IMFPresentationDescriptor* pPD = nullptr;
    hr = m_pSource->CreatePresentationDescriptor(&pPD);
    if (FAILED(hr)) { pTopology->Release(); return hr; }

    DWORD cStreams = 0;
    pPD->GetStreamDescriptorCount(&cStreams);
    LOG_DEBUGF("VideoPlayer: " << cStreams << " stream(s) in presentation");

    for (DWORD i = 0; i < cStreams; i++)
    {
        BOOL selected = FALSE;
        IMFStreamDescriptor* pSD = nullptr;
        pPD->GetStreamDescriptorByIndex(i, &selected, &pSD);

        if (!selected) { pSD->Release(); continue; }

        IMFMediaTypeHandler* pHandler = nullptr;
        pSD->GetMediaTypeHandler(&pHandler);
        GUID majorType = GUID_NULL;
        pHandler->GetMajorType(&majorType);
        pHandler->Release();

        IMFTopologyNode* pSourceNode = nullptr;
        AddSourceNode(pTopology, m_pSource, pPD, pSD, &pSourceNode);

        IMFTopologyNode* pOutputNode = nullptr;

        if (majorType == MFMediaType_Video)
        {
            LOG_DEBUG("VideoPlayer: adding video stream to topology");
            IMFActivate* pActivate = nullptr;
            MFCreateVideoRendererActivate(m_hwndVideo, &pActivate);
            AddOutputNode(pTopology, pActivate, 0, &pOutputNode);
            pActivate->Release();
        }
        else if (majorType == MFMediaType_Audio)
        {
            LOG_DEBUG("VideoPlayer: adding audio stream to topology");
            IMFActivate* pActivate = nullptr;
            MFCreateAudioRendererActivate(&pActivate);
            AddOutputNode(pTopology, pActivate, 0, &pOutputNode);
            pActivate->Release();
        }
        else
        {
            LOG_DEBUGF("VideoPlayer: skipping unknown stream type (index " << i << ")");
        }

        if (pSourceNode && pOutputNode) pSourceNode->ConnectOutput(0, pOutputNode, 0);
        if (pSourceNode) pSourceNode->Release();
        if (pOutputNode) pOutputNode->Release();
        pSD->Release();
    }

    pPD->Release();

    hr = m_pSession->SetTopology(0, pTopology);
    pTopology->Release();
    if (FAILED(hr)) { LOG_ERRORF("VideoPlayer: SetTopology failed (0x" << std::hex << hr << ")"); return hr; }
    LOG_DEBUG("VideoPlayer: topology set");
    return S_OK;
}

HRESULT VideoPlayer::AddSourceNode(IMFTopology* pTopology, IMFMediaSource* pSource,
    IMFPresentationDescriptor* pPD, IMFStreamDescriptor* pSD, IMFTopologyNode** ppNode)
{
    IMFTopologyNode* pNode = nullptr;
    HRESULT hr = MFCreateTopologyNode(MF_TOPOLOGY_SOURCESTREAM_NODE, &pNode);
    CHECK_HR(hr);
    pNode->SetUnknown(MF_TOPONODE_SOURCE, pSource);
    pNode->SetUnknown(MF_TOPONODE_PRESENTATION_DESCRIPTOR, pPD);
    pNode->SetUnknown(MF_TOPONODE_STREAM_DESCRIPTOR, pSD);
    hr = pTopology->AddNode(pNode);
    if (SUCCEEDED(hr)) { *ppNode = pNode; pNode->AddRef(); }
    pNode->Release();
    return hr;
}

HRESULT VideoPlayer::AddOutputNode(IMFTopology* pTopology, IMFActivate* pActivate,
    DWORD dwId, IMFTopologyNode** ppNode)
{
    IMFTopologyNode* pNode = nullptr;
    HRESULT hr = MFCreateTopologyNode(MF_TOPOLOGY_OUTPUT_NODE, &pNode);
    CHECK_HR(hr);
    pNode->SetObject(pActivate);
    pNode->SetUINT32(MF_TOPONODE_STREAMID, dwId);
    pNode->SetUINT32(MF_TOPONODE_NOSHUTDOWN_ON_REMOVE, FALSE);
    hr = pTopology->AddNode(pNode);
    if (SUCCEEDED(hr)) { *ppNode = pNode; pNode->AddRef(); }
    pNode->Release();
    return hr;
}

void VideoPlayer::EventLoop()
{
    LOG_DEBUG("VideoPlayer: event loop running");

    while (m_running)
    {
        if (!m_pSession) break;

        IMFMediaEvent* pEvent = nullptr;
        HRESULT hr = m_pSession->GetEvent(0, &pEvent);

        if (FAILED(hr))
        {
            if (hr == MF_E_SHUTDOWN) { LOG_DEBUG("VideoPlayer: session shutdown signal"); break; }
            Sleep(10);
            continue;
        }

        MediaEventType type = MEUnknown;
        pEvent->GetType(&type);

        switch (type)
        {
        case MESessionTopologyStatus:
        {
            UINT32 status = 0;
            pEvent->GetUINT32(MF_EVENT_TOPOLOGY_STATUS, &status);
            if (status == MF_TOPOSTATUS_READY)
            {
                LOG_INFO("VideoPlayer: topology ready — starting playback");
                if (m_pVideoDisplay) { m_pVideoDisplay->Release(); m_pVideoDisplay = nullptr; }
                MFGetService(m_pSession, MR_VIDEO_RENDER_SERVICE, IID_PPV_ARGS(&m_pVideoDisplay));

                PROPVARIANT varStart;
                PropVariantInit(&varStart);
                hr = m_pSession->Start(&GUID_NULL, &varStart);
                PropVariantClear(&varStart);

                if (FAILED(hr)) LOG_ERRORF("VideoPlayer: Start() failed (0x" << std::hex << hr << ")");
                else            m_isPlaying = true;
            }
            break;
        }
        case MESessionStarted:
            LOG_INFO("VideoPlayer: playback started");
            m_isPlaying = true;
            break;

        case MEEndOfPresentation:
            LOG_INFO("VideoPlayer: end of presentation");
            m_isPlaying = false;
            if (m_hwndVideo && IsWindow(m_hwndVideo))
                PostMessageW(m_hwndVideo, WM_APP_PLAYBACK_END, 0, 0);
            break;

        case MEError:
        {
            HRESULT errHr = S_OK;
            pEvent->GetStatus(&errHr);
            LOG_ERRORF("VideoPlayer: MEError event (0x" << std::hex << errHr << ")");
            break;
        }

        case MESessionClosed:
            LOG_DEBUG("VideoPlayer: session closed");
            m_running = false;
            break;

        default:
            break;
        }

        pEvent->Release();
    }

    LOG_DEBUG("VideoPlayer: event loop exited");
}

HRESULT VideoPlayer::Play()
{
    if (!m_pSession) { LOG_WARN("VideoPlayer::Play() called with no session"); return E_FAIL; }
    LOG_DEBUG("VideoPlayer: Play()");
    m_isPlaying = true;
    PROPVARIANT var; PropVariantInit(&var);
    return m_pSession->Start(&GUID_NULL, &var);
}

HRESULT VideoPlayer::Stop()
{
    if (!m_pSession) return S_OK;
    LOG_DEBUG("VideoPlayer: Stop()");
    m_isPlaying = false;
    return m_pSession->Stop();
}

HRESULT VideoPlayer::Restart()
{
    if (!m_pSession)
    {
        LOG_WARN("VideoPlayer::RestartVideo() called with no session");
        return E_FAIL;
    }

    LOG_DEBUG("VideoPlayer: Restarting video to beginning");

    // Initialize the PROPVARIANT to the start position (0)
    PROPVARIANT varStart;
    PropVariantInit(&varStart);
    varStart.vt = VT_I8;
    varStart.hVal.QuadPart = 0; // 0 ticks (100-nanosecond units)

    // GUID_NULL means "use the current time format" (usually 100-nanosecond units)
    HRESULT hr = m_pSession->Start(&GUID_NULL, &varStart);

    PropVariantClear(&varStart);

    if (SUCCEEDED(hr))
    {
        m_isPlaying = true;
    }
    else
    {
        LOG_ERRORF("VideoPlayer: Restart failed (0x" << std::hex << hr << ")");
    }

    return hr;
}

void VideoPlayer::ResizeVideo(UINT width, UINT height)
{
    if (!m_pVideoDisplay) return;
    LOG_DEBUGF("VideoPlayer: ResizeVideo(" << width << "x" << height << ")");

    // Source: normalized rect covering the entire video frame (no cropping)
    MFVideoNormalizedRect srcRect = { 0.0f, 0.0f, 1.0f, 1.0f };

    // Destination: pixel rect covering the entire window client area
    RECT dstRect = { 0, 0, (LONG)width, (LONG)height };

    HRESULT hr = m_pVideoDisplay->SetVideoPosition(&srcRect, &dstRect);
    if (FAILED(hr))
        LOG_ERRORF("VideoPlayer: SetVideoPosition failed (0x" << std::hex << hr << ")");
}

void VideoPlayer::TearDownSession()
{
    m_running = false;
    m_isPlaying = false;

    if (m_pVideoDisplay) { m_pVideoDisplay->Release(); m_pVideoDisplay = nullptr; }

    if (m_pSession)
    {
        m_pSession->Stop();
        m_pSession->Close();
    }

    if (m_eventThread.joinable())
    {
        LOG_DEBUG("VideoPlayer: joining event thread");
        m_eventThread.join();
    }

    if (m_pSource) { m_pSource->Shutdown();  m_pSource->Release();  m_pSource = nullptr; }
    if (m_pSession) { m_pSession->Shutdown(); m_pSession->Release(); m_pSession = nullptr; }

    LOG_DEBUG("VideoPlayer: session torn down");
}

HRESULT VideoPlayer::Shutdown()
{
    LOG_DEBUG("VideoPlayer: Shutdown()");
    TearDownSession();
    if (m_hAsyncEvent) { CloseHandle(m_hAsyncEvent); m_hAsyncEvent = nullptr; }
    return S_OK;
}

void VideoPlayer::HandleSessionEvent(HWND, UINT, WPARAM, LPARAM) {}
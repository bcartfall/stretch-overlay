#include "pch.h"
#include "Logger.h"
#include "StretchLibrary.h"
#include <sstream>

static std::wstring Utf8ToWide(const std::string& s)
{
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), len);
    if (!w.empty() && w.back() == L'\0') w.pop_back();
    return w;
}

StretchLibrary::StretchLibrary(const std::wstring& folder)
    : m_rng(std::random_device{}())
{
    LOG_INFOF("StretchLibrary: scanning folder '" << std::string(folder.begin(), folder.end()) << "'");

    if (!fs::exists(folder) || !fs::is_directory(folder))
    {
        LOG_WARNF("StretchLibrary: folder does not exist or is not a directory");
        return;
    }

    int skipped = 0;
    for (auto& p : fs::directory_iterator(folder))
    {
        if (p.path().extension() != L".json") continue;

        std::wstring stem      = p.path().stem().wstring();
        std::wstring videoPath = (fs::path(folder) / (stem + L".mp4")).wstring();

        if (!fs::exists(videoPath))
        {
            LOG_WARNF("StretchLibrary: skipping '" << std::string(stem.begin(), stem.end()) << "' — no matching .mp4");
            ++skipped;
            continue;
        }

        std::ifstream f(p.path());
        if (!f)
        {
            LOG_WARNF("StretchLibrary: cannot open JSON for '" << std::string(stem.begin(), stem.end()) << "'");
            ++skipped;
            continue;
        }

        json meta;
        try { f >> meta; }
        catch (...)
        {
            LOG_WARNF("StretchLibrary: JSON parse error for '" << std::string(stem.begin(), stem.end()) << "'");
            ++skipped;
            continue;
        }

        // Convert wstring stem to UTF-8 narrow string for fallback title
        std::string stemNarrow;
        {
            int len = WideCharToMultiByte(CP_UTF8, 0, stem.c_str(), -1, nullptr, 0, nullptr, nullptr);
            if (len > 1) { stemNarrow.resize(len - 1); WideCharToMultiByte(CP_UTF8, 0, stem.c_str(), -1, stemNarrow.data(), len, nullptr, nullptr); }
        }

        StretchEntry entry;
        entry.name        = stem;
        entry.videoPath   = videoPath;
        entry.title       = Utf8ToWide(meta.value("title",       stemNarrow));
        entry.description = Utf8ToWide(meta.value("description", ""));

        LOG_DEBUGF("StretchLibrary: loaded '" << std::string(entry.title.begin(), entry.title.end()) << "'");
        m_entries.push_back(std::move(entry));
    }

    LOG_INFOF("StretchLibrary: " << m_entries.size() << " entries loaded, " << skipped << " skipped");

    m_queue.resize(m_entries.size());
    std::iota(m_queue.begin(), m_queue.end(), 0);
    Shuffle();
}

void StretchLibrary::Shuffle()
{
    std::shuffle(m_queue.begin(), m_queue.end(), m_rng);

    if (m_lastIndex != SIZE_MAX && !m_queue.empty() && m_queue[0] == m_lastIndex && m_queue.size() > 1)
    {
        LOG_DEBUGF("StretchLibrary: swapping first queue item to avoid repeat of index " << m_lastIndex);
        std::swap(m_queue[0], m_queue[1]);
    }

    m_queuePos = 0;
    LOG_DEBUGF("StretchLibrary: queue reshuffled (" << m_queue.size() << " items)");
}

const StretchEntry* StretchLibrary::Next()
{
    if (m_entries.empty())
    {
        LOG_WARN("StretchLibrary::Next() called on empty library");
        return nullptr;
    }

    if (m_queuePos >= m_queue.size())
    {
        LOG_DEBUG("StretchLibrary: queue exhausted — reshuffling");
        Shuffle();
    }

    size_t idx = m_queue[m_queuePos++];
    m_lastIndex = idx;

    const StretchEntry* entry = &m_entries[idx];
    LOG_INFOF("StretchLibrary: next stretch [" << (m_queuePos) << "/" << m_queue.size() << "] '"
              << std::string(entry->title.begin(), entry->title.end()) << "'");
    return entry;
}

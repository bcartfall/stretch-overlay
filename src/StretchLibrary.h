#pragma once
#include "pch.h"

struct StretchEntry
{
    std::wstring videoPath;   // full path to .mp4
    std::wstring title;
    std::wstring description;
    std::wstring name;        // stem (no extension)
};

class StretchLibrary
{
public:
    explicit StretchLibrary(const std::wstring& folder);

    // Returns the next stretch to play. Never the same two in a row.
    // Returns nullptr if library is empty.
    const StretchEntry* Next();

    size_t Count() const { return m_entries.size(); }

private:
    void Shuffle();

    std::vector<StretchEntry>   m_entries;
    std::vector<size_t>         m_queue;      // shuffled indices
    size_t                      m_queuePos = 0;
    size_t                      m_lastIndex = SIZE_MAX;
    std::mt19937                m_rng;
};

#pragma once

#include "base/types.h"

#include <string.h>

#include <map>
#include <string>
#include <vector>

// A game's media appended to its executable, so that one default.xbe is the whole game. The console loads only what
// the XBE's headers list, so what follows them stays on the disk and takes no memory; each file is read when asked
// for. The Studio's deployment helper writes it (tools/blueprint/deploy_xbox.py, which must agree with this).
//
//   executable | padding | files | index | footer
//   index:  one record per file and folder: u16 name length, u8 folder, u8 0, u64 offset, u32 size, name ('/' between)
//   footer: "NXPACK01", u64 where the pack starts, u64 where the index is, u32 index bytes, u32 records, "NXPACK01"
//
// All numbers are little-endian, and offsets count from the start of the whole file.
namespace nx
{
    class BakedMedia
    {
    public:
        struct Entry
        {
            std::string name;  // as it was written, for listing
            u64 offset = 0;
            u32 size = 0;
            bool folder = false;
        };

        static constexpr u32 kFooterSize = 40;
        static constexpr u32 kMostIndex = 4 * 1024 * 1024;

        // read(offset, into, bytes) says whether all of them were read. False if the file carries no sound pack.
        template <class Read>
        bool open(u64 fileSize, Read read)
        {
            m_entries.clear();
            u8 footer[kFooterSize];
            if (fileSize < kFooterSize || !read(fileSize - kFooterSize, footer, kFooterSize) || memcmp(footer, "NXPACK01", 8) != 0 ||
                memcmp(footer + 32, "NXPACK01", 8) != 0)
            {
                return false;
            }
            const u64 start = number(footer + 8, 8), at = number(footer + 16, 8), end = fileSize - kFooterSize;
            const u32 bytes = static_cast<u32>(number(footer + 24, 4)), count = static_cast<u32>(number(footer + 28, 4));
            if (start > at || at > end || bytes != end - at || bytes > kMostIndex)
            {
                return false;
            }
            std::vector<u8> index(bytes);
            if (bytes && !read(at, index.data(), bytes))
            {
                return false;
            }
            size_t next = 0;
            for (u32 i = 0; i < count; i++)
            {
                if (bytes - next < 16)
                {
                    break;
                }
                const u8* record = index.data() + next;
                const size_t length = static_cast<size_t>(number(record, 2));
                Entry entry;
                entry.folder = record[2] != 0;
                entry.offset = number(record + 4, 8);
                entry.size = static_cast<u32>(number(record + 12, 4));
                if (!length || length > bytes - next - 16 ||
                    (!entry.folder && (entry.offset < start || entry.offset > at || entry.size > at - entry.offset)))
                {
                    break;
                }
                entry.name.assign(reinterpret_cast<const char*>(record + 16), length);
                next += 16 + length;
                m_entries[key(entry.name.c_str())] = entry;
            }
            if (next != bytes || m_entries.size() != count)
            {
                m_entries.clear();
            }
            return !m_entries.empty();
        }

        bool empty() const { return m_entries.empty(); }

        // Names match as the console's own file system matches them: without regard to case, with either slash.
        const Entry* find(const char* path) const
        {
            const auto found = m_entries.find(key(path));
            return found == m_entries.end() ? nullptr : &found->second;
        }

        // What is directly in a folder ("" for the top): its files, or its folders.
        template <class Call>
        void list(const char* folder, bool folders, Call call) const
        {
            std::string under = key(folder);
            if (!under.empty())
            {
                under += '/';
            }
            for (auto it = m_entries.lower_bound(under); it != m_entries.end() && it->first.compare(0, under.size(), under) == 0; ++it)
            {
                if (it->second.folder == folders && it->first.find('/', under.size()) == std::string::npos)
                {
                    call(it->second.name.c_str() + under.size());
                }
            }
        }

    private:
        static u64 number(const u8* at, int bytes)
        {
            u64 value = 0;
            for (int i = bytes - 1; i >= 0; i--)
            {
                value = (value << 8) | at[i];
            }
            return value;
        }

        static std::string key(const char* path)
        {
            std::string result;
            for (; *path; path++)
            {
                const char c = *path == '\\' ? '/' : (*path >= 'A' && *path <= 'Z' ? static_cast<char>(*path + 32) : *path);
                if (c != '/' || (!result.empty() && result.back() != '/'))
                {
                    result += c;
                }
            }
            if (!result.empty() && result.back() == '/')
            {
                result.pop_back();
            }
            return result;
        }

        std::map<std::string, Entry> m_entries;
    };
}

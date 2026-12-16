/*
 * Gearboy - Nintendo Game Boy Emulator
 * Copyright (C) 2012  Ignacio Sanchez

 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * any later version.

 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.

 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see http://www.gnu.org/licenses/
 *
 */

#ifndef MCP_AUDIO_H
#define MCP_AUDIO_H

#include "../utils.h"
#include "common.h"
#include "json.hpp"
#include <vector>

class McpAudio
{
public:
    McpAudio() : m_last_update(0), m_reset_update(0), m_update_count(0), m_write(0)
    {
    }

    void Reset()
    {
        m_reset_update = ++m_last_update;
        m_update_count = 0;
        m_write = 0;
    }

    void Push(const s16* samples, int count, u64 frame, bool completed)
    {
        if (count < 0)
            return;

        m_last_update++;
        Update& update = m_updates[m_last_update % k_updates];
        update.frame = frame;
        update.completed = completed;
        update.count = count;
        if (m_update_count < k_updates)
            m_update_count++;

        if (count == 0)
            return;

        if (count > k_samples)
        {
            samples += count - k_samples;
            count = k_samples;
        }

        int first = MIN(count, k_samples - m_write);
        memcpy(m_samples + m_write, samples, first * sizeof(s16));
        if (count > first)
            memcpy(m_samples, samples + first, (count - first) * sizeof(s16));
        m_write = (m_write + count) % k_samples;
    }

    nlohmann::json Read(const nlohmann::json& arguments) const
    {
        using json = nlohmann::json;
        bool delta = arguments.contains("after_update");
        if (delta && arguments.contains("duration_ms"))
            return {{"error", "Use either after_update or duration_ms"}};

        u64 after = arguments.value("after_update", (u64)0);
        if (after > m_last_update)
            return {{"error", "after_update is ahead of this server. Read without it to get a new cursor."}};

        std::string format = arguments.value("format", "wav");
        int duration = arguments.value("duration_ms", 500);
        int limit = delta ? k_samples : (duration * k_rate / 1000) * 2;
        u64 first = m_last_update + 1;
        u64 boundary = MAX(after, m_last_update - m_update_count);
        int count = 0;
        while (first > boundary + 1 && count < limit)
        {
            first--;
            count += m_updates[first % k_updates].count;
        }

        int skip = MAX(0, count - limit);
        count -= skip;
        json result = {
            {"format", format}, {"sample_rate", k_rate}, {"channels", 2}, {"encoding", "s16le"},
            {"sample_count", count}, {"sample_frames", count / 2}, {"last_update", m_last_update},
            {"discontinuity", delta && after < m_reset_update},
            {"truncated", delta && (first > MAX(after, m_reset_update) + 1 || skip > 0)},
            {"updates", json::array()}
        };

        int offset = 0;
        for (u64 id = first; id <= m_last_update; id++)
        {
            const Update& update = m_updates[id % k_updates];
            int size = update.count - skip;
            json entry = {
                {"update", id}, {"frame", update.frame}, {"frame_completed", update.completed},
                {"offset", offset}, {"count", size}
            };
            if (skip > 0)
                entry["source_offset"] = skip;
            result["updates"].push_back(entry);
            offset += size;
            skip = 0;
        }

        int start = (m_write + k_samples - count) % k_samples;
        if (format == "stats")
        {
            AddStats(result, start, count);
        }
        else
        {
            bool wav = format == "wav";
            int header = wav ? 44 : 0;
            std::vector<u8> data(header + count * 2);
            if (wav)
                WriteHeader(data.data(), count * 2);

            for (int i = 0; i < count; i++)
                write_u16_le(data.data() + header + i * 2, (u16)m_samples[(start + i) % k_samples]);

            result["__mcp_audio"] = {
                {"type", "audio"}, {"mimeType", wav ? "audio/wav" : "audio/pcm"},
                {"data", base64_encode(data.data(), (int)data.size())}
            };
        }
        return result;
    }

private:
    enum { k_rate = GB_AUDIO_SAMPLE_RATE, k_samples = k_rate * 2 * 2, k_updates = 512 };

    struct Update
    {
        u64 frame;
        int count;
        bool completed;
    };

    void AddStats(nlohmann::json& result, int start, int count) const
    {
        int peak[2] = {};
        int clipped[2] = {};
        double squares[2] = {};
        for (int i = 0; i < count; i++)
        {
            int channel = i & 1;
            int value = m_samples[(start + i) % k_samples];
            peak[channel] = MAX(peak[channel], abs(value));
            squares[channel] += (double)value * value;
            if (value == -32768 || value == 32767)
                clipped[channel]++;
        }

        double left = count ? sqrt(squares[0] / (count / 2)) : 0.0;
        double right = count ? sqrt(squares[1] / (count / 2)) : 0.0;
        result["left"] = {{"peak", peak[0]}, {"rms", left}, {"clipped", clipped[0]}};
        result["right"] = {{"peak", peak[1]}, {"rms", right}, {"clipped", clipped[1]}};
        result["silent"] = (peak[0] == 0 && peak[1] == 0);
        result["balance"] = (left + right) > 0.0 ? (right - left) / (right + left) : 0.0;
    }

    static void WriteHeader(u8* dest, int bytes)
    {
        memcpy(dest, "RIFF", 4);
        write_u32_le(dest + 4, 36 + bytes);
        memcpy(dest + 8, "WAVEfmt ", 8);
        write_u32_le(dest + 16, 16);
        write_u16_le(dest + 20, 1);
        write_u16_le(dest + 22, 2);
        write_u32_le(dest + 24, k_rate);
        write_u32_le(dest + 28, k_rate * 4);
        write_u16_le(dest + 32, 4);
        write_u16_le(dest + 34, 16);
        memcpy(dest + 36, "data", 4);
        write_u32_le(dest + 40, bytes);
    }

    u64 m_last_update;
    u64 m_reset_update;
    int m_update_count;
    int m_write;
    Update m_updates[k_updates];
    s16 m_samples[k_samples];
};

#endif

#pragma once

#include <cassert>
#include <cstddef>
#include <vector>

class DelayLine {
    std::vector<float> buffer;
    std::size_t write_head{0};

public:
    void allocate(std::size_t length)
    {
        buffer.assign(length, 0.0f);
        write_head = 0;
    }

    [[nodiscard]] std::size_t size() const { return buffer.size(); }

    [[nodiscard]] float read(std::size_t index) const
    {
        assert(index >= 1 && index <= buffer.size());

        std::size_t sample;
        if (index <= write_head)
        {
            sample = write_head - index;
        }
        else
        {
            sample = write_head + buffer.size() - index;
        }
        return buffer[sample];
    }

    // Read a fractional delay (in samples) with cubic (Catmull-Rom) interpolation.
    // Needs 2 <= delay <= size() - 2. At a whole-number delay it returns exactly read(delay).
    [[nodiscard]] float readCubic(float delay) const
    {
        const auto  i = static_cast<std::size_t>(delay);
        const float t = delay - static_cast<float>(i);

        const float y0 = read(i - 1);   // one sample newer
        const float y1 = read(i);
        const float y2 = read(i + 1);
        const float y3 = read(i + 2);   // two samples older

        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    void write(float sample)
    {
        buffer[write_head] = sample;
        write_head = (write_head + 1) % buffer.size();
    }
};
//
// Created by Adit Mandal on 10/29/26.
//
#pragma once
#ifndef MYREVERB_DELAYLINE_H
#define MYREVERB_DELAYLINE_H
#include <cassert>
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

    void write(float sample)
    {
        buffer[write_head] = sample;
        write_head = (write_head + 1) % buffer.size();
    }
};
#endif //MYREVERB_DELAYLINE_H

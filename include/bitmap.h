#ifndef BITMAP_H
#define BITMAP_H

#include <iostream>
#include <cstdlib>
#include <cstdint>
#include <memory>
#include <bit>
#include <array>
#include <string_view>

template <std::uint32_t Layers>
class Bitmap
{
private:
    std::unique_ptr<std::uint64_t []> m_bits;
    std::array<std::uint64_t, Layers> m_layer_start;
    std::uint64_t m_levels {};

    [[noreturn]] void BitmapError(std::string_view msg) const
    {
        std::cerr << msg << "\n";
        std::abort();
    }
public:
    static constexpr std::uint64_t kNotFound = UINT64_MAX;
    explicit Bitmap(std::uint64_t levels) : m_levels {levels}
    {
        if(!levels)
        {
            BitmapError("Number of levels can't be zero");
        }
        std::uint64_t total {0};
        for(std::uint32_t layer = 0; layer < Layers; ++layer)
        {
            m_layer_start[layer] = total;
            levels = (levels + 63) / 64;
            total += levels;
        }
        if(levels != 1)
        {
            BitmapError("The number of layers is too small for the given span of price levels");
        }
        m_bits = std::make_unique<std::uint64_t []>(total);
    }
    
    Bitmap(Bitmap&& bitmap)         = delete;
    void operator=(Bitmap&& bitmap) = delete;

    std::uint64_t searchUp(std::uint64_t idx) const
    {
        if(idx >= m_levels) [[unlikely]]
        {
            BitmapError("Index higher than the number of levels");
        }
        for(std::uint32_t layer = 0; layer < Layers; ++layer)
        {
            std::uint64_t remainder = idx % 64;
            std::uint64_t mask      = (remainder != 63) ? (~0ULL << (remainder + 1)) : 0; // Got to avoid the undefined behaviour you know
            std::uint64_t word      = m_bits[m_layer_start[layer] + idx / 64] & mask;
            if(word)
            {
                idx += static_cast<std::uint64_t>(std::countr_zero(word)) - (idx % 64);
                while(layer)
                {
                    --layer;
                    word = m_bits[m_layer_start[layer] + idx];
                    if(!word)
                    {
                        BitmapError("The child word is somehow zero??? Fix your logic");
                    }
                    idx = idx * 64 + static_cast<std::uint64_t>(std::countr_zero(word));
                }
                return idx;
            }
            idx /= 64;
        }
        return kNotFound;
    }
    std::uint64_t searchDown(std::uint64_t idx) const
    {
        if(idx >= m_levels) [[unlikely]]
        {
            BitmapError("Index higher than the number of levels");
        }
        for(std::uint32_t layer = 0; layer < Layers; ++layer)
        {
            std::uint64_t remainder = idx % 64;
            std::uint64_t mask      = (1ULL << remainder) - 1;
            std::uint64_t word      = m_bits[m_layer_start[layer] + idx / 64] & mask;
            if(word)
            {
                idx = (idx / 64 * 64) + (63 - static_cast<std::uint64_t>(std::countl_zero(word)));
                while(layer)
                {
                    --layer;
                    word = m_bits[m_layer_start[layer] + idx];
                    if(!word)
                    {
                        BitmapError("The child word is somehow zero??? Fix your logic");
                    }
                    idx = idx * 64 + (63 - static_cast<std::uint64_t>(std::countl_zero(word)));
                }
                return idx;
            }
            idx /= 64;
        }
        return kNotFound;
    }
    void set(std::uint64_t idx)
    {
        if(idx >= m_levels) [[unlikely]]
        {
            BitmapError("Index higher than the number of levels");
        }
        for(std::uint32_t layer = 0; layer < Layers; ++layer)
        {
            std::uint64_t& word = m_bits[m_layer_start[layer] + idx / 64];
            bool was_one = (word != 0);
            word |= (1ULL << (idx % 64));
            if(was_one)
            {
                break;
            }
            idx /= 64;
        }
    }
    void clear(std::uint64_t idx)
    {
        if(idx >= m_levels) [[unlikely]]
        {
            BitmapError("Index higher than the number of levels");
        }
        for(std::uint32_t layer = 0; layer < Layers; ++layer)
        {
            std::uint64_t mask  = ~(1ULL << (idx % 64));
            std::uint64_t& word = m_bits[m_layer_start[layer] + idx / 64];
            word               &= mask;
            if(word)
            {
                break;
            }
            idx /= 64;
        }
    }

    // Just picking out a single bit at an index for tests
    bool test(std::uint64_t idx) const
    {
        if(idx >= m_levels) [[unlikely]]
        {
            BitmapError("Index higher than the number of levels");
        }
        std::uint64_t word  = m_bits[m_layer_start[0] + idx / 64];
        std::uint64_t mask  = (1ULL << (idx % 64));

        return (word & mask) != 0;
    }
};
#endif
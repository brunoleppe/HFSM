//   _   _  _____  ____   __  __
//  | | | ||  ___|/ ___| |  \/  |
//  | |_| || |_   \___ \ | |\/| |
//  |  _  ||  _|   ___) || |  | |
//  |_| |_||_|    |____/ |_|  |_|
//
//  HFSM — compile-time Compressed Sparse Row (CSR) table and runtime view.
//  https://github.com/brunoleppe/HFSM
//
//  SPDX-License-Identifier: MIT
//  Copyright (c) 2026 Bruno Leppe
//
//  Permission is hereby granted, free of charge, to any person obtaining a copy
//  of this software and associated documentation files (the "Software"), to deal
//  in the Software without restriction, including without limitation the rights
//  to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
//  copies of the Software, and to permit persons to whom the Software is
//  furnished to do so, subject to the following conditions:
//
//  The above copyright notice and this permission notice shall be included in all
//  copies or substantial portions of the Software.
//
//  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
//  IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
//  FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
//  AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
//  LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
//  OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
//  SOFTWARE.

#ifndef HFSM_CSR_H
#define HFSM_CSR_H

#include <array>
#include <cassert>
#include <cstddef>

namespace hfsm::csr
{
    // Input item fed to build(): carries `from` only during compile-time packing,
    // so the stored `Row` does not need a `from` member at runtime.
    template <typename Row, typename Index = int>
    struct entry
    {
        Index from{};
        Row row{};
    };

    // Lightweight contiguous slice [first, last) — works in C++17 constexpr and runtime.
    template <typename Row>
    struct range
    {
        const Row* first = nullptr;
        const Row* last = nullptr;

        constexpr const Row* begin() const noexcept { return first; }
        constexpr const Row* end() const noexcept { return last; }
        constexpr std::size_t size() const noexcept { return static_cast<std::size_t>(last - first); }
        constexpr bool empty() const noexcept { return first == last; }
        constexpr const Row& operator[](std::size_t i) const noexcept { return first[i]; }
    };

    // Size-erased runtime view held by base_controller.
    template <typename Row, typename Index = int>
    struct view
    {
        const Index* offsets = nullptr;
        const Row* rows = nullptr;
        std::size_t buckets = 0;

        constexpr range<Row> slice(Index bucket) const noexcept
        {
            assert(bucket >= 0 && static_cast<std::size_t>(bucket) < buckets);
            const Index b = offsets[static_cast<std::size_t>(bucket)];
            const Index e = offsets[static_cast<std::size_t>(bucket) + 1];
            if (b == e)
                return {};
            return {rows + b, rows + e};
        }

        constexpr std::size_t bucket_count() const noexcept { return buckets; }
        constexpr std::size_t row_count() const noexcept
        {
            return offsets ? static_cast<std::size_t>(offsets[buckets]) : 0;
        }
    };

    // Compile-time CSR container stored as `static constexpr` in Tcontroller.
    template <typename Row, std::size_t BucketCount, std::size_t RowCount, typename Index = int>
    struct table
    {
        std::array<Index, BucketCount + 1> offsets{};
        std::array<Row, RowCount> rows{};

        constexpr range<Row> slice(Index bucket) const noexcept
        {
            assert(bucket >= 0 && static_cast<std::size_t>(bucket) < BucketCount);
            if constexpr (RowCount == 0)
            {
                return {};
            }
            else
            {
                const Index b = offsets[static_cast<std::size_t>(bucket)];
                const Index e = offsets[static_cast<std::size_t>(bucket) + 1];
                if (b == e)
                    return {};
                return {rows.data() + b, rows.data() + e};
            }
        }

        constexpr view<Row, Index> make_view() const noexcept
        {
            if constexpr (RowCount > 0)
                return {offsets.data(), rows.data(), BucketCount};
            else
                return {offsets.data(), nullptr, BucketCount};
        }

        static constexpr std::size_t bucket_count() noexcept { return BucketCount; }
        static constexpr std::size_t row_count() noexcept { return RowCount; }
    };

    // Stable O(BucketCount + RowCount) compile-time counting-sort packer.
    template <std::size_t BucketCount, typename Row, std::size_t RowCount, typename Index>
    constexpr table<Row, BucketCount, RowCount, Index>
    build(const std::array<entry<Row, Index>, RowCount>& entries) noexcept
    {
        table<Row, BucketCount, RowCount, Index> out{};

        if constexpr (RowCount > 0)
        {
            // 1. Count rows per bucket (shifted by +1 directly into offsets).
            for (std::size_t i = 0; i < RowCount; ++i)
            {
                assert(entries[i].from >= 0 && static_cast<std::size_t>(entries[i].from) < BucketCount);
                ++out.offsets[static_cast<std::size_t>(entries[i].from) + 1];
            }

            // 2. Prefix sum -> final CSR offsets.
            for (std::size_t b = 1; b <= BucketCount; ++b)
                out.offsets[b] += out.offsets[b - 1];

            // 3. Stable scatter preserving declaration order within each bucket.
            auto cursor = out.offsets;
            for (std::size_t i = 0; i < RowCount; ++i)
            {
                const auto b = static_cast<std::size_t>(entries[i].from);
                out.rows[static_cast<std::size_t>(cursor[b]++)] = entries[i].row;
            }
        }
        else
        {
            (void)entries;
        }

        return out;
    }
} // namespace hfsm::csr

#endif // HFSM_CSR_H

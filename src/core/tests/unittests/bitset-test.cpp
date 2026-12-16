/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2021-2026 Inviwo Foundation
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this
 * list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 * this list of conditions and the following disclaimer in the documentation
 * and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR
 * ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
 * ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 * SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 *********************************************************************************/

#include <warn/push>
#include <warn/ignore/all>
#include <gtest/gtest.h>
#include <warn/pop>

#include <inviwo/core/datastructures/bitset.h>
#include <inviwo/core/io/serialization/serializer.h>
#include <inviwo/core/io/serialization/deserializer.h>
#include <inviwo/core/util/exception.h>

#include <span>
#include <vector>
#include <unordered_set>
#include <algorithm>
#include <random>
#include <sstream>

namespace inviwo {

namespace {

std::vector<std::uint32_t> getIndices(const std::size_t count) {
    // Deterministic on purpose
    // NOLINTNEXTLINE(bugprone-random-generator-seed)
    std::mt19937 gen;
    // NOLINTNEXTLINE(bugprone-random-generator-seed)
    gen.seed(1);
    std::uniform_int_distribution<std::uint32_t> distrib(0, 4096);

    std::unordered_set<std::uint32_t> indices;
    while (indices.size() < count) {
        indices.insert(distrib(gen));
    }
    std::vector<std::uint32_t> v(indices.begin(), indices.end());
    std::shuffle(v.begin(), v.end(),
                 std::default_random_engine());  // NOLINT(bugprone-random-generator-seed)
    return v;
}

}  // namespace

TEST(bitset, constructors) {
    // Only testing that construction compiles and does not throw
    // NOLINTBEGIN(bugprone-unused-raii)
    BitSet();
    BitSet(5);
    BitSet(1, 2);
    BitSet(2, 3, 5);

    std::vector<std::uint32_t> indices = getIndices(20);
    BitSet{indices};
    BitSet(std::span<std::uint32_t>(indices));
    BitSet(indices.begin(), indices.end());
    // NOLINTEND(bugprone-unused-raii)

    EXPECT_TRUE(true);
}

TEST(bitset, empty) {
    BitSet b;
    EXPECT_TRUE(b.empty());

    b.add(5);
    EXPECT_FALSE(b.empty());

    b.remove(5);
    EXPECT_TRUE(b.empty());
}

TEST(bitset, cardinality) {
    BitSet b;
    EXPECT_EQ(0, b.cardinality());

    b.add(5);
    EXPECT_EQ(1, b.cardinality());

    b.add(5);
    EXPECT_EQ(1, b.cardinality());
}

TEST(bitset, add_checked) {
    BitSet b;
    EXPECT_TRUE(b.addChecked(1));
    EXPECT_TRUE(b.addChecked(2));
    EXPECT_FALSE(b.addChecked(1));
}

TEST(bitset, add_singleElement) {
    BitSet b;

    b.add(5);
    b.add(2);

    EXPECT_EQ(2, b.cardinality());
}

TEST(bitset, add_iterators) {
    std::vector<std::uint32_t> indices = getIndices(20);

    BitSet b;
    b.add(indices.begin(), indices.end());

    EXPECT_EQ(20, b.cardinality());
}

TEST(bitset, add_boolVec) {
    auto boolVec = [](const auto& indices) {
        std::vector<bool> v(*std::max_element(indices.begin(), indices.end()) + 1, false);
        for (const auto i : indices) {
            v[i] = true;
        }
        return v;
    };

    const auto test = [&](const std::vector<std::uint32_t>& indices, bool pushFalse) {
        std::vector<bool> v = boolVec(indices);
        if (pushFalse) {
            v.push_back(false);
        }
        const BitSet b{v};
        EXPECT_EQ(indices.size(), b.cardinality());
        for (const auto index : indices) {
            EXPECT_TRUE(b.contains(index));
        }
    };

    test({0}, false);
    test({0, 2}, false);
    test({0, 2}, true);
    test({1, 2}, true);
    test({1, 2, 4, 6, 7, 8}, false);
    test({1, 2, 4, 6, 7, 8}, true);
}

TEST(bitset, contains) {
    BitSet b;

    b.add(5);
    b.add(2);
    EXPECT_TRUE(b.contains(5));
    EXPECT_TRUE(b.contains(2));
    EXPECT_FALSE(b.contains(42));

    std::vector<std::uint32_t> indices = getIndices(20);
    const BitSet b1(indices);
    for (const auto index : indices) {
        EXPECT_TRUE(b1.contains(index));
    }

    const BitSet b2(indices.begin(), indices.end());
    for (const auto index : indices) {
        EXPECT_TRUE(b2.contains(index));
    }
}

TEST(bitset, minmax) {
    std::vector<std::uint32_t> indices = getIndices(20);

    const auto b = BitSet(indices.begin(), indices.end());

    EXPECT_EQ(*std::ranges::min_element(indices), b.min());
    EXPECT_EQ(*std::ranges::max_element(indices), b.max());
}

TEST(bitset, serialization) {
    std::vector<std::uint32_t> indices = getIndices(20);

    std::stringstream ss;
    Serializer serializer{};

    const auto b = BitSet(indices.begin(), indices.end());
    b.serialize(serializer);
    serializer.writeFile(ss);

    BitSet result;
    Deserializer deserializer{ss};
    result.deserialize(deserializer);
    EXPECT_EQ(b, result);
}

TEST(bitset, binarySerialization) {
    std::vector<std::uint32_t> indices = getIndices(20);

    std::stringstream ss;

    const auto b = BitSet(indices.begin(), indices.end());
    b.writeData(ss);

    BitSet result;
    result.readData(ss);
    EXPECT_EQ(b, result);
}

TEST(bitset, toBytesFromBytesRoundTrip) {
    const auto roundTrip = [](const BitSet& b) {
        const std::vector<std::byte> bytes = b.toBytes();
        const BitSet result = BitSet::fromBytes(bytes);
        EXPECT_EQ(b, result);
    };

    roundTrip(BitSet{});          // empty
    roundTrip(BitSet{1, 2, 4});   // sparse

    const std::vector<std::uint32_t> scattered = getIndices(200);
    roundTrip(BitSet(scattered.begin(), scattered.end()));

    BitSet contiguous;
    contiguous.addRange(0, 1000);
    roundTrip(contiguous);
}

TEST(bitset, fromBytesTruncatedBufferThrows) {
    const auto b = BitSet(getIndices(50).begin(), getIndices(50).end());
    std::vector<std::byte> bytes = b.toBytes();
    ASSERT_GT(bytes.size(), 1u);
    bytes.resize(bytes.size() / 2);

    EXPECT_THROW(BitSet::fromBytes(bytes), Exception);
}

TEST(bitset, iterators) {
    std::vector<std::uint32_t> indices = getIndices(5);
    const auto b = BitSet(indices.begin(), indices.end());

    for (const auto index : b) {
        EXPECT_TRUE(util::contains(indices, index));
    }

    const std::vector<std::uint32_t> vec(b.begin(), b.end());
    EXPECT_EQ(b.size(), vec.size());
    for (const auto index : vec) {
        EXPECT_TRUE(util::contains(indices, index));
    }
}

TEST(bitset, iteratorNullptrHandling) {
    // Test default-constructed iterator (it_ == nullptr)
    const BitSet::BitSetIterator defaultIt;

    // Test copy constructor with nullptr iterator
    BitSet::BitSetIterator copiedDefault(defaultIt);
    EXPECT_EQ(defaultIt, copiedDefault);

    // Test move constructor with nullptr iterator
    const BitSet::BitSetIterator movedDefault(std::move(copiedDefault));
    EXPECT_EQ(defaultIt, movedDefault);
    EXPECT_EQ(defaultIt, copiedDefault);  // Source should compare equal to default-constructed

    // Test copy assignment with nullptr iterator
    BitSet::BitSetIterator assignTarget;
    assignTarget = defaultIt;
    EXPECT_EQ(defaultIt, assignTarget);

    // Test move assignment with nullptr iterator
    BitSet::BitSetIterator moveAssignTarget;
    moveAssignTarget = std::move(assignTarget);
    EXPECT_EQ(defaultIt, moveAssignTarget);
    EXPECT_EQ(defaultIt, assignTarget);  // Source should compare equal to default-constructed

    // Test moved-from iterator (it_ == nullptr after move)
    const BitSet b(1, 2, 3);
    BitSet::BitSetIterator validIt = b.begin();
    const BitSet::BitSetIterator movedTo(std::move(validIt));

    // validIt should now have nullptr, test copy/move/assignment
    BitSet::BitSetIterator copiedMovedFrom(validIt);  // NOLINT(clang-analyzer-cplusplus.Move)
    EXPECT_EQ(validIt, copiedMovedFrom);

    const BitSet::BitSetIterator movedMovedFrom(std::move(copiedMovedFrom));
    EXPECT_EQ(validIt, movedMovedFrom);
    EXPECT_EQ(validIt, copiedMovedFrom);  // Source should compare equal to moved-from iterator

    // Test comparison operators with nullptr iterators
    const BitSet::BitSetIterator it1;
    const BitSet::BitSetIterator it2;
    EXPECT_TRUE(it1 == it2);   // Both nullptr should be equal
    EXPECT_FALSE(it1 != it2);  // Both nullptr should not be not-equal

    const BitSet::BitSetIterator validIt2 = b.begin();
    EXPECT_FALSE(it1 == validIt2);  // nullptr != valid
    EXPECT_TRUE(it1 != validIt2);   // nullptr should be not-equal to valid

    // Test assignment from nullptr to valid and vice versa
    BitSet::BitSetIterator it3 = b.begin();
    const BitSet::BitSetIterator it4;
    it3 = it4;  // Assign nullptr to valid iterator
    EXPECT_EQ(it3, it4);

    BitSet::BitSetIterator it5;
    const BitSet::BitSetIterator it6 = b.begin();
    it5 = it6;  // Assign valid to nullptr iterator
    EXPECT_EQ(it5, it6);
}

}  // namespace inviwo

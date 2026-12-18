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

#include <inviwo/core/datastructures/bitset.h>
#include <inviwo/core/io/serialization/serializer.h>
#include <inviwo/core/io/serialization/deserializer.h>
#include <inviwo/core/algorithm/base64.h>
#include <inviwo/core/util/assertion.h>

#include <warn/push>
#include <warn/ignore/all>
#include <roaring/roaring.hh>
#include <warn/pop>

namespace inviwo {

BitSet::BitSetIterator::BitSetIterator() : it_(nullptr) {}

BitSet::BitSetIterator::BitSetIterator(const BitSetIterator& rhs)
    : it_{rhs.it_ ? std::make_unique<RoaringIt>(*rhs.it_) : nullptr} {}
BitSet::BitSetIterator::BitSetIterator(BitSetIterator&& rhs) noexcept : it_{std::move(rhs.it_)} {}

auto BitSet::BitSetIterator::operator=(const BitSetIterator& rhs) -> BitSetIterator& {
    if (this != &rhs) {
        if (it_ && rhs.it_) {
            *it_ = *rhs.it_;
        } else if (rhs.it_) {
            it_ = std::make_unique<RoaringIt>(*rhs.it_);
        } else {
            it_.reset();
        }
    }
    return *this;
}
auto BitSet::BitSetIterator::operator=(BitSetIterator&& rhs) noexcept -> BitSetIterator& {
    if (this != &rhs) {
        it_ = std::move(rhs.it_);
    }
    return *this;
}

BitSet::BitSetIterator::~BitSetIterator() = default;

BitSet::BitSetIterator::BitSetIterator(const BitSet& b, bool exhausted)
    : it_(std::make_unique<RoaringIt>(*b.roaring_, exhausted)) {}

BitSet::BitSetIterator::BitSetIterator(const RoaringIt& it)
    : it_(std::make_unique<RoaringIt>(it)) {}

BitSet::BitSetIterator& BitSet::BitSetIterator::operator++() {
    if (it_) it_->operator++();
    return *this;
}

BitSet::BitSetIterator BitSet::BitSetIterator::operator++(int) {
    if (it_) {
        BitSet::BitSetIterator it(*it_);
        it_->operator++();
        return it;
    } else {
        return {};
    }
}

BitSet::BitSetIterator& BitSet::BitSetIterator::operator--() {
    if (it_) it_->operator--();
    return *this;
}

BitSet::BitSetIterator BitSet::BitSetIterator::operator--(int) {
    if (it_) {
        BitSetIterator it(*it_);
        it_->operator--();
        return it;
    } else {
        return {};
    }
}

auto BitSet::BitSetIterator::operator*() const -> value_type {
    IVW_ASSERT(it_, "Dereferencing an invalid BitSetIterator");
    return **it_;
}

bool BitSet::BitSetIterator::operator==(const BitSetIterator& rhs) const {
    if (it_ && rhs.it_) {
        return it_->operator==(*rhs.it_);
    } else {
        return !it_ && !rhs.it_;
    }
}

bool BitSet::BitSetIterator::operator!=(const BitSetIterator& rhs) const {
    if (it_ && rhs.it_) {
        return it_->operator!=(*rhs.it_);
    } else {
        return it_ || rhs.it_;
    }
}

BitSet::BitSet() : roaring_(std::make_unique<roaring::Roaring>()) {}

BitSet::BitSet(std::span<const uint32_t> span) : BitSet() { addMany(span.size(), span.data()); }

BitSet::BitSet(const std::vector<bool>& v) : BitSet() { add(v); }

BitSet::BitSet(const roaring::Roaring& roaring)
    : roaring_(std::make_unique<roaring::Roaring>(roaring)) {}

BitSet::BitSet(roaring::Roaring&& roaring)
    : roaring_(std::make_unique<roaring::Roaring>(std::move(roaring))) {}

BitSet::BitSet(const BitSet& rhs) : roaring_(std::make_unique<roaring::Roaring>(*rhs.roaring_)) {}

BitSet::BitSet(BitSet&& rhs) noexcept : roaring_(std::move(rhs.roaring_)) {}

BitSet::~BitSet() = default;

BitSet& BitSet::operator=(const BitSet& rhs) {
    if (this != &rhs) {
        *roaring_ = *rhs.roaring_;
    }
    return *this;
}

BitSet& BitSet::operator=(BitSet&& rhs) noexcept {
    roaring_ = std::move(rhs.roaring_);
    return *this;
}

auto BitSet::begin() const -> BitSetIterator { return BitSetIterator(*this, false); }

auto BitSet::end() const -> BitSetIterator { return BitSetIterator(*this, true); }

uint32_t BitSet::cardinality() const { return static_cast<uint32_t>(roaring_->cardinality()); }

size_t BitSet::size() const { return static_cast<size_t>(roaring_->cardinality()); }

bool BitSet::empty() const { return roaring_->isEmpty(); }

void BitSet::clear() { roaring::api::roaring_bitmap_clear(&roaring_->roaring); }

bool BitSet::isSubsetOf(const BitSet& b) const { return roaring_->isSubset(*b.roaring_); }

bool BitSet::isStrictSubsetOf(const BitSet& b) const {
    return roaring_->isStrictSubset(*b.roaring_);
}

bool BitSet::set(const BitSet& b) {
    if (operator==(b)) return false;
    *this = b;
    return true;
}

void BitSet::add(std::span<const uint32_t> span) { addMany(span.size(), span.data()); }

void BitSet::add(const std::vector<bool>& v) {
    auto it = v.begin();
    while (it != v.end()) {
        it = std::find(it, v.end(), true);
        const auto endIt = std::find(it, v.end(), false);
        addRange(static_cast<std::uint32_t>(std::distance(v.begin(), it)),
                 static_cast<std::uint32_t>(std::distance(v.begin(), endIt)));
        it = endIt;
    }
}

bool BitSet::addChecked(uint32_t v) { return roaring_->addChecked(v); }

void BitSet::addRange(uint32_t min, uint32_t max) { roaring_->addRange(min, max); }

void BitSet::addRangeClosed(uint32_t min, uint32_t max) {
    roaring::api::roaring_bitmap_add_range_closed(&roaring_->roaring, min, max);
}

void BitSet::remove(uint32_t v) { roaring_->remove(v); }

bool BitSet::removeChecked(uint32_t v) { return roaring_->removeChecked(v); }

uint32_t BitSet::max() const { return roaring_->maximum(); }

uint32_t BitSet::min() const { return roaring_->minimum(); }

bool BitSet::contains(uint32_t v) const { return roaring_->contains(v); }

bool BitSet::containsRange(uint32_t min, uint32_t max) const {
    return roaring_->containsRange(min, max);
}

void BitSet::flip(uint32_t v) { roaring_->flip(v, v + 1); }

void BitSet::flipRange(uint32_t min, uint32_t max) { roaring_->flip(min, max); }

size_t BitSet::rank(uint32_t v) const { return roaring_->rank(v); }

bool BitSet::operator==(const BitSet& b) const { return roaring_->operator==(*b.roaring_); }

bool BitSet::operator!=(const BitSet& b) const { return !operator==(b); }

bool BitSet::intersect(const BitSet& b) const { return roaring_->intersect(*b.roaring_); }

size_t BitSet::orCardinality(const BitSet& b) const {
    return roaring_->and_cardinality(*b.roaring_);
}

size_t BitSet::andCardinality(const BitSet& b) const {
    return roaring_->and_cardinality(*b.roaring_);
}

size_t BitSet::andNotCardinality(const BitSet& b) const {
    return roaring_->and_cardinality(*b.roaring_);
}

size_t BitSet::xorCardinality(const BitSet& b) const {
    return roaring_->and_cardinality(*b.roaring_);
}

double BitSet::jaccardIndex(const BitSet& b) const { return roaring_->jaccard_index(*b.roaring_); }

BitSet& BitSet::operator&=(const BitSet& b) {
    roaring_->operator&=(*b.roaring_);
    return *this;
}

BitSet BitSet::operator&(const BitSet& b) const {
    BitSet result;
    *result.roaring_ = roaring_->operator&(*b.roaring_);
    return result;
}

BitSet& BitSet::operator-=(const BitSet& b) {
    roaring_->operator-=(*b.roaring_);
    return *this;
}

BitSet BitSet::operator-(const BitSet& b) const {
    BitSet result;
    *result.roaring_ = roaring_->operator-(*b.roaring_);
    return result;
}

BitSet& BitSet::operator|=(const BitSet& b) {
    roaring_->operator|=(*b.roaring_);
    return *this;
}

BitSet BitSet::operator|(const BitSet& b) const {
    BitSet result;
    *result.roaring_ = roaring_->operator|(*b.roaring_);
    return result;
}

BitSet& BitSet::operator^=(const BitSet& b) {
    roaring_->operator^=(*b.roaring_);
    return *this;
}

BitSet BitSet::operator^(const BitSet& b) const {
    BitSet result;
    *result.roaring_ = roaring_->operator^(*b.roaring_);
    return result;
}

BitSet BitSet::fastUnion(std::span<const BitSet*> bitsets) {
    using namespace roaring;

    std::vector<const Roaring*> inputs;
    for (const auto* b : bitsets) {
        inputs.push_back(b->roaring_.get());
    }

    return BitSet(Roaring::fastunion(inputs.size(), inputs.data()));
}

std::vector<uint32_t> BitSet::toVector() const {
    std::vector<uint32_t> v(cardinality());
    roaring_->toUint32Array(v.data());
    return v;
}

std::string BitSet::toString() const { return roaring_->toString(); }

size_t BitSet::getSizeInBytes() const { return roaring_->getSizeInBytes(true); }

void BitSet::writeData(std::ostream& os) const {
    std::vector<char> buf(getSizeInBytes());
    const size_t numBytes = roaring_->write(buf.data(), true);
    os << static_cast<uint32_t>(numBytes);
    os.write(buf.data(), static_cast<std::streamsize>(numBytes));
}

void BitSet::readData(std::istream& is) {
    try {
        uint32_t numBytes = 0u;
        is >> numBytes;
        std::vector<char> buf(numBytes);
        is.read(buf.data(), numBytes);
        *roaring_ = roaring::Roaring::read(buf.data(), true);
    } catch (std::runtime_error&) {
        throw Exception("Error reading BitSet");
    }
}

std::vector<std::byte> BitSet::toBytes() const {
    std::vector<std::byte> buf(getSizeInBytes());
    const size_t numBytes = roaring_->write(reinterpret_cast<char*>(buf.data()), true);
    buf.resize(numBytes);
    return buf;
}

BitSet BitSet::fromBytes(std::span<const std::byte> bytes) {
    try {
        return BitSet(roaring::Roaring::readSafe(reinterpret_cast<const char*>(bytes.data()),
                                                  bytes.size()));
    } catch (const std::runtime_error&) {
        throw Exception("Error reading BitSet from binary buffer");
    }
}

void BitSet::optimize() { roaring_->runOptimize(); }

void BitSet::removeRLECompression() { roaring_->removeRunCompression(); }

size_t BitSet::shrinkToFit() { return roaring_->shrinkToFit(); }

void BitSet::serialize(Serializer& s) const {
    std::vector<char> buf(getSizeInBytes());
    roaring_->write(buf.data(), true);

    s.serialize("bitset", util::base64_encode(buf));
}

void BitSet::deserialize(Deserializer& d) {
    std::string str;
    d.deserialize("bitset", str);

    str = util::base64_decode(str);
    *roaring_ = roaring::Roaring::read(str.data(), true);
}

void BitSet::addSingle(uint32_t v) { roaring_->add(v); }

void BitSet::addMany(size_t size, const uint32_t* data) { roaring_->addMany(size, data); }

}  // namespace inviwo

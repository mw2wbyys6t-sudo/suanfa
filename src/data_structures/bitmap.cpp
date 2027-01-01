#include "data_structures/bitmap.hpp"

#include "core/crypto.hpp"
#include "core/events.hpp"

namespace nx::ds {

void Bitmap::resize(std::size_t nbits, bool value) {
    const std::size_t oldBits = nbits_;
    const std::size_t newWords = (nbits + 63) / 64;
    std::vector<uint64_t> fresh(newWords, value ? ~0ULL : 0ULL);
    for (std::size_t i = 0; i < words_.size() && i < newWords; ++i) {
        if (value) {
            // 已有位保留，新增位按 value 填充
            const std::size_t keep = oldBits > i * 64 ? std::min<std::size_t>(64, oldBits - i * 64) : 0;
            const uint64_t mask = keep >= 64 ? ~0ULL : ((1ULL << keep) - 1ULL);
            fresh[i] = (words_[i] & mask) | (~0ULL & ~mask);
        } else {
            fresh[i] = words_[i];
        }
    }
    words_.swap(fresh);
    nbits_ = nbits;
    clearUnusedBits();
}

void Bitmap::clearUnusedBits() {
    if (words_.empty()) return;
    const std::size_t used = nbits_ % 64;
    if (used != 0) {
        const uint64_t mask = (1ULL << used) - 1ULL;
        words_.back() &= mask;
    }
}

bool Bitmap::test(std::size_t i) const {
    if (i >= nbits_) return false;
    return (words_[i / 64] >> (i % 64)) & 1ULL;
}

void Bitmap::set(std::size_t i, bool v) {
    if (i >= nbits_) return;
    uint64_t& word = words_[i / 64];
    const uint64_t mask = 1ULL << (i % 64);
    const bool old = (word & mask) != 0;
    if (v) word |= mask;
    else word &= ~mask;
    if (old != v) {
        viz::live(viz::Cat::Bitmap, v ? "set" : "clear", static_cast<int>(i));
    }
}

void Bitmap::setAll() {
    for (auto& w : words_) w = ~0ULL;
    clearUnusedBits();
}

void Bitmap::clearAll() {
    for (auto& w : words_) w = 0;
}

void Bitmap::fillRange(std::size_t from, std::size_t to, bool v) {
    if (from >= to) return;
    if (to > nbits_) to = nbits_;
    for (std::size_t i = from; i < to; ++i) set(i, v);
}

std::size_t Bitmap::count() const {
    std::size_t c = 0;
    for (const uint64_t w : words_) c += static_cast<std::size_t>(__builtin_popcountll(w));
    return c;
}

int Bitmap::firstClear() const {
    for (std::size_t i = 0; i < words_.size(); ++i) {
        const uint64_t inv = ~words_[i];
        if (inv != 0) {
            const int bit = __builtin_ctzll(inv);
            const std::size_t idx = i * 64 + static_cast<std::size_t>(bit);
            if (idx < nbits_) return static_cast<int>(idx);
            return -1;
        }
    }
    return -1;
}

int Bitmap::firstSet() const {
    for (std::size_t i = 0; i < words_.size(); ++i) {
        if (words_[i] != 0) {
            const int bit = __builtin_ctzll(words_[i]);
            const std::size_t idx = i * 64 + static_cast<std::size_t>(bit);
            if (idx < nbits_) return static_cast<int>(idx);
            return -1;
        }
    }
    return -1;
}

bool Bitmap::allSet() const {
    if (nbits_ == 0) return true;
    if (count() != nbits_) return false;
    return true;
}

std::vector<uint8_t> Bitmap::toBytes() const {
    const std::size_t nbytes = (nbits_ + 7) / 8;
    std::vector<uint8_t> out(nbytes, 0);
    for (std::size_t i = 0; i < nbits_; ++i) {
        if (test(i)) out[i / 8] |= static_cast<uint8_t>(1u << (i % 8));
    }
    return out;
}

bool Bitmap::fromBytes(const std::vector<uint8_t>& bytes, std::size_t nbits, Bitmap& out) {
    const std::size_t need = (nbits + 7) / 8;
    if (bytes.size() < need) return false;
    Bitmap bm(nbits, false);
    for (std::size_t i = 0; i < nbits; ++i) {
        if ((bytes[i / 8] >> (i % 8)) & 1u) bm.set(i, true);
    }
    out = std::move(bm);
    return true;
}

std::string Bitmap::toBase64() const {
    return crypto::base64Encode(toBytes());
}

bool Bitmap::fromBase64(const std::string& b64, std::size_t nbits, Bitmap& out) {
    bool ok = false;
    const std::vector<uint8_t> bytes = crypto::base64Decode(b64, &ok);
    if (!ok) return false;
    return fromBytes(bytes, nbits, out);
}

} // namespace nx::ds

#include "rng/Rng.hpp"

namespace gallimon {

PcgRng::PcgRng(std::uint64_t seed) : state_(seed + 0x853c49e6748fea9bULL) {
    nextU32();
}

std::uint32_t PcgRng::nextU32() {
    const std::uint64_t old = state_;
    state_ = old * 6364136223846793005ULL + 1442695040888963407ULL;
    const std::uint32_t xorshifted = static_cast<std::uint32_t>(((old >> 18) ^ old) >> 27);
    const std::uint32_t rot = static_cast<std::uint32_t>(old >> 59);
    return (xorshifted >> rot) | (xorshifted << ((-static_cast<int>(rot)) & 31));
}

int PcgRng::nextInt(int lo, int hi) {
    if (hi < lo) return lo;
    const std::uint32_t span = static_cast<std::uint32_t>(hi - lo) + 1u;
    const std::uint32_t limit = (0xFFFFFFFFu / span) * span;
    std::uint32_t roll = nextU32();
    while (limit != 0 && roll >= limit) roll = nextU32();
    return lo + static_cast<int>(roll % span);
}

double PcgRng::nextUnit() {
    const std::uint64_t bits = (static_cast<std::uint64_t>(nextU32()) << 21) ^ nextU32();
    return static_cast<double>(bits & ((1ULL << 53) - 1)) * (1.0 / 9007199254740992.0);
}

struct QueueRng::Node {
    double value = 0;
    Node* next = nullptr;
};

void QueueRng::push(Node*& head, double value) {
    Node* node = new Node{value, nullptr};
    if (!head) {
        head = node;
        return;
    }
    Node* tail = head;
    while (tail->next) tail = tail->next;
    tail->next = node;
}

bool QueueRng::pop(Node*& head, double& value) {
    if (!head) return false;
    Node* node = head;
    head = node->next;
    value = node->value;
    delete node;
    return true;
}

void QueueRng::pushInt(int value) { push(ints_, static_cast<double>(value)); }
void QueueRng::pushUnit(double value) { push(units_, value); }

int QueueRng::takeInt(int lo, int hi) {
    double raw = 0;
    if (!pop(ints_, raw)) return lo;
    int value = static_cast<int>(raw);
    if (value < lo) value = lo;
    if (value > hi) value = hi;
    return value;
}

int QueueRng::nextInt(int lo, int hi) { return takeInt(lo, hi); }

double QueueRng::nextUnit() {
    double value = 0;
    if (!pop(units_, value)) return unit_;
    return value;
}

QueueRng::~QueueRng() {
    double ignored = 0;
    while (pop(ints_, ignored)) {}
    while (pop(units_, ignored)) {}
}

}  // namespace gallimon

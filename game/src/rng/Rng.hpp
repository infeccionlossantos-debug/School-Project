#pragma once

#include <cstdint>

namespace gallimon {

// Entero inclusivo en [lo, hi] y real en [0, 1), como math.random de Lua.
// La secuencia no es la de Lua: es un PCG32 con semilla, para poder repetir pruebas.
class Rng {
public:
    virtual ~Rng() = default;
    virtual int nextInt(int lo, int hi) = 0;
    virtual double nextUnit() = 0;
};

class PcgRng final : public Rng {
public:
    explicit PcgRng(std::uint64_t seed);
    int nextInt(int lo, int hi) override;
    double nextUnit() override;
    std::uint64_t state() const { return state_; }
    void setState(std::uint64_t value) { state_ = value; }

private:
    std::uint32_t nextU32();
    std::uint64_t state_;
};

// Para pruebas: si hay valores en cola los devuelve; si no, el extremo bajo
// y 0.99 (un crítico del 10 % no sale).
class QueueRng final : public Rng {
public:
    QueueRng() = default;
    ~QueueRng() override;
    QueueRng(const QueueRng&) = delete;
    QueueRng& operator=(const QueueRng&) = delete;

    int nextInt(int lo, int hi) override;
    double nextUnit() override;
    void pushInt(int value);
    void pushUnit(double value);

private:
    int takeInt(int lo, int hi);
    double unit_ = 0.99;
    struct Node;
    Node* ints_ = nullptr;
    Node* units_ = nullptr;
    void push(Node*& head, double value);
    bool pop(Node*& head, double& value);
};

}

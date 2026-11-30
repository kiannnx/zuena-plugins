// Prueba de tiempo real (CLAUDE.md §2): el motor no reserva memoria en process(), con todos los controles
// automatizados, notas MIDI, cambios de modo y de registro, mono y estéreo, y bloques de tamaño variable.
// Los bloqueos están excluidos por construcción (Core no incluye <mutex> ni primitivas de espera): ver la
// comprobación de cabeceras en tools/check-core.mjs.
#include "SirenaEngine.h"
#include "Signals.h"
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <new>

namespace
{
thread_local bool measuring = false;
thread_local std::size_t allocations = 0;
} // namespace
void *operator new(std::size_t n)
{
    if (measuring)
        ++allocations;
    if (auto *p = std::malloc(n ? n : 1))
        return p;
    throw std::bad_alloc{};
}
void operator delete(void *p) noexcept
{
    std::free(p);
}
void operator delete(void *p, std::size_t) noexcept
{
    std::free(p);
}
void *operator new[](std::size_t n)
{
    return ::operator new(n);
}
void operator delete[](void *p) noexcept
{
    std::free(p);
}
void operator delete[](void *p, std::size_t) noexcept
{
    std::free(p);
}

TEST_CASE("El motor procesa y automatiza todo sin reservar memoria")
{
    for (const double rate : {44100.0, 96000.0})
    {
        sirena::SirenaEngine e;
        sirena::Controls c;
        e.setControls(c);
        e.prepare(rate, 1024);
        auto left = test::voice(rate, 3.0, [](double t) { return 140 + 90 * std::sin(t * 2.1); });
        auto right = left;
        std::bitset<128> held;
        allocations = 0;
        measuring = true;
        std::size_t offset = 0;
        for (int n = 0; offset < left.size(); ++n)
        {
            c.key = n % 12;
            c.scale = static_cast<sirena::ScaleKind>(n % 6);
            c.speedMs = static_cast<float>((n * 37) % 401);
            c.humanize = static_cast<float>(n % 101);
            c.margin = static_cast<float>((n * 7) % 101);
            c.vibrato = static_cast<float>((n * 11) % 151);
            c.transpose = static_cast<float>(n % 25 - 12);
            c.formant = static_cast<float>(n % 13 - 6);
            c.mix = static_cast<float>((n * 13) % 101);
            c.outputDb = static_cast<float>(n % 25 - 12);
            c.bypass = n % 9 == 0;
            c.midi = n % 4 == 0;
            if (n % 23 == 0)
                c.mode = c.mode == sirena::Mode::studio ? sirena::Mode::live : sirena::Mode::studio;
            if (n % 31 == 0)
                c.voice = static_cast<sirena::Register>(n % 3);
            held.reset();
            if (n % 3 == 0)
                held.set(static_cast<std::size_t>(48 + n % 24));
            e.setHeldNotes(held);
            e.setControls(c);
            const auto block = std::min<std::size_t>(static_cast<std::size_t>(1 + (n * 97) % 1024), left.size() - offset);
            if (n % 5 == 0)
                e.process({left.data() + offset, block}, {});
            else
                e.process({left.data() + offset, block}, {right.data() + offset, block});
            offset += block;
            if (n % 50 == 0)
                e.reset();
        }
        measuring = false;
        CHECK(allocations == 0);
        for (const float v : left)
            REQUIRE(std::isfinite(v));
    }
}

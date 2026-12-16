#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>
#include <chrono>
#include <algorithm>
#include <sched.h>

#ifndef CL
#define CL 64
#endif
constexpr std::size_t CACHE_LINE_SIZE = CL;

struct AdjacentCounters {
    std::atomic<std::uint64_t> counters[16]{};
};

struct alignas(CACHE_LINE_SIZE) PaddedCounter {
    std::atomic<std::uint64_t> value{0};
};

static uint64_t ITER = 100000000ULL;
static int THREADS = 2;
static bool print_cpu = true;

static void work(std::atomic<std::uint64_t>* c, int id) {
    int cpu_start = sched_getcpu();
    for (uint64_t i = 0; i < ITER; i++) c->fetch_add(1, std::memory_order_relaxed);
    int cpu_end = sched_getcpu();
    if (print_cpu) printf("  поток %d: ядро в начале %d, в конце %d\n", id, cpu_start, cpu_end);
}

static double run_A() {
    static AdjacentCounters ac;
    for (auto& c : ac.counters) c = 0;
    auto t0 = std::chrono::steady_clock::now();
    std::vector<std::thread> th;
    for (int i = 0; i < THREADS; i++) th.emplace_back(work, &ac.counters[i], i);
    for (auto& t : th) t.join();
    auto t1 = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(t1 - t0).count();
}

static double run_B() {
    static PaddedCounter pc[16];
    for (auto& c : pc) c.value = 0;
    auto t0 = std::chrono::steady_clock::now();
    std::vector<std::thread> th;
    for (int i = 0; i < THREADS; i++) th.emplace_back(work, &pc[i].value, i);
    for (auto& t : th) t.join();
    auto t1 = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(t1 - t0).count();
}

static void stats(const char* name, std::vector<double> v) {
    printf("%s:", name);
    for (double x : v) printf(" %.3f", x);
    std::sort(v.begin(), v.end());
    printf("  | минимум %.3f с, медиана %.3f с\n", v[0], v[v.size() / 2]);
}

int main(int argc, char** argv) {
    const char* mode = argc > 1 ? argv[1] : "both";
    if (argc > 2) THREADS = atoi(argv[2]);
    if (argc > 3) ITER = strtoull(argv[3], nullptr, 10);
    int runs = argc > 4 ? atoi(argv[4]) : 5;

    printf("размер кэш-линии в программе: %zu, sizeof(AdjacentCounters) = %zu, sizeof(PaddedCounter) = %zu\n",
           CACHE_LINE_SIZE, sizeof(AdjacentCounters), sizeof(PaddedCounter));
    printf("потоков: %d, увеличений на поток: %llu, прогонов: %d\n", THREADS, (unsigned long long)ITER, runs);

    std::vector<double> ta, tb;
    for (int r = 0; r < runs; r++) {
        print_cpu = (r == 0);
        if (strcmp(mode, "B") != 0) { if (print_cpu) printf("вариант A, прогон 1:\n"); ta.push_back(run_A()); }
        if (strcmp(mode, "A") != 0) { if (print_cpu) printf("вариант B, прогон 1:\n"); tb.push_back(run_B()); }
    }
    if (!ta.empty()) stats("вариант A (рядом)", ta);
    if (!tb.empty()) stats("вариант B (с отступом)", tb);
    if (!ta.empty() && !tb.empty()) {
        std::vector<double> a = ta, b = tb;
        std::sort(a.begin(), a.end()); std::sort(b.begin(), b.end());
        printf("ускорение B относительно A: по минимуму %.2f, по медиане %.2f\n",
               a[0] / b[0], a[a.size() / 2] / b[b.size() / 2]);
    }
    return 0;
}

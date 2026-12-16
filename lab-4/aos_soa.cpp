#include <cstdio>
#include <cstdint>
#include <vector>
#include <chrono>
#include <algorithm>

struct Particle {
    float x, y, z;
    float vx, vy, vz;
    uint32_t color;
};

struct ParticlesSoA {
    std::vector<float> x, y, z, vx, vy, vz;
    std::vector<uint32_t> color;
};

static const size_t N = 10000000;
static const int STEPS = 10;
static const int RUNS = 5;

__attribute__((noinline)) static void step_aos(std::vector<Particle>& p) {
    for (size_t i = 0; i < p.size(); i++) {
        p[i].x += p[i].vx;
        p[i].y += p[i].vy;
        p[i].z += p[i].vz;
    }
}

__attribute__((noinline)) static void soa_kernel(float* __restrict__ x, float* __restrict__ y, float* __restrict__ z,
                                                 const float* __restrict__ vx, const float* __restrict__ vy,
                                                 const float* __restrict__ vz, size_t n) {
    for (size_t i = 0; i < n; i++) {
        x[i] += vx[i];
        y[i] += vy[i];
        z[i] += vz[i];
    }
}

static void step_soa(ParticlesSoA& s) {
    soa_kernel(s.x.data(), s.y.data(), s.z.data(), s.vx.data(), s.vy.data(), s.vz.data(), s.x.size());
}

template <class F>
static std::vector<double> measure(F f) {
    std::vector<double> t;
    for (int r = 0; r < RUNS; r++) {
        auto a = std::chrono::steady_clock::now();
        for (int s = 0; s < STEPS; s++) f();
        auto b = std::chrono::steady_clock::now();
        t.push_back(std::chrono::duration<double>(b - a).count() / STEPS);
    }
    return t;
}

static void report(const char* name, std::vector<double> t, double& med, double& mn) {
    printf("%s:", name);
    for (double v : t) printf(" %.4f", v);
    std::sort(t.begin(), t.end());
    med = t[t.size() / 2]; mn = t[0];
    printf("  | минимум %.4f с, медиана %.4f с (время одного шага)\n", mn, med);
}

int main() {
    printf("sizeof(Particle) = %zu, частиц: %zu\n", sizeof(Particle), N);

    std::vector<Particle> aos(N);
    ParticlesSoA soa;
    soa.x.resize(N); soa.y.resize(N); soa.z.resize(N);
    soa.vx.resize(N); soa.vy.resize(N); soa.vz.resize(N); soa.color.resize(N);
    for (size_t i = 0; i < N; i++) {
        float v = (float)(i % 7) * 0.001f;
        aos[i] = {0, 0, 0, v, v, v, 0xFF00FF00u};
        soa.x[i] = soa.y[i] = soa.z[i] = 0;
        soa.vx[i] = soa.vy[i] = soa.vz[i] = v;
        soa.color[i] = 0xFF00FF00u;
    }

    double medA, minA, medS, minS;
    report("AoS", measure([&] { step_aos(aos); }), medA, minA);
    report("SoA", measure([&] { step_soa(soa); }), medS, minS);
    printf("ускорение SoA относительно AoS: по минимуму %.2f, по медиане %.2f\n", minA / minS, medA / medS);

    double check = aos[N / 2].x + soa.x[N / 2];
    printf("контрольная сумма: %f\n", check);
    return 0;
}

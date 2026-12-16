#include <cstdio>
#include <cstddef>
#include <cstdint>

struct Mixed {
    char a;
    int b;
    char c;
    double d;
    short e;
};

struct __attribute__((packed)) MixedPacked {
    char a;
    int b;
    char c;
    double d;
    short e;
};

int main() {
    printf("sizeof(Mixed)       = %zu, alignof = %zu\n", sizeof(Mixed), alignof(Mixed));
    printf("sizeof(MixedPacked) = %zu, alignof = %zu\n", sizeof(MixedPacked), alignof(MixedPacked));
    printf("сумма размеров полей = %zu\n", sizeof(char) + sizeof(int) + sizeof(char) + sizeof(double) + sizeof(short));
    printf("смещения Mixed:       a=%zu b=%zu c=%zu d=%zu e=%zu\n",
           offsetof(Mixed, a), offsetof(Mixed, b), offsetof(Mixed, c), offsetof(Mixed, d), offsetof(Mixed, e));
    printf("смещения MixedPacked: a=%zu b=%zu c=%zu d=%zu e=%zu\n",
           offsetof(MixedPacked, a), offsetof(MixedPacked, b), offsetof(MixedPacked, c),
           offsetof(MixedPacked, d), offsetof(MixedPacked, e));

    MixedPacked m = {1, 2, 3, 4.0, 5};
    int* p = &m.b;
    printf("адрес поля b = %p, адрес %% 4 = %lu\n", (void*)p, (unsigned long)((uintptr_t)p % 4));
    printf("значение через указатель: %d\n", *p);
    return 0;
}

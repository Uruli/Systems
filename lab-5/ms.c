// Этап 1
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

#define MAX_CHILDREN 4
#define MAX_OBJS 2000000

typedef struct Obj {
    bool marked;
    int id;
    int nchildren;
    struct Obj *children[MAX_CHILDREN];
} Obj;

static Obj *roots[MAX_OBJS];
static int nroots;
static Obj *heap[MAX_OBJS];
static int nheap;

static Obj *new_obj(int id) {
    Obj *o = calloc(1, sizeof *o);
    o->id = id;
    heap[nheap++] = o;
    return o;
}
static void add_child(Obj *parent, Obj *child) { parent->children[parent->nchildren++] = child; }
static void add_root(Obj *o) { roots[nroots++] = o; }

static long processed;

// Итеративный обход
static void mark(void) {
    Obj **todo = malloc((size_t)(nheap + 1) * sizeof(Obj *));
    int top = 0;
    processed = 0;
    for (int i = 0; i < nroots; i++) {
        Obj *r = roots[i];
        if (r && !r->marked) { r->marked = true; todo[top++] = r; }
    }
    while (top > 0) {
        Obj *o = todo[--top];
        processed++;
        for (int i = 0; i < o->nchildren; i++) {
            Obj *c = o->children[i];
            if (c == NULL) continue;
            if (!c->marked) { c->marked = true; todo[top++] = c; }
        }
    }
    free(todo);
}

static int sweep(void) {
    int freed = 0, j = 0;
    for (int i = 0; i < nheap; i++) {
        Obj *o = heap[i];
        if (o->marked) { o->marked = false; heap[j++] = o; }
        else { free(o); freed++; }
    }
    nheap = j;
    return freed;
}

static int collect(void) { mark(); return sweep(); }

#ifdef RECURSIVE
// Рекурсивный вариант !только для демонстрации переполнения стека!
static void mark_rec(Obj *o) {
    if (o == NULL || o->marked) return;
    o->marked = true;
    for (int i = 0; i < o->nchildren; i++) mark_rec(o->children[i]);
}
#endif

// Проверки
static int failures;
static void check(bool ok, const char *what) {
    printf("[ПРОВЕРКА] %s: %s\n", what, ok ? "успешно" : "ОШИБКА");
    if (!ok) failures++;
}

static bool seen[1000];
static void ref_walk(Obj *o) {
    if (o == NULL || seen[o->id]) return;
    seen[o->id] = true;
    for (int i = 0; i < o->nchildren; i++) ref_walk(o->children[i]);
}

static bool in_heap(Obj *p) { for (int i = 0; i < nheap; i++) if (heap[i] == p) return true; return false; }

static void print_heap_ids(const char *title) {
    printf("%s:", title);
    for (int i = 0; i < nheap; i++) printf(" %d", heap[i]->id);
    printf("\n");
}

int main(int argc, char **argv) {
    (void)argv;
#ifdef RECURSIVE
    if (argc > 1) {
        int n = 1000000;
        Obj *first = NULL, *prev = NULL;
        for (int i = 0; i < n; i++) {
            Obj *o = new_obj(i);
            if (prev) add_child(prev, o); else first = o;
            prev = o;
        }
        printf("цепочка из %d объектов, запускаю рекурсивный mark...\n", n);
        fflush(stdout);
        mark_rec(first);
        printf("рекурсивный mark завершился\n");
        return 0;
    }
#else
    (void)argc;
#endif

// Тестовый граф
    Obj *o[13];
    for (int i = 1; i <= 12; i++) o[i] = new_obj(i);
    add_child(o[1], o[2]); add_child(o[1], o[3]);
    add_child(o[2], o[4]); add_child(o[3], o[4]);
    add_child(o[4], o[1]); add_child(o[4], NULL);
    add_child(o[7], o[7]); add_child(o[7], o[8]); add_child(o[8], NULL);
    add_child(o[5], o[6]); add_child(o[6], o[5]);
    add_child(o[9], o[1]);
    add_child(o[10], o[11]); add_child(o[11], o[12]);
    add_root(o[1]); add_root(o[7]);
 
    memset(seen, 0, sizeof seen);
    for (int i = 0; i < nroots; i++) ref_walk(roots[i]);
    int expected = 0; for (int i = 1; i <= 12; i++) expected += seen[i];

    print_heap_ids("до сборки, объекты в куче");
    printf("всего объектов: %d, достижимых по эталонному обходу: %d\n", nheap, expected);

    int freed = collect();
    printf("collect() освободил объектов: %d, обработано в mark: %ld\n", freed, processed);
    print_heap_ids("после сборки, объекты в куче");

    bool same = (nheap == expected);
    for (int i = 0; i < nheap; i++) if (!seen[heap[i]->id]) same = false;
    check(same, "множество выживших совпадает с множеством достижимых из корней");
    check(freed == 12 - expected, "число освобождённых объектов верно");
    check(processed == expected, "каждый достижимый объект обработан в mark ровно один раз");

    bool no_dangling = true, no_marks = true;
    for (int i = 0; i < nheap; i++) {
        if (heap[i]->marked) no_marks = false;
        for (int k = 0; k < heap[i]->nchildren; k++) {
            Obj *c = heap[i]->children[k];
            if (c != NULL && !in_heap(c)) no_dangling = false;
        }
    }
    check(no_dangling, "после сборки нет ссылок на освобождённые объекты");
    check(no_marks, "у выживших объектов сброшен marked");
    check(collect() == 0, "повторный collect() ничего не освобождает");

    roots[1] = NULL;
    int freed2 = collect();
    printf("после удаления корня 7: освобождено %d, осталось %d\n", freed2, nheap);
    check(freed2 == 2 && nheap == 4, "объекты 7 и 8 освобождены, остались 1, 2, 3, 4");

    int n = 1000000;
    Obj *first = NULL, *prev = NULL;
    for (int i = 0; i < n; i++) {
        Obj *x = new_obj(1000 + i);
        if (prev) add_child(prev, x); else first = x;
        prev = x;
    }
    roots[1] = first;
    int f3 = collect();
    printf("цепочка из %d объектов: освобождено %d, обработано в mark %ld\n", n, f3, processed);
    check(f3 == 0 && processed == n + 4, "цепочка из миллиона объектов обработана без рекурсии");
    roots[1] = NULL;
    int f4 = collect();
    check(f4 == n, "после удаления корня цепочка освобождена целиком");

    printf(failures ? "ИТОГ: есть ошибки (%d)\n" : "ИТОГ: все проверки пройдены\n", failures);
    return failures ? 1 : 0;
}

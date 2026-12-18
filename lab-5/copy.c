// Этап 2
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

#define MAX_CHILDREN 4
#define SPACE_OBJS 16
#define MAX_ROOTS 8

typedef struct Obj {
    struct Obj *forward;
    int id;
    int nchildren;
    struct Obj *children[MAX_CHILDREN];
} Obj;

static Obj space_a[SPACE_OBJS], space_b[SPACE_OBJS];
static Obj *from_start = space_a, *to_start = space_b;
static Obj *alloc_ptr;
static Obj *roots[MAX_ROOTS];
static int nroots;

static Obj *to_end;
static Obj *to_free;
static bool gc_failed;

static void init(void) { alloc_ptr = from_start; }

static Obj *alloc_obj(int id) {
    if (alloc_ptr >= from_start + SPACE_OBJS) return NULL;
    Obj *o = alloc_ptr++;
    memset(o, 0, sizeof *o);
    o->id = id;
    return o;
}
static void add_child(Obj *p, Obj *c) { p->children[p->nchildren++] = c; }
static void add_root(Obj *o) { roots[nroots++] = o; }

static Obj *copy(Obj *o) {
    if (o == NULL) return NULL;
    if (o->forward != NULL) return o->forward;
    if (to_free >= to_end) {
        gc_failed = true;
        return NULL;
    }
    Obj *n = to_free++;
    *n = *o;
    n->forward = NULL;
    o->forward = n;
    return n;
}

static int collect(void) {
    Obj *scan = to_start;
    to_free = to_start;
    gc_failed = false;
    for (int i = 0; i < nroots && !gc_failed; i++) roots[i] = copy(roots[i]);
    while (scan < to_free && !gc_failed) {
        for (int i = 0; i < scan->nchildren; i++) scan->children[i] = copy(scan->children[i]);
        scan++;
    }
    if (gc_failed) {
        printf("ОШИБКА ВЫДЕЛЕНИЯ ПАМЯТИ: выжившие объекты не помещаются в to-space (вместимость %d объектов)\n",
               (int)(to_end - to_start));
        return -1;
    }
    int survivors = (int)(to_free - to_start);
    Obj *t = from_start; from_start = to_start; to_start = t;
    alloc_ptr = to_free;
    to_end = to_start + SPACE_OBJS;
    return survivors;
}

// Проверки
static int failures;
static void check(bool ok, const char *what) {
    printf("[ПРОВЕРКА] %s: %s\n", what, ok ? "успешно" : "ОШИБКА");
    if (!ok) failures++;
}
static bool in_space(Obj *p, Obj *start) { return p >= start && p < start + SPACE_OBJS; }
static int used(void) { return (int)(alloc_ptr - from_start); }

static bool seen[100];
static void ref_walk(Obj *o) {
    if (o == NULL || seen[o->id]) return;
    seen[o->id] = true;
    for (int i = 0; i < o->nchildren; i++) ref_walk(o->children[i]);
}
static Obj *find(int id) {
    for (Obj *p = from_start; p < alloc_ptr; p++) if (p->id == id) return p;
    return NULL;
}

int main(void) {
    init();
    to_end = to_start + SPACE_OBJS;

// Тот же граф, что и на этапе 1
    Obj *o[13];
    for (int i = 1; i <= 12; i++) o[i] = alloc_obj(i);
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

    Obj *old_from = from_start;
    printf("до сборки: занято %d из %d объектов в from-space\n", used(), SPACE_OBJS);
    int s = collect();
    printf("collect() вернул выживших: %d\n", s);
    printf("после сборки: занято %d из %d, свободно %d\n", used(), SPACE_OBJS, SPACE_OBJS - used());
    printf("порядок объектов в новом пространстве (порядок копирования):");
    for (Obj *p = from_start; p < alloc_ptr; p++) printf(" %d", p->id);
    printf("\n");

    bool same = (s == expected);
    for (Obj *p = from_start; p < alloc_ptr; p++) if (!seen[p->id]) same = false;
    check(same, "выжили ровно те объекты, которые достижимы из корней");

    bool all_new = in_space(roots[0], from_start) && in_space(roots[1], from_start);
    bool refs_ok = true, no_fwd = true;
    for (Obj *p = from_start; p < alloc_ptr; p++) {
        if (p->forward != NULL) no_fwd = false;
        for (int i = 0; i < p->nchildren; i++)
            if (p->children[i] != NULL && !in_space(p->children[i], from_start)) refs_ok = false;
    }
    check(all_new && refs_ok, "корни и все ссылки обновлены на адреса в новом пространстве");
    check(no_fwd, "у копий forwarding pointer пустой");
    check(roots[0] != o[1] && roots[1] != o[7] && !in_space(roots[0], old_from), "объекты перенесены на новые адреса");

    Obj *n1 = roots[0], *n2 = n1->children[0], *n3 = n1->children[1], *n4 = n2->children[0];
    check(n3->children[0] == n4, "общий потомок 4 скопирован один раз (ссылки из 2 и из 3 ведут на одну копию)");
    check(n4->children[0] == n1 && n4->children[1] == NULL, "цикл 1-2-4-1 сохранён, пустая ссылка осталась пустой");
    Obj *n7 = roots[1];
    check(n7->children[0] == n7, "петля объекта 7 на самого себя сохранена");

    Obj *a = alloc_obj(20), *b = alloc_obj(21);
    check(a == alloc_ptr - 2 && b == alloc_ptr - 1 && a == from_start + s, "новые объекты выделяются сразу за выжившими");
    int free_slots = SPACE_OBJS - used();
    int k = 0; while (alloc_obj(100 + k)) k++;
    check(k == free_slots && alloc_obj(999) == NULL, "когда место кончилось, alloc_obj возвращает NULL");

    int s2 = collect();
    printf("вторая сборка: выжило %d, занято %d\n", s2, used());
    check(s2 == expected, "вторая сборка (пространства поменялись обратно) тоже сохранила ровно достижимые");
    check(find(20) == NULL && find(100) == NULL, "недостижимые объекты не копировались");

    to_end = to_start + 3;
    int s3 = collect();
    check(s3 == -1, "при нехватке места в to-space сборка завершается с ошибкой");

    printf(failures ? "ИТОГ: есть ошибки (%d)\n" : "ИТОГ: все проверки пройдены\n", failures);
    return failures ? 1 : 0;
}

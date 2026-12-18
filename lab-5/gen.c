// Этап 3
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

#define MAXC 4
#define NURSERY_CAP 12
#define OLD_LIMIT 8
#define PROMOTE_AGE 2
#define MAX_ROOTS 8
#define MAX_ID 4096
#define MAX_OLD 4096

typedef struct Obj {
    struct Obj *forward;
    int id;
    int age; // сколько малых сборок пережил
    bool old; // лежит в старом поколении
    bool marked;
    bool remembered;
    struct Obj *ch[MAXC]; // ссылки на дочерние объекты если есть, а так NULL
} Obj;

static Obj nursery_buf[2][NURSERY_CAP];
static int cur;
static int nfree; // bump pointer
static Obj *old_heap[MAX_OLD];
static int nold;
static Obj *remembered[MAX_OLD];
static int nrem;
static Obj *roots[MAX_ROOTS];

static int old_limit = OLD_LIMIT;
static int minor_count, major_count, promoted_total, freed_total, barrier_hits;

static bool is_young(Obj *p) { return p != NULL && !p->old; }

// Write barrier
static void write_ref(Obj *parent, int idx, Obj *child) {
    parent->ch[idx] = child;
    if (parent->old && is_young(child) && !parent->remembered) {
        parent->remembered = true;
        remembered[nrem++] = parent;
        barrier_hits++;
    }
}

static bool has_young_child(Obj *o) {
    for (int j = 0; j < MAXC; j++) if (is_young(o->ch[j])) return true;
    return false;
}

static int major_gc(void);

// Minor GC
static Obj *evacuate(Obj *o, Obj *to, int *to_n, Obj **promo_q, int *promo_n) {
    if (o == NULL || o->old) return o;
    if (o->forward) return o->forward;
    Obj *n;
    if (o->age + 1 >= PROMOTE_AGE) {
        n = malloc(sizeof *n);
        *n = *o;
        n->old = true;
        n->age = o->age + 1;
        n->marked = false;
        n->remembered = false;
        old_heap[nold++] = n;
        promo_q[(*promo_n)++] = n;
        promoted_total++;
    } else {
        n = &to[(*to_n)++];
        *n = *o;
        n->age = o->age + 1;
    }
    n->forward = NULL;
    o->forward = n;
    return n;
}

static void minor_gc(void) {
    Obj *to = nursery_buf[1 - cur];
    int to_n = 0, scan = 0;
    Obj *promo_q[NURSERY_CAP]; int promo_n = 0, promo_head = 0;
    int before = nfree, promoted_before = promoted_total;

    for (int i = 0; i < MAX_ROOTS; i++) roots[i] = evacuate(roots[i], to, &to_n, promo_q, &promo_n);
    for (int k = 0; k < nrem; k++)
        for (int j = 0; j < MAXC; j++)
            remembered[k]->ch[j] = evacuate(remembered[k]->ch[j], to, &to_n, promo_q, &promo_n);

    while (scan < to_n || promo_head < promo_n) {
        while (scan < to_n) {
            Obj *o = &to[scan++];
            for (int j = 0; j < MAXC; j++) o->ch[j] = evacuate(o->ch[j], to, &to_n, promo_q, &promo_n);
        }
        while (promo_head < promo_n) {
            Obj *p = promo_q[promo_head++];
            for (int j = 0; j < MAXC; j++) p->ch[j] = evacuate(p->ch[j], to, &to_n, promo_q, &promo_n);
        }
    }

    int w = 0;
    for (int k = 0; k < nrem; k++) {
        Obj *r = remembered[k];
        if (has_young_child(r)) remembered[w++] = r; else r->remembered = false;
    }
    nrem = w;
    for (int k = 0; k < promo_n; k++) {
        Obj *p = promo_q[k];
        if (has_young_child(p)) { p->remembered = true; remembered[nrem++] = p; }
    }

    cur = 1 - cur;
    nfree = to_n;
    minor_count++;
    printf("малая сборка №%d: было в nursery %d, осталось в nursery %d, продвинуто в old %d, старых объектов %d, remembered set %d\n",
           minor_count, before, to_n, promoted_total - promoted_before, nold, nrem);

    if (nold > old_limit) major_gc();
}

// Major GC
static int major_gc(void) {
    int old_before = nold;
    Obj **todo = malloc((size_t)(nold + 1) * sizeof(Obj *));
    int top = 0;
#define PUSH(c) do { Obj *c_ = (c); if (c_ && c_->old && !c_->marked) { c_->marked = true; todo[top++] = c_; } } while (0)

    for (int i = 0; i < MAX_ROOTS; i++) PUSH(roots[i]);
    for (int k = 0; k < nfree; k++)
        for (int j = 0; j < MAXC; j++) PUSH(nursery_buf[cur][k].ch[j]);
    while (top > 0) {
        Obj *o = todo[--top];
        for (int j = 0; j < MAXC; j++) PUSH(o->ch[j]);
    }
    free(todo);
#undef PUSH

    int w = 0;
    for (int k = 0; k < nrem; k++) {
        Obj *r = remembered[k];
        if (r->marked) remembered[w++] = r; else r->remembered = false;
    }
    nrem = w;

    int freed = 0, j = 0;
    for (int i = 0; i < nold; i++) {
        Obj *o = old_heap[i];
        if (o->marked) { o->marked = false; old_heap[j++] = o; }
        else { free(o); freed++; }
    }
    nold = j;
    old_limit = (2 * nold > OLD_LIMIT) ? 2 * nold : OLD_LIMIT;
    major_count++;
    freed_total += freed;
    printf("большая сборка №%d: старых было %d, освобождено %d, осталось %d, remembered set %d\n",
           major_count, old_before, freed, nold, nrem);
    return freed;
}

// Выделение
static void fatal(const char *msg) { printf("ФАТАЛЬНАЯ ОШИБКА: %s\n", msg); exit(2); }

static Obj *gc_alloc(int id) {
    int tries = 0;
    while (nfree >= NURSERY_CAP) {
        minor_gc();
        if (++tries > PROMOTE_AGE + 1) fatal("в nursery нет места даже после малых сборок");
    }
    Obj *o = &nursery_buf[cur][nfree++];
    memset(o, 0, sizeof *o);
    o->id = id;
    return o;
}

// Тестовая программа. Ссылки хранятся в roots[]
static int shadow_edge[MAX_ID][MAXC];
static int root_id[MAX_ROOTS];
static int next_id = 1;
static int checks_done, failures;

static void m_alloc(int slot, int id) {
    Obj *o = gc_alloc(id);
    roots[slot] = o;
    for (int j = 0; j < MAXC; j++) shadow_edge[id][j] = -1;
    root_id[slot] = id;
}
static void m_link(int pa, int idx, int pb) {
    Obj *a = roots[pa], *b = roots[pb];
    write_ref(a, idx, b);
    shadow_edge[a->id][idx] = b ? b->id : -1;
}
static void m_copy(int dst, int src) { roots[dst] = roots[src]; root_id[dst] = root_id[src]; }
static void m_clear(int slot) { roots[slot] = NULL; root_id[slot] = -1; }
static int new_id(void) { return next_id++; }

static bool in_nursery(Obj *p) { return p >= nursery_buf[cur] && p < nursery_buf[cur] + nfree; }
static bool in_old_heap(Obj *p) { for (int i = 0; i < nold; i++) if (old_heap[i] == p) return true; return false; }
static bool in_remembered(Obj *p) { for (int i = 0; i < nrem; i++) if (remembered[i] == p) return true; return false; }

static bool bad(const char *what, int id) {
    printf("[ПРОВЕРКА] НАРУШЕНИЕ: %s (объект %d)\n", what, id);
    failures++;
    return false;
}

// Полная проверка состояния кучи
static bool verify(const char *when) {
    static Obj *visited[MAX_ID];
    static bool shadow_seen[MAX_ID];
    memset(visited, 0, sizeof visited);
    memset(shadow_seen, 0, sizeof shadow_seen);
    Obj *stack[MAX_ID]; int top = 0;
    bool ok = true;
    checks_done++;


    int sstack[MAX_ID], stop = 0;
    for (int i = 0; i < MAX_ROOTS; i++) if (root_id[i] >= 0 && !shadow_seen[root_id[i]]) { shadow_seen[root_id[i]] = true; sstack[stop++] = root_id[i]; }
    while (stop > 0) {
        int id = sstack[--stop];
        for (int j = 0; j < MAXC; j++) { int c = shadow_edge[id][j]; if (c >= 0 && !shadow_seen[c]) { shadow_seen[c] = true; sstack[stop++] = c; } }
    }

    // реальный граф
    for (int i = 0; i < MAX_ROOTS; i++) {
        Obj *r = roots[i];
        if (!r) { if (root_id[i] >= 0) ok = bad("корень потерян", root_id[i]); continue; }
        if (r->id != root_id[i]) ok = bad("в корне не тот объект", r->id);
        if (!visited[r->id]) { visited[r->id] = r; stack[top++] = r; }
        else if (visited[r->id] != r) ok = bad("объект скопирован дважды", r->id);
    }
    while (top > 0) {
        Obj *o = stack[--top];
        if (o->old) { if (!in_old_heap(o)) ok = bad("старый объект не числится в old_heap", o->id); }
        else if (!in_nursery(o)) ok = bad("молодой объект лежит не в рабочем nursery (ссылка на from-space?)", o->id);
        if (o->forward != NULL && !o->old) ok = bad("остался forwarding pointer", o->id);
        if (o->old && has_young_child(o) && !(o->remembered && in_remembered(o))) ok = bad("старый объект со ссылкой на молодой не в remembered set", o->id);
        for (int j = 0; j < MAXC; j++) {
            Obj *c = o->ch[j];
            int want = shadow_edge[o->id][j];
            if ((c ? c->id : -1) != want) ok = bad("ссылка не совпадает с моделью", o->id);
            if (!c) continue;
            if (!visited[c->id]) { visited[c->id] = c; stack[top++] = c; }
            else if (visited[c->id] != c) ok = bad("объект скопирован дважды", c->id);
        }
    }
    for (int id = 0; id < MAX_ID; id++) {
        if (shadow_seen[id] && !visited[id]) ok = bad("достижимый объект пропал", id);
        if (!shadow_seen[id] && visited[id]) ok = bad("в куче достижим объект, которого нет в модели", id);
    }
    for (int k = 0; k < nrem; k++) if (!remembered[k]->old || !remembered[k]->remembered) ok = bad("в remembered set лежит не старый объект", remembered[k]->id);
    if (!ok) printf("[ПРОВЕРКА] проверка «%s» не пройдена\n", when);
    return ok;
}

static void check(bool ok, const char *what) {
    printf("[ПРОВЕРКА] %s: %s\n", what, ok ? "успешно" : "ОШИБКА");
    if (!ok) failures++;
}

static int count_ids_in_old(const int *ids, int n) {
    int found = 0;
    for (int i = 0; i < n; i++) for (int k = 0; k < nold; k++) if (old_heap[k]->id == ids[i]) found++;
    return found;
}
static int list_ids(int slot, int *out) {
    int n = 0;
    for (Obj *p = roots[slot]; p; p = p->ch[0]) out[n++] = p->id;
    return n;
}

int main(void) {
    for (int i = 0; i < MAX_ROOTS; i++) root_id[i] = -1;
    printf("параметры: nursery %d объектов (два буфера), начальный порог old %d, N = %d (promotion после %d малых сборок)\n\n",
           NURSERY_CAP, OLD_LIMIT, PROMOTE_AGE, PROMOTE_AGE);

    printf(" Сценарий 1: много короткоживущих объектов и список, который переживает сборки \n");
    for (int i = 1; i <= 120; i++) {
        m_alloc(1, new_id());
        if (i % 10 == 0) {
            m_alloc(2, new_id());
            m_link(2, 0, 0);
            m_copy(0, 2);
        }
        if (!verify("сценарий 1")) return 1;
    }
    check(verify("конец сценария 1"), "после сценария 1 граф совпадает с моделью, remembered set корректен");
    int list1[64]; int n1 = list_ids(0, list1);
    printf("в списке %d объектов, из них в старом поколении: %d\n", n1, count_ids_in_old(list1, n1));
    check(count_ids_in_old(list1, n1) > 0, "объекты, пережившие сборки, продвинуты в старое поколение");
    printf("малых сборок: %d, больших: %d, всего продвинуто: %d\n\n", minor_count, major_count, promoted_total);

    printf(" Сценарий 2: список перестаёт быть нужным, старые объекты должны освободиться \n");
    int dropped[64]; int ndropped = list_ids(0, dropped);
    m_clear(0);
    int majors_before = major_count;
    for (int i = 1; i <= 120; i++) {
        m_alloc(1, new_id());
        if (i % 10 == 0) { m_alloc(2, new_id()); m_link(2, 0, 0); m_copy(0, 2); }
        if (!verify("сценарий 2")) return 1;
    }
    minor_gc(); minor_gc();
    major_gc();
    check(major_count > majors_before, "во втором сценарии выполнялась большая сборка");
    check(count_ids_in_old(dropped, ndropped) == 0,
          "все объекты прежнего списка, ранее продвинутые в old, освобождены (promotion не делает объект бессмертным)");
    int list2[64]; int n2 = list_ids(0, list2);
    (void)n2; (void)list2;
    check(verify("конец сценария 2"), "новый список цел, граф совпадает с моделью");
    printf("\n");

    printf(" Сценарий 3: ссылка из старого объекта на молодой, write barrier и remembered set \n");
    minor_gc(); minor_gc();
    check(roots[0] && roots[0]->old, "голова списка находится в старом поколении");
    int hits0 = barrier_hits;
    m_alloc(3, new_id());
    int yid = roots[3]->id;
    m_link(0, 1, 3);
    check(barrier_hits == hits0 + 1 && nrem >= 1 && in_remembered(roots[0]), "write barrier записал старый объект в remembered set");
    m_clear(3);
    Obj *y_before = roots[0]->ch[1];
    minor_gc();
    Obj *y_after = roots[0]->ch[1];
    check(y_after != NULL && y_after->id == yid && y_after != y_before && !y_after->old,
          "Y, достижимый только из remembered set, пережил малую сборку и ссылка на него обновлена");
    check(nrem >= 1 && in_remembered(roots[0]), "старый объект остаётся в remembered set, пока ссылается на молодого");
    minor_gc();
    check(roots[0]->ch[1] && roots[0]->ch[1]->old && roots[0]->ch[1]->id == yid, "Y продвинут в старое поколение");
    check(!in_remembered(roots[0]), "после продвижения Y запись удалена из remembered set");
    check(verify("сценарий 3, часть 1"), "граф совпадает с моделью");

    printf("\n Сценарий 4: продвинутый объект ссылается на молодого \n");
    m_alloc(4, new_id());
    int zid = roots[4]->id;
    minor_gc();
    m_alloc(5, new_id());
    int wid = roots[5]->id;
    m_link(4, 0, 5);
    m_clear(5);
    minor_gc();
    Obj *z = roots[4];
    check(z && z->old && z->id == zid, "Z продвинут в старое поколение");
    check(z->ch[0] && !z->ch[0]->old && z->ch[0]->id == wid, "W остался в nursery (его возраст меньше порога)");
    check(in_remembered(z), "продвинутый Z, ссылающийся на молодого W, записан в remembered set");
    minor_gc();
    check(roots[4]->ch[0]->old && !in_remembered(roots[4]), "после продвижения W запись о Z удалена");
    check(verify("сценарий 4"), "граф совпадает с моделью");

    printf("\n Сценарий 5: Major GC и объекты nursery как корни \n");
    m_alloc(6, new_id());
    int qid = roots[6]->id;
    minor_gc(); minor_gc();
    check(roots[6]->old, "Q находится в старом поколении");
    m_alloc(7, new_id());
    m_link(7, 0, 6);
    m_clear(6);
    major_gc();
    bool q_alive = false; for (int i = 0; i < nold; i++) if (old_heap[i]->id == qid) q_alive = true;
    check(q_alive, "старый объект, на который ссылается объект из nursery, пережил большую сборку");
    check(verify("сценарий 5"), "граф совпадает с моделью, remembered set актуален");

    printf("\nИТОГ: малых сборок %d, больших %d, продвинуто %d, освобождено старых %d, срабатываний write barrier %d, проверок инвариантов %d\n",
           minor_count, major_count, promoted_total, freed_total, barrier_hits, checks_done);
    printf(failures ? "ИТОГ: есть ошибки (%d)\n" : "ИТОГ: все проверки пройдены\n", failures);
    return failures ? 1 : 0;
}

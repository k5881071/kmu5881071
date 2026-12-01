#define _CRT_SECURE_NO_WARNINGS
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

#ifdef _WIN32
#include <windows.h>
static double now_ns(void) {
    static LARGE_INTEGER freq;
    LARGE_INTEGER t;
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart * 1e9 / (double)freq.QuadPart;
}
#else
#include <time.h>
static double now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}
#endif

#define CSV_DEFAULT      "dataset_id_ascending.csv"
#define NUM_SUCCESS_KEYS 20
#define NUM_FAIL_KEYS    20
#define REPS_EXP1        2000
#define REPS_EXP2        1000
#define BUILD_REPS       200
#define M_START          5
#define M_STEP           5
#define M_MAX            200
#define MAX_KEYS         (NUM_SUCCESS_KEYS + NUM_FAIL_KEYS)

typedef struct {
    char id[32];
    int kor, eng, math, total;
    long seq;
} Student;

typedef struct {
    int first;
    int count;
} Result;

typedef Result(*SearchFn)(const int*, int, int);

typedef struct {
    int maxv;
    int pos;
} IdxEntry;

static long long g_cmp = 0;
static volatile long g_sink = 0;

static inline int cmp3(int a, int b) {
    g_cmp++;
    return (a > b) - (a < b);
}

static char* trim(char* s) {
    char* e;
    while (*s && (isspace((unsigned char)*s) || *s == '"')) s++;
    e = s + strlen(s);
    while (e > s && (isspace((unsigned char)e[-1]) || e[-1] == '"')) *--e = '\0';
    return s;
}

static int split(char* line, char** f, int maxf) {
    int n = 0;
    char* p = line;
    f[n++] = p;
    for (; *p; p++)
        if (*p == ',') {
            *p = '\0';
            if (n < maxf) f[n++] = p + 1;
        }
    for (int i = 0; i < n; i++) f[i] = trim(f[i]);
    return n;
}

static int icontains(const char* s, const char* key) {
    size_t kl = strlen(key);
    for (; *s; s++) {
        size_t i = 0;
        while (i < kl && s[i] && tolower((unsigned char)s[i]) == tolower((unsigned char)key[i])) i++;
        if (i == kl) return 1;
    }
    return 0;
}

static int find_col(char** f, int nf, const char* n1, const char* n2, const char* n3) {
    for (int i = 0; i < nf; i++)
        if (icontains(f[i], n1) || icontains(f[i], n2) || icontains(f[i], n3)) return i;
    return -1;
}

static int is_number(const char* s) {
    char* end;
    if (!*s) return 0;
    strtod(s, &end);
    return *end == '\0';
}

static int parse_row(char** f, int nf, const int cols[3], Student* st, long seq) {
    int v[3];
    for (int i = 0; i < 3; i++) {
        char* end;
        double d;
        if (cols[i] < 0 || cols[i] >= nf || !*f[cols[i]]) return 0;
        d = strtod(f[cols[i]], &end);
        if (*end != '\0') return 0;
        v[i] = (int)lround(d);
    }
    strncpy(st->id, f[0], sizeof st->id - 1);
    st->id[sizeof st->id - 1] = '\0';
    st->kor = v[0]; st->eng = v[1]; st->math = v[2];
    st->total = v[0] + v[1] + v[2];
    st->seq = seq;
    return 1;
}

static Student* load_csv(const char* path, int* out_n, int* skipped) {
    FILE* fp = fopen(path, "r");
    char line[8192], * f[64];
    int cols[3] = { -1, -1, -1 };
    int cap = 1024, n = 0, first = 1;
    Student* arr;

    if (!fp) { fprintf(stderr, "파일을 열 수 없습니다: %s\n", path); return NULL; }
    arr = (Student*)malloc(sizeof(Student) * cap);
    *skipped = 0;

    while (fgets(line, sizeof line, fp)) {
        char* p = line;
        int nf;
        if (first && (unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB &&
            (unsigned char)p[2] == 0xBF) p += 3;
        if (!*trim(p)) continue;
        nf = split(p, f, 64);

        if (first) {
            first = 0;
            cols[0] = find_col(f, nf, "국어", "korean", "kor");
            cols[1] = find_col(f, nf, "영어", "english", "eng");
            cols[2] = find_col(f, nf, "수학", "math", "mathematics");
            if (cols[0] >= 0 && cols[1] >= 0 && cols[2] >= 0) continue;
            cols[0] = nf - 3; cols[1] = nf - 2; cols[2] = nf - 1;
            if (nf >= 3 && is_number(f[cols[0]]) && is_number(f[cols[1]]) && is_number(f[cols[2]])) {}
            else {
                continue;
            }
        }
        if (n == cap) { cap *= 2; arr = (Student*)realloc(arr, sizeof(Student) * cap); }
        if (parse_row(f, nf, cols, &arr[n], n)) n++;
        else (*skipped)++;
    }
    fclose(fp);
    *out_n = n;
    return arr;
}

static int cmp_student(const void* x, const void* y) {
    const Student* a = (const Student*)x, * b = (const Student*)y;
    if (a->total != b->total) return (a->total > b->total) - (a->total < b->total);
    return (a->seq > b->seq) - (a->seq < b->seq);
}

static Result expand(const int* a, int n, int pos, int key) {
    int l = pos, r = pos;
    Result res;
    while (l > 0 && cmp3(a[l - 1], key) == 0) l--;
    while (r < n - 1 && cmp3(a[r + 1], key) == 0) r++;
    res.first = l;
    res.count = r - l + 1;
    return res;
}

static Result binary_search(const int* a, int n, int key) {
    int lo = 0, hi = n - 1;
    Result none = { -1, 0 };
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        int c = cmp3(key, a[mid]);
        if (c == 0) return expand(a, n, mid, key);
        if (c < 0) hi = mid - 1; else lo = mid + 1;
    }
    return none;
}

static Result interpolation_search(const int* a, int n, int key) {
    int lo = 0, hi = n - 1;
    Result none = { -1, 0 };
    while (lo <= hi) {
        int pos, c;
        if (cmp3(key, a[lo]) < 0) break;
        if (cmp3(key, a[hi]) > 0) break;
        if (cmp3(a[hi], a[lo]) == 0)
            pos = lo;
        else
            pos = lo + (int)(((long long)(key - a[lo]) * (hi - lo)) /
                ((long long)a[hi] - a[lo]));
        c = cmp3(key, a[pos]);
        if (c == 0) return expand(a, n, pos, key);
        if (c < 0) hi = pos - 1; else lo = pos + 1;
    }
    return none;
}

static int build_index(const int* a, int n, int m, IdxEntry* idx) {
    int bs = (n + m - 1) / m;
    int cnt = (n + bs - 1) / bs;
    for (int i = 0; i < cnt; i++) {
        int start = i * bs;
        int end = start + bs; if (end > n) end = n;
        idx[i].maxv = a[end - 1];
        idx[i].pos = start;
    }
    return cnt;
}

static int index_find_block(const IdxEntry* idx, int cnt, int key) {
    for (int i = 0; i < cnt; i++)
        if (cmp3(key, idx[i].maxv) <= 0) return i;
    return -1;
}

static Result block_scan(const int* a, int n, int start, int key) {
    int j = start;
    Result res = { -1, 0 };
    while (j < n) {
        int c = cmp3(a[j], key);
        if (c < 0) { j++; continue; }
        if (c > 0) return res;
        res.first = j;
        res.count = 1;
        j++;
        while (j < n && cmp3(a[j], key) == 0) { res.count++; j++; }
        return res;
    }
    return res;
}

static int make_keys(const int* a, int n, int* keys, int* n_succ) {
    int* d = (int*)malloc(sizeof(int) * n), * gaps = (int*)malloc(sizeof(int) * n);
    int nd = 0, ng = 0, nk = 0;
    for (int i = 0; i < n; i++)
        if (i == 0 || a[i] != a[i - 1]) d[nd++] = a[i];

    int ns = nd < NUM_SUCCESS_KEYS ? nd : NUM_SUCCESS_KEYS;
    for (int i = 0; i < ns; i++)
        keys[nk++] = d[ns == 1 ? 0 : (int)((long long)i * (nd - 1) / (ns - 1))];
    *n_succ = nk;

    keys[nk++] = d[0] - 1;
    keys[nk++] = d[nd - 1] + 1;
    for (int i = 0; i + 1 < nd; i++)
        if (d[i + 1] - d[i] > 1) gaps[ng++] = d[i] + 1;
    int want = NUM_FAIL_KEYS - 2;
    if (ng < want) want = ng;
    for (int i = 0; i < want; i++)
        keys[nk++] = gaps[want == 1 ? 0 : (int)((long long)i * (ng - 1) / (want - 1))];
    free(d); free(gaps);
    return nk;
}

static void verify(const int* a, int n, const IdxEntry* idx, int cnt, const int* keys, int nk) {
    for (int k = 0; k < nk; k++) {
        int first = -1, c = 0;
        Result r1, r2, r3;
        int b;
        for (int i = 0; i < n; i++)
            if (a[i] == keys[k]) { if (first < 0) first = i; c++; }
        r1 = binary_search(a, n, keys[k]);
        r2 = interpolation_search(a, n, keys[k]);
        b = index_find_block(idx, cnt, keys[k]);
        r3 = (b >= 0) ? block_scan(a, n, idx[b].pos, keys[k]) : (Result) { -1, 0 };
        if (r1.first != first || r1.count != c || r2.first != first || r2.count != c ||
            r3.first != first || r3.count != c) {
            fprintf(stderr, "검증 실패: key=%d (정답 first=%d count=%d / bin=%d,%d / interp=%d,%d / index=%d,%d)\n",
                keys[k], first, c, r1.first, r1.count, r2.first, r2.count, r3.first, r3.count);
            exit(1);
        }
    }
}

static void measure(SearchFn fn, const int* a, int n, const int* keys, int nk, int reps,
    double* avg_cmp, double* avg_ns) {
    long long tot = 0;
    double t0, t1;
    for (int k = 0; k < nk; k++) {
        g_cmp = 0;
        Result r = fn(a, n, keys[k]);
        tot += g_cmp;
        g_sink += r.count;
    }
    t0 = now_ns();
    for (int rep = 0; rep < reps; rep++)
        for (int k = 0; k < nk; k++) {
            Result r = fn(a, n, keys[k]);
            g_sink += r.first + r.count;
        }
    t1 = now_ns();
    *avg_cmp = (double)tot / nk;
    *avg_ns = (t1 - t0) / ((double)reps * nk);
}

static void print_exp1_group(const char* title, const int* a, int n, const int* keys, int nk) {
    double bc, bt, ic, it;
    if (nk <= 0) return;
    measure(binary_search, a, n, keys, nk, REPS_EXP1, &bc, &bt);
    measure(interpolation_search, a, n, keys, nk, REPS_EXP1, &ic, &it);
    printf("<%s: keys=%d>\n", title, nk);
    printf("%-22s %16s %16s\n", "Method", "Avg.Comparisons", "Avg.Time(ns)");
    printf("------------------------------------------------------\n");
    printf("%-22s %16.2f %16.1f\n", "Binary Search", bc, bt);
    printf("%-22s %16.2f %16.1f\n\n", "Interpolation Search", ic, it);
}

int main(int argc, char** argv) {
    const char* path = (argc > 1) ? argv[1] : CSV_DEFAULT;
    int n = 0, skipped = 0;
    Student* st = load_csv(path, &n, &skipped);
    if (!st) return 1;
    if (n == 0) { fprintf(stderr, "읽은 학생 데이터가 없습니다.\n"); return 1; }

    qsort(st, n, sizeof(Student), cmp_student);
    int* a = (int*)malloc(sizeof(int) * n);
    for (int i = 0; i < n; i++) a[i] = st[i].total;

    int distinct = 1;
    for (int i = 1; i < n; i++) if (a[i] != a[i - 1]) distinct++;
    printf("[Data] file=%s, students=%d (skipped rows=%d), total range=%d~%d, distinct totals=%d\n\n",
        path, n, skipped, a[0], a[n - 1], distinct);

    int keys[MAX_KEYS], n_succ = 0;
    int nk = make_keys(a, n, keys, &n_succ);

    int m_max = M_MAX < n ? M_MAX : n;
    IdxEntry* idx = (IdxEntry*)malloc(sizeof(IdxEntry) * m_max);
    int cnt0 = build_index(a, n, m_max < 10 ? m_max : 10, idx);
    verify(a, n, idx, cnt0, keys, nk);
    printf("[Verify] binary / interpolation / index search results match linear scan (keys=%d)\n\n", nk);

    printf("[Experiment 1]  repeat=%d per key\n\n", REPS_EXP1);
    print_exp1_group("Success", a, n, keys, n_succ);
    print_exp1_group("Failure", a, n, keys + n_succ, nk - n_succ);
    print_exp1_group("All keys", a, n, keys, nk);

    printf("[Experiment 2]  keys=%d (same keys for every m), repeat=%d per key\n", nk, REPS_EXP2);
    printf("Time = IdxTime + BlkTime (the two parts are timed in separate passes). Build cost is separate.\n\n");
    printf("%-8s %-8s %12s %14s | %9s %9s | %10s %10s | %11s\n",
        "Index(m)", "Entries", "Avg.Cmp", "Avg.Time(ns)", "IdxCmp", "BlkCmp",
        "IdxTime", "BlkTime", "Build(ns)");
    printf("------------------------------------------------------------------------------------------------\n");

    int best_m_cmp = -1, best_m_time = -1;
    double best_cmp = 1e30, best_cmp_time = 1e30, best_time = 1e30;
    int blocks[MAX_KEYS];

    for (int m = M_START; m <= m_max; m += M_STEP) {
        int cnt = 0;
        double t0, t1, build_ns, idx_ns, blk_ns;
        long long idx_cmp_sum = 0, blk_cmp_sum = 0;

        t0 = now_ns();
        for (int r = 0; r < BUILD_REPS; r++) {
            cnt = build_index(a, n, m, idx);
            g_sink += idx[0].maxv;
        }
        t1 = now_ns();
        build_ns = (t1 - t0) / BUILD_REPS;

        for (int k = 0; k < nk; k++) {
            g_cmp = 0;
            blocks[k] = index_find_block(idx, cnt, keys[k]);
            idx_cmp_sum += g_cmp;
            g_cmp = 0;
            if (blocks[k] >= 0) {
                Result r = block_scan(a, n, idx[blocks[k]].pos, keys[k]);
                g_sink += r.count;
            }
            blk_cmp_sum += g_cmp;
        }

        t0 = now_ns();
        for (int rep = 0; rep < REPS_EXP2; rep++)
            for (int k = 0; k < nk; k++) g_sink += index_find_block(idx, cnt, keys[k]);
        t1 = now_ns();
        idx_ns = (t1 - t0) / ((double)REPS_EXP2 * nk);

        t0 = now_ns();
        for (int rep = 0; rep < REPS_EXP2; rep++)
            for (int k = 0; k < nk; k++)
                if (blocks[k] >= 0) {
                    Result r = block_scan(a, n, idx[blocks[k]].pos, keys[k]);
                    g_sink += r.first + r.count;
                }
        t1 = now_ns();
        blk_ns = (t1 - t0) / ((double)REPS_EXP2 * nk);

        double ic = (double)idx_cmp_sum / nk, bc = (double)blk_cmp_sum / nk;
        double tc = ic + bc, tt = idx_ns + blk_ns;
        printf("%-8d %-8d %12.2f %14.1f | %9.2f %9.2f | %10.1f %10.1f | %11.1f\n",
            m, cnt, tc, tt, ic, bc, idx_ns, blk_ns, build_ns);

        if (tc < best_cmp || (tc == best_cmp && tt < best_cmp_time)) {
            best_cmp = tc; best_cmp_time = tt; best_m_cmp = m;
        }
        if (tt < best_time) { best_time = tt; best_m_time = m; }
    }

    printf("\nBest Index Size : %d  (fewest avg. comparisons: %.2f)\n", best_m_cmp, best_cmp);
    printf("Best Index Size by time : %d  (shortest avg. time: %.1f ns)\n", best_m_time, best_time);
    printf("(Reference: sqrt(n) = %.1f)\n", sqrt((double)n));
    if (best_m_cmp == m_max || best_m_cmp == M_START)
        printf("Note: the best m is at the boundary of the tested range; adjust M_START/M_STEP/M_MAX.\n");

    free(idx); free(a); free(st);
    return 0;
}
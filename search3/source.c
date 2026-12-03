#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

typedef unsigned long long ull;

static char* dup_str(const char* src)
{
    size_t n = strlen(src) + 1;
    char* p = (char*)malloc(n);
    if (p) memcpy(p, src, n);
    return p;
}

static ull parse_id(const char* s)
{
    ull v = 0;
    for (; *s; s++)
        if (*s >= '0' && *s <= '9') v = v * 10 + (ull)(*s - '0');
    return v;
}

#define MAX_REC 1000
#define MAX_COL 64
#define LINE_LEN 4096

typedef struct {
    ull   id;
    char* f[MAX_COL];
} Rec;

static char header[MAX_COL][128];
static int  ncol = 0;
static int  col_id = 0, col_name = -1, col_total = -1;

static Rec  recs[MAX_REC];
static int  nrec = 0;

static int parse_line(char* line, char* out[], int max)
{
    int n = 0;
    char* p = line;
    while (n < max) {
        char* start;
        if (*p == '"') {
            p++; start = p;
            while (*p && *p != '"') p++;
            if (*p == '"') *p++ = '\0';
            while (*p && *p != ',') p++;
        }
        else {
            start = p;
            while (*p && *p != ',') p++;
        }
        out[n++] = start;
        if (*p == ',') { *p++ = '\0'; }
        else { break; }
    }
    for (int i = 0; i < n; i++) {
        char* s = out[i];
        while (isspace((unsigned char)*s)) s++;
        out[i] = s;
        size_t L = strlen(s);
        while (L > 0 && isspace((unsigned char)s[L - 1])) s[--L] = '\0';
    }
    return n;
}

static int contains_ci(const char* s, const char* key)
{
    char a[128], b[128];
    size_t i;
    for (i = 0; s[i] && i < 127; i++) a[i] = (char)tolower((unsigned char)s[i]);
    a[i] = '\0';
    for (i = 0; key[i] && i < 127; i++) b[i] = (char)tolower((unsigned char)key[i]);
    b[i] = '\0';
    return strstr(a, b) != NULL;
}

static int load_csv(const char* path)
{
    FILE* fp = fopen(path, "r");
    if (!fp) { perror("CSV 파일 열기 실패"); return 0; }

    char line[LINE_LEN];
    char* tok[MAX_COL];

    if (!fgets(line, sizeof line, fp)) { fclose(fp); return 0; }
    char* h = line;
    if ((unsigned char)h[0] == 0xEF && (unsigned char)h[1] == 0xBB && (unsigned char)h[2] == 0xBF)
        h += 3;
    ncol = parse_line(h, tok, MAX_COL);
    for (int i = 0; i < ncol; i++) {
        strncpy(header[i], tok[i], 127);
        header[i][127] = '\0';
    }
    int found_id = 0;
    for (int i = 0; i < ncol; i++) {
        if (!found_id && (contains_ci(header[i], "id") || strstr(header[i], "학번"))) {
            col_id = i; found_id = 1;
        }
        if (col_name < 0 && (contains_ci(header[i], "name") || strstr(header[i], "이름")))
            col_name = i;
        if (col_total < 0 && (contains_ci(header[i], "total") || strstr(header[i], "총점") ||
            contains_ci(header[i], "sum")))
            col_total = i;
    }

    while (nrec < MAX_REC && fgets(line, sizeof line, fp)) {
        if (line[0] == '\n' || line[0] == '\r' || line[0] == '\0') continue;
        int n = parse_line(line, tok, MAX_COL);
        if (n <= col_id) continue;
        Rec* r = &recs[nrec];
        r->id = parse_id(tok[col_id]);
        for (int i = 0; i < MAX_COL; i++) r->f[i] = NULL;
        for (int i = 0; i < n && i < ncol; i++) r->f[i] = dup_str(tok[i]);
        nrec++;
    }
    fclose(fp);
    return nrec;
}

static void print_student(const Rec* r)
{
    printf("  학번: %llu\n", r->id);
    if (col_name >= 0 && r->f[col_name]) printf("  이름: %s\n", r->f[col_name]);
    double sum = 0;
    for (int i = 0; i < ncol; i++) {
        if (i == col_id || i == col_name || i == col_total || !r->f[i]) continue;
        printf("  %s: %s\n", header[i], r->f[i]);
        sum += atof(r->f[i]);
    }
    if (col_total >= 0 && r->f[col_total]) printf("  총점: %s\n", r->f[col_total]);
    else                                   printf("  총점: %.2f (과목 점수 합산)\n", sum);
}

typedef int (*HashFn)(ull key, int m);

static int num_digits(ull v)
{
    int d = 1;
    while (v >= 10) { v /= 10; d++; }
    return d;
}

static int hash_division(ull key, int m)
{
    return (int)(key % (ull)m);
}

static int hash_midsquare(ull key, int m)
{
    int dg[24], nd = 0;
    ull t = key;
    if (t == 0) dg[nd++] = 0;
    while (t > 0) { dg[nd++] = (int)(t % 10); t /= 10; }

    int prod[48] = { 0 };
    for (int i = 0; i < nd; i++)
        for (int j = 0; j < nd; j++)
            prod[i + j] += dg[i] * dg[j];
    int len = 2 * nd;
    for (int i = 0; i < len - 1; i++) { prod[i + 1] += prod[i] / 10; prod[i] %= 10; }
    while (len > 1 && prod[len - 1] == 0) len--;

    char buf[48];
    for (int i = 0; i < len; i++) buf[i] = (char)('0' + prod[len - 1 - i]);
    buf[len] = '\0';

    int d = num_digits((ull)(m - 1));
    ull mid = 0;
    if (len <= d) {
        mid = strtoull(buf, NULL, 10);
    }
    else {
        int start = (len - d) / 2;
        for (int i = 0; i < d; i++) mid = mid * 10 + (ull)(buf[start + i] - '0');
    }
    return (int)(mid % (ull)m);
}

static int hash_folding(ull key, int m)
{
    int d = num_digits((ull)(m - 1));
    ull base = 1;
    for (int i = 0; i < d; i++) base *= 10;
    ull sum = 0;
    while (key > 0) { sum += key % base; key /= base; }
    return (int)(sum % (ull)m);
}

typedef struct {
    int      m, s, cap;
    Rec** slot;
    HashFn   fn;
    long long collisions;
    int      max_probe;
    int* dist;
} HashTable;

static void ht_init(HashTable* t, int m, int s, HashFn fn)
{
    t->m = m; t->s = s; t->cap = m * s; t->fn = fn;
    t->slot = calloc((size_t)t->cap, sizeof(Rec*));
    t->dist = calloc((size_t)m, sizeof(int));
    t->collisions = 0; t->max_probe = 0;
}

static void ht_free(HashTable* t) { free(t->slot); free(t->dist); }

static int ht_insert(HashTable* t, Rec* r)
{
    int h = t->fn(r->id, t->m);
    t->dist[h]++;
    int pos = h * t->s;
    int probes = 0;
    for (int i = 0; i < t->cap; i++) {
        probes++;
        if (t->slot[pos] == NULL) {
            t->slot[pos] = r;
            if (probes > t->max_probe) t->max_probe = probes;
            return 1;
        }
        t->collisions++;
        pos = (pos + 1) % t->cap;
    }
    return 0;
}

static Rec* ht_search(const HashTable* t, ull key)
{
    int pos = t->fn(key, t->m) * t->s;
    for (int i = 0; i < t->cap; i++) {
        Rec* r = t->slot[pos];
        if (r == NULL) return NULL;
        if (r->id == key) return r;
        pos = (pos + 1) % t->cap;
    }
    return NULL;
}

static void build_table(HashTable* t, int m, int s, HashFn fn)
{
    ht_init(t, m, s, fn);
    for (int i = 0; i < nrec; i++) {
        if (!ht_insert(t, &recs[i])) {
            fprintf(stderr, "삽입 실패: 테이블이 가득 찼습니다.\n");
            break;
        }
    }
}

static int cmp_rec(const void* a, const void* b)
{
    ull x = (*(Rec* const*)a)->id, y = (*(Rec* const*)b)->id;
    return (x > y) - (x < y);
}

static Rec* binary_search(Rec** arr, int n, ull key)
{
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        if (arr[mid]->id == key) return arr[mid];
        if (arr[mid]->id < key) lo = mid + 1;
        else hi = mid - 1;
    }
    return NULL;
}

static void print_distribution(const char* name, const HashTable* t)
{
    int empty = 0, maxload = 0;
    int hist[5] = { 0 };
    for (int b = 0; b < t->m; b++) {
        int c = t->dist[b];
        if (c == 0) empty++;
        if (c > maxload) maxload = c;
        hist[c > 4 ? 4 : c]++;
    }
    printf("\n[%s] 버킷별 키 개수 (버킷 번호: 개수, 한 줄에 10개)\n", name);
    for (int b = 0; b < t->m; b += 10) {
        printf("  %3d~%3d :", b, (b + 9 < t->m - 1) ? b + 9 : t->m - 1);
        for (int k = b; k < b + 10 && k < t->m; k++) printf(" %2d", t->dist[k]);
        printf("\n");
    }
    printf("  요약: 빈 버킷 %d개, 버킷당 최대 키 수 %d\n", empty, maxload);
    printf("  키 개수별 버킷 수: 0개=%d, 1개=%d, 2개=%d, 3개=%d, 4개 이상=%d\n",
        hist[0], hist[1], hist[2], hist[3], hist[4]);
}

static double now_sec(void)
{
    return (double)clock() / (double)CLOCKS_PER_SEC;
}

int main(int argc, char** argv)
{
    const char* path = (argc > 1) ? argv[1] : "dataset_id_ascending(100 sampled).csv";
    if (!load_csv(path)) {
        fprintf(stderr, "데이터를 읽지 못했습니다: %s\n"
            "CSV 파일을 실행 파일과 같은 폴더에 두거나 경로를 인자로 주세요.\n", path);
        return 1;
    }
    printf("데이터 파일: %s (학생 %d명 로드)\n", path, nrec);
    printf("열 구성: ");
    for (int i = 0; i < ncol; i++) printf("%s%s", header[i], i + 1 < ncol ? ", " : "\n");
    printf("학번 열: %s\n", header[col_id]);

    printf("\n[실험 1] 소수 m vs 비소수 m (제산법, 선형 조사법)\n\n");
    const int m1[2] = { 101, 100 };
    const int s1 = 2;
    HashTable t1[2];
    printf("%-6s %-4s %-9s %-10s %-10s\n", "m", "s", "저장용량/", "충돌 횟수/", "최대 탐사");
    printf("--------------------------------------------\n");
    for (int i = 0; i < 2; i++) {
        build_table(&t1[i], m1[i], s1, hash_division);
        printf("%-6d %-4d %-9d %-10lld %-10d  (%s)\n", m1[i], s1, m1[i] * s1,
            t1[i].collisions, t1[i].max_probe, i == 0 ? "소수" : "비소수");
    }
    printf("\n분석: ");
    if (t1[0].collisions < t1[1].collisions)
        printf("소수(m=101)의 충돌이 %lld회 더 적어 키가 더 고르게 분산되었습니다.\n",
            t1[1].collisions - t1[0].collisions);
    else if (t1[0].collisions > t1[1].collisions)
        printf("이 데이터에서는 비소수(m=100)의 충돌이 %lld회 더 적었습니다. "
            "학번 분포의 규칙성에 따라 달라질 수 있습니다.\n",
            t1[0].collisions - t1[1].collisions);
    else
        printf("두 경우의 충돌 횟수가 같습니다.\n");

    printf("\n[실험 2] 해시 함수 비교 (m=101, s=2, 저장용량=202)\n\n");
    const char* names[3] = { "제산법", "중간 제곱법", "폴딩법" };
    HashFn fns[3] = { hash_division, hash_midsquare, hash_folding };
    HashTable t2[3];
    printf("%-14s %-10s %-12s\n", "방법", "충돌횟수/", "최대탐사길이");
    printf("--------------------------------------------\n");
    for (int i = 0; i < 3; i++) {
        build_table(&t2[i], 101, 2, fns[i]);
        printf("%-14s %-10lld %-12d\n", names[i], t2[i].collisions, t2[i].max_probe);
    }
    for (int i = 0; i < 3; i++) print_distribution(names[i], &t2[i]);

    int best = 0;
    for (int i = 1; i < 3; i++)
        if (t2[i].collisions < t2[best].collisions) best = i;
    printf("\n분석: 충돌 횟수가 가장 적은 방법은 '%s'(%lld회)입니다. "
        "빈 버킷이 적고 버킷당 최대 키 수가 작을수록 분포가 고른 해시 함수입니다.\n",
        names[best], t2[best].collisions);

    printf("\n[실험 3] 검색 성능 (해시 검색 vs 이진 탐색)\n\n");
    Rec** sorted = malloc(sizeof(Rec*) * (size_t)nrec);
    for (int i = 0; i < nrec; i++) sorted[i] = &recs[i];
    qsort(sorted, (size_t)nrec, sizeof(Rec*), cmp_rec);

    srand((unsigned)time(NULL));
    ull target = recs[rand() % nrec].id;
    volatile ull key = target;
    const long K = 20000000L;
    volatile ull sink = 0;

    Rec* found = ht_search(&t2[0], target);
    if (!found) { fprintf(stderr, "검색 실패: 해시 테이블 오류\n"); return 1; }
    printf("검색 대상 학번: %llu\n", target);
    if (found) { printf("검색 결과:\n"); print_student(found); }
    printf("\n");

    Rec* (* volatile hash_fn)(const HashTable*, ull) = ht_search;
    Rec* (* volatile bin_fn)(Rec**, int, ull) = binary_search;

    for (long i = 0; i < 1000; i++) {
        Rec* a = hash_fn(&t2[0], key);
        Rec* b = bin_fn(sorted, nrec, key);
        if (a) sink += a->id;
        if (b) sink += b->id;
    }

    double t0 = now_sec();
    for (long i = 0; i < K; i++) sink += hash_fn(&t2[0], key)->id;
    double hash_total = now_sec() - t0;

    t0 = now_sec();
    for (long i = 0; i < K; i++) sink += bin_fn(sorted, nrec, key)->id;
    double bin_total = now_sec() - t0;

    printf("검색 횟수 : %ld\n\n", K);
    printf("%-14s %-18s %-18s\n", "방법", "총 시간(ms)", "평균 시간(ns)");
    printf("------------------------------------------------\n");
    printf("%-14s %-18.3f %-18.2f\n", "해시 검색", hash_total * 1e3, hash_total / K * 1e9);
    printf("%-14s %-18.3f %-18.2f\n", "이진 탐색", bin_total * 1e3, bin_total / K * 1e9);

    printf("\n분석: ");
    if (hash_total < bin_total)
        printf("해시 검색이 이진 탐색보다 약 %.2f배 빠릅니다. ", bin_total / hash_total);
    else
        printf("이 실행에서는 이진 탐색이 해시 검색보다 약 %.2f배 빠릅니다. ", hash_total / bin_total);
    printf("해시 검색은 평균 O(1), 이진 탐색은 O(log n)이지만 n=%d처럼 데이터가 작으면 "
        "차이가 작고 해시 계산(나머지 연산)·충돌 탐사 비용이 영향을 줍니다.\n", nrec);
    (void)sink;

    for (int i = 0; i < 2; i++) ht_free(&t1[i]);
    for (int i = 0; i < 3; i++) ht_free(&t2[i]);
    free(sorted);
    return 0;
}
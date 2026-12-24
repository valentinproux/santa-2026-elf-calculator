// Recuit sur l'ensemble des valeurs, avec un nombre de registres virtuels au choix.
//
// État : des valeurs, une recette (op, a, b) par valeur calculée et un ordre d'exécution.
// Énergie : nombre de valeurs calculées + pénalité quand plus de V valeurs sont vivantes.
// Mouvement : une valeur intermédiaire y disparaît. Chaque utilisatrice de y reprend une
// recette sans y ; si c'est impossible, on ajoute une valeur x (parfois deux) qui sert
// toutes les utilisatrices bloquées. Remplacer y par x garde la longueur (plateau) ;
// ne rien avoir à ajouter la réduit.
// Les énumérations « u = x op w pour tout w présent » sont faites par 8 en AVX-512, avec
// deux tables de compteurs : valeurs présentes, et valeurs à une instruction de l'ensemble.
//
// Usage  : ensemble secondes graine threads V tChaud tFroid [cycles]
// Entrée : « id limite nS s... nT t... n op a b op a b ... » (a et b sont des valeurs).
// Sortie : « id n pic op a b ... », n = -1 si aucun programme ne tient dans V registres.
// Variables d'environnement : DEEP (part du temps en recherche profonde, 0 par défaut), BATCH
// (cibles par recherche profonde), LAMBDA (poids de la pénalité), GROW, TRACE.
// Compilation (x86 avec AVX-512, paquet libhwy-dev) :
//   g++ -O3 -march=native -std=c++20 -pthread ensemble.cpp -o ensemble -lhwy_contrib -lhwy
#include <immintrin.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "profond.hpp"

using u64 = uint64_t;
using u128 = unsigned __int128;
constexpr int MAXN = 512, NEARBITS = 20, INBITS = 15, SBITS = 11;
constexpr u64 K = 0x9E3779B97F4A7C15ull;
static double LAMBDA = 0.6;
static double DEEP = 0;       // part du temps passée en recherche profonde
static int BATCH = 4;         // valeurs visées par recherche profonde
static bool TRACE = false;  // affiche température:longueur moyenne/valeurs d'origine gardées
static int GROW = 50;  // % des tirages chauds qui ajoutent une valeur sans en viser une autre

struct Rng {
    u64 s;
    u64 operator()() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s * 0x2545F4914F6CDD1Dull; }
    int below(int n) { return (int)(((*this)() >> 32) * (u64)n >> 32); }
    double unit() { return ((*this)() >> 11) * 0x1p-53; }
};
struct Op { char op; u64 a, b; };
struct Puzzle { std::string id; u64 limit; std::vector<u64> start, targets; std::vector<Op> prog; };

static u64 apply(char op, u64 a, u64 b) {
    return op == '+' ? a + b : op == '-' ? a - b : op == '*' ? a * b : a / b;
}

// Table de compteurs approchée (les collisions donnent seulement des faux positifs).
template <int BITS> struct Filter {
    std::vector<uint8_t> n = std::vector<uint8_t>((1u << BITS) + 8, 0);
    long long wanted = 0xFF;  // 0xFE exige un compteur d'au moins 2
    static uint32_t cell(u64 v) { return (uint32_t)(v * K >> (64 - BITS)); }
    bool has(u64 v) const { return n[cell(v)]; }
    void add(u64 v, int d) { n[cell(v)] += d; }
    __mmask8 has8(__m512i v, __mmask8 m) const {
        const __m512i h = _mm512_srli_epi64(_mm512_mullo_epi64(v, _mm512_set1_epi64(K)), 64 - BITS);
        const __m512i g = _mm512_mask_i64gather_epi64(_mm512_setzero_si512(), m, h, n.data(), 1);
        return _mm512_mask_test_epi64_mask(m, g, _mm512_set1_epi64(wanted));
    }
};

// Façons d'obtenir u à partir d'une inconnue x et d'une valeur présente w.
enum Form : uint8_t { ADD, SUB, RSUB, MUL, DIV, RDIV, TWICE, SQUARE };
struct Cand { u64 x; short w; Form f; };

struct State {
    int top = 0, count = 0, len = 0;
    alignas(64) u64 val[MAXN];
    short a[MAXN], b[MAXN], uses[MAXN], ord[MAXN];
    char op[MAXN], fixed[MAXN];  // fixed : 1 = départ, 2 = cible

    int freeSlot() { int i = 0; while (i < top && val[i]) ++i; if (i == top) ++top; return i; }
    void link(int i, char o, int x, int y) {
        op[i] = o; a[i] = (short)x; b[i] = (short)y;
        ++uses[x]; if (y != x) ++uses[y];
    }
    void unlink(int i) { --uses[a[i]]; if (b[i] != a[i]) --uses[b[i]]; }
    void copy(const State& o) {
        top = o.top; count = o.count; len = o.len;
        const int n = (o.top + 7) & ~7;
        std::memcpy(val, o.val, n * sizeof(u64));
        std::memcpy(a, o.a, top * 2); std::memcpy(b, o.b, top * 2);
        std::memcpy(uses, o.uses, top * 2); std::memcpy(ord, o.ord, len * 2);
        std::memcpy(op, o.op, top); std::memcpy(fixed, o.fixed, top);
    }
};

struct Walk {
    const Puzzle& pz;
    Rng rng;
    const u64 limit;
    const int V;
    State cur, next, best;
    Filter<NEARBITS> near;   // valeurs à une instruction
    Filter<NEARBITS> near2;  // les mêmes, avec un autre hachage : confirme les rares touches
    static uint32_t cell2(u64 h) { return (uint32_t)(h >> 20) & ((1u << NEARBITS) - 1); }
    Filter<INBITS> in;       // valeurs présentes
    u64 key[1 << SBITS] = {};
    short slot[1 << SBITS];
    int starts = 0, lower = 0, curPeak = 0, bestCost = 1 << 20, bestPeak = 0;
    long iters = 0, accepted = 0, ups = 0, bests = 0;

    int find(u64 v) const {
        for (u64 h = v * K >> (64 - SBITS);; h = (h + 1) & ((1 << SBITS) - 1)) {
            if (key[h] == v) return slot[h];
            if (!key[h]) return -1;
        }
    }
    void hashIn(u64 v, int i) {
        u64 h = v * K >> (64 - SBITS);
        while (key[h]) h = (h + 1) & ((1 << SBITS) - 1);
        key[h] = v; slot[h] = (short)i; in.add(v, 1);
    }
    void hashOut(u64 v) {
        constexpr u64 M = (1 << SBITS) - 1;
        u64 h = v * K >> (64 - SBITS);
        while (key[h] != v) h = (h + 1) & M;
        in.add(v, -1);
        for (u64 k = h;;) {  // suppression avec recul des suivants
            key[h] = 0;
            for (;;) {
                k = (k + 1) & M;
                if (!key[k]) return;
                const u64 home = key[k] * K >> (64 - SBITS);
                if (((k - home) & M) >= ((k - h) & M)) break;
            }
            key[h] = key[k]; slot[h] = slot[k]; h = k;
        }
    }

    Walk(const Puzzle& p, u64 seed, int v) : pz(p), rng{seed * K + 88172645463325252ull}, limit(p.limit), V(v) {
        std::memset((void*)&cur, 0, sizeof cur);
        auto place = [&](u64 x, char f) {
            const int i = cur.freeSlot();
            cur.val[i] = x; cur.fixed[i] = f; cur.a[i] = cur.b[i] = -1; ++cur.count;
            hashIn(x, i);
            return i;
        };
        for (u64 x : p.start) if (find(x) < 0) place(x, 1);
        starts = cur.count;
        for (const Op& o : p.prog) {
            const u64 x = apply(o.op, o.a, o.b);
            if (find(x) >= 0) continue;
            const bool t = std::find(p.targets.begin(), p.targets.end(), x) != p.targets.end();
            const int i = place(x, t ? 2 : 0);
            cur.link(i, o.op, find(o.a), find(o.b));
            cur.ord[cur.len++] = (short)i;
            lower += t;
        }
        next.copy(cur);
        for (int k = cur.len - 1; k >= 0; --k) kill(next, next.ord[k]);
        compact(next);
        commit();
        curPeak = settle(cur, 60);
        curExcess = V < MAXN && curPeak > V ? excess(cur) : 0;
        record();
    }

    // Compteurs des valeurs v op w, w parcourant les valeurs présentes d'indice != i.
    void tally(const State& s, int i, int d) {
        const u64 v = s.val[i];
        auto one = [&](u64 x) { near.add(x, d); near2.n[cell2(x * K)] += d; };
        if (2 * v <= limit) one(2 * v);
        if ((u128)v * v <= limit) one(v * v);
        alignas(64) u64 h[8];
        const __m512i vv = _mm512_set1_epi64(v), lim = _mm512_set1_epi64(limit), k = _mm512_set1_epi64(K);
        const __m512d vd = _mm512_cvtepu64_pd(vv), ld = _mm512_set1_pd((double)limit * 1.0000001);
        auto put = [&](__m512i x, __mmask8 m) {
            _mm512_store_si512(h, _mm512_mullo_epi64(x, k));
            for (unsigned b = m; b; b &= b - 1) {
                const u64 e = h[__builtin_ctz(b)];
                near.n[e >> (64 - NEARBITS)] += d;
                near2.n[cell2(e)] += d;
            }
        };
        for (int j = 0; j < s.top; j += 8) {
            const __m512i w = _mm512_load_si512(s.val + j);
            __mmask8 ok = _mm512_test_epi64_mask(w, w);
            if (i >= j && i < j + 8) ok &= ~(1 << (i - j));
            if (j + 8 > s.top) ok &= (1 << (s.top - j)) - 1;
            const __m512i sum = _mm512_add_epi64(vv, w);
            put(sum, _mm512_mask_cmple_epu64_mask(ok, sum, lim));
            const __m512i hi = _mm512_max_epu64(vv, w), lo = _mm512_min_epu64(vv, w);
            put(_mm512_sub_epi64(hi, lo), ok);
            const __m512d wd = _mm512_cvtepu64_pd(w);
            const __mmask8 fit = _mm512_mask_cmp_pd_mask(ok, _mm512_mul_pd(vd, wd), ld, _CMP_LE_OQ);
            const __m512i pr = _mm512_mullo_epi64(vv, w);
            put(pr, _mm512_mask_cmple_epu64_mask(fit, pr, lim));
            __m512i q;
            const __mmask8 ex = divides(hi, lo, ok, q);
            put(q, ex);
        }
    }
    // q = hi / lo quand la division est exacte.
    static __mmask8 divides(__m512i hi, __m512i lo, __mmask8 ok, __m512i& q) {
        const __m512d ld = _mm512_cvtepu64_pd(lo);
        q = _mm512_maskz_cvtpd_epi64(ok, _mm512_div_pd(_mm512_cvtepu64_pd(hi), ld));
        const __m512i r = _mm512_sub_epi64(hi, _mm512_mullo_epi64(q, lo));
        q = _mm512_add_epi64(q, _mm512_maskz_cvtpd_epi64(ok, _mm512_div_pd(_mm512_cvtepi64_pd(r), ld)));
        return _mm512_mask_cmpeq_epi64_mask(ok, _mm512_mullo_epi64(q, lo), hi);
    }

    // Tous les x retenus par le filtre tels que u = x op w (dans un sens ou l'autre).
    template <class F> __attribute__((noinline)) int split(const State& s, u64 u, const F& filter, Cand* out) const {
        int n = 0;
        alignas(64) u64 xs[8];
        const __m512i uu = _mm512_set1_epi64(u), lim = _mm512_set1_epi64(limit), one = _mm512_set1_epi64(1);
        const __m512d ud = _mm512_cvtepu64_pd(uu), ld = _mm512_set1_pd((double)limit * 1.0000001);
        for (int j = 0; j < s.top; j += 8) {
            const __m512i w = _mm512_load_si512(s.val + j);
            __mmask8 ok = _mm512_test_epi64_mask(w, w);
            if (j + 8 > s.top) ok &= (1 << (s.top - j)) - 1;
            auto put = [&](__m512i x, __mmask8 m, Form f) {
                m = filter.has8(x, m);
                if (!m) return;
                _mm512_store_si512(xs, x);
                for (unsigned b = m; b; b &= b - 1) {
                    const int t = __builtin_ctz(b);
                    out[n++] = {xs[t], (short)(j + t), f};
                }
            };
            const __mmask8 lt = _mm512_mask_cmplt_epu64_mask(ok, w, uu), gt = _mm512_mask_cmpgt_epu64_mask(ok, w, uu);
            const __mmask8 big = _mm512_mask_cmpgt_epu64_mask(ok, w, one);
            put(_mm512_sub_epi64(uu, w), lt, ADD);
            put(_mm512_sub_epi64(w, uu), gt, RSUB);
            const __m512i sum = _mm512_add_epi64(uu, w);
            put(sum, _mm512_mask_cmple_epu64_mask(ok, sum, lim), SUB);
            const __mmask8 fit = _mm512_mask_cmp_pd_mask(big, _mm512_mul_pd(ud, _mm512_cvtepu64_pd(w)), ld, _CMP_LE_OQ);
            if (fit) {
                const __m512i pr = _mm512_mullo_epi64(uu, w);
                put(pr, _mm512_mask_cmple_epu64_mask(fit, pr, lim), DIV);
            }
            __m512i q;
            const __mmask8 ex = divides(_mm512_max_epu64(uu, w), _mm512_min_epu64(uu, w), ok, q);
            if (ex & lt & big) put(q, ex & lt & big, MUL);
            if (u > 1 && (ex & gt)) put(q, ex & gt, RDIV);
        }
        if (u % 2 == 0 && filter.has(u / 2)) out[n++] = {u / 2, -1, TWICE};
        const u64 r = (u64)std::llround(std::sqrt((double)u));
        if (r > 1 && r * r == u && filter.has(r)) out[n++] = {r, -1, SQUARE};
        return n;
    }
    static void linkForm(State& s, int u, int x, const Cand& c) {
        switch (c.f) {
            case ADD: s.link(u, '+', x, c.w); break;
            case SUB: s.link(u, '-', x, c.w); break;
            case RSUB: s.link(u, '-', c.w, x); break;
            case MUL: s.link(u, '*', x, c.w); break;
            case DIV: s.link(u, '/', x, c.w); break;
            case RDIV: s.link(u, '/', c.w, x); break;
            case TWICE: s.link(u, '+', x, x); break;
            case SQUARE: s.link(u, '*', x, x); break;
        }
    }

    // Marque les descendants de i (i compris).
    void descend(const State& s, int i, uint8_t* mark) const {
        mark[i] = 1;
        int k = 0;
        while (s.ord[k] != i) ++k;
        for (++k; k < s.len; ++k) { const int j = s.ord[k]; mark[j] |= mark[s.a[j]] | mark[s.b[j]]; }
    }

    // Recette de u avec deux valeurs présentes et permises (tirage uniforme).
    bool direct(u64 u, const uint8_t* bad, Cand& out, int& j) {
        const int n = split(cur, u, in, buf0);
        int seen = 0;
        for (int k = 0; k < n; ++k) {
            const Cand& c = buf0[k];
            if (c.w >= 0 && bad[c.w]) continue;
            const int i = find(c.x);
            if (i < 0 || bad[i]) continue;
            if (rng.below(++seen) == 0) { out = c; j = i; }
        }
        return seen > 0;
    }

    // u = x op w avec w présent et permis.
    bool pairs(u64 x, u64 u, const uint8_t* bad, Cand& out) const {
        auto ok = [&](u64 w, Form f) {
            if (!in.has(w)) return false;
            const int i = find(w);
            if (i < 0 || bad[i]) return false;
            out = {x, (short)i, f};
            return true;
        };
        if (x < u) {
            if (ok(u - x, ADD)) return true;
            if (x > 1) {
                const u64 q = u / x;
                if (q * x == u && ok(q, MUL)) return true;
                if (x == u - x) { out = {x, -1, TWICE}; return true; }
                if (q == x && q * x == u) { out = {x, -1, SQUARE}; return true; }
            }
        } else {
            if (x > u && ok(x - u, SUB)) return true;
            if (u > 1) { const u64 q = x / u; if (q * u == x && ok(q, DIV)) return true; }
        }
        if (x + u <= limit && ok(x + u, RSUB)) return true;
        u64 p;
        return x > 1 && !__builtin_mul_overflow(x, u, &p) && p <= limit && ok(p, RDIV);
    }

    static void kill(State& s, int i) {
        if (!s.val[i] || s.fixed[i] || s.uses[i]) return;
        const int x = s.a[i], y = s.b[i];
        s.unlink(i); s.val[i] = 0; --s.count;
        kill(s, x); if (y != x) kill(s, y);
    }
    static void compact(State& s) {
        int n = 0;
        for (int k = 0; k < s.len; ++k) if (s.val[s.ord[k]]) s.ord[n++] = s.ord[k];
        s.len = n;
    }

    // Ordre topologique le plus proche de l'ancien. Faux s'il y a un cycle.
    uint8_t done[MAXN];
    bool pull(State& s, int i) {
        if (done[i] == 2) return true;
        if (done[i] == 1) return false;
        done[i] = 1;
        if (!pull(s, s.a[i]) || !pull(s, s.b[i])) return false;
        done[i] = 2; s.ord[s.len++] = (short)i;
        return true;
    }
    bool reorder(State& s) {
        short old[MAXN];
        const int n = s.len;
        std::memcpy(old, s.ord, n * 2);
        for (int i = 0; i < s.top; ++i) done[i] = s.fixed[i] == 1 ? 2 : 0;
        s.len = 0;
        for (int k = 0; k < n; ++k) if (s.val[old[k]] && !pull(s, old[k])) return false;
        return true;
    }

    int last[MAXN];
    int peak(const State& s) {
        for (int i = 0; i < s.top; ++i) last[i] = -1;
        for (int k = 0; k < s.len; ++k) last[s.a[s.ord[k]]] = last[s.b[s.ord[k]]] = k;
        int live = 0, top = 0;
        for (int i = 0; i < s.top; ++i) live += s.val[i] && s.fixed[i] == 1 && last[i] >= 0;
        for (int k = 0; k < s.len; ++k) {
            const int i = s.ord[k], x = s.a[i], y = s.b[i];
            live += 1 - (last[x] == k) - (y != x && last[y] == k);
            top = std::max(top, live);
            live -= last[i] < 0;
        }
        return top;
    }
    // Échanges de voisins qui réduisent le nombre de valeurs vivantes.
    void sweep(State& s, bool forward) {
        const int n = s.len;
        for (int t = 0; t + 1 < n; ++t) {
            const int k = forward ? t : n - 2 - t, v = s.ord[k], w = s.ord[k + 1];
            const int va = s.a[v], vb = s.b[v], wa = s.a[w], wb = s.b[w];
            if (wa == v || wb == v) continue;
            const bool sa = wa == va || wa == vb, sb = wb == va || wb == vb;
            const int nv = (s.uses[v] > 0) - (last[va] == k) - (vb != va && last[vb] == k);
            const int nw = (s.uses[w] > 0) - (last[wa] == k + 1 && !sa) - (wb != wa && last[wb] == k + 1 && !sb);
            if (nw > nv || (nw == nv && (rng() >> 63))) continue;
            s.ord[k] = (short)w; s.ord[k + 1] = (short)v;
            if (last[va] == k) last[va] = k + 1;
            if (last[vb] == k) last[vb] = k + 1;
            if (last[wa] == k + 1 && !sa) last[wa] = k;
            if (last[wb] == k + 1 && !sb) last[wb] = k;
        }
    }
    int settle(State& s, int sweeps) {
        if (V >= MAXN) return 0;
        int p = peak(s);
        for (int i = 0; i < sweeps && p > V; ++i) {
            sweep(s, i & 1);
            if ((i & 1) || i + 1 == sweeps) p = peak(s);
        }
        return p;
    }

    // Dépassement total : somme sur l'ordre de max(0, valeurs vivantes - V).
    int excess(const State& s) {
        std::fill(last, last + s.top, -1);
        for (int k = 0; k < s.len; ++k) last[s.a[s.ord[k]]] = last[s.b[s.ord[k]]] = k;
        int live = 0, sum = 0;
        for (int i = 0; i < s.top; ++i) live += s.val[i] && s.fixed[i] == 1 && last[i] >= 0;
        for (int k = 0; k < s.len; ++k) {
            const int i = s.ord[k], x = s.a[i], y = s.b[i];
            live += 1 - (last[x] == k) - (y != x && last[y] == k);
            sum += std::max(0, live - V);
            live -= last[i] < 0;
        }
        return sum;
    }
    // Recuit sur l'ordre seul : une instruction se déplace entre ses opérandes et ses lectrices.
    long tightened = 0, nextTighten = 0;
    void tighten(State& s, int tries) {
        ++tightened;
        int e = excess(s), low = e;
        short keep[MAXN];
        std::memcpy(keep, s.ord, s.len * 2);
        for (int t = 0; t < tries && low > 0; ++t) {
            const double temp = 3.0 * (1 - (double)t / tries) + 0.2;
            const int p = rng.below(s.len), i = s.ord[p];
            int lo = p, hi = p;
            while (lo > 0 && s.ord[lo - 1] != s.a[i] && s.ord[lo - 1] != s.b[i]) --lo;
            while (hi + 1 < s.len && s.a[s.ord[hi + 1]] != i && s.b[s.ord[hi + 1]] != i) ++hi;
            if (lo == hi) continue;
            const int q = lo + rng.below(hi - lo + 1);
            auto shift = [&](int from, int to) {
                const short v = s.ord[from];
                if (to > from) std::memmove(s.ord + from, s.ord + from + 1, (to - from) * 2);
                else std::memmove(s.ord + to + 1, s.ord + to, (from - to) * 2);
                s.ord[to] = v;
            };
            shift(p, q);
            const int f = excess(s);
            if (f <= e || rng.unit() < std::exp((e - f) / temp)) {
                e = f;
                if (e < low) { low = e; std::memcpy(keep, s.ord, s.len * 2); }
            } else shift(q, p);
        }
        std::memcpy(s.ord, keep, s.len * 2);
    }

    // Remplace cur par next et met les tables à jour.
    void commit() {
        const int top = std::max(cur.top, next.top);
        for (int i = 0; i < cur.top; ++i)
            if (cur.val[i] && (i >= next.top || next.val[i] != cur.val[i])) {
                if (tallied) tally(cur, i, -1);
                hashOut(cur.val[i]);
                cur.val[i] = 0;
            }
        if (!tallied) {
            State& s = next;  // première fois : construire la table valeur par valeur
            for (int i = 0; i < s.top; ++i) if (s.val[i]) {
                const int t = s.top; s.top = i + 1; tally(s, i, +1); s.top = t;
            }
            tallied = true;
        } else {
            for (int i = cur.top; i < top; ++i) cur.val[i] = 0;
            cur.top = top;
            for (int i = 0; i < next.top; ++i)
                if (next.val[i] && !cur.val[i]) {
                    cur.val[i] = next.val[i];
                    hashIn(cur.val[i], i);
                    tally(cur, i, +1);
                }
        }
        cur.copy(next);
        while (cur.top && !cur.val[cur.top - 1]) --cur.top;
    }
    bool tallied = false;

    void record() {
        const int cost = cur.count - starts;
        if (cost > bestCost || (cost == bestCost && curPeak >= bestPeak)) return;
        if (curPeak > V) { curPeak = settle(cur, 60); curExcess = curPeak > V ? excess(cur) : 0; }
        // Plus court mais trop large de peu : cela vaut un vrai recuit de l'ordre, de temps en temps.
        if (curPeak > V && curPeak <= V + 3 && cost < bestCost && accepted >= nextTighten) {
            tighten(cur, 20000);
            curPeak = peak(cur);
            curExcess = curPeak > V ? excess(cur) : 0;
            nextTighten = accepted + 500;
        }
        if (curPeak > V) return;
        if (cost < bestCost) ++bests;
        best.copy(cur); bestCost = cost; bestPeak = curPeak;
    }
    // Pénalité selon le dépassement total, pour que chaque instant trop plein compte.
    static double penalty(int e) { return e ? LAMBDA * (0.3 + 0.1 * e) : 0; }
    int curExcess = 0;

    Cand buf0[MAXN * 6 + 8], buf1[MAXN * 6 + 8], buf2[MAXN * 6 + 8];
    struct Fresh { u64 v; Cand how; int j; };  // j : opérande présent, ou -1 - rang d'une valeur neuve
    struct Fix { int u; Cand how; int j; };

    bool step(double temp) {
        ++iters;
        const double room = -std::log(rng.unit() + 1e-300) * temp;
        if (room >= 1 && rng.below(100) < GROW) return grow(room);
        const int y = cur.ord[rng.below(cur.len)];
        if (cur.fixed[y]) return false;
        // Utilisatrices de y : celles qui ont une autre recette, et les bloquées.
        int users[64], nu = 0;
        if (cur.uses[y] > 12) return false;
        for (int i = 0; i < cur.top && nu < cur.uses[y]; ++i)
            if (cur.val[i] && (cur.a[i] == y || cur.b[i] == y)) users[nu++] = i;
        static thread_local uint8_t bad[12][MAXN], all[MAXN];
        std::memset(all, 0, cur.top); all[y] = 1;
        Fix fix[12]; int nf = 0;
        int stuck[12], ns = 0;
        for (int k = 0; k < nu; ++k) {
            std::memset(bad[k], 0, cur.top);
            descend(cur, users[k], bad[k]);
            bad[k][y] = 1;
            for (int i = 0; i < cur.top; ++i) all[i] |= bad[k][i];
            Cand c; int j;
            if (direct(cur.val[users[k]], bad[k], c, j)) fix[nf++] = {users[k], c, j};
            else stuck[ns++] = k;
        }
        const int most = 1 + (int)std::min(room, 3.0) + (rng.below(8) == 0);
        Fresh fresh[8]; int nn = 0;
        const u64 gone = cur.val[y];
        while (ns) {
            if (nn >= most) return false;
            const int pick = rng.below(ns), k0 = stuck[pick];
            stuck[pick] = stuck[--ns];
            const u64 u = cur.val[users[k0]];
            // x neuve à une instruction, qui débloque aussi les autres si possible.
            const int n = inverses(u);
            int got = -1, gotServed = -1; Cand gotHow{}, gotSub{}; int gotJ = 0; Cand how[12]{}, gotAll[12]{};
            const bool strict = nn + 1 >= most;  // plus de place : x doit tout débloquer
            const int from = n ? rng.below(n) : 0;
            for (int t = 0, tries = 0; t < n && tries < 24; ++t) {
                const Cand& c = buf1[t + from < n ? t + from : t + from - n];
                if (c.x == gone || c.x == u || (c.w >= 0 && bad[k0][c.w])) continue;
                if (in.has(c.x) && find(c.x) >= 0) continue;
                int served = 0;
                for (int q = 0; q < ns; ++q) {
                    how[q].x = 0;
                    if (pairs(c.x, cur.val[users[stuck[q]]], bad[stuck[q]], how[q])) ++served;
                    else { how[q].x = 0; if (strict) break; }
                }
                if (strict ? served < ns : served <= gotServed) continue;
                ++tries;
                Cand sub; int j;
                if (!direct(c.x, all, sub, j)) continue;
                got = 1; gotServed = served; gotHow = c; gotSub = sub; gotJ = j;
                std::copy(how, how + ns, gotAll);
                if (served == ns) break;
            }
            if (got >= 0) {
                fresh[nn] = {gotHow.x, gotSub, gotJ};
                fix[nf++] = {users[k0], gotHow, -1 - nn};
                int m = 0;
                for (int q = 0; q < ns; ++q)
                    if (gotAll[q].x) fix[nf++] = {users[stuck[q]], gotAll[q], -1 - nn};
                    else stuck[m++] = stuck[q];
                ns = m; ++nn;
                continue;
            }
            if (nn + 2 > most || ns) return false;
            // Deux valeurs neuves en chaîne : u = x op w, x = z op w', z à une instruction.
            const int m = split(cur, u, *this, buf1);
            bool ok = false;
            for (int t = 0; t < 12 && m && !ok; ++t) {
                const Cand c = buf1[rng.below(m)];
                if (c.x == gone || c.x == u || (c.w >= 0 && bad[k0][c.w]) || find(c.x) >= 0) continue;
                const int r = split(cur, c.x, near, buf2);
                for (int e = 0; e < 3 && r && !ok; ++e) {
                    const Cand d = buf2[rng.below(r)];
                    if (!near2.n[cell2(d.x * K)] || d.x == gone || d.x == u || d.x == c.x || (d.w >= 0 && all[d.w]) || find(d.x) >= 0) continue;
                    Cand sub; int j;
                    if (!direct(d.x, all, sub, j)) continue;
                    fresh[nn++] = {d.x, sub, j};
                    fresh[nn++] = {c.x, d, -nn};
                    fix[nf++] = {users[k0], c, -nn};
                    ok = true;
                }
            }
            if (!ok) return false;
        }
        for (int i = 0; i < nn; ++i) for (int k = 0; k < i; ++k) if (fresh[i].v == fresh[k].v) return false;

        next.copy(cur);
        int where[8];
        for (int i = 0; i < nn; ++i) {
            const int s = next.freeSlot();
            if (next.top >= MAXN - 16) return false;
            next.val[s] = fresh[i].v; next.fixed[s] = 0; next.uses[s] = 0; ++next.count;
            where[i] = s;
        }
        for (int i = 0; i < nn; ++i)
            linkForm(next, where[i], fresh[i].j >= 0 ? fresh[i].j : where[-1 - fresh[i].j], fresh[i].how);
        for (int i = 0; i < nf; ++i) {
            const int u = fix[i].u, oa = next.a[u], ob = next.b[u];
            next.unlink(u);
            linkForm(next, u, fix[i].j >= 0 ? fix[i].j : where[-1 - fix[i].j], fix[i].how);
            old[2 * i] = oa; old[2 * i + 1] = ob;
        }
        for (int i = 0; i < 2 * nf; ++i) kill(next, old[i]);
        kill(next, y);
        return accept(room);
    }

    // Les x de split(u) qui sont à une instruction. Comme u et w sont présents, x = u op w
    // l'est toujours par eux-mêmes : il faut une deuxième façon, sans quoi x dépend de u.
    int inverses(u64 u) {
        near.wanted = 0xFE;
        int n = split(cur, u, near, buf1), m = 0;
        near.wanted = 0xFF;
        for (int k = 0; k < n; ++k) if (near2.n[cell2(buf1[k].x * K)] >= (buf1[k].w >= 0 ? 2 : 1)) buf1[m++] = buf1[k];
        return m;
    }

    // Une valeur neuve x sert à refaire u ; l'ancienne recette de u peut devenir inutile.
    bool grow(double room) {
        const int u = cur.ord[rng.below(cur.len)];
        static thread_local uint8_t bad[MAXN];
        std::memset(bad, 0, cur.top);
        descend(cur, u, bad);
        const int n = inverses(cur.val[u]);
        for (int t = 0; t < 6 && n; ++t) {
            const Cand c = buf1[rng.below(n)];
            if ((c.w >= 0 && bad[c.w]) || c.x == cur.val[u] || find(c.x) >= 0) continue;
            Cand sub; int j;
            if (!direct(c.x, bad, sub, j)) continue;
            next.copy(cur);
            const int s = next.freeSlot();
            if (next.top >= MAXN - 16) return false;
            next.val[s] = c.x; next.fixed[s] = 0; next.uses[s] = 0; ++next.count;
            linkForm(next, s, j, sub);
            const int oa = next.a[u], ob = next.b[u];
            next.unlink(u);
            linkForm(next, u, s, c);
            kill(next, oa); kill(next, ob);
            return accept(room);
        }
        return false;
    }

    // Coût propre de u : u et les valeurs qui ne servent qu'à lui.
    std::vector<int> cone(int u) const {
        std::vector<int> out{u};
        short left[MAXN];
        std::memcpy(left, cur.uses, cur.top * 2);
        for (size_t k = 0; k < out.size(); ++k) {
            const int i = out[k], x = cur.a[i], y = cur.b[i];
            if (--left[x] == 0 && !cur.fixed[x]) out.push_back(x);
            if (y != x && --left[y] == 0 && !cur.fixed[y]) out.push_back(y);
        }
        return out;
    }

    // Cherche presque exhaustivement une valeur de coût propre >= 4 avec une instruction de moins.
    std::unique_ptr<Deep> deep;
    long deepRuns = 0, deepTried = 0, deepHits = 0, deepGain = 0;
    void deepen(int batch) {
        if (!deep) deep = std::make_unique<Deep>();
        std::vector<std::pair<int, int>> todo;  // (coût propre, case)
        for (int k = 0; k < cur.len; ++k) {
            const int i = cur.ord[k], c = (int)cone(i).size();
            if (c >= 4 && (cur.fixed[i] || cur.uses[i] > 1)) todo.push_back({c, i});
        }
        for (size_t k = todo.size(); k > 1; --k) std::swap(todo[k - 1], todo[rng.below((int)k)]);
        std::vector<uint8_t> out(MAXN, 0);
        std::vector<std::pair<int, u64>> goals;
        int left = cur.count;
        for (auto [c, i] : todo) {
            if ((int)goals.size() >= batch) break;
            uint8_t mark[MAXN] = {};
            descend(cur, i, mark);
            for (int x : cone(i)) mark[x] = 1;
            int lost = 0;
            for (int x = 0; x < cur.top; ++x) lost += cur.val[x] && mark[x] && !out[x];
            if (left - lost < cur.count * 0.8) continue;
            left -= lost;
            for (int x = 0; x < cur.top; ++x) out[x] |= mark[x];
            goals.push_back({c, cur.val[i]});
        }
        if (goals.empty()) return;
        std::vector<u64> pool;
        for (int i = 0; i < cur.top; ++i) if (cur.val[i] && !out[i]) pool.push_back(cur.val[i]);
        ++deepRuns;
        if (!deep->build(pool, limit)) return;
        std::vector<Deep::Step> steps;
        for (auto [c, v] : goals) {
            ++deepTried;
            if (!deep->find(v, std::min(5, c - 1), steps)) continue;
            ++deepHits;
            next.copy(cur);
            const int u = find(v), oa = next.a[u], ob = next.b[u], before = cur.count;
            std::vector<std::pair<u64, int>> made;
            auto where = [&](u64 x) {
                for (auto& [w, s] : made) if (w == x) return s;
                return find(x);
            };
            for (auto& s : steps) {
                if (s.out == v || where(s.out) >= 0) continue;
                const int i = next.freeSlot();
                next.val[i] = s.out; next.fixed[i] = 0; next.uses[i] = 0; ++next.count;
                next.link(i, s.op, where(s.a), where(s.b));
                made.push_back({s.out, i});
            }
            next.unlink(u);
            next.link(u, steps.back().op, where(steps.back().a), where(steps.back().b));
            kill(next, oa); kill(next, ob);
            if (accept(0)) deepGain += before - cur.count;
        }
    }

    bool accept(double room) {
        const double before = cur.count + penalty(curExcess);
        if (next.count - before > room) return false;
        if (!reorder(next)) return false;
        const int p = settle(next, 6);
        const int e = p > V ? excess(next) : 0;
        if (next.count + penalty(e) - before > room) return false;
        ++accepted; ups += next.count > cur.count;
        // Une case libérée puis réutilisée par une autre valeur est vue comme un échange.
        commit();
        curPeak = p; curExcess = e;
        record();
        return true;
    }
    int old[24];
    // Filtre qui accepte tout (énumération complète).
    __mmask8 has8(__m512i, __mmask8 m) const { return m; }
    bool has(u64) const { return true; }

    void restart() { next.copy(best); commit(); curPeak = peak(cur); curExcess = 0; }
};

int main(int argc, char** argv) {
    if (argc < 7) { std::cerr << "usage : ensemble secondes graine threads V tChaud tFroid [cycles]\n"; return 2; }
    const double seconds = std::atof(argv[1]), hot = std::atof(argv[5]), cold = std::atof(argv[6]);
    const u64 seed = std::atoll(argv[2]);
    const int threads = std::atoi(argv[3]), V = std::atoi(argv[4]), cycles = argc > 7 ? std::atoi(argv[7]) : 1;
    if (const char* l = std::getenv("LAMBDA")) LAMBDA = std::atof(l);
    if (const char* d = std::getenv("DEEP")) DEEP = std::atof(d);
    if (const char* b = std::getenv("BATCH")) BATCH = std::atoi(b);
    TRACE = std::getenv("TRACE") != nullptr;
    if (const char* g = std::getenv("GROW")) GROW = std::atoi(g);
    std::vector<Puzzle> puzzles;
    for (std::string line; std::getline(std::cin, line);) {
        std::istringstream f(line);
        Puzzle p; size_t n;
        f >> p.id >> p.limit >> n; p.start.resize(n); for (auto& v : p.start) f >> v;
        f >> n; p.targets.resize(n); for (auto& v : p.targets) f >> v;
        f >> n; p.prog.resize(n); for (auto& o : p.prog) f >> o.op >> o.a >> o.b;
        if (f) puzzles.push_back(p);
    }
    std::atomic<size_t> todo{0};
    std::mutex lock;
    std::vector<std::thread> workers;
    for (int t = 0; t < threads; ++t) workers.emplace_back([&] {
        for (size_t k; (k = todo++) < puzzles.size();) {
            const Puzzle& p = puzzles[k];
            auto w = std::make_unique<Walk>(p, seed * 1000003 + k, V);
            const auto begin = std::chrono::steady_clock::now();
            double temp = hot;
            int round = 0;
            double deepTime = 0;
            const std::vector<u64> origin(w->cur.val, w->cur.val + w->cur.top);
            std::ostringstream trace;
            int slice = 0; double sum = 0; long cnt = 0;
            if (w->cur.len) for (long n = 0;; ++n) {
                if (n % 256 == 0) {
                    if (TRACE) {
                        sum += w->cur.count - w->starts; ++cnt;
                        const double e = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
                        if (e > seconds * (slice + 1) / 12) {
                            int same = 0;
                            for (u64 v : origin) same += v && w->find(v) >= 0;
                            trace << ' ' << (int)(100 * temp) << ':' << (int)(sum / cnt * 10) / 10.0 << '/' << same * 100 / w->bestCost << '%';
                            ++slice; sum = 0; cnt = 0;
                        }
                    }
                    const double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
                    if (el > seconds || w->bestCost <= w->lower) break;
                    const double x = el / seconds * cycles;
                    if ((int)x > round) { round = (int)x; if (w->bestCost < 1 << 20) w->restart(); }
                    temp = hot * std::pow(cold / hot, x - (int)x);
                }
                if (DEEP > 0 && n % 64 == 0) {
                    const auto t0 = std::chrono::steady_clock::now();
                    if (deepTime <= DEEP * std::chrono::duration<double>(t0 - begin).count()) {
                        w->deepen(BATCH);
                        deepTime += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                    }
                }
                w->step(temp);
            }
            const State& b = w->best;
            const int n = w->bestCost < 1 << 20 ? b.len : -1;
            std::lock_guard<std::mutex> g(lock);
            std::cout << p.id << ' ' << n << ' ' << w->bestPeak;
            for (int i = 0; i < n; ++i) { const int s = b.ord[i]; std::cout << ' ' << b.op[s] << ' ' << b.val[b.a[s]] << ' ' << b.val[b.b[s]]; }
            std::cout << std::endl;
            std::cerr << p.id << " bits=" << 64 - __builtin_clzll(p.limit) << " cibles=" << w->lower
                      << " avant=" << p.prog.size() << " apres=" << n << " fin=" << w->cur.count - w->starts
                      << " iter=" << w->iters << " acceptes=" << w->accepted << " +1=" << w->ups << " pic=" << w->curPeak
                      << " exces=" << w->curExcess << " serrages=" << w->tightened
                      << " profond=" << w->deepRuns << '/' << w->deepTried << '/' << w->deepHits << " gainP=" << w->deepGain << trace.str() << '\n';
        }
    });
    for (auto& w : workers) w.join();
}

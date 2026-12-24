// Construit des programmes de zéro : constructeur glouton aléatoire, puis recuit lent
// sur l'ensemble des valeurs. Écrit pour AVX-512 (compiler avec -march=native).
//
// État : un graphe de valeurs (une recette par valeur) et un ordre d'exécution.
// Énergie : nombre d'instructions + pénalité si plus de 48 valeurs sont vivantes.
// `near` compte, par case de hachage, les valeurs présentes ou à une instruction de
// l'ensemble : tester des milliers d'opérandes manquants ne coûte que quelques cycles.
//
// Usage  : forge secondes graine threads tChaud tFroid depuisZero(1/0) [pivots]
// Entrée : une ligne par puzzle (id, limite, départs, cibles, programme éventuel).
// Sortie : « id n op i j d op i j d ... » (n = 0 si aucun programme ne tient dans 48 registres).
// SHARE (environnement) : part du temps donnée aux reconstructions profondes, 0,5 par défaut.
#include <immintrin.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using u64 = uint64_t;
using u128 = unsigned __int128;
constexpr int REGS = 48, MAXN = 1024, HBITS = 21, SBITS = 12, VBITS = 15;
constexpr u64 PHI = 0x9E3779B97F4A7C15ull;
constexpr char OPC[4] = {'+', '-', '*', '/'};

struct Rng {
    u64 s;
    u64 operator()() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s * 0x2545F4914F6CDD1Dull; }
    int below(int n) { return (int)(((*this)() >> 32) * (u64)n >> 32); }
    double unit() { return ((*this)() >> 11) * 0x1p-53; }
};
struct Instr { char op; int i, j, d; };
struct Puzzle {
    std::string id;
    u64 limit;
    std::vector<u64> start, targets;
    std::vector<Instr> prog;
    std::vector<std::vector<u64>> pivots;  // jeux de facteurs communs supposés des cibles
};

static bool calc(int op, u64 x, u64 y, u64 limit, u64& r) {
    if (op == 0) { r = x + y; return r <= limit; }
    if (op == 1) { r = x - y; return x > y; }
    if (op == 2) return !__builtin_mul_overflow(x, y, &r) && r <= limit;
    r = x / y;
    return r * y == x;
}

// Tableau de valeurs prêt pour les calculs vectoriels.
struct Lane {
    alignas(64) u64 val[MAXN];
    alignas(64) double dbl[MAXN], inv[MAXN];
    void set(int i, u64 v) { val[i] = v; dbl[i] = (double)v; inv[i] = v ? 1.0 / (double)v : 0; }
};

struct State : Lane {
    int top = 0, count = 0, len = 0;
    short a[MAXN], b[MAXN], uses[MAXN], ord[MAXN];
    signed char op[MAXN], fixed[MAXN];  // fixed : 1 = départ, 2 = cible
    short slot[1 << SBITS];             // hachage valeur -> case + 1

    int find(u64 v) const {
        for (u64 h = v * PHI >> (64 - SBITS);; h = (h + 1) & ((1 << SBITS) - 1)) {
            if (!slot[h]) return -1;
            if (val[slot[h] - 1] == v) return slot[h] - 1;
        }
    }
    int insert(u64 v, int fix) {
        int i = 0;
        while (i < top && val[i]) ++i;
        if (i == top) ++top;
        set(i, v);
        fixed[i] = fix; uses[i] = 0; a[i] = b[i] = -1; op[i] = 0; ++count;
        u64 h = v * PHI >> (64 - SBITS);
        while (slot[h]) h = (h + 1) & ((1 << SBITS) - 1);
        slot[h] = i + 1;
        return i;
    }
    void erase(int i) {
        constexpr u64 M = (1 << SBITS) - 1;
        u64 h = val[i] * PHI >> (64 - SBITS);
        while (slot[h] != i + 1) h = (h + 1) & M;
        for (u64 k = h;;) {
            slot[h] = 0;
            for (;;) {
                k = (k + 1) & M;
                if (!slot[k]) {
                    set(i, 0); --count;
                    while (top && !val[top - 1]) --top;
                    return;
                }
                const u64 home = val[slot[k] - 1] * PHI >> (64 - SBITS);
                if (((k - home) & M) >= ((k - h) & M)) break;
            }
            slot[h] = slot[k]; h = k;
        }
    }
    void link(int i, int o, int x, int y) { op[i] = o; a[i] = x; b[i] = y; ++uses[x]; ++uses[y]; }
    void kill(int i) {
        if (!val[i] || fixed[i] || uses[i]) return;
        const int x = a[i], y = b[i];
        --uses[x]; --uses[y];
        erase(i);
        kill(x); if (y != x) kill(y);
    }
    void copy(const State& s) {
        const int t = (std::max(top, s.top) + 7) & ~7;
        std::memcpy(val, s.val, t * 8); std::memcpy(dbl, s.dbl, t * 8); std::memcpy(inv, s.inv, t * 8);
        top = s.top; count = s.count; len = s.len;
        std::memcpy(a, s.a, t * 2); std::memcpy(b, s.b, t * 2); std::memcpy(uses, s.uses, t * 2);
        std::memcpy(ord, s.ord, len * 2);
        std::memcpy(op, s.op, t); std::memcpy(fixed, s.fixed, t);
        std::memcpy(slot, s.slot, sizeof slot);
    }
};

// Une façon d'écrire v avec w (case i du tableau) et y. Formes :
// 0: y+w  1: y-w  2: w-y  3: y*w  4: w/y  5: y/w
struct Hit { u64 y; short i; signed char form; };
constexpr int FORM_OP[6] = {0, 1, 1, 2, 3, 3};
constexpr bool Y_FIRST[6] = {true, true, false, true, false, true};

struct Node { u64 v; int op, x, y; };  // x, y : case >= 0, ou ~k pour le k-ième nœud du plan

struct Forge {
    const Puzzle& pz;
    Rng rng;
    const u64 limit;
    State cur, save, best;
    std::vector<uint16_t> near = std::vector<uint16_t>((1 << HBITS), 0);
    std::vector<uint32_t> nearBits = std::vector<uint32_t>((1 << (HBITS - 5)) + 1, 0);  // case de near non vide
    std::vector<uint32_t> twiceBits = nearBits;                                              // compteur >= 2
    std::vector<uint16_t> own = std::vector<uint16_t>(1 << VBITS, 0);                   // valeurs présentes seulement
    std::vector<uint32_t> ownBits = std::vector<uint32_t>((1 << (VBITS - 5)) + 1, 0);
    Lane pool, tmp;  // pool : copie dense des valeurs comptées dans near
    int npool = 0;
    int starts = 0, lower = 0, curPeak = 0, curCost = 0, bestCost = 1 << 20;
    alignas(64) unsigned char ok[MAXN];
    u64 clocks[8] = {};
    long tried[8] = {}, moved[8] = {}, gained[8] = {}, iters = 0;
    Hit hits[MAXN * 6 + 64], sub[MAXN * 6 + 64];

    static u64 cell(u64 v) { return v * PHI >> (64 - HBITS); }

    Forge(const Puzzle& p, u64 seed) : pz(p), rng{seed * PHI + 88172645463325252ull}, limit(p.limit) {
        std::memset((void*)&cur, 0, sizeof cur);
        std::memset((void*)&save, 0, sizeof save);
        std::memset((void*)&best, 0, sizeof best);
        std::memset((void*)&pool, 0, sizeof pool);
        std::memset((void*)&tmp, 0, sizeof tmp);
        for (u64 v : p.start) if (cur.find(v) < 0) addPool(v), cur.insert(v, 1);
        starts = cur.count;
        for (u64 t : p.targets) lower += cur.find(t) < 0;
    }

    // ---- table near ----
    void bump(u64 h, int d) {
        const uint16_t c = near[h] += d;
        const uint32_t m = 1u << (h & 31);
        if (c) nearBits[h >> 5] |= m; else nearBits[h >> 5] &= ~m;
        if (c > 1) twiceBits[h >> 5] |= m; else twiceBits[h >> 5] &= ~m;
    }
    bool isNear(u64 v) const { const u64 h = cell(v); return nearBits[h >> 5] >> (h & 31) & 1; }
    void tally(u64 v, int d) {  // paires (v, pool) et v lui-même
        bump(cell(v), d);
        const u64 o = v * PHI >> (64 - VBITS);
        const uint32_t om = 1u << (o & 31);
        if (own[o] += d) ownBits[o >> 5] |= om; else ownBits[o >> 5] &= ~om;
        if (2 * v <= limit) bump(cell(2 * v), d);
        u64 sq;
        if (!__builtin_mul_overflow(v, v, &sq) && sq <= limit) bump(cell(sq), d);
        const __m512i vv = _mm512_set1_epi64(v), lim = _mm512_set1_epi64(limit), phi = _mm512_set1_epi64(PHI);
        const __m512d dv = _mm512_set1_pd((double)v), iv = _mm512_set1_pd(1.0 / (double)v), dl = _mm512_set1_pd((double)limit * 1.0000001);
        alignas(64) u64 h[8];
        auto put = [&](__m512i y, unsigned m) {
            _mm512_store_si512(h, _mm512_srli_epi64(_mm512_mullo_epi64(y, phi), 64 - HBITS));
            for (; m; m &= m - 1) bump(h[__builtin_ctz(m)], d);
        };
        for (int k = 0; k < npool; k += 8) {
            unsigned all = npool - k >= 8 ? 255 : (1u << (npool - k)) - 1;
            const __m512i w = _mm512_load_si512(pool.val + k);
            const __m512d dw = _mm512_load_pd(pool.dbl + k), iw = _mm512_load_pd(pool.inv + k);
            const __m512i s = _mm512_add_epi64(vv, w);
            put(s, all & _mm512_cmple_epu64_mask(s, lim));
            const __m512i hi = _mm512_max_epu64(vv, w), lo = _mm512_min_epu64(vv, w);
            put(_mm512_sub_epi64(hi, lo), all);
            const __m512i pr = _mm512_mullo_epi64(vv, w);
            put(pr, all & _mm512_cmp_pd_mask(_mm512_mul_pd(dv, dw), dl, _CMP_LE_OQ) & _mm512_cmple_epu64_mask(pr, lim));
            __m512i q = divide(vv, dv, w, iw);
            unsigned m = all & _mm512_cmpeq_epu64_mask(_mm512_mullo_epi64(q, w), vv) & _mm512_cmpge_epu64_mask(vv, w);
            if (m) put(q, m);
            q = divide(w, dw, vv, iv);
            m = all & _mm512_cmpeq_epu64_mask(_mm512_mullo_epi64(q, vv), w) & _mm512_cmpgt_epu64_mask(w, vv);
            if (m) put(q, m);
        }
    }
    static __m512i divide(__m512i n, __m512d dn, __m512i d, __m512d id) {
        __m512i q = _mm512_cvtpd_epu64(_mm512_mul_pd(dn, id));
        const __m512i r = _mm512_sub_epi64(n, _mm512_mullo_epi64(q, d));
        return _mm512_add_epi64(q, _mm512_cvtpd_epi64(_mm512_mul_pd(_mm512_cvtepi64_pd(r), id)));
    }
    void addPool(u64 v) { tally(v, +1); pool.set(npool++, v); }
    void dropPool(u64 v) {
        int i = 0;
        while (pool.val[i] != v) ++i;
        pool.set(i, pool.val[npool - 1]);
        --npool;
        tally(v, -1);
    }

    // ---- énumération des opérandes manquants ----
    // Écrit dans out les y tels que v = f(y, w). all = 0 : y présent ou à une instruction,
    // 1 : tous, 2 : y présent (à quelques faux positifs près dans les cas 0, 2 et 3).
    // 3 : comme 0 quand v est présent. La paire (v, w) compte elle-même pour y = v ∘ w :
    // il faut donc un deuxième passage pour que y soit accessible sans v.
    template <int all> int split(u64 v, const Lane& s, int n, const unsigned char* good, Hit* out) {
        const __m512i vv = _mm512_set1_epi64(v), lim = _mm512_set1_epi64(limit), phi = _mm512_set1_epi64(PHI), one = _mm512_set1_epi64(1);
        const __m512d dv = _mm512_set1_pd((double)v), iv = _mm512_set1_pd(1.0 / (double)v), dl = _mm512_set1_pd((double)limit * 1.0000001);
        int cnt = 0;
        alignas(64) u64 ys[8];
        for (int k = 0; k < n; k += 8) {
            const unsigned g = _mm_movepi8_mask(_mm_loadl_epi64((const __m128i*)(good + k))) & 255;
            if (!g) continue;
            const __m512i w = _mm512_load_si512(s.val + k);
            const __m512d dw = _mm512_load_pd(s.dbl + k), iw = _mm512_load_pd(s.inv + k);
            auto emit = [&](__m512i y, unsigned m, int form) {
                if (!m) return;
                if (all != 1) {
                    const __m512i h = _mm512_srli_epi64(_mm512_mullo_epi64(y, phi), 64 - (all == 2 ? VBITS : HBITS));
                    const __m256i c = _mm512_i64gather_epi32(_mm512_srli_epi64(h, 5), all == 0 ? nearBits.data() : all == 3 ? twiceBits.data() : ownBits.data(), 4);
                    const __m256i b = _mm256_sllv_epi32(_mm256_set1_epi32(1), _mm256_and_si256(_mm512_cvtepi64_epi32(h), _mm256_set1_epi32(31)));
                    m &= _mm256_test_epi32_mask(c, b);
                    if (!m) return;
                }
                _mm512_store_si512(ys, y);
                for (; m; m &= m - 1) { const int j = __builtin_ctz(m); out[cnt++] = {ys[j], (short)(k + j), (signed char)form}; }
            };
            const unsigned lt = g & _mm512_cmplt_epu64_mask(w, vv), gt = g & _mm512_cmpgt_epu64_mask(w, vv);
            emit(_mm512_sub_epi64(vv, w), lt, 0);
            const __m512i sum = _mm512_add_epi64(vv, w);
            emit(sum, g & _mm512_cmple_epu64_mask(sum, lim), 1);
            emit(_mm512_sub_epi64(w, vv), gt, 2);
            const unsigned big = _mm512_cmpgt_epu64_mask(w, one);
            const __m512i q = divide(vv, dv, w, iw);
            emit(q, (g & ~gt) & big & _mm512_cmpeq_epu64_mask(_mm512_mullo_epi64(q, w), vv), 3);
            if (gt && v > 1) {
                const __m512i q2 = divide(w, dw, vv, iv);
                emit(q2, gt & _mm512_cmpeq_epu64_mask(_mm512_mullo_epi64(q2, vv), w), 4);
            }
            const __m512i pr = _mm512_mullo_epi64(vv, w);
            emit(pr, g & big & _mm512_cmp_pd_mask(_mm512_mul_pd(dv, dw), dl, _CMP_LE_OQ) & _mm512_cmple_epu64_mask(pr, lim), 5);
        }
        return cnt;
    }

    static Node node(u64 v, const Hit& h, int y, int w) {
        return Y_FIRST[h.form] ? Node{v, FORM_OP[h.form], y, w} : Node{v, FORM_OP[h.form], w, y};
    }
    // Recette de v avec des valeurs autorisées, tirée au hasard ; ox, oy : recette à éviter.
    bool direct(const State& s, u64 v, Node& out, int ox = -1, int oy = -1) {
        static thread_local Hit h[MAXN * 6 + 64];
        const int n = split<2>(v, s, s.top, ok, h);
        int c = 0;
        for (int k = 0; k < n; ++k) {
            const int j = s.find(h[k].y);
            if (j < 0 || !ok[j]) continue;
            if ((j == ox && h[k].i == oy) || (j == oy && h[k].i == ox)) continue;
            if (rng.below(++c) == 0) out = node(v, h[k], j, h[k].i);
        }
        return c > 0;
    }

    // ok = 0xff pour les cases utilisables dans une recette de v (ni v ni ses descendants).
    void allow(const State& s, int v) {
        for (int i = 0; i < s.top; ++i) ok[i] = s.val[i] ? 0xff : 0;
        std::memset(ok + s.top, 0, 8);
        if (v < 0) return;
        ok[v] = 0;
        if (!s.uses[v]) return;
        int k = 0;
        while (s.ord[k] != v) ++k;
        for (++k; k < s.len; ++k) { const int i = s.ord[k]; ok[i] = ok[s.a[i]] & ok[s.b[i]]; }
    }

    // ---- plans : quelques valeurs nouvelles, puis la nouvelle recette de v ----
    Node plan[8];
    int np = 0;
    int allowed = 9;      // valeurs nouvelles permises au plus
    double budget = 1e9;  // hausse de coût permise

    int garbage(State& s, int v) {  // valeurs libérées si v prend le plan (s est rétabli)
        static thread_local short lg[MAXN * 2 + 32];
        int n = 0, freed = 0;
        for (int k = 0; k < np; ++k) { if (plan[k].x >= 0) ++s.uses[plan[k].x]; if (plan[k].y >= 0) ++s.uses[plan[k].y]; }
        auto drop = [&](auto&& self, int x) -> void {
            lg[n++] = x;
            if (--s.uses[x] || s.fixed[x]) return;
            ++freed;
            self(self, s.a[x]); self(self, s.b[x]);
        };
        drop(drop, s.a[v]); drop(drop, s.b[v]);
        while (n) ++s.uses[lg[--n]];
        for (int k = 0; k < np; ++k) { if (plan[k].x >= 0) --s.uses[plan[k].x]; if (plan[k].y >= 0) --s.uses[plan[k].y]; }
        return freed;
    }
    void apply(State& s, int v) {
        int at[8];
        for (int k = 0; k + 1 < np; ++k) at[k] = s.insert(plan[k].v, 0);
        auto ref = [&](int x) { return x >= 0 ? x : at[~x]; };
        for (int k = 0; k + 1 < np; ++k) s.link(at[k], plan[k].op, ref(plan[k].x), ref(plan[k].y));
        const int x = s.a[v], y = s.b[v];
        s.link(v, plan[np - 1].op, ref(plan[np - 1].x), ref(plan[np - 1].y));
        --s.uses[x]; --s.uses[y];
        s.kill(x); if (y != x) s.kill(y);
        reorder(s);
    }
    static void pull(State& s, int i, char* done) {
        done[i] = 1;
        if (!done[s.a[i]]) pull(s, s.a[i], done);
        if (!done[s.b[i]]) pull(s, s.b[i], done);
        s.ord[s.len++] = i;
    }
    // Ordre topologique le plus proche de l'ancien.
    void reorder(State& s) {
        static thread_local short old[MAXN];
        char done[MAXN];
        for (int i = 0; i < s.top; ++i) done[i] = s.fixed[i] == 1;
        const int n = s.len;
        std::memcpy(old, s.ord, n * 2);
        s.len = 0;
        for (int k = 0; k < n; ++k) {
            const int i = old[k];
            if (i < s.top && s.val[i] && !done[i]) pull(s, i, done);
        }
    }

    // Trouve un plan pour v. type : 1 = au plus une valeur nouvelle, 2 = chaîne de deux,
    // 3 = deux valeurs nouvelles combinées, 5 = v = x*y ± r avec trois valeurs nouvelles.
    bool search(State& s, int v, int type) {
        const u64 t = s.val[v];
        np = 0;
        if (type == 1) {
            const bool fresh = allowed >= 1;
            const int n = fresh ? split<3>(t, s, s.top, ok, hits) : split<2>(t, s, s.top, ok, hits);
            int m = 0, tie = 0, low = 1 << 20;
            Node pick{};
            for (int k = 0; k < n; ++k) {
                const int j = s.find(hits[k].y);
                if (j < 0) { hits[m++] = hits[k]; continue; }
                if (!ok[j]) continue;
                if ((j == s.a[v] && hits[k].i == s.b[v]) || (j == s.b[v] && hits[k].i == s.a[v])) continue;
                plan[0] = node(t, hits[k], j, hits[k].i); np = 1;
                const int d = -garbage(s, v);
                if (d < low) low = d, tie = 0;
                if (d == low && rng.below(++tie) == 0) pick = plan[0];
            }
            if (!fresh) m = 0;
            if (tie && (low < 0 || m == 0 || rng.below(2))) { plan[0] = pick; np = 1; return true; }
            for (int c = 0; c < 6 && m; ++c) {
                const int k = rng.below(m);
                const Hit h = hits[k]; hits[k] = hits[--m];
                if (h.y == t) continue;
                plan[0] = node(t, h, h.i, h.i); np = 1;  // seul h.i est sûr d'être gardé
                if (1 - garbage(s, v) > budget) continue;
                if (!direct(s, h.y, plan[0])) continue;
                plan[1] = node(t, h, ~0, h.i); np = 2;
                if (1 - garbage(s, v) > budget) continue;
                return true;
            }
            return false;
        }
        if (type == 2) {
            const int n = split<1>(t, s, s.top, ok, hits);
            if (!n) return false;
            for (int c = 0; c < 24; ++c) {
                const Hit h = hits[rng.below(n)];
                if (h.y == t || s.find(h.y) >= 0) continue;
                const int m = split<0>(h.y, s, s.top, ok, sub);
                for (int e = 0; e < 2 && m; ++e) {
                    const Hit g = sub[rng.below(m)];
                    if (g.y == t || g.y == h.y || s.find(g.y) >= 0) continue;
                    if (!direct(s, g.y, plan[0])) continue;
                    plan[1] = node(h.y, g, ~0, g.i);
                    plan[2] = node(t, h, ~1, h.i); np = 3;
                    return true;
                }
            }
            return false;
        }
        // type 3 : x = c op d pour un c tiré au hasard et tous les d.
        for (int tries = 0; tries < 4; ++tries) {
            int c;
            do c = rng.below(s.top); while (!ok[c]);
            static thread_local short from[MAXN]; static thread_local signed char how[MAXN];
            static thread_local unsigned char good[MAXN + 8];
            int n = 0;
            const u64 cv = s.val[c];
            const int o = rng.below(3);
            for (int d = 0; d < s.top; ++d) {
                if (!ok[d]) continue;
                u64 x;
                if (o == 0) { x = cv + s.val[d]; if (x > limit) continue; }
                else if (o == 1) { if (cv == s.val[d]) continue; x = cv > s.val[d] ? cv - s.val[d] : s.val[d] - cv; }
                else if (__builtin_mul_overflow(cv, s.val[d], &x) || x > limit) continue;
                tmp.set(n, x); from[n] = d; how[n] = o; good[n] = 0xff; ++n;
            }
            std::memset(good + n, 0, 8);
            const int m = split<0>(t, tmp, n, good, hits);
            for (int e = 0; e < 3 && m; ++e) {
                const Hit h = hits[rng.below(m)];
                const u64 x = tmp.val[h.i];
                if (x == t || h.y == t || s.find(x) >= 0) continue;
                const int d = from[h.i];
                plan[0] = how[h.i] == 1 && s.val[d] > cv ? Node{x, 1, d, c} : Node{x, how[h.i], c, d};
                if (h.y == x) { plan[1] = node(t, h, ~0, ~0); np = 2; return true; }
                const int j = s.find(h.y);
                if (j >= 0) { if (!ok[j]) continue; plan[1] = node(t, h, j, ~0); np = 2; return true; }
                if (!direct(s, h.y, plan[1])) continue;
                plan[2] = node(t, h, ~1, ~0); np = 3;
                return true;
            }
        }
        return false;
    }

    // ---- registres ----
    int last[MAXN];
    int spill = 0, curSpill = 0;  // somme des dépassements de 48 le long du programme
    int peak(const State& s) {
        for (int i = 0; i < s.top; ++i) last[i] = -1;
        for (int k = 0; k < s.len; ++k) last[s.a[s.ord[k]]] = last[s.b[s.ord[k]]] = k;
        int live = 0, most = 0;
        spill = 0;
        for (int i = 0; i < s.top; ++i) live += s.val[i] && s.fixed[i] == 1 && last[i] >= 0;
        for (int k = 0; k < s.len; ++k) {
            const int i = s.ord[k], x = s.a[i], y = s.b[i];
            live += 1 - (last[x] == k) - (y != x && last[y] == k);
            most = std::max(most, live);
            spill += std::max(0, live - REGS);
            live -= last[i] < 0;
        }
        return most;
    }
    void sweep(State& s, bool forward) {  // échanges de voisins qui réduisent les valeurs vivantes
        const int n = s.len;
        for (int t = 0; t + 1 < n; ++t) {
            const int k = forward ? t : n - 2 - t, v = s.ord[k], w = s.ord[k + 1];
            const int va = s.a[v], vb = s.b[v], wa = s.a[w], wb = s.b[w];
            if (wa == v || wb == v) continue;
            const bool sa = wa == va || wa == vb, sb = wb == va || wb == vb;
            const int nv = (s.uses[v] > 0) - (last[va] == k) - (vb != va && last[vb] == k);
            const int nw = (s.uses[w] > 0) - (last[wa] == k + 1 && !sa) - (wb != wa && last[wb] == k + 1 && !sb);
            if (nw > nv || (nw == nv && (rng() >> 63))) continue;
            s.ord[k] = w; s.ord[k + 1] = v;
            if (last[va] == k) last[va] = k + 1;
            if (last[vb] == k) last[vb] = k + 1;
            if (last[wa] == k + 1 && !sa) last[wa] = k;
            if (last[wb] == k + 1 && !sb) last[wb] = k;
        }
    }
    int settle(State& s, int sweeps) {
        int p = peak(s);
        for (int i = 0; i < sweeps && p > REGS; ++i) {
            sweep(s, i & 1);
            if ((i & 1) || i + 1 == sweeps) p = peak(s);
        }
        return p;
    }
    u64 allClock = 1, deepClock = 0;
    double deepShare = 0.5; int deepWidth = 40, deepWide = 2, plantWidth = 200, plantWide = 10;
    double weight = 0.5;  // prix d'un registre de trop
    double penalty(int p, int sum) const { return p > REGS ? weight * (0.5 * (p - REGS) + 0.05 * sum) : 0; }

    // Un pas de recuit. cur est modifié sur place ; save permet de revenir en arrière.
    bool step(double temp) {
        ++iters;
        const int v = cur.ord[rng.below(cur.len)];
        const int r = rng.below(1000);
        int type = r < 700 ? 1 : r < 760 ? 2 : r < 820 ? 3 : 4;
        // Les reconstructions profondes reçoivent une part fixe du temps de calcul.
        const u64 t0 = __rdtsc();
        const bool deep = !growing && deepClock < deepShare * allClock;
        struct Tick { u64 t0; bool deep; u64 &all, &part; ~Tick() { const u64 d = __rdtsc() - t0; all += d; if (deep) part += d; } } tick{t0, deep, allClock, deepClock};
        if (deep) type = 5;
        if (type == 4 && (cur.fixed[v] || cur.uses[v] > 6)) type = 1;
        ++tried[type];
        struct Prof { u64 t0; u64& c; ~Prof() { c += __rdtsc() - t0; } } prof{__rdtsc(), clocks[type]};
        const double room = -std::log(rng.unit() + 1e-300) * temp;
        const double before = curCost + penalty(curPeak, curSpill);
        if (type == 5) {
            if (!replant(v, deepWidth, deepWide, room, before)) return false;
        } else if (type != 4) {
            np = 0;
            budget = room + before - curCost;
            allowed = (int)std::floor(std::min(8.0, budget + garbage(cur, v)));
            if (allowed < 0) return false;
            if (allowed < 2) type = 1;
            allow(cur, v);
            if (!search(cur, v, type)) return false;
            const int delta = np - 1 - garbage(cur, v);
            if (curCost + delta - before > room) return false;
            save.copy(cur);
            apply(cur, v);
        } else {
            // v disparaît : chaque utilisatrice trouve une autre recette.
            const u64 gone = cur.val[v];
            budget = 1e9; allowed = 9;
            save.copy(cur);
            bool good = true;
            for (int guard = 0; good && cur.val[v] == gone && cur.uses[v] > 0; ++guard) {
                int u = -1;
                for (int k = cur.len - 1; k >= 0 && u < 0; --k) if (cur.a[cur.ord[k]] == v || cur.b[cur.ord[k]] == v) u = cur.ord[k];
                allow(cur, u);
                ok[v] = 0;
                good = guard < 8 && search(cur, u, rng.below(12) ? 1 : 3);
                for (int k = 0; good && k + 1 < np; ++k) good = plan[k].v != gone;
                if (good) apply(cur, u);
            }
            if (!good || cur.count - starts - before > room) { cur.copy(save); return false; }
        }
        const int cost = cur.count - starts;
        int p = peak(cur);
        if (p > REGS && (p > curPeak || rng.below(8) == 0)) p = settle(cur, 6);
        if (cost + penalty(p, spill) - before > room) { cur.copy(save); return false; }
        ++moved[type];
        if (cost < curCost) ++gained[type];
        syncPool(save);
        curCost = cost; curPeak = p; curSpill = spill;
        if (cost < bestCost && !growing) {
            if (curPeak > REGS) { curPeak = settle(cur, 100); curSpill = spill; }
            if (curPeak <= REGS) { best.copy(cur); bestCost = cost; }
        }
        return true;
    }

    // ---- construction ----
    int add(u64 v, int op, int x, int y) {
        const int i = cur.insert(v, 0);
        cur.link(i, op, x, y);
        cur.ord[cur.len++] = i;
        ok[i] = 0xff;
        addPool(v);
        return i;
    }
    static double bits(u64 v) { return v ? 64 - __builtin_clzll(v) : 0; }

    // ---- recherche profonde d'une valeur ----
    // On part de v et on remonte : un « reste » de niveau c donne v en c instructions une
    // fois produit. On garde les `width` plus petits restes de chaque niveau et on s'arrête
    // quand un reste est à une ou plusieurs instructions connues des valeurs présentes.
    struct Atom { u64 v; short i, j; signed char op; };     // valeur à une instruction
    struct Rest { u64 v; int parent, x, y; signed char kind, form; };
    // kind : 0 parent = f(v, w)   1 parent = x*y ± v   2 parent = v*m ± r
    // Références x, y : case >= 0, ou ~k pour atoms[k].
    struct End { int rest, x, y; signed char op; int cost; };
    std::vector<Atom> atoms;
    std::vector<u64> atomVal;
    std::vector<std::pair<u64, short>> plain;
    std::vector<Rest> rests;
    std::vector<std::pair<float, int>> level[40];
    std::vector<End> ends;
    float bar[40];
    int endBest = 0, slack = 0;

    void listAtoms() {
        atoms.clear(); plain.clear();
        for (int i = 0; i < cur.top; ++i) if (ok[i]) plain.push_back({cur.val[i], (short)i});
        std::sort(plain.begin(), plain.end());
        static thread_local std::vector<std::pair<u64, uint32_t>> key;
        key.clear();
        const int n = (int)plain.size();
        for (int p = 0; p < n; ++p) for (int q = 0; q <= p; ++q) {
            const u64 hi = plain[p].first, lo = plain[q].first;  // hi >= lo
            const uint32_t id = p << 12 | q << 2;
            if (hi + lo <= limit) key.push_back({hi + lo, id});
            if (hi > lo) key.push_back({hi - lo, id | 1});
            u64 r;
            if (lo > 1 && !__builtin_mul_overflow(hi, lo, &r) && r <= limit) key.push_back({r, id | 2});
            if (lo > 1 && (r = hi / lo) * lo == hi) key.push_back({r, id | 3});
        }
        std::sort(key.begin(), key.end());
        u64 prev = 0;
        for (auto& [v, id] : key) {
            if (v == prev || cur.find(v) >= 0) continue;
            prev = v;
            atoms.push_back({v, plain[id >> 12].second, plain[id >> 2 & 1023].second, (signed char)(id & 3)});
        }
        atomVal.resize(atoms.size());
        for (size_t k = 0; k < atoms.size(); ++k) atomVal[k] = atoms[k].v;
    }
    int refer(u64 y) {  // case, ~atome ou MAXN si introuvable
        const int j = cur.find(y);
        if (j >= 0) return ok[j] ? j : MAXN;
        const auto it = std::lower_bound(atomVal.begin(), atomVal.end(), y);
        return it != atomVal.end() && *it == y ? ~(int)(it - atomVal.begin()) : MAXN;
    }
    static int fee(int ref) { return ref < 0; }
    void finish(int rest, int op, int x, int y, int cost) {
        if (cost > endBest + slack) return;
        if (cost < endBest) endBest = cost;
        if (ends.size() < 4000) ends.push_back({rest, x, y, (signed char)op, cost});
        else if (cost < ends[0].cost) ends[rng.below(4000)] = {rest, x, y, (signed char)op, cost};
    }
    void push(int c, size_t width, u64 v, int parent, int kind, int form, int x, int y) {
        if (c >= 38 || c + 1 > endBest + slack) return;
        const float k = (float)v * (0.8f + 0.4f * (float)((rng() >> 40) * 0x1p-24));
        if (k >= bar[c]) return;
        auto& L = level[c];
        L.push_back({k, (int)rests.size()});
        rests.push_back({v, parent, x, y, (signed char)kind, (signed char)form});
        if (L.size() >= 4 * width) {
            std::nth_element(L.begin(), L.begin() + 2 * width, L.end());
            L.resize(2 * width);
            bar[c] = std::max_element(L.begin(), L.end())->first;
        }
    }
    // v = x*y ± reste, x et y donnés par référence
    void product(int c, size_t width, u64 v, int k, u64 xv, int x, u64 yv, int y) {
        u64 p;
        if (__builtin_mul_overflow(xv, yv, &p) || p > limit) return;
        const int cost = c + 2 + fee(x) + fee(y);
        if (p == v) { finish(k, 2, x, y, cost - 1); return; }
        const u64 r = p > v ? p - v : v - p;
        if (r == v) return;
        push(cost, width, r, k, 1, p > v, x, y);
        if (isNear(r)) {  // le reste est déjà là, ou à une instruction
            const int z = refer(r);
            if (z != MAXN && cost + fee(z) <= endBest + slack) {
                finish(k, 4, (int)rests.size(), z, cost + fee(z));
                rests.push_back({r, k, x, y, 1, (signed char)(p > v)});
            }
        }
    }
    // Remplit ends avec des recettes de v ; ok doit être à jour. Renvoie le meilleur coût.
    int dig(u64 v, size_t width, size_t wide, int most, int slk) {
        rests.clear(); ends.clear();
        for (int c = 0; c < 40; ++c) level[c].clear(), bar[c] = 1e30f;
        endBest = most; slack = slk;
        static thread_local std::vector<Hit> all(MAXN * 6 + 64);
        const int np0 = (int)plain.size(), na = (int)atoms.size();
        level[0].push_back({0, 0});
        rests.push_back({v, -1, 0, 0, 0, 0});
        for (int c = 0; c < 38 && c + 1 <= endBest + slack; ++c) {
            auto& L = level[c];
            std::sort(L.begin(), L.end());
            u64 prev = 0; size_t used = 0;
            for (size_t e = 0; e < L.size() && used < width; ++e) {
                const int k = L[e].second;
                const u64 u = rests[k].v;
                if (u == prev) continue;
                prev = u; ++used;
                const int d = refer(u);
                if (d != MAXN && d >= 0) { finish(k, -1, d, d, c); continue; }
                if (d != MAXN) { const Atom& a = atoms[~d]; finish(k, a.op, a.i, a.j, c + 1); continue; }
                if (c + 2 > endBest + slack) continue;
                int n = split<0>(u, cur, cur.top, ok, hits);
                for (int h = 0; h < n; ++h) {
                    const int y = refer(hits[h].y);
                    if (y == MAXN) continue;
                    const int f = hits[h].form;
                    if (Y_FIRST[f]) finish(k, FORM_OP[f], y, hits[h].i, c + 1 + fee(y));
                    else finish(k, FORM_OP[f], hits[h].i, y, c + 1 + fee(y));
                }
                if (c + 3 > endBest + slack) continue;
                n = split<1>(u, cur, cur.top, ok, all.data());
                for (int h = 0; h < n; ++h) push(c + 1, width, all[h].y, k, 0, all[h].form, all[h].i, 0);
                // u = m*q ± r
                for (auto& [r, ri] : plain) for (int sg = 0; sg < 3; ++sg) {
                    u64 w;
                    if (sg == 0) { if (r >= u) continue; w = u - r; }
                    else if (sg == 1) { w = u + r; if (w > limit) continue; }
                    else { if (r <= u) continue; w = r - u; }
                    quotients(c + 2, width, w, k, sg, ri);
                }
                // u = x*y ± reste
                for (int p = np0 - 1; p >= 0; --p) {
                    const u64 x = plain[p].first;
                    if (x < 2 || x > u) continue;
                    const u64 q = u / x;
                    int j = (int)(std::lower_bound(plain.begin(), plain.begin() + p + 1, std::make_pair(q, (short)0)) - plain.begin());
                    for (int z = std::max(0, j - 1); z <= std::min(p, j); ++z) product(c, width, u, k, x, plain[p].second, plain[z].first, plain[z].second);
                    j = (int)(std::lower_bound(atomVal.begin(), atomVal.end(), q) - atomVal.begin());
                    for (int z = std::max(0, j - 2); z <= std::min(na - 1, j + 1); ++z) product(c, width, u, k, x, plain[p].second, atomVal[z], ~z);
                }
                if (used <= wide && c + 4 <= endBest + slack) {
                    int j = na - 1;
                    for (int p = 0; p < na; ++p) {
                        const u64 x = atomVal[p];
                        if (x < 2) continue;
                        const u64 q = u / x;
                        if (q < x) break;
                        while (j >= 0 && atomVal[j] > q) --j;
                        if (j >= 0) product(c, width, u, k, x, ~p, atomVal[j], ~j);
                        if (j + 1 < na) product(c, width, u, k, x, ~p, atomVal[j + 1], ~(j + 1));
                    }
                    pairs(c, u, k);
                }
            }
        }
        return ends.empty() ? 99 : endBest;
    }
    void quotients(int c, size_t width, u64 w, int k, int sg, int ri) {
        const __m512i vv = _mm512_set1_epi64(w), one = _mm512_set1_epi64(1);
        const __m512d dv = _mm512_set1_pd((double)w);
        alignas(64) u64 qs[8];
        for (int i = 0; i < cur.top; i += 8) {
            const unsigned g = _mm_movepi8_mask(_mm_loadl_epi64((const __m128i*)(ok + i))) & 255;
            const __m512i m = _mm512_load_si512(cur.val + i);
            const __m512i q = divide(vv, dv, m, _mm512_load_pd(cur.inv + i));
            unsigned h = g & _mm512_cmpgt_epu64_mask(m, one) & _mm512_cmpge_epu64_mask(vv, m) & _mm512_cmpeq_epu64_mask(_mm512_mullo_epi64(q, m), vv);
            if (!h) continue;
            _mm512_store_si512(qs, q);
            for (; h; h &= h - 1) { const int b = __builtin_ctz(h); push(c, width, qs[b], k, 2, sg, i + b, ri); }
        }
    }
    // u = a ∘ b, a et b tous deux à une instruction
    void pairs(int c, u64 u, int k) {
        const int na = (int)atoms.size();
        for (int p = 0; p < na; ++p) {
            const u64 x = atomVal[p];
            auto test = [&](u64 y, int op, bool first) {  // first : x est le premier opérande
                if (!isNear(y) || cur.find(y) >= 0) return;
                const int r = refer(y);
                if (r != MAXN) finish(k, op, first ? ~p : r, first ? r : ~p, c + 3);
            };
            if (x < u) { test(u - x, 0, true); if (x > 1) { const u64 q = u / x; if (q * x == u) test(q, 2, true); } }
            else if (x > u) test(x - u, 1, true);
            if (u + x <= limit) test(u + x, 1, false);
        }
    }

    // Donne à la case `root` (sans recette) la recette décrite par e. Faux si impossible.
    int root = -1;
    int make(u64 v, int op, int x, int y) {
        if (x < 0 || y < 0) return -1;
        if (v == cur.val[root]) {
            if (cur.a[root] >= 0) return -1;
            cur.link(root, op, x, y);
            return root;
        }
        const int j = cur.find(v);
        if (j >= 0) return ok[j] ? j : -1;
        const int i = cur.insert(v, 0);
        cur.link(i, op, x, y);
        ok[i] = 0xff;
        return i;
    }
    int solid(int ref) {
        if (ref >= 0) return ref;
        const Atom a = atoms[~ref];
        return make(a.v, a.op, a.i, a.j);
    }
    bool realise(End e) {
        int k = e.rest, at;
        if (e.op >= 4) {  // le reste numéro e.x est directement la référence e.y
            k = e.x; at = solid(e.y);
        } else if (e.op < 0) {
            at = e.x;
        } else {
            const int x = solid(e.x), y = solid(e.y);
            at = make(rests[k].v, e.op, x, y);
        }
        while (at >= 0 && rests[k].parent >= 0) {
            const Rest r = rests[k];
            const u64 up = rests[r.parent].v, v = r.v;
            if (r.kind == 0) {
                at = Y_FIRST[r.form] ? make(up, FORM_OP[r.form], at, r.x) : make(up, FORM_OP[r.form], r.x, at);
            } else if (r.kind == 1) {
                const int x = solid(r.x), y = solid(r.y);
                if (x < 0 || y < 0) return false;
                const int p = make(cur.val[x] * cur.val[y], 2, x, y);
                at = make(up, r.form ? 1 : 0, p, at);
            } else {
                const int p = make(v * cur.val[r.x], 2, at, r.x);
                at = r.form == 0 ? make(up, 0, p, r.y) : r.form == 1 ? make(up, 1, p, r.y) : make(up, 1, r.y, p);
            }
            k = r.parent;
        }
        return at == root && cur.a[root] >= 0;
    }
    // Valeurs nouvelles qu'apporterait la recette e (sans rien modifier).
    int trace(const End& e, u64* out) {
        int n = 0;
        auto put = [&](u64 v) {
            if (v == rests[0].v || cur.find(v) >= 0) return;
            for (int i = 0; i < n; ++i) if (out[i] == v) return;
            if (n < 60) out[n++] = v;
        };
        auto ref = [&](int x) { if (x < 0) put(atomVal[~x]); return x < 0 ? atomVal[~x] : cur.val[x]; };
        int k = e.rest;
        if (e.op >= 4) k = e.x, ref(e.y);
        else if (e.op >= 0) ref(e.x), ref(e.y);
        for (; k > 0; k = rests[k].parent) {
            const Rest& r = rests[k];
            put(r.v);
            if (r.kind == 1) put(ref(r.x) * ref(r.y));
            else if (r.kind == 2) put(r.v * cur.val[r.x]);
        }
        return n;
    }
    // Bénéfice cumulé : ce que les autres valeurs présentes gagneraient à être refaites
    // avec une des valeurs u (z = u ∘ w pour w et z présents). save donne les libérations.
    int worth[MAXN], seen[MAXN], stamp = 0;
    std::vector<int> fans;
    void weigh(int skip) {
        np = 0;
        for (int i = 0; i < cur.top; ++i) { seen[i] = 0; worth[i] = cur.val[i] && cur.fixed[i] != 1 && i != skip ? garbage(cur, i) : 0; }
        stamp = 0;
    }
    int bonus(const u64* u, int n, int skip) {
        ++stamp; fans.clear();
        int sum = 0;
        const __m512i phi = _mm512_set1_epi64(PHI);
        alignas(64) u64 zs[8];
        for (int k = 0; k < n; ++k) {
            const __m512i vv = _mm512_set1_epi64(u[k]);
            const __m512d dv = _mm512_set1_pd((double)u[k]), iv = _mm512_set1_pd(1.0 / (double)u[k]);
            for (int i = 0; i < cur.top; i += 8) {
                const __m512i w = _mm512_load_si512(cur.val + i);
                const unsigned g = _mm512_test_epi64_mask(w, w);
                auto look = [&](__m512i z, unsigned m) {
                    if (!m) return;
                    const __m512i h = _mm512_srli_epi64(_mm512_mullo_epi64(z, phi), 64 - VBITS);
                    const __m256i c = _mm512_i64gather_epi32(_mm512_srli_epi64(h, 5), ownBits.data(), 4);
                    m &= _mm256_test_epi32_mask(c, _mm256_sllv_epi32(_mm256_set1_epi32(1), _mm256_and_si256(_mm512_cvtepi64_epi32(h), _mm256_set1_epi32(31))));
                    if (!m) return;
                    _mm512_store_si512(zs, z);
                    for (; m; m &= m - 1) {
                        const int j = cur.find(zs[__builtin_ctz(m)]);
                        if (j < 0 || j == skip || !worth[j] || seen[j] == stamp) continue;
                        seen[j] = stamp; sum += worth[j]; fans.push_back(j);
                    }
                };
                const __m512i hi = _mm512_max_epu64(vv, w), lo = _mm512_min_epu64(vv, w);
                look(_mm512_add_epi64(vv, w), g);
                look(_mm512_sub_epi64(hi, lo), g & _mm512_cmpneq_epu64_mask(vv, w));
                look(_mm512_mullo_epi64(vv, w), g & _mm512_cmp_pd_mask(_mm512_mul_pd(dv, _mm512_load_pd(cur.dbl + i)), _mm512_set1_pd(2e18), _CMP_LE_OQ));
                const __m512i q = divide(vv, dv, w, _mm512_load_pd(cur.inv + i));
                look(q, g & _mm512_cmpge_epu64_mask(vv, w) & _mm512_cmpeq_epu64_mask(_mm512_mullo_epi64(q, w), vv));
                const __m512i q2 = divide(w, _mm512_load_pd(cur.dbl + i), vv, iv);
                look(q2, g & _mm512_cmpgt_epu64_mask(w, vv) & _mm512_cmpeq_epu64_mask(_mm512_mullo_epi64(q2, vv), w));
            }
        }
        return sum;
    }
    // Refait les valeurs z données si cela libère quelque chose.
    int polish(std::vector<int> list) {
        int won = 0;
        std::vector<u64> vals;
        for (int z : list) vals.push_back(cur.val[z]);
        budget = -1; allowed = 0;
        for (u64 x : vals) {
            const int z = x ? cur.find(x) : -1;
            if (z < 0 || cur.a[z] < 0) continue;
            np = 0;
            if (!garbage(cur, z)) continue;
            allow(cur, z);
            if (!search(cur, z, 1)) continue;
            const int g = garbage(cur, z);
            if (g > 0) { apply(cur, z); won += g; }
        }
        return won;
    }
    void syncPool(const State& was) {  // near et pool suivent le passage de was à cur
        for (int i = 0; i < was.top; ++i) if (was.val[i] && (i >= cur.top || cur.val[i] != was.val[i])) if (cur.find(was.val[i]) < 0) dropPool(was.val[i]);
        for (int i = 0; i < cur.top; ++i) if (cur.val[i] && (i >= was.top || cur.val[i] != was.val[i])) if (was.find(cur.val[i]) < 0) addPool(cur.val[i]);
    }

    // Interdit les valeurs qu'on ne peut plus garder en vie jusqu'à la fin du programme :
    // une période à 48 valeurs vivantes ou presque suit leur dernier usage.
    bool tight = false;
    void reachable() {
        peak(cur);
        int live = 0, wall = -1;  // wall : dernière position saturée
        for (int i = 0; i < cur.top; ++i) live += cur.val[i] && cur.fixed[i] == 1 && last[i] >= 0;
        for (int k = 0; k < cur.len; ++k) {
            const int i = cur.ord[k], x = cur.a[i], y = cur.b[i];
            live += 1 - (last[x] == k) - (y != x && last[y] == k);
            if (live >= REGS - 2) wall = k;
            live -= last[i] < 0;
            if (last[i] < 0) last[i] = k;
        }
        for (int i = 0; i < cur.top; ++i) if (last[i] < wall) ok[i] = 0;
    }

    // Ajoute la cible t au graphe avec la recherche profonde.
    bool plant(u64 t, size_t width, size_t wide) {
        const int j = cur.find(t);
        if (j >= 0) { if (!cur.fixed[j]) cur.fixed[j] = 2; return true; }
        allow(cur, -1);
        if (tight) reachable();
        listAtoms();
        dig(t, width, wide, 30, 0);
        static thread_local State was;
        was.copy(cur);
        for (int tries = 0; tries < 20; ++tries) {
            int n = 0; End e{};
            for (const End& x : ends) if (x.cost == endBest && rng.below(++n) == 0) e = x;
            if (!n) return false;
            root = cur.insert(t, 2);
            ok[root] = 0;
            cur.ord[cur.len++] = root;
            if (realise(e)) { reorder(cur); syncPool(was); return true; }
            cur.copy(was);
            allow(cur, -1);
            if (tight) reachable();
        }
        return false;
    }
    // Refait la valeur v (et ce qui ne sert qu'à elle) avec la recherche profonde.
    bool replant(int v, size_t width, size_t wide, double room, double before) {
        save.copy(cur);
        const int x = cur.a[v], y = cur.b[v];
        --cur.uses[x]; --cur.uses[y];
        cur.a[v] = cur.b[v] = -1;
        cur.kill(x); if (y != x) cur.kill(y);
        const int freed = save.count - cur.count;
        auto undo = [&] { cur.copy(save); return false; };
        // descendants de v interdits
        for (int i = 0; i < cur.top; ++i) ok[i] = cur.val[i] ? 0xff : 0;
        std::memset(ok + cur.top, 0, 8);
        ok[v] = 0;
        for (int k = 0; k < save.len; ++k) { const int i = save.ord[k]; if (i < cur.top && cur.val[i] && i != v) ok[i] = ok[cur.a[i]] & ok[cur.b[i]]; }
        const int most = freed + 1 + (int)std::floor(room + before - curCost + 1e-9);
        if (most + extra < 1) return undo();
        listAtoms();
        if (dig(cur.val[v], width, wide, most + extra, extra) > most + extra) return undo();
        // Parmi les recettes trouvées, celle dont les valeurs servent le plus aux autres.
        weigh(v);
        const int total = (int)ends.size();
        double low = 1e9; End e{}; std::vector<int> help;
        for (int c = 0; c < std::min(total, looks); ++c) {
            const int k = c + rng.below(total - c);
            std::swap(ends[c], ends[k]);
            if (ends[c].cost > endBest + slack) continue;
            u64 u[64];
            const int n = trace(ends[c], u);
            const double p = ends[c].cost - bonus(u, n, v) + rng.unit() * 0.9;
            if (p < low) low = p, e = ends[c], help = fans;
        }
        if (low - 0.9 > most) return undo();
        root = v;
        if (low > 1e8 || !realise(e)) return undo();
        reorder(cur);
        if (!help.empty()) { fansSeen += help.size(); fansWon += polish(help); }
        return true;
    }
    int extra = 0, looks = 30;
    long fansSeen = 0, fansWon = 0;

    void prune() {  // retire les valeurs inutiles et remet l'état en ordre
        save.copy(cur);
        for (int k = cur.len - 1; k >= 0; --k) if (cur.ord[k] < cur.top) cur.kill(cur.ord[k]);
        for (int i = 0; i < save.top; ++i) if (save.val[i] && cur.find(save.val[i]) < 0) dropPool(save.val[i]);
        reorder(cur);
        curPeak = settle(cur, 100);
        curSpill = spill;
        curCost = cur.count - starts;
    }
    bool growing = false;
    int grow = 3000; double growTemp = 0.25;
    void seed(u64 t) {  // plante t, en enrichissant la réserve si elle est trop pauvre
        for (int help = 0; help < 6 && !plant(t, plantWidth, plantWide); ++help) {  // réserve trop pauvre
            allow(cur, -1);
            const int one = cur.find(1);
            if (one < 0) { const int s0 = cur.find(pz.start[0]); add(1, 3, s0, s0); continue; }
            u64 big = 1;
            while (cur.find(big + 1) >= 0) ++big;
            add(big + 1, 0, cur.find(big), one);
        }
    }
    void construct() {
        growing = true;
        // Les pivots d'abord, tenus en vie comme des cibles jusqu'à la fin de la construction.
        std::vector<u64> held;
        if (!pz.pivots.empty()) held = pz.pivots[rng.below((int)pz.pivots.size())];
        std::sort(held.begin(), held.end());
        for (u64 h : held) seed(h);
        std::vector<std::pair<double, u64>> order;
        for (u64 t : pz.targets) order.push_back({bits(t) + 4 * rng.unit(), t});
        std::sort(order.begin(), order.end());
        for (auto& [k, t] : order) {
            seed(t);
            if (cur.find(t) < 0) { std::cerr << pz.id << " : cible impossible\n"; return; }
            curPeak = settle(cur, 20);
            curSpill = spill;
            curCost = cur.count - starts;
            for (int n = 0; n < grow; ++n) step(growTemp);
        }
        for (u64 h : held) {
            const int j = cur.find(h);
            if (j >= 0 && cur.fixed[j] == 2 && !std::count(pz.targets.begin(), pz.targets.end(), h)) cur.fixed[j] = 0;
        }
        prune();
        growing = false;
    }
    void load() {
        std::vector<u64> reg(REGS, 0);
        std::copy(pz.start.begin(), pz.start.end(), reg.begin());
        for (const Instr& i : pz.prog) {
            const int o = i.op == '+' ? 0 : i.op == '-' ? 1 : i.op == '*' ? 2 : 3;
            const u64 x = reg[i.i], y = reg[i.j];
            u64 v; calc(o, x, y, limit, v);
            reg[i.d] = v;
            if (cur.find(v) < 0) add(v, o, cur.find(x), cur.find(y));
        }
        for (u64 t : pz.targets) { const int j = cur.find(t); if (!cur.fixed[j]) cur.fixed[j] = 2; }
    }
    void begin(bool scratch, bool careful) {
        tight = careful;
        if (scratch) construct(); else load();
        prune();
        if (curPeak <= REGS) { best.copy(cur); bestCost = curCost; }
    }

    std::vector<Instr> program() {
        std::vector<Instr> out;
        if (bestCost >= 1 << 20) return out;
        const State& s = best;
        peak(s);
        std::vector<int> where(MAXN, -1), freeRegs;
        std::vector<char> busy(REGS, 0);
        for (size_t r = 0; r < pz.start.size(); ++r) {
            const int i = s.find(pz.start[r]);
            if (where[i] < 0 && last[i] >= 0) { where[i] = (int)r; busy[r] = 1; }
        }
        for (int r = REGS - 1; r >= 0; --r) if (!busy[r]) freeRegs.push_back(r);
        for (int k = 0; k < s.len; ++k) {
            const int i = s.ord[k], x = s.a[i], y = s.b[i], rx = where[x], ry = where[y];
            if (last[x] == k) freeRegs.push_back(rx);
            if (y != x && last[y] == k) freeRegs.push_back(ry);
            out.push_back({OPC[(int)s.op[i]], rx, ry, freeRegs.back()});
            if (last[i] >= 0) { where[i] = freeRegs.back(); freeRegs.pop_back(); }
        }
        return out;
    }
};

int main(int argc, char** argv) {
    const double seconds = argc > 1 ? std::atof(argv[1]) : 10;
    const u64 seed = argc > 2 ? std::atoll(argv[2]) : 1;
    const int threads = argc > 3 ? std::atoi(argv[3]) : 4;
    const double hot = argc > 4 ? std::atof(argv[4]) : 0.5, cold = argc > 5 ? std::atof(argv[5]) : 0.15;
    const bool scratch = argc > 6 ? std::atoi(argv[6]) : 1;
    std::vector<Puzzle> puzzles;
    for (std::string line; std::getline(std::cin, line);) {
        std::istringstream in(line);
        Puzzle p; size_t n;
        in >> p.id >> p.limit >> n; p.start.resize(n); for (auto& v : p.start) in >> v;
        in >> n; p.targets.resize(n); for (auto& v : p.targets) in >> v;
        in >> n; p.prog.resize(n); for (auto& i : p.prog) in >> i.op >> i.i >> i.j >> i.d;
        puzzles.push_back(p);
    }
    // Fichier facultatif : « id bits  prix pivot pivot | prix pivot ... » par ligne.
    if (argc > 7) {
        std::ifstream file(argv[7]);
        for (std::string line; std::getline(file, line);) {
            std::istringstream in(line);
            std::string id, word;
            in >> id >> word >> word;
            for (auto& p : puzzles) if (p.id == id) {
                p.pivots.emplace_back();
                while (in >> word) {
                    if (word == "|") { p.pivots.emplace_back(); in >> word; }
                    else p.pivots.back().push_back(std::stoull(word));
                }
            }
        }
    }
    std::atomic<size_t> todo{0};
    std::mutex lock;
    std::vector<std::thread> workers;
    for (int t = 0; t < threads; ++t) workers.emplace_back([&] {
        for (size_t k; (k = todo++) < puzzles.size();) {
            const Puzzle& p = puzzles[k];
            auto f = std::make_unique<Forge>(p, seed * 1000003 + k);
            const auto tb = std::chrono::steady_clock::now();
            const char* share = std::getenv("SHARE");
            if (share) f->deepShare = std::atof(share);
            f->begin(scratch, false);
            if (f->curPeak > REGS + 2) {  // trop de registres : on recommence en les comptant
                f = std::make_unique<Forge>(p, seed * 1000003 + k + 500000);
                if (share) f->deepShare = std::atof(share);
                f->begin(scratch, true);
            }
            const double tc = std::chrono::duration<double>(std::chrono::steady_clock::now() - tb).count();
            const int first = f->curCost;
            const auto t0 = std::chrono::steady_clock::now();
            double temp = hot, el = 0;
            if (f->cur.len) for (long n = 0;; ++n) {
                if (n % 256 == 0) {
                    el = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                    const bool found = f->bestCost < 1 << 20;
                    // Sans programme tenant dans 48 registres, on insiste encore un peu.
                    if ((el > seconds && found) || el > 5 * seconds + 20 || f->bestCost <= f->lower) break;
                    const double x = std::min(1.0, el / seconds);
                    temp = hot * std::pow(cold / hot, x);
                    // Dépasser 48 registres coûte de plus en plus cher.
                    f->weight = 0.25 + 1.25 * el / seconds;  // continue de monter au-delà de x = 1
                }
                f->step(temp);
            }
            const auto out = f->program();
            std::lock_guard<std::mutex> g(lock);
            std::cout << p.id << ' ' << out.size();
            for (auto& i : out) std::cout << ' ' << i.op << ' ' << i.i << ' ' << i.j << ' ' << i.d;
            std::cout << std::endl;
            std::cerr << p.id << " bits=" << 64 - __builtin_clzll(p.limit) << " cibles=" << f->lower << " debut=" << first << " (" << tc << "s)"
                      << " fin=" << out.size() << " cout=" << f->curCost << " pic=" << f->curPeak << " kit/s=" << (long)(f->iters / (el + 1e-9) / 1000);
            for (int i = 1; i < 6; ++i) std::cerr << " | " << i << ' ' << f->tried[i] << ' ' << f->moved[i] << ' ' << f->gained[i] << ' ' << f->clocks[i] / 2100.0 / std::max(1L, f->tried[i]) << "us";
            std::cerr << " | aides " << f->fansSeen << ' ' << f->fansWon << '\n';
        }
    });
    for (auto& w : workers) w.join();
}

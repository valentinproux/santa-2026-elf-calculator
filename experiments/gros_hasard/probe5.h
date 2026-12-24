// Exhaustive search for T as a 5-operation tree over a pool of values.
#pragma once
#include <immintrin.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <sys/mman.h>
#include <unordered_map>
#include <unordered_set>
#include <vector>
typedef uint64_t u64;
typedef unsigned __int128 u128;
typedef long long ll;
using std::vector;
static const u64 HK = 0x9E3779B97F4A7C15ull;
struct Op {
    char o;
    u64 a, b, v;
};
typedef vector<Op> Der;
struct Bloom {
    u64* w = nullptr;
    int lg = 0;
    size_t bytes = 0;
    void init(int l) {
        if (l == lg) {
            clear();
            return;
        }
        if (w) munmap(w, bytes);
        lg = l;
        bytes = (size_t)8 << l;
        w = (u64*)mmap(0, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        madvise(w, bytes, MADV_HUGEPAGE);
    }
    void clear() { memset(w, 0, bytes); }
    static u64 bits(u64 h) {
        return 1ull << (h >> 14 & 63) | 1ull << (h >> 20 & 63) | 1ull << (h >> 26 & 63) | 1ull << (h >> 8 & 63);
    }
    void add(u64 v) {
        u64 h = v * HK;
        w[h >> (64 - lg)] |= bits(h);
    }
    bool has(u64 v) const {
        u64 h = v * HK, b = bits(h);
        return (w[h >> (64 - lg)] & b) == b;
    }
    inline __mmask8 has8(__m512i v, __mmask8 m) const {
        __m512i h = _mm512_mullo_epi64(v, _mm512_set1_epi64(HK)), one = _mm512_set1_epi64(1),
                k = _mm512_set1_epi64(63);
        __m512i b =
            _mm512_or_si512(_mm512_or_si512(_mm512_sllv_epi64(one, _mm512_and_si512(_mm512_srli_epi64(h, 14), k)),
                                            _mm512_sllv_epi64(one, _mm512_and_si512(_mm512_srli_epi64(h, 20), k))),
                            _mm512_or_si512(_mm512_sllv_epi64(one, _mm512_and_si512(_mm512_srli_epi64(h, 26), k)),
                                            _mm512_sllv_epi64(one, _mm512_and_si512(_mm512_srli_epi64(h, 8), k))));
        __m512i g = _mm512_mask_i64gather_epi64(_mm512_setzero_si512(), m, _mm512_srli_epi64(h, 64 - lg), w, 8);
        return _mm512_mask_cmpeq_epi64_mask(m, _mm512_and_si512(g, b), b);
    }
};
struct Probe {
    u64 L;
    vector<u64> S0, S1, A1;
    Bloom b1, b2;
    std::unordered_map<u64, Op> r1;
    std::unordered_set<u64> h0;
    // prefetch queue on b2
    static const int Q = 32;
    u64 qv[Q], qt[Q];
    int qn = 0;
    ll looks = 0, fps = 0;
    vector<Der> out;
    u64 T;
    size_t maxOut = 1 << 30;
    template <class F>
    void fwd(u64 a, u64 b, F f) const {
        if (a < b) std::swap(a, b);
        if (a + b <= L) f('+', a, b, a + b);
        if (a > b) f('-', a, b, a - b);
        if (a > 1 && b > 1 && (u128)a * b <= L) f('*', a, b, a * b);
        if (b > 1 && a % b == 0) f('/', a, b, a / b);
    }
    // x such that x op k = v (or k op x = v)
    template <class F>
    void inv(u64 v, u64 k, F f) const {
        if (v > k) f('+', v - k, k, v - k);
        if (v + k <= L) f('-', v + k, k, v + k);
        if (k > v) f('-', k, v == k ? 0 : k - v, k - v);
        if (k > 1) {
            if (v % k == 0) f('*', v / k, k, v / k);
            if ((u128)v * k <= L) f('/', v * k, k, v * k);
            if (v && k % v == 0) f('/', k, k / v, k / v);
        }
    }
    void build(const vector<u64>& pool, u64 lim) {
        L = lim;
        S0 = pool;
        std::sort(S0.begin(), S0.end());
        S0.erase(std::unique(S0.begin(), S0.end()), S0.end());
        h0.clear();
        for (u64 v : S0) h0.insert(v);
        r1.clear();
        r1.reserve(1 << 17);
        std::unordered_set<u64> add;
        size_t n = S0.size();
        for (size_t i = 0; i < n; i++)
            for (size_t j = 0; j <= i; j++)
                fwd(S0[i], S0[j], [&](char o, u64 a, u64 b, u64 v) {
                    if (h0.count(v)) return;
                    r1.emplace(v, Op{o, a, b, v});
                    if (o != '*') add.insert(v);
                });
        S1.clear();
        for (auto& p : r1) S1.push_back(p.first);
        std::sort(S1.begin(), S1.end());
        A1.assign(add.begin(), add.end());
        A1.erase(std::remove(A1.begin(), A1.end(), 1), A1.end());
        std::sort(A1.begin(), A1.end());
        b1.init(17);
        for (u64 v : S1) b1.add(v);
        for (u64 v : S0) b1.add(v);
        b2.init(25);
        u64 q[64];
        int k = 0;
        auto push = [&](u64 v) {
            u64 h = v * HK;
            __builtin_prefetch(&b2.w[h >> (64 - b2.lg)], 1);
            q[k++] = v;
            if (k == 64) {
                for (u64 x : q) b2.add(x);
                k = 0;
            }
        };
        eachS2([&](u64 v) { push(v); });
        for (int i = 0; i < k; i++) b2.add(q[i]);
        for (u64 v : S1) b2.add(v);
        for (u64 v : S0) b2.add(v);
    }
    template <class F>
    void eachS2(F f) {
        for (u64 l : S0) {
            double dl = l;
            for (u64 a : S1) {
                u64 s = a + l;
                if (s <= L) f(s);
                if (a != l) f(a > l ? a - l : l - a);
                if (l > 1 && dl * a <= 1.0000001 * L && (u128)a * l <= L) f(a * l);
            }
            if (l > 1)
                for (u64 a : S1) {
                    u64 q = (u64)((double)a / dl);
                    if (q * l == a && q)
                        f(q);
                    else if (a >> 52 && a % l == 0)
                        f(a / l);
                    else if (a > 1 && a < l && l % a == 0)
                        f(l / a);
                }
        }
    }
    // -- reconstruction: all derivations of v with at most k (0..2) operations
    void der(u64 v, int k, vector<Der>& o) const {
        if (h0.count(v)) {
            o.push_back({});
            return;
        }
        if (k == 0) return;
        auto it = r1.find(v);
        if (it != r1.end()) {
            for (u64 x : S0)
                inv(v, x, [&](char op, u64 a, u64 b, u64 w) {
                    if (w >= x && h0.count(w))
                        o.push_back({Op{op, a, b, v}});
                    else if (w && w < x && h0.count(w) && (op == '-' || op == '/'))
                        o.push_back({Op{op, a, b, v}});
                });
            return;
        }
        if (k == 1) return;
        for (u64 x : S0)
            inv(v, x, [&](char op, u64 a, u64 b, u64 w) {
                auto j = r1.find(w);
                if (w && j != r1.end()) o.push_back({j->second, Op{op, a, b, v}});
            });
    }
    // record T from sub-values x (<=2 ops), y (<=2 ops) and the remaining tail
    void hit(std::initializer_list<u64> need, std::initializer_list<Op> tail) {
        if (out.size() >= maxOut) return;
        vector<Der> cur{{}};
        for (u64 v : need) {
            vector<Der> d;
            der(v, 2, d);
            if (d.empty()) {
                fps++;
                return;
            }
            vector<Der> nx;
            for (auto& a : cur)
                for (auto& b : d) {
                    if (nx.size() > 64) break;
                    Der c = a;
                    c.insert(c.end(), b.begin(), b.end());
                    nx.push_back(c);
                }
            cur.swap(nx);
        }
        for (auto& c : cur) {
            c.insert(c.end(), tail.begin(), tail.end());
            std::unordered_set<u64> seen;
            Der e;
            for (auto& x : c)
                if (!h0.count(x.v) && seen.insert(x.v).second) e.push_back(x);
            if (e.size() <= 5 && !e.empty()) out.push_back(e);
        }
    }
    // Scan u op b for b in S1 against S2
    void scanX(u64 u, std::function<void(u64)> f) {
        size_t n = S1.size();
        __m512i vu = _mm512_set1_epi64(u), vl = _mm512_set1_epi64(L);
        const int D = 16;
        __m512i pq[D];
        __mmask8 pm[D];
        int k = 0;
        auto put = [&](__m512i v, __mmask8 m) {
            if (!m) return;
            __m512i h = _mm512_srli_epi64(_mm512_mullo_epi64(v, _mm512_set1_epi64(HK)), 64 - b2.lg);
            alignas(64) u64 ix[8];
            _mm512_store_si512(ix, h);
            for (int i = 0; i < 8; i++)
                if (m >> i & 1) __builtin_prefetch(b2.w + ix[i]);
            pq[k] = v;
            pm[k++] = m;
            if (k == D) {
                flush(pq, pm, k, f);
                k = 0;
            }
        };
        for (size_t i = 0; i < n; i += 8) {
            __mmask8 m = n - i >= 8 ? 0xff : (1 << (n - i)) - 1;
            __m512i b = _mm512_maskz_loadu_epi64(m, &S1[i]);
            __mmask8 gt = _mm512_mask_cmpgt_epu64_mask(m, vu, b);
            put(_mm512_mask_sub_epi64(_mm512_sub_epi64(b, vu), gt, vu, b), m & _mm512_cmpneq_epu64_mask(vu, b));
            __m512i s = _mm512_add_epi64(vu, b);
            put(s, _mm512_mask_cmple_epu64_mask(m, s, vl));
        }
        flush(pq, pm, k, f);
    }
    void flush(__m512i* pq, __mmask8* pm, int k, std::function<void(u64)>& f) {
        for (int i = 0; i < k; i++) {
            looks += 8;
            __mmask8 h = b2.has8(pq[i], pm[i]);
            if (h) {
                alignas(64) u64 t[8];
                _mm512_store_si512(t, pq[i]);
                for (int j = 0; j < 8; j++)
                    if (h >> j & 1) f(t[j]);
            }
        }
    }
    static Op mk(char o, u64 a, u64 b) {
        return Op{o, a, b, o == '+' ? a + b : o == '-' ? a - b : o == '*' ? a * b : a / b};
    }
    // operation giving v from w and k when inv produced w
    static Op opOf(char o, u64 a, u64 b, u64 v) { return Op{o, a, b, v}; }
    void sumPairs(u64 u, std::initializer_list<Op> tail) {  // u = c+d or c-d , c,d in S1
        size_t n = S1.size();
        for (size_t i = 0, j = n; i < n && S1[i] <= u / 2; i++) {
            while (j > 0 && S1[j - 1] > u - S1[i]) j--;
            if (j && S1[j - 1] == u - S1[i]) hitT({S1[i], u - S1[i]}, Op{'+', u - S1[i], S1[i], u}, tail);
        }
        for (size_t i = 0, j = 0; j < n; i++) {
            while (j < n && S1[j] < u + S1[i]) j++;
            if (j < n && S1[j] == u + S1[i]) hitT({S1[j], S1[i]}, Op{'-', S1[j], S1[i], u}, tail);
        }
    }
    void prodPairs(u64 u, std::initializer_list<Op> tail) {
        for (u64 c : S1) {
            if (c < 2) continue;
            if ((u128)c * c > u) break;
            if (u % c == 0 && r1.count(u / c)) hitT({c, u / c}, Op{'*', u / c, c, u}, tail);
        }
    }
    void hitT(std::initializer_list<u64> need, Op o, std::initializer_list<Op> tail) {
        vector<Op> t{o};
        t.insert(t.end(), tail.begin(), tail.end());
        if (t.size() == 1)
            hit(need, {t[0]});
        else if (t.size() == 2)
            hit(need, {t[0], t[1]});
        else
            hit(need, {t[0], t[1], t[2]});
    }
    const vector<Der>& run(u64 target) {
        T = target;
        out.clear();
        size_t n0 = S0.size();
        // X: T = (A2 . b) . l
        for (u64 l : S0)
            inv(T, l, [&](char o, u64 a, u64 b, u64 u) {
                if (!u) return;
                Op top{o, a, b, T};
                scanX(u, [&](u64 w) {  // u = w.b with b in S1
                    if (w < u && r1.count(u - w)) hit({w, u - w}, {Op{'+', w, u - w, u}, top});
                    if (w > u && r1.count(w - u)) hit({w, w - u}, {Op{'-', w, w - u, u}, top});
                    if (r1.count(w + u)) hit({w, w + u}, {Op{'-', w + u, w, u}, top});
                });
                for (u64 c : S1) {
                    if (c < 2) continue;
                    if (u % c == 0 && b2.has(u / c)) hit({u / c, c}, {Op{'*', u / c, c, u}, top});
                    if ((u128)c * u <= L && b2.has(c * u)) hit({c * u, c}, {Op{'/', c * u, c, u}, top});
                }
                if (o == '*' || o == '/') {
                    sumPairs(u, {top});
                    prodPairs(u, {top});
                }  // cheap 4-op forms too
                // (c.d).l' then l
                for (u64 k : S0) {
                    if (k < 2) continue;
                    if (u % k == 0) {
                        u64 q = u / k;
                        Op t2{'*', q, k, u};
                        sumPairs(q, {t2, top});
                        prodPairs(q, {t2, top});
                        for (u64 x : S0)
                            inv(q, x, [&](char o2, u64 a2, u64 b2_, u64 w) {
                                if (w && b2.has(w)) hit({w}, {Op{o2, a2, b2_, q}, t2, top});
                            });
                    }
                    if ((u128)u * k <= L) {
                        u64 q = u * k;
                        Op t2{'/', q, k, u};
                        sumPairs(q, {t2, top});
                        for (u64 x : S0)
                            inv(q, x, [&](char o2, u64 a2, u64 b2_, u64 w) {
                                if (w && b2.has(w)) hit({w}, {Op{o2, a2, b2_, q}, t2, top});
                            });
                    }
                }
                // T = (A2*l'' .l').l : u .l' divisible by l''
                if (o == '+' || o == '-')
                    for (u64 k : S0)
                        inv(u, k, [&](char o2, u64 a2, u64 b2_, u64 w) {
                            if (!w || o2 == '*' || o2 == '/') return;
                            for (u64 x : S0)
                                if (x > 1) {
                                    if (w % x == 0 && b2.has(w / x))
                                        hit({w / x}, {Op{'*', w / x, x, w}, Op{o2, a2, b2_, u}, top});
                                    if (x < 4096 && (u128)w * x <= L && b2.has(w * x))
                                        hit({w * x}, {Op{'/', w * x, x, w}, Op{o2, a2, b2_, u}, top});
                                }
                        });
            });
        // Y: T = (A2 . l) . b with a multiplicative step
        for (u64 b : S1)
            inv(T, b, [&](char o, u64 a, u64 b_, u64 u) {
                if (!u) return;
                Op top{o, a, b_, T};
                if (o == '*' || o == '/') {
                    for (u64 l : S0)
                        inv(u, l, [&](char o2, u64 a2, u64 b2_, u64 w) {
                            if (w && b2.has(w)) hit({w, b}, {Op{o2, a2, b2_, u}, top});
                        });
                    sumPairsB(u, b, top);
                    prodPairs2(u, b, top);
                } else
                    for (size_t i = 0; i < n0; i++) {
                        u64 l = S0[i];
                        if (l < 2) continue;
                        if (l > u) break;
                        if (u % l == 0 && b2.has(u / l)) hit({u / l, b}, {Op{'*', u / l, l, u}, top});
                        if ((u128)u * l <= L && b2.has(u * l)) hit({u * l, b}, {Op{'/', u * l, l, u}, top});
                    }
            });
        // squares: T = c*c . b  (c up to 2 operations, b in S0 or S1)
        {
            auto sq = [&](u64 b, bool leaf) {
                for (int k = 0; k < 3; k++) {
                    u64 x = k == 0 ? (T > b ? T - b : 0) : k == 1 ? (T + b <= L ? T + b : 0) : (b > T ? b - T : 0);
                    if (!x) continue;
                    u64 r = (u64)std::sqrt((double)x);
                    while (r * r > x) r--;
                    while ((r + 1) * (r + 1) <= x) r++;
                    if (r * r != x || r < 2 || !b2.has(r)) continue;
                    Op s1{'*', r, r, x}, t = k == 0   ? Op{'+', x, b, T}
                                             : k == 1 ? Op{'-', x, b, T}
                                                      : Op{'-', b, x, T};
                    if (leaf)
                        hit({r}, {s1, t});
                    else
                        hit({r, b}, {s1, t});
                }
            };
            for (u64 b : S0) sq(b, true);
            for (u64 b : S1) sq(b, false);
        }
        // T = c*c . A2 with c in S1
        for (u64 c : A1) {
            if ((u128)c * c > L) break;
            u64 x = c * c;
            Op s1{'*', c, c, x};
            if (x < T && b2.has(T - x)) hit({c, T - x}, {s1, Op{'+', x, T - x, T}});
            if (x > T && b2.has(x - T)) hit({c, x - T}, {s1, Op{'-', x, x - T, T}});
            if (x + T <= L && b2.has(x + T)) hit({c, x + T}, {s1, Op{'-', x + T, x, T}});
        }
        // W: S2 . S2
        {
            u64 buf[8];
            int k = 0;
            __m512i vt = _mm512_set1_epi64(T), vl = _mm512_set1_epi64(L);
            const int D = 16;
            __m512i pq[D];
            __mmask8 pm[D];
            int nq = 0;
            std::function<void(u64)> f = [&](u64 w) {
                if (w < T && b2.has(T - w)) hit({w, T - w}, {Op{'+', w, T - w, T}});
                if (w > T && b2.has(w - T)) hit({w, w - T}, {Op{'-', w, w - T, T}});
                if (w + T <= L && b2.has(w + T)) hit({w + T, w}, {Op{'-', w + T, w, T}});
            };
            auto go = [&](__m512i v, __mmask8 m) {
                __m512i h = _mm512_srli_epi64(_mm512_mullo_epi64(v, _mm512_set1_epi64(HK)), 64 - b2.lg);
                alignas(64) u64 ix[8];
                _mm512_store_si512(ix, h);
                for (int i = 0; i < 8; i++)
                    if (m >> i & 1) __builtin_prefetch(b2.w + ix[i]);
                pq[nq] = v;
                pm[nq++] = m;
                if (nq == D) {
                    flush(pq, pm, nq, f);
                    nq = 0;
                }
            };
            double dT = T;
            ll muls = 0;
            (void)muls;
            auto eat = [&]() {
                __m512i a = _mm512_loadu_si512(buf);
                __mmask8 lt = _mm512_cmplt_epu64_mask(a, vt);
                __m512i d = _mm512_mask_sub_epi64(_mm512_sub_epi64(a, vt), lt, vt, a);
                go(d, _mm512_cmpneq_epu64_mask(a, vt));
                __m512i s = _mm512_add_epi64(a, vt);
                __mmask8 m = _mm512_cmple_epu64_mask(s, vl);
                if (m) go(s, m);
                __m512d q = _mm512_div_pd(_mm512_set1_pd(dT), _mm512_cvtepu64_pd(a));
                __m512i qi = _mm512_cvtpd_epu64(q);
                __m512i r = _mm512_mullo_epi64(qi, a);
                __mmask8 e = _mm512_cmpeq_epu64_mask(r, vt);
                if (e)
                    for (int i = 0; i < 8; i++)
                        if (e >> i & 1 && buf[i] > 1 && buf[i] < T && T % buf[i] == 0 && b2.has(T / buf[i]))
                            hit({buf[i], T / buf[i]}, {Op{'*', buf[i], T / buf[i], T}});
            };
            eachS2([&](u64 v) {
                buf[k++] = v;
                if (k == 8) {
                    eat();
                    k = 0;
                }
            });
            while (k && k < 8) buf[k++] = T;
            if (k) eat();
            flush(pq, pm, nq, f);
        }
        // V: c*d . b, c and d non-products
        {
            size_t n = A1.size();
            __m512i vt = _mm512_set1_epi64(T), vl = _mm512_set1_epi64(L);
            for (size_t i = 0; i < n; i++) {
                u64 c = A1[i];
                if ((u128)c * c > L) break;
                __m512i vc = _mm512_set1_epi64(c);
                u64 mx = L / c;
                __m512i vm = _mm512_set1_epi64(mx);
                for (size_t j = i; j < n && A1[j] <= mx; j += 8) {
                    __mmask8 m = n - j >= 8 ? 0xff : (1 << (n - j)) - 1;
                    __m512i d = _mm512_maskz_loadu_epi64(m, &A1[j]);
                    m = _mm512_mask_cmple_epu64_mask(m, d, vm);
                    __m512i p = _mm512_mullo_epi64(vc, d);
                    __mmask8 lt = _mm512_cmplt_epu64_mask(p, vt);
                    __m512i r = _mm512_mask_sub_epi64(_mm512_sub_epi64(p, vt), lt, vt, p);
                    __mmask8 h = b1.has8(r, m);
                    __m512i s = _mm512_add_epi64(p, vt);
                    __mmask8 h2 = _mm512_mask_cmple_epu64_mask(m, s, vl);
                    if (h2) h2 = b1.has8(s, h2);
                    if (h | h2)
                        for (int q = 0; q < 8 && j + q < n; q++) {
                            u64 dd = A1[j + q], P = c * dd;
                            if (h >> q & 1) {
                                if (P < T)
                                    hit({c, dd, T - P}, {Op{'*', c, dd, P}, Op{'+', P, T - P, T}});
                                else if (P > T)
                                    hit({c, dd, P - T}, {Op{'*', c, dd, P}, Op{'-', P, P - T, T}});
                                else
                                    hit({c, dd}, {Op{'*', c, dd, P}});
                            }
                            if (h2 >> q & 1) hit({c, dd, P + T}, {Op{'*', c, dd, P}, Op{'-', P + T, P, T}});
                        }
                }
            }
        }
        // three products
        {
            vector<u64> M;
            for (auto& p : r1)
                if (p.second.o == '*') M.push_back(p.first);
            std::sort(M.begin(), M.end());
            size_t n = M.size();
            __m512i vt = _mm512_set1_epi64(T);
            for (size_t i = 0; i < n; i++)
                for (int sg = 0; sg < 2; sg++) {
                    if (sg && M[i] == T) continue;
                    u64 u = sg ? (T > M[i] ? T - M[i] : M[i] - T) : T + M[i];
                    bool neg = sg && M[i] > T;
                    if (u > L) continue;
                    __m512i vu = _mm512_set1_epi64(u);
                    (void)vt;
                    Op top = sg ? (neg ? Op{'-', M[i], u, T} : Op{'+', u, M[i], T}) : Op{'-', u, M[i], T};
                    for (size_t j = 0; j < n; j += 8) {
                        __mmask8 m = n - j >= 8 ? 0xff : (1 << (n - j)) - 1;
                        __m512i d = _mm512_maskz_loadu_epi64(m, &M[j]);
                        __mmask8 lt = _mm512_cmplt_epu64_mask(d, vu);
                        __m512i r = _mm512_mask_sub_epi64(_mm512_sub_epi64(d, vu), lt, vu, d);
                        __mmask8 h = b1.has8(r, m);
                        if (h)
                            for (int q = 0; q < 8; q++)
                                if (h >> q & 1) {
                                    u64 x = M[j + q];
                                    if (x < u)
                                        hit({M[i], x, u - x}, {Op{'+', x, u - x, u}, top});
                                    else if (x > u)
                                        hit({M[i], x, x - u}, {Op{'-', x, x - u, u}, top});
                                }
                    }
                }
        }
        return out;
    }
    void sumPairsB(u64 u, u64 b, Op top) {
        size_t n = S1.size();
        for (size_t i = 0, j = n; i < n && S1[i] <= u / 2; i++) {
            while (j > 0 && S1[j - 1] > u - S1[i]) j--;
            if (j && S1[j - 1] == u - S1[i]) hit({b, S1[i], u - S1[i]}, {Op{'+', u - S1[i], S1[i], u}, top});
        }
        for (size_t i = 0, j = 0; j < n; i++) {
            while (j < n && S1[j] < u + S1[i]) j++;
            if (j < n && S1[j] == u + S1[i]) hit({b, S1[j], S1[i]}, {Op{'-', S1[j], S1[i], u}, top});
        }
    }
    void prodPairs2(u64 u, u64 b, Op top) {
        for (u64 c : S1) {
            if (c < 2) continue;
            if ((u128)c * c > u) break;
            if (u % c == 0 && r1.count(u / c)) hit({b, c, u / c}, {Op{'*', u / c, c, u}, top});
        }
    }
};
static inline bool checkDer(const Der& d, const std::unordered_set<u64>& pool, u64 L, u64 T) {
    std::unordered_set<u64> h;
    bool ok = false;
    for (auto& o : d) {
        auto in = [&](u64 x) { return pool.count(x) || h.count(x); };
        if (!in(o.a) || !in(o.b)) return false;
        u64 v;
        if (o.o == '+')
            v = o.a + o.b;
        else if (o.o == '-') {
            if (o.a <= o.b) return false;
            v = o.a - o.b;
        } else if (o.o == '*') {
            if ((u128)o.a * o.b > L) return false;
            v = o.a * o.b;
        } else {
            if (!o.b || o.a % o.b) return false;
            v = o.a / o.b;
        }
        if (v != o.v || v > L || !v) return false;
        h.insert(v);
        if (v == T) ok = true;
    }
    return ok;
}

// Recherche profonde d'une cible en 3 à 5 instructions à partir d'un ensemble de valeurs.
//
// D1 : valeurs à une instruction de l'ensemble. D2 : valeurs à une ou deux instructions
// (chaînes), triées. Une cible u s'écrit alors :
//   u = X op Y        avec X dans D2 et Y dans D1          (au plus 4 instructions)
//   u = X * m ± w     avec X dans D2, m et w présents      (au plus 4)
//   u = X ± Y         avec X et Y dans D2, par fusion      (au plus 5)
#pragma once
#include <hwy/contrib/sort/vqsort.h>
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <vector>

struct Deep {
    using u64 = uint64_t;
    using u128 = unsigned __int128;
    struct Step { char op; u64 a, b, out; };
    static constexpr size_t MAXD2 = 130'000'000;  // environ 1 Gio par thread

    u64 limit = 0;
    std::vector<u64> pool, d1;
    u64* d2 = nullptr;
    size_t n2 = 0;
    ~Deep() { std::free(d2); }

    template <class F> void combine(u64 x, u64 w, F&& put) const {
        if (x + w <= limit) put(x + w);
        if (x != w) put(x > w ? x - w : w - x);
        if (w == 1 || x == 1) return;
        u64 p;
        if (!__builtin_mul_overflow(x, w, &p) && p <= limit) put(p);
        const u64 hi = std::max(x, w), lo = std::min(x, w), q = hi / lo;
        if (q > 1 && q * lo == hi) put(q);
    }

    bool build(std::vector<u64> values, u64 lim) {
        if (!d2) d2 = (u64*)std::malloc(MAXD2 * sizeof(u64));
        if (!d2) return false;
        pool = std::move(values); limit = lim;
        std::sort(pool.begin(), pool.end());
        d1.clear();
        for (size_t i = 0; i < pool.size(); ++i)
            for (size_t j = i; j < pool.size(); ++j) combine(pool[i], pool[j], [&](u64 v) { d1.push_back(v); });
        std::sort(d1.begin(), d1.end());
        d1.erase(std::unique(d1.begin(), d1.end()), d1.end());
        d1.erase(std::remove_if(d1.begin(), d1.end(), [&](u64 v) { return std::binary_search(pool.begin(), pool.end(), v); }), d1.end());
        n2 = 0;
        for (u64 x : d1) d2[n2++] = x;
        for (u64 x : d1) {
            if (n2 + 4 * pool.size() > MAXD2) return false;
            for (u64 w : pool) combine(x, w, [&](u64 v) { d2[n2++] = v; });
        }
        hwy::VQSort(d2, n2, hwy::SortAscending());
        n2 = std::unique(d2, d2 + n2) - d2;
        return true;
    }

    static bool in(const std::vector<u64>& s, u64 v) { return std::binary_search(s.begin(), s.end(), v); }

    // v = x op w avec w présent et x dans `xs` ; appelle use(op, a, b, x).
    template <class S, class F> bool undo(u64 v, S&& has, F&& use) const {
        for (u64 w : pool) {
            if (v > w && has(v - w) && use('+', v - w, w, v - w)) return true;
            if (v + w <= limit && has(v + w) && use('-', v + w, w, v + w)) return true;
            if (w > v && has(w - v) && use('-', w, w - v, w - v)) return true;
            if (w == 1) continue;
            if (v % w == 0 && v / w > 1 && has(v / w) && use('*', v / w, w, v / w)) return true;
            u64 p;
            if (!__builtin_mul_overflow(v, w, &p) && p <= limit && has(p) && use('/', p, w, p)) return true;
            if (v > 1 && w > v && w % v == 0 && has(w / v) && use('/', w, w / v, w / v)) return true;
        }
        return false;
    }
    // Ajoute à `out` les instructions qui produisent v (présent, dans D1 ou dans D2).
    bool make(u64 v, std::vector<Step>& out) const {
        if (in(pool, v)) return true;
        if (undo(v, [&](u64 x) { return in(pool, x); }, [&](char o, u64 a, u64 b, u64) { out.push_back({o, a, b, v}); return true; })) return true;
        return undo(v, [&](u64 x) { return in(d1, x); }, [&](char o, u64 a, u64 b, u64 x) {
            return make(x, out) && (out.push_back({o, a, b, v}), true);
        });
    }
    bool finish(char o, u64 a, u64 b, u64 u, std::vector<Step>& out) const {
        out.clear();
        if (!make(a, out) || !make(b, out)) return false;
        out.push_back({o, a, b, u});
        return true;
    }

    // u en au plus `most` instructions (3 à 5).
    bool find(u64 u, int most, std::vector<Step>& out) const {
        auto two = [&](u64 v) { return std::binary_search(d2, d2 + n2, v); };
        auto good = [&](char o, u64 a, u64 b) { return finish(o, a, b, u, out) && (int)out.size() <= most; };
        for (u64 y : d1) {
            if (u > y && two(u - y) && good('+', u - y, y)) return true;
            if (u + y <= limit && two(u + y) && good('-', u + y, y)) return true;
            if (y > u && two(y - u) && good('-', y, y - u)) return true;
            if (y > 1 && u % y == 0 && u != y && two(u / y) && good('*', u / y, y)) return true;
            u64 p;
            if (y > 1 && !__builtin_mul_overflow(u, y, &p) && p <= limit && two(p) && good('/', p, y)) return true;
        }
        for (u64 w : pool) for (int side = 0; side < 3; ++side) {
            if (side == 0 ? u <= w : side == 1 ? u + w > limit : w <= u) continue;
            const u64 r = side == 0 ? u - w : side == 1 ? u + w : w - u;
            for (u64 m : pool) {
                if (m == 1 || r % m || !two(r / m)) continue;
                out.clear();
                if (!make(r / m, out)) continue;
                out.push_back({'*', r / m, m, r});
                if (side == 0) out.push_back({'+', r, w, u});
                else if (side == 1) out.push_back({'-', r, w, u});
                else out.push_back({'-', w, r, u});
                if ((int)out.size() <= most) return true;
            }
        }
        if (most < 5) return false;
        const u64 *lo = d2, *end = d2 + n2, *hi = std::lower_bound(lo, end, u);
        for (const u64* h = hi; lo < h;) {  // X + Y = u
            const u64 s = *lo + h[-1];
            if (s == u && good('+', h[-1], *lo)) return true;
            const bool less = s < u;
            lo += less; h -= !less;
        }
        lo = d2;
        for (const u64* h = hi; h < end;) {  // X - Y = u
            const u64 d = *h - *lo;
            if (d == u && *h != *lo && good('-', *h, *lo)) return true;
            const bool more = d > u;
            lo += more; h += !more;
        }
        return false;
    }
};

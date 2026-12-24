// Énumère les valeurs atteignables depuis les départs et mesure ce qui les relie aux cibles.
// Une ligne de 20 flottants par valeur (voir donnees.py). Lit build/apprentissage/data.txt.
//
// Usage : candidats sortie.bin parts part negatifs profondeur
//   ne traite que les puzzles dont le rang modulo `parts` vaut `part` ;
//   garde environ `negatifs` valeurs non clés par puzzle (0 = toutes) ; profondeur 4 = 4 opérations.
#include <bits/stdc++.h>
using namespace std;
typedef unsigned long long u64;
typedef unsigned __int128 u128;
u64 LIM;
struct Map {
    vector<u64> k;
    vector<int> c;
    vector<unsigned char> l;
    size_t m, n = 0;
    Map(int b) : k(1ull << b), c(1ull << b), l(1ull << b), m((1ull << b) - 1) {}
    size_t pos(u64 v) const {
        size_t p = (v * 0x9E3779B97F4A7C15ull >> 20) & m;
        while (k[p] && k[p] != v) p = (p + 1) & m;
        return p;
    }
    void add(u64 v, int lev) {
        size_t p = pos(v);
        if (!k[p]) {
            if (n > m * 7 / 10) return;
            k[p] = v;
            l[p] = lev;
            n++;
        }
        if (lev < l[p]) l[p] = lev;
        c[p]++;
    }
    int lev(u64 v) const {
        if (!v) return 0;
        size_t p = pos(v);
        return k[p] ? l[p] : 9;
    }
};
template <class F>
void pr(u64 x, u64 y, F f) {
    if (x + y <= LIM) f(x + y);
    if (x != y) f(x > y ? x - y : y - x);
    u128 q = (u128)x * y;
    if (q <= LIM && x > 1 && y > 1) f((u64)q);
    if (x > y && y > 1 && x % y == 0) f(x / y);
    if (y > x && x > 1 && y % x == 0) f(y / x);
}
static bool uses(const vector<u64>& c, u64 z) {
    u64 l = c.back();
    for (u64 y : c) {
        bool f = false;
        pr(l, y, [&](u64 w) { f |= w == z; });
        if (f) return true;
    }
    return false;
}
int main(int a, char** v) {
    ifstream in("build/apprentissage/data.txt");
    string s;
    mt19937_64 R(1);
    FILE* o = fopen(v[1], "wb");
    int mod = atoi(v[2]), want = atoi(v[3]);
    int NEG = atoi(v[4]);
    const int DEP = atoi(v[5]);
    double rr[8] = {};
    int id = 0;
    double tot = 0, r1 = 0, r2 = 0, r3 = 0, rt = 0, ru = 0, pool = 0;
    int np = 0;
    while (getline(in, s)) {
        int me = id++;
        if ((want >= 0) != (me % mod == abs(want) - (want < 0 ? 1 : 0))) {
            if (want >= 0 || true) continue;
        }
        istringstream is(s);
        string nm;
        size_t n;
        is >> nm >> LIM >> n;
        vector<u64> S(n);
        for (auto& x : S) is >> x;
        is >> n;
        vector<u64> T(n);
        for (auto& x : T) is >> x;
        is >> n;
        vector<u64> H(n);
        for (auto& x : H) is >> x;
        Map M(23);
        for (u64 x : S) M.add(x, 0);
        vector<u64> b = S;
        vector<u64> L1;
        for (size_t i = 0; i < b.size(); i++)
            for (size_t j = i; j < b.size(); j++) pr(b[i], b[j], [&](u64 z) { L1.push_back(z); });
        sort(L1.begin(), L1.end());
        L1.erase(unique(L1.begin(), L1.end()), L1.end());
        for (u64 z : L1) M.add(z, 1);
        vector<pair<u64, u64>> P2;
        for (u64 x : L1) {
            b.push_back(x);
            for (u64 y : b) pr(x, y, [&](u64 z) { P2.push_back({x, z}); });
            b.pop_back();
        }
        function<void(vector<u64>&, int)> dfs = [&](vector<u64>& c, int lev) {
            size_t e = c.size();
            for (size_t i = 0; i < e; i++)
                for (size_t j = i; j < e; j++)
                    pr(c[i], c[j], [&](u64 z) {
                        if (lev > 1) M.add(z, lev);
                        if (lev < DEP) {
                            for (u64 q : c)
                                if (q == z) return;
                            if (lev > 1 && z < c.back() && !uses(c, z)) return;
                            c.push_back(z);
                            dfs(c, lev + 1);
                            c.pop_back();
                        }
                    });
        };
        vector<u64> c0 = S;
        dfs(c0, 1);
        unordered_set<u64> D;
        for (size_t i = 0; i < T.size(); i++)
            for (size_t j = 0; j < i; j++) {
                pr(T[i], T[j], [&](u64 z) { D.insert(z); });
            }
        for (u64 t : T)
            for (size_t p = 0; p < M.k.size(); p++)
                if (M.k[p] && M.l[p] <= 1) {
                    pr(t, M.k[p], [&](u64 z) { D.insert(z); });
                }
        for (u64 h : H) {
            int l = M.lev(h);
            tot++;
            for (int k = l; k < 8; k++) rr[k]++;
            r1 += l <= 1;
            r2 += l <= 2;
            r3 += l <= 3;
            bool d = D.count(h);
            rt += d;
            ru += l <= 3 || d;
        }
        pool += M.n;
        np++;
        unordered_set<u64> hs(H.begin(), H.end()), ex(S.begin(), S.end());
        for (u64 t : T) ex.insert(t);
        auto emit = [&](u64 h, int c, int l, int y) {
            float f[20] = {};
            int e = 0;
            f[e++] = me;
            f[e++] = y;
            f[e++] = l;
            f[e++] = log2f(c);
            f[e++] = log2f(h);
            f[e++] = log2f(LIM);
            f[e++] = (float)T.size();
            f[e++] = (float)S.size();
            f[e++] = __builtin_ctzll(h);
            int dv = 0, q1 = 0, q2 = 0, q3 = 0, sm = 0, df = 0;
            double lr = 0;
            for (u64 t : T) {
                if (h >= t || h < 2) {
                    continue;
                }
                u64 q = t / h, r = t % h;
                dv += r == 0;
                u64 r2 = min(r, h - r);
                int a1 = M.lev(r2), b1 = min(M.lev(q), M.lev(q + 1));
                q1 += a1 <= 1;
                q2 += a1 <= 2;
                q3 += a1 <= 2 && b1 <= 2;
                sm += r2 * 20 < h;
                lr += log2((double)(r2 + 1) / h);
                df += M.lev(t - h) <= 3;
            }
            f[e++] = dv;
            f[e++] = q1;
            f[e++] = q2;
            f[e++] = q3;
            f[e++] = sm;
            f[e++] = lr;
            f[e++] = df;
            int g = 0, gs = 0;
            for (size_t i = 1; i < T.size(); i++) {
                u64 z = T[i] - T[i - 1];
                g += z % h == 0;
                gs += M.lev(z % h) <= 1;
            }
            f[e++] = g;
            f[e++] = gs;
            f[e++] = D.count(h);
            f[e++] = (float)(h & 0xffffff);
            fwrite(f, 4, 20, o);
        };
        double keep = NEG > 0 ? min(1.0, (double)NEG / M.n) : 1;
        for (size_t p = 0; p < M.k.size(); p++)
            if (M.k[p] && !ex.count(M.k[p])) {
                int y = hs.count(M.k[p]);
                if (y || (R() >> 11) * 0x1p-53 < keep) emit(M.k[p], M.c[p], M.l[p], y);
            }
    }
    printf(
        "puzzles %d candidats/puzzle %.0f | part des cles: <=1 op %.3f <=2 %.3f <=3 %.3f | derive de cibles %.3f "
        "| union %.3f\n",
        np, pool / np, r1 / tot, r2 / tot, r3 / tot, rt / tot, ru / tot);
    printf("par niveau");
    for (int k = 1; k < 8; k++) printf(" %.3f", rr[k] / tot);
    puts("");
    fclose(o);
}

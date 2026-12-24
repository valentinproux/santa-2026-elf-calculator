// Exact exchange scan on value sets: remove 3 intermediate values, add 2 (or 2 -> 1), keep every target derivable.
// stdin: id L nS starts nT targets nV values ; stdout: improved value sets, then statistics on stderr.
#include <bits/stdc++.h>
#include <thread>
#include <mutex>
#include <atomic>
using namespace std;
using u64 = uint64_t;
using u128 = unsigned __int128;
typedef vector<u64> VV;
static double now() { return chrono::duration<double>(chrono::steady_clock::now().time_since_epoch()).count(); }
struct Job {
    string id;
    u64 L;
    VV S, T, V;
};
struct Solver {
    Job& J;
    u64 L;
    VV V;
    int n;
    vector<char> isS, isT;
    vector<array<int, 3>> rel;
    vector<vector<int>> relOf, use;
    static constexpr int HB = 12;
    u64 hk[1 << HB];
    int hv[1 << HB];
    static u64 h(u64 x) { return x * 0x9e3779b97f4a7c15ULL >> (64 - HB); }
    void put(u64 k, int v) {
        u64 p = h(k);
        while (hv[p] >= 0 && hk[p] != k) p = (p + 1) & ((1 << HB) - 1);
        hk[p] = k;
        hv[p] = v;
    }
    int look(u64 k) const {
        u64 p = h(k);
        while (hv[p] >= 0) {
            if (hk[p] == k) return hv[p];
            p = (p + 1) & ((1 << HB) - 1);
        }
        return -1;
    }
    vector<char> gone;
    Solver(Job& j) : J(j), L(j.L) {
        V = j.S;
        for (u64 v : j.V) V.push_back(v);
        sort(V.begin(), V.end());
        V.erase(unique(V.begin(), V.end()), V.end());
        n = V.size();
        memset(hv, -1, sizeof hv);
        for (int i = 0; i < n; i++) put(V[i], i);
        isS.assign(n, 0);
        isT.assign(n, 0);
        for (u64 s : j.S) isS[look(s)] = 1;
        for (u64 t : j.T) {
            int k = look(t);
            if (k >= 0) isT[k] = 1;
        }
        relOf.resize(n);
        for (int a = 0; a < n; a++)
            for (int b = a; b < n; b++) {
                u64 s = V[a] + V[b];
                int c;
                auto add = [&](int c) { rel.push_back({a, b, c}); };
                if (s <= L && (c = look(s)) >= 0) add(c);  // a+b=c ; also gives the subtractions
                u128 m = (u128)V[a] * V[b];
                if (m <= L && (c = look((u64)m)) >= 0) add(c | 1 << 20);
            }
        gone.assign(n, 0);
        brk.assign(n, 0);
    }
    // closure from starts; known[] output
    vector<char> kn;
    VV extra;
    static bool der1(u64 w, const VV& A, const function<bool(u64)>& in, u64 L) { return false; }
    bool closure(const VV& W, vector<char>& k) {  // W: added values
        k.assign(n + W.size(), 0);
        for (int i = 0; i < n; i++) k[i] = isS[i] && !gone[i];
        bool ch = true;
        int left = 0;
        auto tri = [&](int a, int b,
                       int c) {  // any two known give the third (division exact, difference positive)
            if (k[a] && k[b] && !k[c]) {
                k[c] = 1;
                return true;
            }
            if (k[c] && k[a] && !k[b]) {
                k[b] = 1;
                return true;
            }
            if (k[c] && k[b] && !k[a]) {
                k[a] = 1;
                return true;
            }
            return false;
        };
        vector<array<int, 3>> xr;
        auto id = [&](u64 x) -> int {
            int i = look(x);
            if (i >= 0 && !gone[i]) return i;
            for (size_t q = 0; q < W.size(); q++)
                if (W[q] == x) return n + q;
            return -1;
        };
        for (size_t q = 0; q < W.size(); q++) {
            u64 w = W[q];
            auto go = [&](u64 x, int xi) {
                int c;
                if (x + w <= L && (c = id(x + w)) >= 0) xr.push_back({xi, int(n + q), c});
                if ((u128)x * w <= L && (c = id(x * w)) >= 0) xr.push_back({xi, int(n + q), c});
                if (w > x && (c = id(w - x)) >= 0) xr.push_back({xi, c, int(n + q)});
                if (w % x == 0 && (c = id(w / x)) >= 0) xr.push_back({xi, c, int(n + q)});
            };
            for (int i = 0; i < n; i++)
                if (!gone[i]) go(V[i], i);
            for (size_t r = 0; r < W.size(); r++) go(W[r], n + r);
        }
        while (ch) {
            ch = false;
            for (auto& r : rel) {
                int c = r[2] & 0xfffff;
                if (gone[r[0]] || gone[r[1]] || gone[c]) continue;
                if ((r[2] >> 20) && k[c] && r[0] == r[1])
                    if (!k[r[0]]) continue;
                if (r[0] == r[1] && !k[r[0]]) {
                    if (false) ch = true;
                    continue;
                }
                ch |= tri(r[0], r[1], c);
            }
            for (auto& r : xr) {
                if (r[0] == r[1] && !k[r[0]]) continue;
                ch |= tri(r[0], r[1], r[2]);
            }
        }
        for (int i = 0; i < n; i++)
            if (!gone[i] && !k[i]) return false;
        for (size_t q = 0; q < W.size(); q++)
            if (!k[n + q]) return false;
        return true;
    }
    void comp(u64 d, const VV& A, VV& out) {
        out.clear();
        for (u64 x : A) {
            if (d > x) out.push_back(d - x);
            if (d + x <= L) out.push_back(d + x);
            if (x > d) out.push_back(x - d);
            if (d % x == 0) out.push_back(d / x);
            if ((u128)d * x <= L) out.push_back(d * x);
            if (x % d == 0) out.push_back(x / d);
        }
        if (d % 2 == 0) out.push_back(d / 2);
        u64 s = sqrtl((long double)d);
        for (u64 q = s ? s - 1 : 0; q <= s + 1; q++)
            if (q * q == d) out.push_back(q);
        sort(out.begin(), out.end());
        out.erase(unique(out.begin(), out.end()), out.end());
    }
    bool inA(u64 x) {
        int i = look(x);
        return i >= 0 && !gone[i];
    }
    bool one(u64 w, const VV& A) {
        for (u64 x : A) {
            if (w > x && inA(w - x)) return true;
            if (w + x <= L && inA(w + x)) return true;
            if (w % x == 0 && inA(w / x)) return true;
            if ((u128)w * x <= L && inA(w * x)) return true;
        }
        return false;
    }
    long tested = 0;
    vector<VV> found;
    bool tryW(VV W, const vector<int>& R) {
        if (W.size() == 2 && W[0] == W[1]) W.pop_back();
        for (u64 w : W)
            if (inA(w)) return false;
        for (int r : R)
            for (u64 w : W)
                if (w == V[r]) return false;
        vector<char> k;
        if (!closure(W, k)) return false;
        VV o;
        for (int i = 0; i < n; i++)
            if (!gone[i] && !isS[i]) o.push_back(V[i]);
        for (u64 w : W) o.push_back(w);
        found.push_back(o);
        return true;
    }
    bool part(u64 d, u64 w) {  // d is one step from w and a value still present
        if (d != w && inA(d > w ? d - w : w - d)) return true;
        if (d + w <= L && inA(d + w)) return true;
        if ((u128)d * w <= L && inA((u64)((u128)d * w))) return true;
        if (d >= w) {
            if (d % w == 0 && inA(d / w)) return true;
        } else if (w % d == 0 && inA(w / d))
            return true;
        return d == w + w || (u128)w * w == d;
    }
    bool via(u64 d, u64 w, u64 b) {
        return b + w == d || b == d + w || w == d + b || ((u128)b * w == d) || ((u128)d * w == b) ||
               ((u128)d * b == w);
    }
    bool alive(u64 w) {
        auto it = O.find(w);
        if (it == O.end()) return false;
        for (auto& [a, b] : it->second)
            if (!gone[a] && !gone[b]) return true;
        return false;
    }
    vector<char> brk;
    bool strict(u64 w) {
        auto it = O.find(w);
        if (it == O.end()) return false;
        for (auto& [a, b] : it->second)
            if (!gone[a] && !gone[b] && !brk[a] && !brk[b]) return true;
        return false;
    }
    bool partK(u64 d, u64 w) {  // same, the partner being reachable without any addition
        auto K = [&](u64 x) {
            int i = look(x);
            return i >= 0 && !gone[i] && !brk[i];
        };
        if (d != w && K(d > w ? d - w : w - d)) return true;
        if (d + w <= L && K(d + w)) return true;
        if ((u128)d * w <= L && K((u64)((u128)d * w))) return true;
        if (d >= w) {
            if (d % w == 0 && K(d / w)) return true;
        } else if (w % d == 0 && K(w / d))
            return true;
        return d == w + w || (u128)w * w == d;
    }
    bool chain(u64 w, u64 b, bool two, const vector<int>& D) {  // w first
        if (!strict(w)) return false;
        for (int d : D)
            if (partK(V[d], w)) return true;
        if (two && (partK(b, w) || strict(b))) {
            for (int d : D)
                if (partK(V[d], b) || via(V[d], w, b)) return true;
        }
        return false;
    }
    bool pre(u64 w, u64 b, const vector<int>& D) {
        bool two = w != b;
        if (!(chain(w, b, two, D) || (two && chain(b, w, two, D)))) return false;
        for (int d : D) {
            u64 v = V[d];
            if (!part(v, w) && !(two && (part(v, b) || via(v, w, b)))) return false;
        }
        if (!two) return true;
        bool aw = alive(w), ab = alive(b);
        if (aw && ab) return true;
        if (aw) return part(b, w);
        if (ab) return part(w, b);
        return false;
    }
    bool scan(const vector<int>& R, int nw) {
        tested++;
        for (int r : R) gone[r] = 1;
        bool ok = scan2(R, nw);
        for (int r : R) gone[r] = 0;
        return ok;
    }
    bool scan2(const vector<int>& R, int nw) {
        // values that have lost every relation
        static thread_local vector<int> D;
        D.clear();
        static thread_local vector<int> cand;
        cand.clear();
        for (int r : R)
            for (int d : use[r])
                if (!gone[d]) cand.push_back(d);
        sort(cand.begin(), cand.end());
        cand.erase(unique(cand.begin(), cand.end()), cand.end());
        for (int d : cand) {
            bool ok = isS[d];
            for (int q : relOf[d]) {
                auto& r = rel[q];
                int c = r[2] & 0xfffff;
                if (!gone[r[0]] && !gone[r[1]] && !gone[c]) {
                    ok = true;
                    break;
                }
            }
            if (!ok) D.push_back(d);
        }
        if (D.empty()) {
            return tryW({}, R);
        }
        if (nw == 0) return false;
        if ((int)D.size() > (nw == 1 ? 6 : 9)) return false;
        const int nd = D.size();
        {
            static thread_local vector<char> k0;
            closure({}, k0);
            for (int i = 0; i < n; i++) brk[i] = !k0[i];
        }
        if (nw == 1) {
            for (u64 w : nd == 1 ? C1[D[0]] : pairOf(D[0], D[1])) {
                if (!O.count(w)) continue;
                bool ok = true;
                for (int q = 2; q < nd && ok; q++) ok = binary_search(CC[D[q]].begin(), CC[D[q]].end(), w);
                if (ok && pre(w, w, D) && tryW({w}, R)) return true;
            }
            return false;
        }
        if (nd == 1) return false;  // a single value rebuilt in 3 steps: already exhausted by the public searches
        auto it = memo.find(D);
        if (it == memo.end()) {
            if (memo.size() > 400000) memo.clear();
            it = memo.emplace(D, propose(D)).first;
        }
        for (auto& [w, b] : it->second)
            if (pre(w, b, D) && tryW({w, b}, R)) return true;
        return false;
    }
    // candidates are computed on the whole set, so they are a superset; closure() decides
    vector<VV> CC, C1;
    unordered_map<u64, vector<pair<short, short>>> O;
    map<vector<int>, vector<pair<u64, u64>>> memo;
    vector<VV> PI;
    vector<char> PD;
    const VV& pairOf(int a, int b) {
        if (a > b) swap(a, b);
        size_t k = (size_t)a * n + b;
        if (!PD[k]) {
            PD[k] = 1;
            set_intersection(CC[a].begin(), CC[a].end(), CC[b].begin(), CC[b].end(), back_inserter(PI[k]));
        }
        return PI[k];
    }
    static void raw(u64 d, u64 x, u64 L, u64* o, int& k) {
        k = 0;
        if (d != x) o[k++] = d > x ? d - x : x - d;
        if (d + x <= L) o[k++] = d + x;
        if ((u128)d * x <= L) o[k++] = d * x;
        if (d >= x) {
            if (d % x == 0) o[k++] = d / x;
        } else if (x % d == 0)
            o[k++] = x / d;
    }
    void prep() {
        CC.resize(n);
        C1.resize(n);
        PI.resize((size_t)n * n);
        PD.assign((size_t)n * n, 0);
        O.reserve(1 << 18);
        u64 o[8];
        int k;
        for (int a = 0; a < n; a++)
            for (int b = a; b < n; b++) {
                raw(V[a], V[b], L, o, k);
                for (int q = 0; q < k; q++)
                    if (look(o[q]) < 0) O[o[q]].push_back({(short)a, (short)b});
            }
        for (int d = 0; d < n; d++) {
            comp(V[d], V, CC[d]);
            auto& c = CC[d];
            c.erase(remove_if(c.begin(), c.end(), [&](u64 w) { return look(w) >= 0; }), c.end());
            for (u64 w : c)
                if (O.count(w)) C1[d].push_back(w);
        }
    }
    bool has(int d, u64 w, u64 b) {  // is V[d] one step from b, given the set plus w
        if (binary_search(CC[d].begin(), CC[d].end(), b)) return true;
        u64 v = V[d];
        return b + w == v || b == v + w || w == v + b || ((u128)b * w == v) || ((u128)v * w == b) ||
               ((u128)v * b == w);
    }
    vector<pair<u64, u64>> propose(const vector<int>& D) {
        vector<pair<u64, u64>> out;
        int nd = D.size();
        u64 o[8];
        int k;
        if (nd == 2)
            for (u64 a : C1[D[0]])
                for (u64 b : C1[D[1]])
                    if (a != b) out.push_back({a, b});
        VV H;
        for (int i = 0; i < nd; i++)
            for (int j = 0; j < i; j++) {
                auto& p = pairOf(D[i], D[j]);
                H.insert(H.end(), p.begin(), p.end());
            }
        sort(H.begin(), H.end());
        H.erase(unique(H.begin(), H.end()), H.end());
        for (u64 w : H) {
            int c = 0;
            vector<int> rest;
            for (int d : D)
                if (binary_search(CC[d].begin(), CC[d].end(), w))
                    c++;
                else
                    rest.push_back(d);
            if (c < (nd + 1) / 2) continue;
            bool ow = O.count(w);
            auto ok = [&](u64 b) {
                if (b == w || look(b) >= 0) return;
                for (int d : rest)
                    if (!has(d, w, b)) return;
                out.push_back({w, b});
            };
            if (rest.empty()) {
                if (ow) {
                    out.push_back({w, w});
                    continue;
                }
                for (int i = 0; i < n; i++) {
                    raw(w, V[i], L, o, k);
                    for (int q = 0; q < k; q++)
                        if (O.count(o[q])) ok(o[q]);
                }
            } else {
                if (ow)
                    for (int i = 0; i < n; i++) {
                        raw(w, V[i], L, o, k);
                        for (int q = 0; q < k; q++) ok(o[q]);
                    }
                for (u64 b : C1[rest[0]]) ok(b);
                raw(V[rest[0]], w, L, o, k);
                for (int q = 0; q < k; q++)
                    if (ow || O.count(o[q])) ok(o[q]);
            }
        }
        sort(out.begin(), out.end());
        out.erase(unique(out.begin(), out.end()), out.end());
        nprop += out.size();
        return out;
    }
    long nprop = 0;
    bool complete = true;
    void go(double lim) {
        use.resize(n);
        for (size_t q = 0; q < rel.size(); q++) {
            int m[3] = {rel[q][0], rel[q][1], rel[q][2] & 0xfffff};
            for (int x : m) {
                if (find(relOf[x].begin(), relOf[x].end(), (int)q) == relOf[x].end()) relOf[x].push_back(q);
                for (int y : m)
                    if (x != y) use[x].push_back(y);
            }
        }
        for (auto& u : use) {
            sort(u.begin(), u.end());
            u.erase(unique(u.begin(), u.end()), u.end());
        }
        vector<int> F;
        for (int i = 0; i < n; i++)
            if (!isS[i] && !isT[i]) F.push_back(i);
        int m = F.size();
        double t0 = now();
        prep();
        for (int a = 0; a < m; a++) {
            scan({F[a]}, 0);
            if (found.size() > 60) return;
        }
        for (int a = 0; a < m; a++)
            for (int b = 0; b < a; b++) {
                scan({F[a], F[b]}, 1);
                if (found.size() > 60) return;
            }
        vector<vector<char>> E(n, vector<char>(n, 0));
        for (int x = 0; x < n; x++)
            for (int y : use[x]) {
                E[x][y] = E[y][x] = 1;
                for (int z : use[x]) E[y][z] = 1;
            }  // same relation, or both used with a common value
        vector<array<int, 3>> R3;
        for (int a = 0; a < m; a++)
            for (int b = 0; b < a; b++)
                for (int c = 0; c < b; c++) {
                    int x = F[a], y = F[b], z = F[c];
                    if (E[x][y] + E[x][z] + E[y][z] >= 2) R3.push_back({x, y, z});
                }
        total = R3.size();
        mt19937_64 g(1);
        shuffle(R3.begin(), R3.end(), g);
        for (auto& r : R3) {
            if (now() - t0 > lim) {
                complete = false;
                return;
            }
            scan({r[0], r[1], r[2]}, 2);
            if (found.size() > 60) return;
        }
    }
    size_t total = 0;
};
int main(int ac, char** av) {
    double lim = atof(av[1]);
    int nt = atoi(av[2]);
    vector<Job> Q;
    string l;
    while (getline(cin, l)) {
        istringstream s(l);
        Job j;
        int k;
        s >> j.id >> j.L;
        for (VV* v : {&j.S, &j.T, &j.V}) {
            s >> k;
            v->resize(k);
            for (auto& x : *v) s >> x;
        }
        Q.push_back(j);
    }
    atomic<size_t> nx(0);
    mutex m;
    auto w = [&] {
        for (size_t k; (k = nx++) < Q.size();) {
            auto s = make_unique<Solver>(Q[k]);
            double t = now();
            size_t n0 = 0;
            for (int i = 0; i < s->n; i++) n0 += !s->isS[i];
            s->go(lim);
            lock_guard<mutex> g(m);
            fprintf(stderr, "%s n=%zu triples=%zu tested=%ld %.1fs %s %s\n", Q[k].id.c_str(), n0, s->total,
                    s->tested, now() - t, s->complete ? "full" : "partial", s->found.empty() ? "-" : "FOUND");
            for (auto& o : s->found) {
                printf("%s %zu %zu", Q[k].id.c_str(), n0, o.size());
                for (u64 v : o) printf(" %llu", (unsigned long long)v);
                puts("");
                fflush(stdout);
            }
        }
    };
    vector<thread> T;
    for (int i = 0; i < nt; i++) T.emplace_back(w);
    for (auto& t : T) t.join();
}

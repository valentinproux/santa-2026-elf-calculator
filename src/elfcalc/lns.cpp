// Recherche locale (« détruire et reconstruire ») sur des programmes existants.
//
// Un programme est vu comme un graphe : valeur -> (op, a, b). L'ordre et les registres
// sont recalculés ensuite, donc toute valeur du graphe peut servir d'opérande, pas
// seulement celles présentes dans les 48 registres à un instant donné.
// Un mouvement retire quelques valeurs requises et tout ce qui ne servait qu'à elles,
// puis les reconstruit au plus court. On accepte si ce n'est pas plus long (et parfois
// une instruction de plus), à condition que 48 registres suffisent.
//
// Usage  : lns secondes largeur graine threads proba_plus_un
// Entrée : « id limite nS s... nT t... nI op i j d ... » par ligne.
// Sortie : « id n op i j d ... » par ligne.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <deque>
#include <fstream>
#include <iostream>
#include <mutex>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using u64 = uint64_t;
using u128 = unsigned __int128;
using Rng = std::mt19937_64;
constexpr int REGS = 48;
size_t MAX_POOL = 240;
constexpr int MAX_K = 12;
double PATIENCE = 16;
bool FULL = false;
size_t KEEP = 16;
std::unordered_map<std::string, std::vector<std::vector<u64>>> PIVOTS;
int DEEPMOVE = 0;     // pour mille : recherche par les deux bouts
int CLUSTER = 25;     // % de mouvements qui visent un groupe de cibles liées
size_t DEEP = 600;    // petites valeurs à une instruction essayées comme m ou r
int BIG = 5, RESTARTS = 0;
size_t CASCADE = 8;

struct Recipe { char op; u64 a, b; };
struct Step { char op; u64 a, b, out; };
struct Instr { char op; int i, j, d; };
using Graph = std::unordered_map<u64, Recipe>;
struct Puzzle { std::string id; u64 limit; std::vector<u64> start, targets; std::vector<Instr> prog; };

// Test de divisibilité exacte par une constante : une multiplication, pas de division.
struct Divisor {
    u64 d, inv, maxq; int shift;
    explicit Divisor(u64 x = 1) : d(x) {
        shift = __builtin_ctzll(x);
        const u64 o = x >> shift;
        inv = o * 3 ^ 2;
        for (int i = 0; i < 4; ++i) inv *= 2 - o * inv;
        maxq = ~0ull / x;
    }
    bool divides(u64 n, u64& q) const {
        q = n * inv;
        if (shift) q = (q >> shift) | (q << (64 - shift));
        return q <= maxq;
    }
};

struct Table {
    static constexpr int BITS = 18, FBITS = 20;
    static constexpr uint32_t MASK = (1u << BITS) - 1;
    std::vector<u64> key = std::vector<u64>(MASK + 1);
    std::vector<uint32_t> epoch = std::vector<uint32_t>(MASK + 1, 0);
    std::vector<Recipe> val = std::vector<Recipe>(MASK + 1);
    std::vector<u64> bits = std::vector<u64>(1 << (FBITS - 6));
    uint32_t now = 0;
    static u64 hash(u64 k) { return k * 0x9E3779B97F4A7C15ull; }
    void clear() { ++now; std::fill(bits.begin(), bits.end(), 0); }
    bool has(u64 k) const {
        const u64 h = hash(k), b = h >> (64 - FBITS);
        if (!(bits[b >> 6] >> (b & 63) & 1)) return false;
        return find(k) != nullptr;
    }
    const Recipe* find(u64 k) const {
        for (uint32_t s = hash(k) >> (64 - BITS); epoch[s] == now; s = (s + 1) & MASK)
            if (key[s] == k) return &val[s];
        return nullptr;
    }
    bool insert(u64 k, Recipe r) {
        const u64 h = hash(k);
        uint32_t s = h >> (64 - BITS);
        for (; epoch[s] == now; s = (s + 1) & MASK)
            if (key[s] == k) return false;
        epoch[s] = now; key[s] = k; val[s] = r;
        const u64 b = h >> (64 - FBITS);
        bits[b >> 6] |= 1ull << (b & 63);
        return true;
    }
};

// Filtre de Bloom (deux bits dans un même mot) des valeurs à deux instructions du pool.
struct Reach2 {
    static constexpr int WBITS = 23;  // 2^23 mots de 64 bits = 64 Mio
    std::vector<u64> w;
    static u64 mask(u64 h) { return 1ull << (h & 63) | 1ull << (h >> 6 & 63); }
    void add(u64 v) { const u64 h = v * 0x9E3779B97F4A7C15ull; w[h >> (64 - WBITS)] |= mask(h >> 20); }
    bool maybe(u64 v) const {
        const u64 h = v * 0x9E3779B97F4A7C15ull, m = mask(h >> 20);
        return (w[h >> (64 - WBITS)] & m) == m;
    }
};

enum Form : uint8_t { ROOT, ADD, SUB, RSUB, DIV };
struct Res { u64 v, m, r; int parent; Form form; };

// Valeurs disponibles et valeurs à une instruction.
struct Context {
    u64 limit;
    Table d1;
    std::vector<u64> pool, d1v;  // d1v triée
    std::vector<Divisor> poolDiv, d1Div;

    void build(std::vector<u64> values, u64 lim, Rng& rng) {
        limit = lim;
        pool = std::move(values);
        std::shuffle(pool.begin(), pool.end(), rng);
        if (pool.size() > MAX_POOL) pool.resize(MAX_POOL);
        d1.clear(); d1v.clear();
        for (u64 p : pool) d1.insert(p, {0, p, p});  // op 0 : déjà disponible
        auto add = [&](char op, u64 a, u64 b, u64 v) {
            if (d1.insert(v, {op, a, b})) d1v.push_back(v);
        };
        for (size_t i = 0; i < pool.size(); ++i)
            for (size_t j = i; j < pool.size(); ++j) {
                const u64 a = std::max(pool[i], pool[j]), b = std::min(pool[i], pool[j]);
                if (a + b <= limit) add('+', a, b, a + b);
                if ((u128)a * b <= limit) add('*', a, b, a * b);
                if (a > b) add('-', a, b, a - b);
                if (a % b == 0) add('/', a, b, a / b);
            }
        std::sort(d1v.begin(), d1v.end());
        poolDiv.clear(); d1Div.clear();
        for (u64 p : pool) poolDiv.emplace_back(p);
        for (u64 x : d1v) d1Div.emplace_back(x);
    }
};

struct Search {
    const Context& c;
    Rng& rng;
    size_t width;
    std::vector<Res> nodes;
    std::vector<std::vector<int>> level;
    int expandedTo = 0;

    Search(const Context& ctx, Rng& r, size_t w, u64 target)
        : c(ctx), rng(r), width(w), level(MAX_K + 4) { reset(target); }
    // Réutilise la mémoire d'une recherche précédente (les allocations coûtaient cher).
    void reset(u64 target) {
        nodes.clear();
        for (auto& l : level) l.clear();
        expandedTo = 0;
        nodes.push_back({target, 1, 0, -1, ROOT});
        level[0].push_back(0);
    }
    void push(int cost, u64 v, int parent, u64 m, u64 r, Form f) {
        if (v == 0 || v > c.limit || cost >= (int)level.size()) return;
        nodes.push_back({v, m, r, parent, f});
        level[cost].push_back((int)nodes.size() - 1);
    }
    void divide(int cost, u64 v, int id, const Divisor& m, u64 r) {
        u64 q;
        if (v > r && m.divides(v - r, q)) push(cost, q, id, m.d, r, ADD);
        if (v + r <= c.limit && m.divides(v + r, q)) push(cost, q, id, m.d, r, SUB);
        if (r > v && m.divides(r - v, q)) push(cost, q, id, m.d, r, RSUB);
    }
    void prune(int k) {
        auto& l = level[k];
        const size_t cap = k <= 1 ? 1000 : std::max(4 * width, KEEP);
        auto less = [&](int a, int b) { return nodes[a].v < nodes[b].v; };
        if (l.size() > 4 * cap) {  // les doublons sont rares : 4 * cap suffit largement
            std::nth_element(l.begin(), l.begin() + 4 * cap, l.end(), less);
            l.resize(4 * cap);
        }
        std::sort(l.begin(), l.end(), less);
        l.erase(std::unique(l.begin(), l.end(),
                            [&](int a, int b) { return nodes[a].v == nodes[b].v; }), l.end());
        if (l.size() > cap) l.resize(cap);
    }
    // v = m*Q + R avec R (en valeur absolue) disponible ou à une instruction : une division
    // et quelques recherches dans la table au lieu d'essayer tous les R.
    void reduce(int cost, u64 v, int id, u64 m, int span) {
        const u64 q0 = v / m, t = v - q0 * m;
        if (t == 0) push(cost + 1, q0, id, m, 0, ADD);
        for (int k = -span; k < span; ++k) {
            const __int128 R = (__int128)t + (__int128)k * m;
            const __int128 Q = (__int128)q0 - k;
            if (R == 0 || Q == 0) continue;
            const u64 r = R < 0 ? (u64)-R : (u64)R;
            if (r > c.limit || !c.d1.has(r)) continue;
            const int extra = c.d1.find(r)->op != 0;
            const u64 q = Q < 0 ? (u64)-Q : (u64)Q;
            if ((u128)q * m > c.limit) continue;
            push(cost + 2 + extra, q, id, m, r, Q < 0 ? RSUB : R > 0 ? ADD : SUB);
        }
    }

    // Rend le niveau k définitif (les niveaux < k sont déjà développés).
    void ready(int k) {
        while (expandedTo < k) {
            const int e = expandedTo++;
            const std::vector<int>& l = level[e];  // push n'écrit que dans les niveaux > e
            const size_t wide = e == 0 ? 1 : width / 8 + 1;
            static const Divisor one(1);
            for (size_t n = 0; n < l.size(); ++n) {
                const int id = l[n];
                const u64 v = nodes[id].v;
                const bool dense = n < width;
                u64 q;
                for (size_t i = 0; i < c.pool.size(); ++i) {
                    const Divisor& p = c.poolDiv[i];
                    divide(e + 1, v, id, one, p.d);
                    if (p.d == 1) continue;
                    if ((u128)v * p.d <= c.limit) push(e + 1, v * p.d, id, p.d, 0, DIV);
                    if (!dense) {
                        if (p.divides(v, q)) push(e + 1, q, id, p.d, 0, ADD);
                    } else {
                        if (p.d < 256) {
                            if (p.divides(v, q)) push(e + 1, q, id, p.d, 0, ADD);
                            for (u64 r : c.pool) divide(e + 2, v, id, p, r);
                        } else {
                            reduce(e, v, id, p.d, 3);
                        }
                    }
                }
                if (n < wide)
                    for (u64 x : c.d1v) if (x > 1) reduce(e + 1, v, id, x, 1);
            }
            // T = p*q ± y avec y grand (par exemple un produit) : tous les couples (p, y).
            if (e == 2 && FULL) {
                const u64 v = nodes[0].v;
                u64 q;
                for (const Divisor& p : c.poolDiv) {
                    if (p.d < 64) continue;
                    const size_t from = std::upper_bound(c.d1v.begin(), c.d1v.end(), p.d) - c.d1v.begin();
                    for (size_t i = from; i < c.d1v.size(); ++i) {
                        const u64 y = c.d1v[i];
                        if (y < v) {
                            if (p.divides(v - y, q)) push(3, q, 0, p.d, y, ADD);
                        } else if (p.divides(y - v, q)) push(3, q, 0, p.d, y, RSUB);
                        if (v + y <= c.limit && p.divides(v + y, q)) push(3, q, 0, p.d, y, SUB);
                    }
                }
            }
            prune(e + 1);
        }
    }

    // v = x op y avec x dans xs (triée si `sorted`) et y à une instruction.
    bool pairSearch(u64 v, const std::vector<u64>& xs, const std::vector<Divisor>& ds,
                    bool sorted, Step& last) {
        const Table& d1 = c.d1;
        const size_t n = xs.size();
        if (!n) return false;
        // Les boucles partent d'un point au hasard pour varier les solutions trouvées.
        auto scan = [&](size_t end, auto&& test) {
            if (!end) return false;
            const size_t s = rng() % end;
            for (size_t i = s; i < end; ++i) if (test(i)) return true;
            for (size_t i = 0; i < s; ++i) if (test(i)) return true;
            return false;
        };
        auto upto = [&](u64 bound) {
            return sorted ? size_t(std::upper_bound(xs.begin(), xs.end(), bound) - xs.begin()) : n;
        };
        const u64 root = (u64)std::sqrt((double)v) + 1;
        u64 q;
        auto add = [&](size_t i) {
            if (xs[i] < v && d1.has(v - xs[i])) { last = {'+', v - xs[i], xs[i], v}; return true; }
            return false;
        };
        auto sub = [&](size_t i) {
            if (v + xs[i] <= c.limit && d1.has(v + xs[i])) { last = {'-', v + xs[i], xs[i], v}; return true; }
            return false;
        };
        auto mul = [&](size_t i) {
            if (xs[i] > 1 && ds[i].divides(v, q) && d1.has(q)) { last = {'*', q, xs[i], v}; return true; }
            return false;
        };
        auto div = [&](size_t i) {
            if (xs[i] > 1 && (u128)v * xs[i] <= c.limit && d1.has(v * xs[i])) { last = {'/', v * xs[i], xs[i], v}; return true; }
            return false;
        };
        auto rsub = [&](size_t i) {  // seulement utile quand xs est le pool
            if (xs[i] > v && d1.has(xs[i] - v)) { last = {'-', xs[i], xs[i] - v, v}; return true; }
            return false;
        };
        if (scan(upto(sorted ? root : 0), mul)) return true;
        if (scan(upto(c.limit / v), div)) return true;
        if (rng() & 1) {
            if (scan(upto(v / 2 + 1), add) || scan(upto(c.limit - v), sub)) return true;
        } else {
            if (scan(upto(c.limit - v), sub) || scan(upto(v / 2 + 1), add)) return true;
        }
        return !sorted && scan(n, rsub);
    }

    bool attempt(int total, std::vector<Step>& out) {
        for (int rest = std::min(3, total); rest >= 1; --rest) {
            const int k = total - rest;
            ready(k);
            size_t n = level[k].size();
            if (rest == 3 && k > 1) n = std::min(n, width);
            // Un grand reste a trop peu de chances d'être une combinaison de deux valeurs
            // de D1 (environ |D1|^2 / v) pour payer un balayage complet.
            if (rest == 3 && k > 0) {
                const double bound = (double)c.d1v.size() * c.d1v.size() * PATIENCE;
                while (n > 0 && (double)nodes[level[k][n - 1]].v > bound) --n;
            }
            const size_t s = n ? rng() % n : 0;
            for (size_t i = 0; i < n; ++i) {
                const int id = level[k][(i + s) % n];
                const u64 v = nodes[id].v;
                Step last{0, 0, 0, 0};
                bool ok = false;
                if (rest == 1) {
                    if (c.d1.has(v)) { const Recipe* r = c.d1.find(v); last = {r->op, r->a, r->b, v}; ok = true; }
                } else if (rest == 2) {
                    if (v % 2 == 0 && c.d1.has(v / 2)) { last = {'+', v / 2, v / 2, v}; ok = true; }
                    else ok = pairSearch(v, c.pool, c.poolDiv, false, last);
                } else {
                    ok = pairSearch(v, c.d1v, c.d1Div, true, last);
                }
                if (ok) { build(id, last, out); return true; }
            }
        }
        return false;
    }

    // --- Recherche par les deux bouts ---
    // f(y) pour chaque valeur y obtenue par x op p, avec x dans D1 et p dans le pool.
    template <class F> bool eachTwoStep(F&& f) const {
        for (size_t i = 0; i < c.pool.size(); ++i) {
            const Divisor& p = c.poolDiv[i];
            u64 q;
            for (size_t k = 0; k < c.d1v.size(); ++k) {
                const u64 x = c.d1v[k];
                if (x + p.d <= c.limit && f(x + p.d)) return true;
                if (x != p.d && f(x > p.d ? x - p.d : p.d - x)) return true;
                if (p.d == 1 || x == 1) continue;
                if ((u128)x * p.d <= c.limit && f(x * p.d)) return true;
                if (p.divides(x, q) && f(q)) return true;
                if (x < p.d && c.d1Div[k].divides(p.d, q) && f(q)) return true;
            }
        }
        return false;
    }
    void fill(Reach2& far) const {
        far.w.assign(1ull << Reach2::WBITS, 0);
        eachTwoStep([&](u64 v) { far.add(v); return false; });
    }

    // Solutions de coût `total` (4 à 6) dont une branche coûte deux instructions.
    bool deep(int total, const Reach2& far, std::chrono::steady_clock::time_point until,
              std::vector<Step>& out) {
        // v (sous `parent`) est-il vraiment à deux instructions ?
        auto hit = [&](u64 v, int parent, u64 m, u64 r, Form f) {
            if (v == 0 || v > c.limit || !far.maybe(v)) return false;
            Step last{0, 0, 0, 0};
            if (!pairSearch(v, c.pool, c.poolDiv, false, last)) return false;
            nodes.push_back({v, m, r, parent, f});
            build((int)nodes.size() - 1, last, out);
            return true;
        };
        auto split = [&](u64 v, int id, u64 x) {  // v = y op x, y à deux instructions
            if (v > x && hit(v - x, id, 1, x, ADD)) return true;
            if (v + x <= c.limit && hit(v + x, id, 1, x, SUB)) return true;
            return x > v && hit(x - v, id, 1, x, RSUB);
        };
        auto join = [&](int id) {  // coût + 4
            const u64 v = nodes[id].v;
            u64 q;
            for (size_t k = 0; k < c.d1v.size(); ++k) {
                const u64 x = c.d1v[k];
                if (split(v, id, x)) return true;
                if (x == 1) continue;
                if (c.d1Div[k].divides(v, q) && hit(q, id, x, 0, ADD)) return true;
                if ((u128)v * x <= c.limit && hit(v * x, id, x, 0, DIV)) return true;
            }
            return false;
        };
        auto late = [&] { return std::chrono::steady_clock::now() > until; };
        const u64 T = nodes[0].v;
        if (total == 4) return join(0);
        ready(total - 4);
        if (total == 5) {
            u64 q;
            // T = m*q + r avec m dans le pool et r dans D1, ou l'inverse.
            auto affine = [&](const Divisor& m, u64 r) {
                if (T > r && m.divides(T - r, q) && hit(q, 0, m.d, r, ADD)) return true;
                if (T + r <= c.limit && m.divides(T + r, q) && hit(q, 0, m.d, r, SUB)) return true;
                return r > T && m.divides(r - T, q) && hit(q, 0, m.d, r, RSUB);
            };
            for (const Divisor& p : c.poolDiv) if (p.d > 1)
                for (u64 x : c.d1v) if (affine(p, x)) return true;
            for (const Divisor& x : c.d1Div) if (x.d > 1)
                for (u64 p : c.pool) if (affine(x, p)) return true;
            if (late()) return false;
            if (eachTwoStep([&](u64 y) { return split(T, 0, y); })) return true;
        }
        const std::vector<int> l = level[total - 4];
        for (int id : l) {
            if (late()) return false;
            if (join(id)) return true;
        }
        return false;
    }

    void build(int id, Step last, std::vector<Step>& out) {
        out.clear();
        std::unordered_set<u64> have(c.pool.begin(), c.pool.end());
        auto emit = [&](char op, u64 a, u64 b, u64 v) {
            if (have.insert(v).second) out.push_back({op, a, b, v});
        };
        auto need = [&](u64 v) {
            if (have.count(v)) return;
            if (!c.d1.has(v)) {  // valeur à deux instructions
                Step s{0, 0, 0, 0};
                pairSearch(v, c.pool, c.poolDiv, false, s);
                for (u64 x : {s.a, s.b}) if (!have.count(x)) {
                    const Recipe* r = c.d1.find(x);
                    emit(r->op, r->a, r->b, x);
                }
                emit(s.op, s.a, s.b, v);
                return;
            }
            const Recipe* r = c.d1.find(v);
            emit(r->op, r->a, r->b, v);
        };
        if (last.op) { need(last.a); need(last.b); }
        if (last.op) emit(last.op, last.a, last.b, last.out);
        for (int k = id; nodes[k].parent >= 0; k = nodes[k].parent) {
            const Res& n = nodes[k];
            const u64 goal = nodes[n.parent].v;
            if (n.form == DIV) { need(n.m); emit('/', n.v, n.m, goal); continue; }
            u64 w = n.v;
            if (n.m > 1) { need(n.m); w = n.v * n.m; emit('*', n.v, n.m, w); }
            if (n.r) {
                need(n.r);
                if (n.form == ADD) emit('+', w, n.r, goal);
                if (n.form == SUB) emit('-', w, n.r, goal);
                if (n.form == RSUB) emit('-', n.r, w, goal);
            }
        }
    }
};

// Ordonne le graphe et alloue les registres. Faux si 48 registres ne suffisent pas.
// `rank` donne la position de chaque valeur dans l'ordre précédent, qui était faisable :
// on part de là, puis on améliore par échanges de voisins qui réduisent le nombre de
// valeurs vivantes. En secours, un ordonnancement glouton randomisé.
struct Scheduler {
    const Puzzle& pz;
    Rng& rng;
    std::vector<u64> vals;
    int S = 0, N = 0;
    std::vector<int> A, B, uses0, wait0, last, order;
    std::vector<char> op;
    std::vector<std::vector<int>> users;

    Scheduler(const Puzzle& p, const Graph& g, Rng& r) : pz(p), rng(r), vals(p.start) {
        std::unordered_map<u64, int> index;
        for (auto& [v, rec] : g) vals.push_back(v);
        for (size_t i = 0; i < vals.size(); ++i) index[vals[i]] = (int)i;
        S = (int)pz.start.size(); N = (int)vals.size();
        A.assign(N, -1); B.assign(N, -1); uses0.assign(N, 0); wait0.assign(N, 0); op.assign(N, 0);
        users.resize(N);
        for (int i = S; i < N; ++i) {
            const Recipe& r = g.at(vals[i]);
            op[i] = r.op; A[i] = index.at(r.a); B[i] = index.at(r.b);
            use(A[i], i);
            if (B[i] != A[i]) use(B[i], i);
        }
    }
    void use(int x, int i) { ++uses0[x]; users[x].push_back(i); if (x >= S) ++wait0[i]; }

    // Ordre topologique qui suit au mieux les rangs donnés.
    void byRank(const std::unordered_map<u64, double>& rank) {
        std::vector<double> pr(N, -1);
        std::vector<int> wait = wait0;
        std::set<std::pair<double, int>> ready;
        order.clear();
        auto prio = [&](int i) {
            auto it = rank.find(vals[i]);
            return it != rank.end() ? it->second : std::max(pr[A[i]], pr[B[i]]) + 1e-6;
        };
        for (int i = S; i < N; ++i) if (!wait[i]) ready.insert({pr[i] = prio(i), i});
        while (!ready.empty()) {
            const int i = ready.begin()->second;
            ready.erase(ready.begin());
            order.push_back(i);
            for (int u : users[i]) if (--wait[u] == 0) ready.insert({pr[u] = prio(u), u});
        }
    }

    // Ordre glouton : exécuter d'abord ce qui libère des registres.
    void byGreedy(double noise) {
        std::vector<int> uses = uses0, wait = wait0, ready, stamp(N, 0);
        std::vector<double> bias(N);
        for (auto& b : bias) b = (rng() % 1000) / 1000.0 * noise;
        for (int i = S; i < N; ++i) if (!wait[i]) ready.push_back(i);
        order.clear();
        while (!ready.empty()) {
            size_t bi = 0; double best = 1e9;
            for (size_t k = 0; k < ready.size(); ++k) {
                const int i = ready[k];
                double s = (uses[i] > 0) - (uses[A[i]] == 1);
                if (B[i] != A[i]) s -= uses[B[i]] == 1;
                s -= 0.3 / uses[A[i]] + 0.3 / uses[B[i]];
                s -= 0.2 * std::max(stamp[A[i]], stamp[B[i]]) / (order.size() + 1.0);
                for (int u : users[i]) if (wait[u] == 1) { s -= 0.3; break; }
                s += bias[i];
                if (s < best) { best = s; bi = k; }
            }
            const int i = ready[bi];
            ready[bi] = ready.back(); ready.pop_back();
            --uses[A[i]];
            if (B[i] != A[i]) --uses[B[i]];
            order.push_back(i);
            stamp[i] = (int)order.size();
            for (int u : users[i]) if (--wait[u] == 0) ready.push_back(u);
        }
    }

    int peak() {
        last.assign(N, -1);
        for (int k = 0; k < (int)order.size(); ++k) last[A[order[k]]] = last[B[order[k]]] = k;
        int live = 0, top = 0;
        for (int i = 0; i < S; ++i) live += last[i] >= 0;
        for (int k = 0; k < (int)order.size(); ++k) {
            const int i = order[k];
            live -= last[A[i]] == k;
            if (B[i] != A[i]) live -= last[B[i]] == k;
            ++live;                       // le résultat occupe un registre, même s'il ne sert plus
            top = std::max(top, live);
            live -= uses0[i] == 0;
        }
        return top;
    }

    // Échanges de voisins ; `last` doit être à jour (voir peak).
    void sweep(bool forward) {
        const int n = (int)order.size();
        for (int s = 0; s + 1 < n; ++s) {
            const int k = forward ? s : n - 2 - s;
            const int v = order[k], w = order[k + 1];
            if (A[w] == v || B[w] == v) continue;
            auto shares = [&](int x, int y) { return A[y] == x || B[y] == x; };
            int nv = uses0[v] > 0, nw = uses0[w] > 0;
            nv -= last[A[v]] == k; if (B[v] != A[v]) nv -= last[B[v]] == k;
            nw -= last[A[w]] == k + 1 && !shares(A[w], v);
            if (B[w] != A[w]) nw -= last[B[w]] == k + 1 && !shares(B[w], v);
            if (nw > nv || (nw == nv && (rng() & 1))) continue;
            order[k] = w; order[k + 1] = v;
            for (int x : {A[w], B[w]}) if (last[x] == k + 1 && !shares(x, v)) last[x] = -2;
            for (int x : {A[v], B[v]}) if (last[x] == k) last[x] = k + 1;
            for (int x : {A[w], B[w]}) if (last[x] == -2) last[x] = k;
        }
    }

    bool improve(int sweeps) {
        if ((int)order.size() != N - S) return false;  // cycle : ne doit pas arriver
        if (peak() <= REGS) return true;
        for (int i = 0; i < sweeps; ++i) {
            sweep(i & 1);
            if (i % 8 == 7 && peak() <= REGS) return true;
        }
        return peak() <= REGS;
    }

    bool run(const std::unordered_map<u64, double>& rank, int tries, std::vector<Instr>& out) {
        bool ok = false;
        if (!rank.empty()) { byRank(rank); ok = improve(160); }
        for (int t = 0; t < tries && !ok; ++t) { byGreedy(t ? 0.9 : 0.1); ok = improve(80); }
        if (ok) emit(out);
        return ok;
    }

    void emit(std::vector<Instr>& out) {
        peak();
        std::vector<int> where(N, -1), freeRegs;
        for (int r = REGS - 1; r >= 0; --r) {
            if (r < S && last[r] >= 0) where[r] = r;
            else freeRegs.push_back(r);
        }
        out.clear();
        for (int k = 0; k < (int)order.size(); ++k) {
            const int i = order[k], ra = where[A[i]], rb = where[B[i]];
            if (last[A[i]] == k) freeRegs.push_back(ra);
            if (B[i] != A[i] && last[B[i]] == k) freeRegs.push_back(rb);
            out.push_back({op[i], ra, rb, freeRegs.back()});
            if (uses0[i]) { where[i] = freeRegs.back(); freeRegs.pop_back(); }
        }
    }
};

struct Stats { long iters = 0, noFind = 0, regs = 0, ups = 0, cl = 0, clGain = 0, gain = 0, deep = 0, deepRuns = 0, deepGain = 0; };

struct Lns {
    const Puzzle& pz;
    Rng rng;
    size_t width;
    double upProb;
    std::chrono::steady_clock::time_point deadline;
    std::unordered_set<u64> starts, targets;
    Context ctx;
    std::deque<Search> searches;
    Graph cur;
    std::vector<Instr> best;
    Stats st;

    Lns(const Puzzle& p, u64 seed, size_t w, double up)
        : pz(p), rng(seed), width(w), upProb(up), starts(p.start.begin(), p.start.end()) {
        for (u64 t : p.targets) if (!starts.count(t)) targets.insert(t);
        std::vector<u64> reg(REGS, 0);
        std::copy(p.start.begin(), p.start.end(), reg.begin());
        for (const Instr& i : p.prog) {
            const u64 a = reg[i.i], b = reg[i.j];
            const u64 v = i.op == '+' ? a + b : i.op == '-' ? a - b : i.op == '*' ? a * b : a / b;
            if (!starts.count(v)) cur.emplace(v, Recipe{i.op, a, b});
            reg[i.d] = v;
        }
        best = p.prog;
        cleanup(cur, {});
        std::vector<Instr> o;
        if (cur.size() < best.size() && place(cur, 50, o)) best = o;
    }

    // Ordonne g et mémorise l'ordre trouvé comme point de départ du suivant.
    std::unordered_map<u64, double> rank;
    bool place(const Graph& g, int tries, std::vector<Instr>& out) {
        Scheduler s(pz, g, rng);
        if (!s.run(rank, tries, out)) return false;
        rank.clear();
        for (size_t k = 0; k < s.order.size(); ++k) rank[s.vals[s.order[k]]] = (double)k;
        return true;
    }

    // Supprime les valeurs inutiles.
    void cleanup(Graph& g, const std::unordered_set<u64>& keep) const {
        std::unordered_map<u64, int> uses;
        for (auto& [v, r] : g) { ++uses[r.a]; ++uses[r.b]; }
        std::vector<u64> dead;
        auto useless = [&](u64 v) { return !targets.count(v) && !keep.count(v) && uses[v] == 0; };
        for (auto& [v, r] : g) if (useless(v)) dead.push_back(v);
        while (!dead.empty()) {
            const u64 v = dead.back(); dead.pop_back();
            auto it = g.find(v);
            if (it == g.end()) continue;
            const Recipe r = it->second;
            g.erase(it);
            --uses[r.a]; --uses[r.b];
            for (u64 x : {r.a, r.b}) if (g.count(x) && useless(x)) dead.push_back(x);
        }
    }

    std::vector<u64> available(const Graph& g) const {
        std::unordered_set<u64> ok(starts);
        std::vector<std::pair<u64, Recipe>> left(g.begin(), g.end());
        for (bool more = true; more;) {
            more = false;
            for (size_t i = 0; i < left.size();) {
                const Recipe& r = left[i].second;
                if (ok.count(r.a) && ok.count(r.b)) {
                    ok.insert(left[i].first); left[i] = left.back(); left.pop_back(); more = true;
                } else ++i;
            }
        }
        return {ok.begin(), ok.end()};
    }

    bool move() {
        if (cur.empty()) return false;
        ++st.iters;
        bool wasCluster = false;
        Graph g = cur;
        std::vector<u64> all;
        for (auto& [v, r] : cur) all.push_back(v);
        std::vector<u64> tg(targets.begin(), targets.end());
        std::sort(all.begin(), all.end()); std::sort(tg.begin(), tg.end());
        std::unordered_set<u64> missing;
        std::unordered_map<u64, Link> links;
        const int kind = rng() % 10;
        if ((int)(rng() % 100) < CLUSTER && destroyCluster(missing, links)) {
            ++st.cl; wasCluster = true;
        } else if (kind < 3) {
            missing.insert(tg[rng() % tg.size()]);
        } else if (kind < 6) {
            for (int k = 2 + rng() % BIG; k--;) missing.insert(tg[rng() % tg.size()]);
        } else if (kind < 7) {
            missing.insert(all[rng() % all.size()]);  // n'importe quelle valeur, reconstruite à l'identique
        } else {
            // Une valeur intermédiaire disparaît : on refait les cibles qui en dépendent.
            std::vector<u64> todo{all[rng() % all.size()]};
            std::unordered_set<u64> seen;
            while (!todo.empty()) {
                const u64 x = todo.back(); todo.pop_back();
                if (!seen.insert(x).second) continue;
                if (targets.count(x)) { missing.insert(x); continue; }
                g.erase(x);
                for (auto& [v, r] : cur) if (r.a == x || r.b == x) todo.push_back(v);
            }
            if (missing.size() > CASCADE) return false;
        }
        for (u64 v : missing) g.erase(v);
        cleanup(g, missing);
        long budget = (long)cur.size() + (rng() % 100000 < upProb * 100000 ? 1 : 0);

        if (!rebuild(g, missing, budget, links)) { ++st.noFind; return false; }
        cleanup(g, {});
        if ((long)g.size() > budget) return false;
        std::vector<Instr> o;
        if (!place(g, 4, o)) { ++st.regs; return false; }
        if (g.size() > cur.size()) ++st.ups;
        if (g.size() < cur.size()) (wasCluster ? st.clGain : st.gain) += cur.size() - g.size();
        cur = std::move(g);
        if (best.empty() || o.size() < best.size()) best = o;
        return true;
    }

    bool required(u64 v, const Graph& g) const {
        if (targets.count(v)) return true;
        for (auto& [x, r] : g) if (r.a == v || r.b == v) return true;
        return false;
    }

    struct Link { u64 via; int cost; };
    static double estimate(u64 v) { return std::max(1.0, (64 - __builtin_clzll(v)) / 9.0); }

    // Les cibles partagent souvent une valeur cachée w (T1 = 2w + 45, T2 = 22w + 25...).
    // On remonte chaque cible d'une ou deux instructions et on cherche les valeurs
    // communes à plusieurs cibles ; les plus rentables deviennent des cibles à leur tour.
    struct Pre { u64 w; int t, cost; };
    struct Cluster { u64 w; double gain; std::vector<std::pair<int, int>> uses; };  // (cible, coût)

    // Antécédents w de T : T = w*m ± r, avec m et r disponibles (coût 0) ou à une
    // instruction et petits (coût 1).
    void precursors(u64 T, int t, std::vector<Pre>& pre) const {
        const u64 least = (u64)std::cbrt((double)T);
        auto put = [&](u64 w, int cost) { if (w > least && w > 256) pre.push_back({w, t, cost}); };
        u64 q;
        const size_t small = std::min<size_t>(DEEP, std::upper_bound(ctx.d1v.begin(), ctx.d1v.end(), least) - ctx.d1v.begin());
        put(T, 0);
        for (u64 r : ctx.pool) if (T > r) put(T - r, 1);
        for (size_t k = 0; k < small; ++k) put(T - ctx.d1v[k], 2);
        auto with = [&](const Divisor& m, int extra) {
            if (m.divides(T, q)) put(q, 1 + extra);
            for (u64 r : ctx.pool) {
                if (T > r && m.divides(T - r, q)) put(q, 2 + extra);
                if (T + r <= pz.limit && m.divides(T + r, q)) put(q, 2 + extra);
            }
        };
        for (const Divisor& m : ctx.poolDiv) {
            if (m.d == 1 || m.d >= T) continue;
            with(m, 0);
            for (size_t k = 0; k < small; ++k) {
                const u64 r = ctx.d1v[k];
                if (m.divides(T - r, q)) put(q, 3);
                if (T + r <= pz.limit && m.divides(T + r, q)) put(q, 3);
            }
        }
        for (size_t k = 0; k < small; ++k) if (ctx.d1v[k] > 1) with(ctx.d1Div[k], 1);
    }

    // Valeurs w communes à plusieurs cibles, de la plus rentable à la moins rentable.
    std::vector<Cluster> clusters(const std::vector<u64>& ts, const std::vector<double>& est,
                                  const std::unordered_set<u64>& avail, double least) {
        std::vector<Pre> pre;
        for (size_t t = 0; t < ts.size(); ++t) if (est[t] > 0) precursors(ts[t], (int)t, pre);
        std::sort(pre.begin(), pre.end(), [](const Pre& a, const Pre& b) {
            return a.w != b.w ? a.w < b.w : a.t != b.t ? a.t < b.t : a.cost < b.cost;
        });
        std::vector<Cluster> out;
        for (size_t i = 0, j; i < pre.size(); i = j) {
            for (j = i + 1; j < pre.size() && pre[j].w == pre[i].w;) ++j;
            if (pre[i].t == pre[j - 1].t) continue;
            const u64 w = pre[i].w;
            double gain = -estimate(w);
            int n = 0;
            for (size_t k = i; k < j; ++k) {
                if (k > i && pre[k].t == pre[k - 1].t) continue;
                if (pre[k].cost == 0) { gain += estimate(w); ++n; }  // w est déjà une cible
                else if (ts[pre[k].t] > w && est[pre[k].t] > pre[k].cost) { gain += est[pre[k].t] - pre[k].cost; ++n; }
            }
            if (n < 2) continue;
            gain += (rng() % 1000) / 1000.0 * 0.8 - 0.4;  // départage au hasard
            if (gain < least || ctx.d1.has(w) || avail.count(w)) continue;
            Cluster c{w, gain, {}};
            for (size_t k = i; k < j; ++k)
                if ((k == i || pre[k].t != pre[k - 1].t) && pre[k].cost && ts[pre[k].t] > w)
                    c.uses.push_back({pre[k].t, pre[k].cost});
            out.push_back(std::move(c));
        }
        std::sort(out.begin(), out.end(), [](const Cluster& a, const Cluster& b) { return a.gain > b.gain; });
        return out;
    }

    void shareIntermediates(std::unordered_set<u64>& missing, std::unordered_map<u64, Link>& links,
                            const std::unordered_set<u64>& avail) {
        std::vector<u64> ts(missing.begin(), missing.end());
        std::sort(ts.begin(), ts.end());
        std::vector<double> est(ts.size());
        for (size_t t = 0; t < ts.size(); ++t) {
            auto l = links.find(ts[t]);
            est[t] = l != links.end() && missing.count(l->second.via) ? 0 : estimate(ts[t]);
        }
        for (const Cluster& c : clusters(ts, est, avail, 0.3)) {
            double gain = missing.count(c.w) ? 0 : -estimate(c.w);
            for (auto [t, cost] : c.uses) gain += std::max(0.0, est[t] - cost);
            if (gain < 0.3) continue;
            for (auto [t, cost] : c.uses)
                if (est[t] > cost) { links[ts[t]] = {c.w, cost}; est[t] = 0; }
            missing.insert(c.w);
        }
    }

    // Groupes de cibles liées dans le programme courant, recalculés de temps en temps.
    std::vector<Cluster> groups;
    std::vector<u64> groupTargets;
    int groupAge = 0;
    bool destroyCluster(std::unordered_set<u64>& missing, std::unordered_map<u64, Link>& links) {
        if (groupAge-- <= 0) {
            groupAge = 40;
            groupTargets.assign(targets.begin(), targets.end());
            std::sort(groupTargets.begin(), groupTargets.end());
            const std::vector<u64> ready = available(cur);
            ctx.build(ready, pz.limit, rng);
            std::vector<double> est;
            for (u64 t : groupTargets) est.push_back(estimate(t));
            groups = clusters(groupTargets, est, {ready.begin(), ready.end()}, 0.0);
            if (groups.size() > 400) groups.resize(400);
        }
        if (groups.empty()) return false;
        const double u = (rng() % 1000000) / 1e6;
        const Cluster& c = groups[size_t(u * u * groups.size())];
        if (cur.count(c.w)) return false;
        for (auto [t, cost] : c.uses) {
            if (missing.size() >= CASCADE) break;
            missing.insert(groupTargets[t]);
            links[groupTargets[t]] = {c.w, cost};
        }
        missing.insert(c.w);
        return true;
    }

    // Reprend une cible et cherche, presque exhaustivement, une instruction de moins.
    Reach2 far;
    bool deepMove() {
        ++st.deep;
        std::vector<u64> tg(targets.begin(), targets.end());
        std::sort(tg.begin(), tg.end());
        for (int attempt = 0; attempt < 20; ++attempt) {
            const u64 t = tg[rng() % tg.size()];
            Graph g = cur;
            g.erase(t);
            cleanup(g, {t});
            const int cost = (int)(cur.size() - g.size());
            if (cost < 5 || cost > 7 || !tried.insert({t, cur.size()}).second) continue;
            const std::vector<u64> ready = available(g);
            ctx.build(ready, pz.limit, rng);
            Search s(ctx, rng, 100, t);
            std::vector<Step> steps;
            s.fill(far);
            const auto until = std::min(deadline, std::chrono::steady_clock::now() + std::chrono::milliseconds(3000));
            bool found = false;
            for (int k = 4; k < cost && !found; ++k) found = s.deep(k, far, until, steps);
            ++st.deepRuns;
            if (!found) return false;
            const std::unordered_set<u64> avail(ready.begin(), ready.end());
            for (const Step& q : steps) if (!avail.count(q.out)) g[q.out] = {q.op, q.a, q.b};
            cleanup(g, {});
            std::vector<Instr> o;
            if (g.size() >= cur.size() || !place(g, 8, o)) { ++st.regs; return false; }
            st.deepGain += cur.size() - g.size();
            cur = std::move(g);
            if (o.size() < best.size()) best = o;
            return true;
        }
        return false;
    }
    std::set<std::pair<u64, size_t>> tried;

    // Produit toutes les valeurs manquantes, la moins chère d'abord.
    bool rebuild(Graph& g, std::unordered_set<u64>& missing, long budget,
                 std::unordered_map<u64, Link> links = {}) {
        std::vector<Step> steps;
        bool share = true;
        while (!missing.empty()) {
            const std::vector<u64> ready = available(g);
            const std::unordered_set<u64> avail(ready.begin(), ready.end());
            // Un antécédent peut être devenu disponible grâce à une autre cible.
            for (auto it = missing.begin(); it != missing.end();) it = avail.count(*it) ? missing.erase(it) : std::next(it);
            if (missing.empty()) break;
            ctx.build(ready, pz.limit, rng);
            if (std::chrono::steady_clock::now() > deadline) return false;
            if (missing.size() > 1 && share && (budget >= 4000 || rng() % 4 == 0)) shareIntermediates(missing, links, avail);
            std::vector<u64> order(missing.begin(), missing.end());
            std::sort(order.begin(), order.end());
            std::shuffle(order.begin(), order.end(), rng);
            for (size_t i = 0; i < order.size(); ++i) {
                if (i < searches.size()) searches[i].reset(order[i]);
                else searches.emplace_back(ctx, rng, width, order[i]);
            }
            bool found = false;
            const int cap = budget >= 4000 ? MAX_K : 8;
            for (int k = 1; k < cap && !found; ++k) {
                if ((long)g.size() + k + (long)missing.size() - 1 > budget) break;
                for (size_t i = 0; i < order.size(); ++i) {
                    // Une cible qui attend un antécédent n'est pas refaite de zéro à prix fort.
                    auto l = links.find(order[i]);
                    if (l != links.end() && missing.count(l->second.via) && k > l->second.cost + 1) continue;
                    if (searches[i].attempt(k, steps)) { found = true; break; }
                }
            }
            if (!found) {
                // Un antécédent choisi peut être trop cher : on l'abandonne avant de renoncer.
                bool dropped = false;
                for (u64 t : order) if (!required(t, g)) { missing.erase(t); dropped = true; }
                share = false;
                if (dropped && budget >= 4000) continue;
                return false;
            }
            // Le pool est un échantillon : une étape peut recalculer une valeur déjà disponible.
            // On garde alors l'ancienne recette, sinon un cycle est possible.
            for (const Step& s : steps) {
                if (!avail.count(s.out)) g[s.out] = {s.op, s.a, s.b};
                missing.erase(s.out);
            }
        }
        return true;
    }

    // Repart de zéro : `seeds` petites valeurs, puis toutes les cibles.
    bool scratch(int seeds, int bitsWanted, bool hubs = false) {
        Graph g;
        for (int i = 0; i < seeds; ++i) {
            ctx.build(available(g), pz.limit, rng);
            if (ctx.d1v.empty()) break;
            // Taille visée tirée au sort, pour des graines d'ordres de grandeur variés.
            const u64 goal = 1ull << (rng() % bitsWanted + 1);
            size_t k = std::lower_bound(ctx.d1v.begin(), ctx.d1v.end(), goal) - ctx.d1v.begin();
            k = std::min<size_t>(k + rng() % 3, ctx.d1v.size() - 1);
            const u64 v = ctx.d1v[k];
            g[v] = *ctx.d1.find(v);
        }
        std::unordered_set<u64> missing(targets);
        // Pivots détectés par pivots.cpp : un ensemble, surtout le meilleur, avec un peu de hasard.
        auto known = PIVOTS.find(pz.id.substr(0, pz.id.find('#')));
        if (hubs && known != PIVOTS.end()) {
            const auto& sets = known->second;
            const double u = (rng() % 1000000) / 1e6;
            for (u64 h : sets[size_t(u * u * sets.size())])
                if (rng() % 100 < (h >= 400 ? 92 : 30) && h <= pz.limit && !starts.count(h) && !g.count(h))
                    missing.insert(h);
        }
        if (!rebuild(g, missing, 4000)) return false;
        cleanup(g, {});
        std::vector<Instr> o;
        rank.clear();
        const bool ok = place(g, 50, o);
        if (!ok) return false;
        if (cur.empty() || g.size() < cur.size()) cur = std::move(g);
        if (best.empty() || o.size() < best.size()) best = o;
        return true;
    }
};

int main(int argc, char** argv) {
    const double seconds = argc > 1 ? std::atof(argv[1]) : 10;
    const size_t width = argc > 2 ? std::atoi(argv[2]) : 60;
    const u64 seed = argc > 3 ? std::atoll(argv[3]) : 1;
    const int threads = argc > 4 ? std::atoi(argv[4]) : 8;
    const double up = argc > 5 ? std::atof(argv[5]) : 0.02;
    if (argc > 6) RESTARTS = std::atoi(argv[6]);
    if (argc > 7) BIG = std::atoi(argv[7]);
    if (argc > 8) CASCADE = std::atoi(argv[8]);
    if (std::getenv("POOL")) MAX_POOL = std::atoi(std::getenv("POOL"));
    if (std::getenv("FULL")) FULL = std::atoi(std::getenv("FULL"));
    if (std::getenv("KEEP")) KEEP = std::atoi(std::getenv("KEEP"));
    if (std::getenv("DEEP")) DEEP = std::atoi(std::getenv("DEEP"));
    if (std::getenv("CL")) CLUSTER = std::atoi(std::getenv("CL"));
    if (std::getenv("DM")) DEEPMOVE = std::atoi(std::getenv("DM"));
    if (const char* file = std::getenv("PIVOTS")) {
        std::ifstream in(file);
        for (std::string line; std::getline(in, line);) {
            std::istringstream f(line);
            std::string id, word;
            f >> id >> word;
            auto& sets = PIVOTS[id];
            bool first = true;  // le premier nombre de chaque ensemble est son coût
            sets.emplace_back();
            while (f >> word) {
                if (word == "|") { sets.emplace_back(); first = true; }
                else if (first) first = false;
                else sets.back().push_back(std::stoull(word));
            }
        }
    }
    if (std::getenv("PAT")) PATIENCE = std::atof(std::getenv("PAT"));
    std::vector<Puzzle> puzzles;
    for (std::string line; std::getline(std::cin, line);) {
        std::istringstream in(line);
        Puzzle p; size_t n;
        in >> p.id >> p.limit >> n; p.start.resize(n); for (auto& v : p.start) in >> v;
        in >> n; p.targets.resize(n); for (auto& v : p.targets) in >> v;
        in >> n; p.prog.resize(n); for (auto& i : p.prog) in >> i.op >> i.i >> i.j >> i.d;
        puzzles.push_back(p);
    }
    std::atomic<size_t> next{0};
    std::mutex lock;
    std::vector<std::thread> workers;
    for (int t = 0; t < threads; ++t) workers.emplace_back([&] {
        for (size_t k; (k = next++) < puzzles.size();) {
            const Puzzle& p = puzzles[k];
            Lns s(p, seed * 1000003 + k, width, up);
            const auto begin = std::chrono::steady_clock::now();
            s.deadline = begin + std::chrono::milliseconds((long)(seconds * 1000));
            for (int i = 0; i < RESTARTS; ++i) s.scratch(s.rng() % 9, 6 + s.rng() % 4, s.rng() % 8 != 0);
            // Inutile de continuer une fois la borne atteinte (une instruction par cible).
            while (CLUSTER >= 0 && (s.best.empty() || s.best.size() > s.targets.size()) &&
                   std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count() < seconds)
                if (s.cur.empty()) s.scratch(s.rng() % 9, 8);
                else if ((int)(s.rng() % 1000) < DEEPMOVE) s.deepMove();
                else s.move();
            std::lock_guard<std::mutex> g(lock);
            std::cout << p.id << ' ' << s.best.size();
            for (auto& i : s.best) std::cout << ' ' << i.op << ' ' << i.i << ' ' << i.j << ' ' << i.d;
            std::cout << std::endl;
            std::cerr << p.id << " bits=" << 64 - __builtin_clzll(p.limit) << " cibles=" << s.targets.size()
                      << " avant=" << p.prog.size() << " apres=" << s.best.size() << " iter=" << s.st.iters
                      << " introuvable=" << s.st.noFind << " registres=" << s.st.regs << " +1=" << s.st.ups << " groupes=" << s.st.cl << " gainG=" << s.st.clGain << " gain=" << s.st.gain << " deep=" << s.st.deepRuns << " gainD=" << s.st.deepGain << '\n';
        }
    });
    for (auto& w : workers) w.join();
}

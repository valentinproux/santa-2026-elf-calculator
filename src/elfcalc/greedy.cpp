// Solveur glouton. A chaque tour, on produit la cible restante la moins chère à
// partir des valeurs présentes dans les registres (le « pool »).
//
// Coût d'une cible : on part de la cible et on remonte. Un « reste » v est une
// valeur qui, une fois produite, donne la cible en c instructions. Fins possibles
// (D1 = valeurs atteignables en une instruction depuis le pool) :
//   v dans D1            -> c + 1
//   v = x op p, x dans D1 -> c + 2
//   v = x op y dans D1    -> c + 3
// Sinon on réduit v (v = m*q, m*q + r, m*q - r, r - m*q, v ± p, v*p) et on garde les
// `width` plus petits restes de chaque niveau.
//
// Entrée  : par ligne « id limite nS s... nT t... ».
// Sortie  : par ligne « id n op i j d op i j d ... ».
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using u64 = uint64_t;
using u128 = unsigned __int128;
constexpr int REGS = 48;
constexpr int MAX_COST = 60;
constexpr size_t WIDE = 1;

struct Instr { char op; int i, j, d; };
struct Step { char op; u64 a, b, out; };  // instruction exprimée en valeurs
struct Recipe { char op; u64 a, b; };
struct Puzzle { std::string id; u64 limit; std::vector<u64> start, targets; };

// Table de hachage à adressage ouvert, vidée en O(1) par changement d'époque.
struct Table {
    static constexpr int BITS = 15;
    static constexpr uint32_t MASK = (1u << BITS) - 1;
    std::vector<u64> key = std::vector<u64>(MASK + 1);
    std::vector<uint32_t> epoch = std::vector<uint32_t>(MASK + 1, 0);
    std::vector<Recipe> val = std::vector<Recipe>(MASK + 1);
    uint32_t now = 0;
    std::vector<u64> bits = std::vector<u64>(1 << 11);  // préfiltre tenant dans le cache L1
    static uint32_t slot(u64 k) { return (k * 0x9E3779B97F4A7C15ull) >> (64 - BITS); }
    static uint32_t bit(u64 k) { return (k * 0x9E3779B97F4A7C15ull) >> 47; }
    void clear() { ++now; std::fill(bits.begin(), bits.end(), 0); }
    const Recipe* find(u64 k) const {
        const uint32_t b = bit(k);
        if (!(bits[b >> 6] >> (b & 63) & 1)) return nullptr;
        for (uint32_t s = slot(k); epoch[s] == now; s = (s + 1) & MASK)
            if (key[s] == k) return &val[s];
        return nullptr;
    }
    bool insert(u64 k, Recipe r) {
        uint32_t s = slot(k);
        for (; epoch[s] == now; s = (s + 1) & MASK)
            if (key[s] == k) return false;
        epoch[s] = now; key[s] = k; val[s] = r;
        bits[bit(k) >> 6] |= 1ull << (bit(k) & 63);
        return true;
    }
};

// Reste : `parent` s'obtient par w = v*m puis (w+r, w-r ou r-w), ou v+r, v-r, r-v, v/m.
enum Form { ROOT, ADD, SUB, RSUB, DIV };
struct Node { u64 v; int parent; u64 m, r; Form form; };

struct Search {
    const Table& d1;
    const std::vector<u64>& pool;
    const std::vector<u64>& d1v;
    u64 limit;
    size_t width;
    std::vector<Node> nodes;
    std::vector<std::vector<int>> level;     // restes par coût
    std::vector<int> finalized;              // niveaux déjà réduits à `width`
    std::vector<int> expanded;
    Search(const Table& t, const std::vector<u64>& p, const std::vector<u64>& d, u64 lim,
           size_t w, u64 target)
        : d1(t), pool(p), d1v(d), limit(lim), width(w), level(MAX_COST + 8),
          finalized(MAX_COST + 8, 0), expanded(MAX_COST + 8, 0) {
        nodes.push_back({target, -1, 1, 0, ROOT});
        level[0].push_back(0);
    }

    void push(int cost, u64 v, int parent, u64 m, u64 r, Form f) {
        if (v == 0 || v > limit || cost >= (int)level.size()) return;
        nodes.push_back({v, parent, m, r, f});
        level[cost].push_back((int)nodes.size() - 1);
    }

    void prune(int c) {
        if (finalized[c]) return;
        finalized[c] = 1;
        auto& l = level[c];
        std::sort(l.begin(), l.end(), [&](int a, int b) { return nodes[a].v < nodes[b].v; });
        l.erase(std::unique(l.begin(), l.end(),
                            [&](int a, int b) { return nodes[a].v == nodes[b].v; }), l.end());
        if (l.size() > width) l.resize(width);
    }

    // Tous les q avec v = m*q + r, m*q - r ou r - m*q.
    void divide(int cost, u64 v, int parent, u64 m, u64 r) {
        if (v > r && (v - r) % m == 0) push(cost, (v - r) / m, parent, m, r, ADD);
        if (v + r <= limit && (v + r) % m == 0) push(cost, (v + r) / m, parent, m, r, SUB);
        if (r > v && (r - v) % m == 0) push(cost, (r - v) / m, parent, m, r, RSUB);
    }

    void expand(int c) {
        if (expanded[c]) return;
        expanded[c] = 1;
        prune(c);
        const std::vector<int> l = level[c];
        for (size_t k = 0; k < l.size(); ++k) {
            const u64 v = nodes[l[k]].v;
            const int id = l[k];
            for (u64 p : pool) {
                divide(c + 1, v, id, 1, p);
                if (p > 1) {
                    if (v % p == 0) push(c + 1, v / p, id, p, 0, ADD);
                    if ((u128)v * p <= limit) push(c + 1, v * p, id, p, 0, DIV);
                    for (u64 r : pool) divide(c + 2, v, id, p, r);
                }
            }
            if (k >= WIDE) continue;  // mouvements à 3 instructions : seulement les meilleurs
            for (u64 x : d1v) {
                if (x > 1 && v % x == 0) push(c + 2, v / x, id, x, 0, ADD);
                for (u64 p : pool) {
                    if (x > 1) divide(c + 3, v, id, x, p);
                    if (p > 1) divide(c + 3, v, id, p, x);
                }
            }
        }
    }

    bool pairSearch(u64 v, const std::vector<u64>& xs, Step& last) const {
        for (u64 x : xs) {
            if (x < v && d1.find(v - x)) { last = {'+', v - x, x, v}; return true; }
            if (v + x <= limit && d1.find(v + x)) { last = {'-', v + x, x, v}; return true; }
            if (x > v && d1.find(x - v)) { last = {'-', x, x - v, v}; return true; }
            if (x > 1) {
                if (x < v && v % x == 0 && d1.find(v / x)) { last = {'*', v / x, x, v}; return true; }
                if ((u128)v * x <= limit && d1.find(v * x)) { last = {'/', v * x, x, v}; return true; }
                if (x > v && x % v == 0 && d1.find(x / v)) { last = {'/', x, x / v, v}; return true; }
            }
        }
        return false;
    }

    // Cherche une solution de coût exactement `total` ; remplit les étapes dans l'ordre.
    bool attempt(int total, std::vector<Step>& out) {
        for (int c = 0; c < total; ++c) {
            // Niveau c utile seulement pour une fin de coût 1, 2 ou 3.
            const int rest = total - c;
            if (c > 0) for (int b = std::max(0, c - 3); b < c; ++b) expand(b);
            prune(c);
            if (rest > 3) continue;
            for (int id : level[c]) {
                const u64 v = nodes[id].v;
                Step last{0, 0, 0, 0};
                bool ok = false;
                if (rest == 1) {
                    if (const Recipe* r = d1.find(v)) { last = {r->op, r->a, r->b, v}; ok = true; }
                } else if (rest == 2) {
                    if (v % 2 == 0 && d1.find(v / 2)) { last = {'+', v / 2, v / 2, v}; ok = true; }
                    else ok = pairSearch(v, pool, last);
                } else {
                    ok = pairSearch(v, d1v, last);
                }
                if (ok) { build(id, last, out); return true; }
            }
        }
        return false;
    }

    void build(int id, Step last, std::vector<Step>& out) const {
        out.clear();
        std::unordered_set<u64> have(pool.begin(), pool.end());
        auto emit = [&](char op, u64 a, u64 b, u64 v) {
            if (have.insert(v).second) out.push_back({op, a, b, v});
        };
        auto need = [&](u64 v) {
            if (have.count(v)) return;
            const Recipe* r = d1.find(v);
            if (!r) { std::fprintf(stderr, "valeur introuvable\n"); std::abort(); }
            emit(r->op, r->a, r->b, v);
        };
        need(last.a); need(last.b);
        emit(last.op, last.a, last.b, last.out);
        for (int k = id; nodes[k].parent >= 0; k = nodes[k].parent) {
            const Node& n = nodes[k];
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

std::vector<Instr> solve(const Puzzle& pz, std::mt19937_64& rng, size_t width, size_t best) {
    std::vector<u64> reg(REGS, 0);  // 0 = libre
    std::unordered_map<u64, int> where;
    std::vector<Instr> prog;
    std::vector<u64> todo;
    for (size_t i = 0; i < pz.start.size(); ++i) { reg[i] = pz.start[i]; where[pz.start[i]] = (int)i; }
    for (u64 t : pz.targets) if (!where.count(t)) todo.push_back(t);

    static thread_local Table d1;
    std::vector<u64> pool, d1v;
    std::vector<Step> steps;
    // Taille minimale du pool avant de viser les cibles, tirée au sort à chaque essai.
    const size_t grow = 4 + rng() % 9;
    const int smallBias = 3;                 // ajouts : le plus petit de 3 tirages
    const int evictBias = 4 + rng() % 17;    // écrasements : le plus grand de n tirages
    int stalls = 0;  // échecs depuis la dernière cible : on accepte alors des coûts plus élevés
    while (!todo.empty()) {
        if (prog.size() + todo.size() >= best) return {};
        pool.clear(); d1v.clear(); d1.clear();
        for (auto& [v, r] : where) pool.push_back(v);
        std::shuffle(pool.begin(), pool.end(), rng);
        auto add = [&](char op, u64 a, u64 b, u64 v) {
            if (!where.count(v) && d1.insert(v, {op, a, b})) d1v.push_back(v);
        };
        for (size_t i = 0; i < pool.size(); ++i)
            for (size_t j = i; j < pool.size(); ++j) {
                const u64 a = std::max(pool[i], pool[j]), b = std::min(pool[i], pool[j]);
                if (a + b <= pz.limit) add('+', a, b, a + b);
                if ((u128)a * b <= pz.limit) add('*', a, b, a * b);
                if (a > b) add('-', a, b, a - b);
                if (a % b == 0) add('/', a, b, a / b);
            }
        std::shuffle(todo.begin(), todo.end(), rng);
        std::vector<Search> searches;
        searches.reserve(todo.size());
        for (u64 t : todo) searches.emplace_back(d1, pool, d1v, pz.limit, width, t);
        bool found = false;
        const int cap = pool.size() < grow ? 2 : std::min(MAX_COST, 9 + 3 * stalls);
        for (int total = 1; total <= cap && !found; ++total)
            for (auto& s : searches)
                if (s.attempt(total, steps)) { found = true; break; }
        if (found) stalls = 0;
        else if (pool.size() >= grow) ++stalls;
        if (!found) {  // rien d'abordable : ajouter une valeur au hasard au pool
            if (d1v.empty() || prog.size() > 4000) return {};
            u64 v = d1v[rng() % d1v.size()];
            for (int k = 1; k < smallBias; ++k) v = std::min(v, d1v[rng() % d1v.size()]);
            const Recipe rc = *d1.find(v);
            steps.assign(1, {rc.op, rc.a, rc.b, v});
        }

        std::unordered_set<u64> pinned;
        for (const Step& s : steps) { pinned.insert(s.a); pinned.insert(s.b); pinned.insert(s.out); }
        for (const Step& s : steps) {
            int d = -1;
            for (int r = 0; r < REGS; ++r) if (!reg[r]) { d = r; break; }
            if (d < 0) {
                std::vector<int> free;
                for (int r = 0; r < REGS; ++r) if (!pinned.count(reg[r])) free.push_back(r);
                if (free.empty()) return {};
                d = free[rng() % free.size()];
                for (int k = 1; k < evictBias; ++k) {
                    const int e = free[rng() % free.size()];
                    if (reg[e] > reg[d]) d = e;
                }
            }
            prog.push_back({s.op, where.at(s.a), where.at(s.b), d});
            if (reg[d]) where.erase(reg[d]);
            reg[d] = s.out; where[s.out] = d;
            todo.erase(std::remove(todo.begin(), todo.end(), s.out), todo.end());
        }
    }
    return prog;
}

int main(int argc, char** argv) {
    const double seconds = argc > 1 ? std::atof(argv[1]) : 1.0;  // par puzzle
    const size_t width = argc > 2 ? std::atoi(argv[2]) : 20;
    const u64 seed = argc > 3 ? std::atoll(argv[3]) : 1;
    const int threads = argc > 4 ? std::atoi(argv[4]) : (int)std::thread::hardware_concurrency();
    std::vector<Puzzle> puzzles;
    for (std::string line; std::getline(std::cin, line);) {
        std::istringstream in(line);
        Puzzle p; size_t n;
        in >> p.id >> p.limit >> n; p.start.resize(n); for (auto& v : p.start) in >> v;
        in >> n; p.targets.resize(n); for (auto& v : p.targets) in >> v;
        puzzles.push_back(p);
    }
    std::atomic<size_t> next{0};
    std::mutex lock;
    std::vector<std::thread> workers;
    for (int t = 0; t < threads; ++t) workers.emplace_back([&] {
        for (size_t k; (k = next++) < puzzles.size();) {
            const Puzzle& p = puzzles[k];
            std::mt19937_64 rng(seed * 1000003 + k);
            std::vector<Instr> best;
            bool have = false;
            int runs = 0;
            const auto begin = std::chrono::steady_clock::now();
            do {
                auto r = solve(p, rng, width, have ? best.size() : SIZE_MAX);
                if (!r.empty() && (!have || r.size() < best.size())) { best = r; have = true; }
                ++runs;
            } while (std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count() < seconds);
            std::lock_guard<std::mutex> g(lock);
            std::cout << p.id << ' ' << best.size();
            for (auto& i : best) std::cout << ' ' << i.op << ' ' << i.i << ' ' << i.j << ' ' << i.d;
            std::cout << std::endl;
            std::cerr << p.id << " len=" << best.size() << " essais=" << runs << '\n';
        }
    });
    for (auto& w : workers) w.join();
}

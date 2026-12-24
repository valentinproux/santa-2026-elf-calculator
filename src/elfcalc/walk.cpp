// Recuit simulé rapide sur l'ensemble des valeurs d'un programme.
//
// État : un graphe de valeurs (chacune avec une recette op, a, b) et un ordre d'exécution.
// Énergie : nombre d'instructions + pénalité si plus de 48 valeurs sont vivantes à la fois.
// Mouvement : changer la recette d'une valeur (ou supprimer une valeur et réparer celles
// qui s'en servaient) en ajoutant au besoin une ou deux valeurs nouvelles, puis retirer
// tout ce qui ne sert plus. Une table de compteurs indique en O(1) si une valeur est à une
// instruction de l'ensemble ; elle est mise à jour en O(n) quand une valeur entre ou sort.
//
// Usage  : walk secondes graine threads tChaud tFroid cycle(s)
// Entrée et sortie : mêmes formats que lns.cpp.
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
#include <unordered_map>
#include <vector>

using u64 = uint64_t;
using u128 = unsigned __int128;
constexpr int REGS = 48, MAXN = 512, HBITS = 18, SBITS = 12;

static int PRODUCT = 0, DEEP = 12;  // en %
static double SHARE = 0;  // prime aux valeurs très réutilisées

static std::unordered_map<std::string, std::vector<std::vector<u64>>> PIVOTS;
static int INJECT = 75;  // % des cycles où l'on impose des pivots absents

struct Rng {
    u64 s;
    u64 operator()() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s * 0x2545F4914F6CDD1Dull; }
    int below(int n) { return (int)(((*this)() >> 32) * (u64)n >> 32); }
    double unit() { return ((*this)() >> 11) * 0x1p-53; }
};
struct Instr { char op; int i, j, d; };
struct Puzzle { std::string id; u64 limit; std::vector<u64> start, targets; std::vector<Instr> prog; };
static u64 mix(u64 v) { return v * 0x9E3779B97F4A7C15ull; }

struct State {
    int top = 0, count = 0, len = 0;  // cases utilisées, valeurs présentes, longueur de l'ordre
    u64 val[MAXN];                    // 0 = case libre
    short a[MAXN], b[MAXN], uses[MAXN], ord[MAXN];
    char op[MAXN], fixed[MAXN];       // fixed : 1 = départ, 2 = cible, 4 = pivot imposé
    short slot[1 << SBITS];           // valeur -> case + 1

    int find(u64 v) const {
        for (u64 h = mix(v) >> (64 - SBITS);; h = (h + 1) & ((1 << SBITS) - 1)) {
            if (!slot[h]) return -1;
            if (val[slot[h] - 1] == v) return slot[h] - 1;
        }
    }
    int insert(u64 v, char fix) {
        int i = 0;
        while (i < top && val[i]) ++i;
        if (i == top) ++top;
        val[i] = v; fixed[i] = fix; uses[i] = 0; a[i] = b[i] = -1; op[i] = 0; ++count;
        u64 h = mix(v) >> (64 - SBITS);
        while (slot[h]) h = (h + 1) & ((1 << SBITS) - 1);
        slot[h] = i + 1;
        return i;
    }
    void erase(int i) {
        constexpr u64 M = (1 << SBITS) - 1;
        u64 h = mix(val[i]) >> (64 - SBITS);
        while (slot[h] != i + 1) h = (h + 1) & M;
        for (u64 k = h;;) {  // suppression avec recul des suivants
            slot[h] = 0;
            for (;;) {
                k = (k + 1) & M;
                if (!slot[k]) { val[i] = 0; --count; return; }
                const u64 home = mix(val[slot[k] - 1]) >> (64 - SBITS);
                if (((k - home) & M) >= ((k - h) & M)) break;
            }
            slot[h] = slot[k]; h = k;
        }
    }
    void link(int i, char o, int x, int y) {
        op[i] = o; a[i] = x; b[i] = y;
        ++uses[x]; if (y != x) ++uses[y];
    }
    void unlink(int i) {
        if (a[i] < 0) return;
        --uses[a[i]]; if (b[i] != a[i]) --uses[b[i]];
        a[i] = b[i] = -1;
    }
};

struct Pair { char op; int x, y; };

struct Walk {
    const Puzzle& pz;
    Rng rng;
    u64 limit;
    State cur, next, best;
    std::vector<uint16_t> near = std::vector<uint16_t>(1 << HBITS, 0);
    int starts = 0, curPeak = 0, curCost = 0, bestCost = 0, lower = 0;
    bool improved = false;
    long iters = 0, accepted = 0, bests = 0, drifts = 0;
    char bad[MAXN];

    static uint32_t cell(u64 v) { return mix(v) >> (64 - HBITS); }

    Walk(const Puzzle& p, u64 seed) : pz(p), rng{seed * 0x9E3779B97F4A7C15ull + 88172645463325252ull}, limit(p.limit) {
        std::memset((void*)&cur, 0, sizeof cur);
        for (u64 v : p.start) if (cur.find(v) < 0) cur.insert(v, 1);
        starts = cur.count;
        std::vector<u64> reg(REGS, 0);
        std::copy(p.start.begin(), p.start.end(), reg.begin());
        for (const Instr& i : p.prog) {
            const u64 x = reg[i.i], y = reg[i.j];
            const u64 v = i.op == '+' ? x + y : i.op == '-' ? x - y : i.op == '*' ? x * y : x / y;
            reg[i.d] = v;
            if (cur.find(v) >= 0) continue;
            const bool target = std::find(p.targets.begin(), p.targets.end(), v) != p.targets.end();
            const int s = cur.insert(v, target ? 2 : 0);
            cur.link(s, i.op, cur.find(x), cur.find(y));
            cur.ord[cur.len++] = s;
            lower += target;
        }
        for (int k = cur.len - 1; k >= 0; --k) kill(cur, cur.ord[k]);
        compact(cur);
        for (int i = 0; i < cur.top; ++i) tally(cur, i, i, +1);
        curPeak = settle(cur, 40);
        curCost = cur.count - starts;
        best = cur; bestCost = (int)p.prog.size();
        if (curCost < bestCost && curPeak <= REGS) { bestCost = curCost; improved = true; }
    }

    // Compte les valeurs obtenues avec la case i et les cases < `upto` (plus i lui-même).
    void tally(const State& s, int i, int upto, int d) {
        const u64 v = s.val[i];
        auto hit = [&](u64 x) { near[cell(x)] += d; };
        if (2 * v <= limit) hit(2 * v);
        if ((u128)v * v <= limit) hit(v * v);
        hit(1);
        for (int k = 0; k < upto; ++k) {
            const u64 w = s.val[k];
            if (!w || k == i) continue;
            const u64 hi = std::max(v, w), lo = std::min(v, w);
            if (hi + lo <= limit) hit(hi + lo);
            hit(hi - lo);
            u64 pr;
            if (!__builtin_mul_overflow(hi, lo, &pr) && pr <= limit) hit(pr);
            const u64 q = hi / lo;
            if (q * lo == hi) hit(q);
        }
    }

    static void kill(State& s, int i) {
        if (!s.val[i] || s.fixed[i] || s.uses[i]) return;
        const int x = s.a[i], y = s.b[i];
        s.unlink(i); s.erase(i);
        if (x >= 0) kill(s, x);
        if (y >= 0 && y != x) kill(s, y);
    }
    static void compact(State& s) {
        int n = 0;
        for (int k = 0; k < s.len; ++k) if (s.val[s.ord[k]]) s.ord[n++] = s.ord[k];
        s.len = n;
    }

    // Descendants de v (v compris) : ils ne peuvent pas servir à refaire v.
    void markBad(const State& s, int v) {
        std::memset(bad, 0, s.top);
        bad[v] = 1;
        int k = 0;
        while (k < s.len && s.ord[k] != v) ++k;
        for (++k; k < s.len; ++k) {
            const int i = s.ord[k];
            if (s.val[i] && s.a[i] >= 0 && (bad[s.a[i]] | bad[s.b[i]])) bad[i] = 1;
        }
    }

    // Énumère v = f(case i, y) ; `visit(y, op, i, yFirst)`.
    template <class F> void split(const State& s, u64 v, F&& visit) {
        for (int i = 0; i < s.top; ++i) {
            const u64 w = s.val[i];
            if (!w || bad[i]) continue;
            if (v > w) visit(v - w, '+', i, true);
            if (v + w <= limit) visit(v + w, '-', i, true);
            if (w > v) visit(w - v, '-', i, false);
            if (w > 1) {
                if (v >= w) { const u64 q = v / w; if (q * w == v) visit(q, '*', i, true); }
                else if (v > 1) { const u64 q = w / v; if (q * v == w) visit(q, '/', i, false); }
                u64 pr;
                if (!__builtin_mul_overflow(v, w, &pr) && pr <= limit) visit(pr, '/', i, true);
            }
        }
    }

    // Une recette de v avec les seules valeurs présentes, au hasard, autre que (ox, oy).
    bool direct(const State& s, u64 v, Pair& out, int ox, int oy) {
        int n = 0;
        split(s, v, [&](u64 y, char o, int i, bool first) {
            const int j = s.find(y);
            if (j < 0 || bad[j]) return;
            const int p = first ? j : i, q = first ? i : j;
            if ((p == ox && q == oy) || (p == oy && q == ox)) return;
            if (rng.below(++n) == 0) out = {o, p, q};
        });
        return n > 0;
    }

    int added[16], nAdded = 0;
    int create(State& s, u64 v, Pair p) {
        const int i = s.insert(v, 0);
        s.link(i, p.op, p.x, p.y);
        bad[i] = 0;
        added[nAdded++] = i;
        return i;
    }

    // v = w * m ± r avec w et r présents et m à une instruction : énumération complète.
    // Les divisions exactes sont rares, donc presque toutes les pistes gardées aboutissent.
    bool product(State& s, u64 v, Pair& out) {
        struct Hit { u64 y, q; char op; short r, w; bool first; };
        static thread_local std::vector<Hit> hits;
        static thread_local std::vector<std::pair<u64, short>> big;
        hits.clear(); big.clear();
        for (int i = 0; i < s.top; ++i) if (s.val[i] > 2 && !bad[i]) big.push_back({s.val[i], (short)i});
        for (int i = 0; i < s.top; ++i) {
            const u64 r = s.val[i];
            if (!r || bad[i]) continue;
            auto look = [&](u64 y, char o, bool first) {
                if (s.find(y) >= 0) return;
                for (auto [w, k] : big) {
                    if (w >= y) continue;
                    const u64 q = y / w;
                    if (q * w == y && q != v && near[cell(q)]) hits.push_back({y, q, o, (short)i, k, first});
                }
            };
            if (v > r) look(v - r, '+', true);
            if (v + r <= limit) look(v + r, '-', true);
            if (r > v) look(r - v, '-', false);
        }
        for (int t = 0; t < 12 && !hits.empty(); ++t) {
            const int k = rng.below((int)hits.size());
            const Hit h = hits[k];
            hits[k] = hits.back(); hits.pop_back();
            int m = s.find(h.q);
            if (m >= 0 && bad[m]) continue;
            if (m < 0) {
                Pair p;
                if (!direct(s, h.q, p, -1, -1)) continue;
                m = create(s, h.q, p);
            }
            const int y = create(s, h.y, {'*', h.w, m});
            out = h.first ? Pair{h.op, y, h.r} : Pair{h.op, h.r, y};
            return true;
        }
        return false;
    }

    // Donne à la case v une nouvelle recette avec au plus `depth` valeurs nouvelles.
    bool derive(State& s, u64 v, int depth, Pair& out, int ox, int oy) {
        if (near[cell(v)] > 1 && (depth == 0 || rng.below(4) == 0)) if (direct(s, v, out, ox, oy)) return true;
        if (depth == 0) return false;
        if (depth > 1 && rng.below(100) < PRODUCT && product(s, v, out)) return true;
        struct Cand { u64 y; char op; short i; bool first; };
        static thread_local Cand cand[MAXN * 6];
        int n = 0;
        const bool deep = depth > 1;
        split(s, v, [&](u64 y, char o, int i, bool first) {
            // v est présent, donc y = v op w est toujours compté une fois par (v, w) :
            // il faut une deuxième façon de l'obtenir.
            if (!deep && near[cell(y)] < 2) return;
            if (s.find(y) >= 0) return;
            cand[n++] = {y, o, (short)i, first};
        });
        for (int t = 0; t < (deep ? 24 : 4) && n; ++t) {
            const int k = rng.below(n);
            const Cand c = cand[k];
            cand[k] = cand[--n];
            Pair p;
            const int mark = nAdded;
            if (deep) {
                // Profondeur 2 : y lui-même refait avec une valeur nouvelle.
                static thread_local Cand sub[MAXN * 6];
                int m = 0;
                split(s, c.y, [&](u64 y, char o, int i, bool first) {
                    if (near[cell(y)] && y != v && s.find(y) < 0) sub[m++] = {y, o, (short)i, first};
                });
                bool ok = false;
                for (int u = 0; u < 3 && m && !ok; ++u) {
                    const Cand e = sub[rng.below(m)];
                    if (!direct(s, e.y, p, -1, -1)) continue;
                    const int z = create(s, e.y, p);
                    p = e.first ? Pair{e.op, z, e.i} : Pair{e.op, e.i, z};
                    ok = true;
                }
                if (!ok) { (void)mark; continue; }
            } else if (!direct(s, c.y, p, -1, -1)) {
                continue;
            }
            const int j = create(s, c.y, p);
            out = c.first ? Pair{c.op, j, c.i} : Pair{c.op, c.i, j};
            return true;
        }
        return direct(s, v, out, ox, oy);
    }

    bool remake(State& s, int v, int depth) {
        markBad(s, v);
        if (forbidden >= 0 && forbidden < s.top) bad[forbidden] = 1;
        Pair p;
        if (!derive(s, s.val[v], depth, p, s.a[v], s.b[v])) return false;
        const int x = s.a[v], y = s.b[v];
        s.unlink(v);
        s.link(v, p.op, p.x, p.y);
        kill(s, x);
        if (y != x) kill(s, y);
        reorder(s);
        return true;
    }
    int forbidden = -1;

    // Ordre topologique le plus proche de l'ancien : chaque valeur tire ses opérandes manquants.
    void reorder(State& s) {
        static thread_local short old[MAXN];
        char done[MAXN];
        std::memset(done, 0, s.top);
        for (int i = 0; i < s.top; ++i) if (s.fixed[i] == 1) done[i] = 1;
        const int n = s.len;
        std::memcpy(old, s.ord, n * sizeof(short));
        s.len = 0;
        for (int k = 0; k < n; ++k) if (s.val[old[k]] && !done[old[k]]) pull(s, old[k], done);
    }
    void pull(State& s, int i, char* done) {
        done[i] = 1;
        if (!done[s.a[i]]) pull(s, s.a[i], done);
        if (!done[s.b[i]]) pull(s, s.b[i], done);
        s.ord[s.len++] = i;
    }

    // Balayages d'échanges de voisins pour réduire le nombre de valeurs vivantes ; renvoie le pic.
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
            if (i & 1 || i + 1 == sweeps) p = peak(s);
        }
        return p;
    }

    // Nombre de valeurs qui disparaîtraient si v perdait sa recette.
    int freed(const State& s, int v) {
        static thread_local short cut[MAXN];
        static thread_local int stamp[MAXN], now = 0;
        ++now;
        int n = 0, m = 0;
        short stack[MAXN];
        stack[m++] = v;
        while (m) {
            const int i = stack[--m];
            for (int t = 0; t < 2; ++t) {
                const int x = t ? s.b[i] : s.a[i];
                if (x < 0 || (t && x == s.a[i])) continue;
                if (stamp[x] != now) { stamp[x] = now; cut[x] = 0; }
                if (++cut[x] == s.uses[x] && !s.fixed[x]) { ++n; stack[m++] = x; }
            }
        }
        return n;
    }

    bool step(double temp) {
        ++iters;
        nAdded = 0; forbidden = -1;
        const int kind = rng.below(100);
        const int v = cur.ord[rng.below(cur.len)];
        // Le seuil d'acceptation est tiré d'abord : avec ce que le mouvement libère, il fixe
        // le nombre de valeurs nouvelles admissibles et évite les essais perdus d'avance.
        const double room = -std::log(rng.unit() + 1e-300) * temp;
        const int budget = (int)room + freed(cur, v);
        const int depth = budget <= 0 ? 0 : budget > 1 && rng.below(100) < DEEP ? 2 : 1;
        // La table compte aussi la recette actuelle : à 1, la valeur n'en a pas d'autre.
        const auto stuck = [&](int i) { return near[cell(cur.val[i])] <= 1; };
        if (kind < 65 || cur.fixed[v] || cur.uses[v] > 5) {
            if (depth == 0 && stuck(v)) return false;
        } else {
            int need = 0;
            for (int i = 0; i < cur.top; ++i)
                need += cur.val[i] && cur.a[i] >= 0 && (cur.a[i] == v || cur.b[i] == v) && stuck(i);
            if (need > budget + 1) return false;
        }
        next = cur;
        if (kind < 65 || cur.fixed[v] || cur.uses[v] > 5) {
            if (!remake(next, v, depth)) return false;
        } else {
            // La valeur v disparaît : ses utilisatrices trouvent une autre recette.
            const u64 gone = cur.val[v];
            forbidden = v;
            for (int guard = 0; next.val[v] == gone && next.uses[v] > 0; ++guard) {
                if (guard > 6) return false;
                int u = -1;
                for (int i = 0; i < next.top; ++i)
                    if (next.val[i] && next.a[i] >= 0 && (next.a[i] == v || next.b[i] == v)) { u = i; break; }
                if (u < 0) return false;
                const int left = starts + curCost + (int)room - next.count + 1;  // v partira : +1
                if (nAdded > 8 || left < 0 || !remake(next, u, left > 0)) return false;
            }
        }
        const int cost = next.count - starts;
        const double before = curCost + penalty(curPeak) + shape(cur), sh = shape(next);
        if (cost + sh - before > room) return false;
        const int p = settle(next, 6);
        if (cost + sh + penalty(p) - before > room) return false;
        // Accepté : mettre à jour la table (retraits puis ajouts).
        ++accepted;
        for (int i = 0; i < cur.top; ++i)
            if (cur.val[i] && (i >= next.top || next.val[i] != cur.val[i])) {
                tally(cur, i, cur.top, -1);
                cur.val[i] = 0;
            }
        for (int i = 0; i < next.top; ++i)
            if (next.val[i] && cur.val[i] != next.val[i]) {
                if (i >= cur.top) { for (int k = cur.top; k <= i; ++k) cur.val[k] = 0; cur.top = i + 1; }
                cur.val[i] = next.val[i];
                tally(cur, i, cur.top, +1);
            }
        cur = next;
        curCost = cost; curPeak = p;
        if (cost < bestCost) {
            if (curPeak > REGS) curPeak = settle(cur, 200);
            if (curPeak <= REGS) {
                best = cur;
                for (int i = 0; i < best.top; ++i) if (best.fixed[i] == 4) best.fixed[i] = 0;
                bestCost = cost; improved = true; ++bests; }
        }
        return true;
    }
    // À longueur égale, préfère des emplois concentrés sur peu de valeurs : une valeur qui sert
    // une seule fois est sur le point de disparaître.
    static double shape(const State& s) {
        static const std::vector<double> gain = [] {
            std::vector<double> g(MAXN * 2, 0);
            for (size_t u = 2; u < g.size(); ++u) g[u] = std::log2((double)u) * (u < 16 ? u : 16) / 4;
            return g;
        }();
        double x = 0;
        if (SHARE > 0) for (int i = 0; i < s.top; ++i) if (s.val[i]) x += gain[s.uses[i]];
        return -SHARE * x;
    }
    static double penalty(int p) { return p > REGS ? 0.6 * (p - REGS) : 0; }

    // Ajoute au programme des pivots détectés (pivots.cpp) qu'il n'utilise pas. Ils sont
    // protégés pendant la première moitié du cycle, le temps que les cibles s'y accrochent.
    int injected = 0;
    void inject() {
        injected = 0;
        const auto known = PIVOTS.find(pz.id);
        if (known == PIVOTS.end() || known->second.empty() || rng.below(100) >= INJECT) return;
        const auto& sets = known->second;
        const double u = rng.unit();
        for (u64 h : sets[size_t(u * u * sets.size())]) {
            if (h < 300 || h > limit || cur.find(h) >= 0 || rng.below(100) < 25) continue;
            next = cur;
            nAdded = 0; forbidden = -1;
            std::memset(bad, 0, sizeof bad);
            Pair p;
            bool ok = false;
            for (int t = 0; t < 30 && !ok; ++t) ok = derive(next, h, 2, p, -1, -1);
            if (!ok || next.count > MAXN - 100) continue;
            const int i = create(next, h, p);
            next.fixed[i] = 4;
            next.ord[next.len++] = i;
            reorder(next);
            cur = next;
            ++injected;
        }
    }
    void release() {
        if (!injected) return;
        injected = 0;
        for (int i = 0; i < cur.top; ++i) if (cur.val[i] && cur.fixed[i] == 4) cur.fixed[i] = 0;
        for (int k = cur.len - 1; k >= 0; --k) kill(cur, cur.ord[k]);
        compact(cur);
        std::fill(near.begin(), near.end(), 0);
        for (int i = 0; i < cur.top; ++i) if (cur.val[i]) tally(cur, i, i, +1);
        curPeak = settle(cur, 40);
        curCost = cur.count - starts;
    }

    // Un programme différent mais aussi court devient le nouveau point de départ.
    void adopt() {
        if (curCost == bestCost && curPeak <= REGS && !injected) { best = cur; improved = true; ++drifts; }
    }
    void restart() {
        adopt();
        cur = best;
        inject();
        std::fill(near.begin(), near.end(), 0);
        for (int i = 0; i < cur.top; ++i) if (cur.val[i]) tally(cur, i, i, +1);
        curPeak = settle(cur, 40);
        curCost = cur.count - starts;
    }

    std::vector<Instr> program() {
        if (!improved) return pz.prog;
        State s = best;
        peak(s);
        std::vector<int> where(MAXN, -1), freeRegs;
        std::vector<char> busy(REGS, 0);
        for (size_t r = 0; r < pz.start.size(); ++r) {
            const int i = s.find(pz.start[r]);
            if (where[i] < 0 && last[i] >= 0) { where[i] = (int)r; busy[r] = 1; }
        }
        for (int r = REGS - 1; r >= 0; --r) if (!busy[r]) freeRegs.push_back(r);
        std::vector<Instr> out;
        for (int k = 0; k < s.len; ++k) {
            const int i = s.ord[k], x = s.a[i], y = s.b[i], rx = where[x], ry = where[y];
            if (last[x] == k) freeRegs.push_back(rx);
            if (y != x && last[y] == k) freeRegs.push_back(ry);
            out.push_back({s.op[i], rx, ry, freeRegs.back()});
            if (last[i] >= 0) { where[i] = freeRegs.back(); freeRegs.pop_back(); }
        }
        return out;
    }
};

int main(int argc, char** argv) {
    const double seconds = argc > 1 ? std::atof(argv[1]) : 10;
    const u64 seed = argc > 2 ? std::atoll(argv[2]) : 1;
    const int threads = argc > 3 ? std::atoi(argv[3]) : 8;
    const double hot = argc > 4 ? std::atof(argv[4]) : 0.5, cold = argc > 5 ? std::atof(argv[5]) : 0.15;
    const double cycle = argc > 6 ? std::atof(argv[6]) : seconds;
    if (argc > 7) PRODUCT = std::atoi(argv[7]);
    if (argc > 8) DEEP = std::atoi(argv[8]);
    if (argc > 9) SHARE = std::atof(argv[9]);
    if (argc > 10) {
        std::ifstream in(argv[10]);
        for (std::string line; std::getline(in, line);) {
            std::istringstream f(line);
            std::string id, word;
            f >> id >> word;
            auto& sets = PIVOTS[id];
            bool first = true;  // le premier nombre de chaque ensemble est son coût
            while (f >> word) {
                if (word == "|") first = true;
                else if (first) { sets.emplace_back(); first = false; }
                else sets.back().push_back(std::stoull(word));
            }
        }
    }
    std::vector<Puzzle> puzzles;
    for (std::string line; std::getline(std::cin, line);) {
        std::istringstream in(line);
        Puzzle p; size_t n;
        in >> p.id >> p.limit >> n; p.start.resize(n); for (auto& v : p.start) in >> v;
        in >> n; p.targets.resize(n); for (auto& v : p.targets) in >> v;
        in >> n; p.prog.resize(n); for (auto& i : p.prog) in >> i.op >> i.i >> i.j >> i.d;
        puzzles.push_back(p);
    }
    std::atomic<size_t> todo{0};
    std::mutex lock;
    std::vector<std::thread> workers;
    for (int t = 0; t < threads; ++t) workers.emplace_back([&] {
        for (size_t k; (k = todo++) < puzzles.size();) {
            const Puzzle& p = puzzles[k];
            auto w = std::make_unique<Walk>(p, seed * 1000003 + k);
            const auto begin = std::chrono::steady_clock::now();
            double temp = hot;
            long round = 0;
            if (w->cur.len) w->restart();
            if (w->cur.len) for (long n = 0;; ++n) {
                if (n % 256 == 0) {
                    const double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
                    if (el > seconds || w->bestCost <= w->lower) break;
                    const double x = el / cycle;
                    if ((long)x > round) { round = (long)x; w->restart(); }
                    if (x - (long)x > 0.5) w->release();
                    temp = hot * std::pow(cold / hot, x - (long)x);
                }
                w->step(temp);
            }
            if (w->cur.len) { w->release(); w->adopt(); }
            const auto out = w->program();
            std::lock_guard<std::mutex> g(lock);
            std::cout << p.id << ' ' << out.size();
            for (auto& i : out) std::cout << ' ' << i.op << ' ' << i.i << ' ' << i.j << ' ' << i.d;
            std::cout << std::endl;
            std::cerr << p.id << " bits=" << 64 - __builtin_clzll(p.limit) << " cibles=" << w->lower
                      << " avant=" << p.prog.size() << " apres=" << out.size() << " iter=" << w->iters
                      << " acceptes=" << w->accepted << " fin=" << w->curCost << " pic=" << w->curPeak << " derives=" << w->drifts << '\n';
        }
    });
    for (auto& w : workers) w.join();
}

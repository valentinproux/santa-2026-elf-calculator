// Détection des pivots cachés d'un puzzle.
//
// Dans les puzzles structurés, presque toutes les cibles valent (produit de pivots) * m ± r,
// avec m et r petits. On cherche l'ensemble H de pivots qui minimise la longueur de
// description des cibles : pour chaque cible T, le moins de bits log2(m) + log2(2r + 1) parmi
// les produits P de pivots, plus LAMBDA * log2(h) par pivot. Recherche par ajouts et
// remplacements successifs, avec un balayage complet de h, depuis plusieurs départs.
//
// Usage  : pivots secondes threads [hMax] [nbMax]
// Entrée : même format que lns.cpp (le programme en fin de ligne est ignoré).
// Sortie : « id bitsSansPivot  bits h h h | bits h h | ... » (les meilleurs ensembles).
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <mutex>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using u64 = uint64_t;
using u128 = unsigned __int128;
using Set = std::vector<u64>;
constexpr double LAMBDA = 1.5;
constexpr int DEGREE = 4, KEEP = 6;
constexpr u64 LOWEST = 64;
constexpr size_t SHORT = 20000;

struct Model {
    std::vector<u64> T;
    u64 top = 0;

    static float lg(u64 v) { return std::log2((float)v); }
    static float bits(u64 t, u64 p) {
        const u64 m = t / p, r = t - m * p;
        if (m == 0) return lg(2 * (p - t) + 1) + 1;
        return lg(m) + lg(2 * std::min(r, p - r) + 1) + (m > 1) + 1;
    }
    std::vector<u64> products(const Set& H, int degree) const {
        std::vector<u64> out{1};
        std::vector<int> deg{0};
        for (u64 h : H)
            for (size_t i = 0, n = out.size(); i < n; ++i) {
                u128 p = out[i];
                for (int e = 1; deg[i] + e <= degree && (p *= h) <= top; ++e) {
                    out.push_back((u64)p); deg.push_back(deg[i] + e);
                }
            }
        return out;
    }
    std::vector<float> each(const Set& H, int degree) const {
        const auto P = products(H, degree);
        std::vector<float> out;
        for (u64 t : T) {
            float b = lg(t);
            for (u64 p : P) if (p > 1 && p <= t + t / 2) b = std::min(b, bits(t, p));
            out.push_back(b);
        }
        return out;
    }
    double price(const Set& H) const {
        double s = 0;
        for (u64 h : H) s += LAMBDA * lg(h);
        return s;
    }
    double cost(const Set& H) const {
        double s = price(H);
        for (float b : each(H, DEGREE)) s += b;
        return s;
    }
    // Coût de H + {h} pour chaque candidat h, du meilleur au moins bon.
    std::vector<std::pair<double, u64>> scan(const Set& H, const Set& candidates, size_t keep) const {
        const auto Q = products(H, DEGREE - 1);
        const auto base = each(H, DEGREE);
        const double fix = price(H);
        std::vector<std::pair<double, u64>> all;
        std::vector<u64> P;
        for (u64 h : candidates) {
            P.clear();
            for (u64 q : Q) {
                u128 p = q;
                for (int e = 0; e < 3 && (p *= h) <= top; ++e) P.push_back((u64)p);
            }
            double s = fix + LAMBDA * lg(h);
            for (size_t i = 0; i < T.size(); ++i) {
                float b = base[i];
                for (u64 p : P) if (p <= T[i] + T[i] / 2) b = std::min(b, bits(T[i], p));
                s += b;
            }
            all.push_back({s, h});
        }
        keep = std::min(keep, all.size());
        std::partial_sort(all.begin(), all.begin() + keep, all.end());
        all.resize(keep);
        return all;
    }
};

int main(int argc, char** argv) {
    const double seconds = argc > 1 ? std::atof(argv[1]) : 10;
    const int threads = argc > 2 ? std::atoi(argv[2]) : 8;
    const u64 hi = argc > 3 ? std::atoll(argv[3]) : 1 << 20;
    const size_t most = argc > 4 ? std::atoi(argv[4]) : 6;
    std::vector<std::string> lines;
    for (std::string l; std::getline(std::cin, l);) lines.push_back(l);
    std::atomic<size_t> todo{0};
    std::mutex lock;
    std::vector<std::thread> workers;
    for (int w = 0; w < threads; ++w) workers.emplace_back([&] {
        for (size_t k; (k = todo++) < lines.size();) {
            std::istringstream in(lines[k]);
            std::string id;
            u64 limit, skip;
            size_t n;
            Model m;
            in >> id >> limit >> n;
            for (size_t i = 0; i < n; ++i) in >> skip;
            in >> n;
            m.T.resize(n);
            for (u64& t : m.T) in >> t;
            m.top = *std::max_element(m.T.begin(), m.T.end());
            m.top += m.top / 2;
            std::mt19937_64 rng(k + 1);
            const auto begin = std::chrono::steady_clock::now();
            auto late = [&](double x) {
                return std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count() > x;
            };
            // Un pivot est déjà visible seul : un balayage complet donne une liste courte, et
            // les ensembles sont ensuite cherchés dans cette liste.
            Set every, shortlist;
            for (u64 h = LOWEST; h < std::min(hi, m.top); ++h) every.push_back(h);
            const auto first = m.scan({}, every, SHORT);
            for (auto& [c, h] : first) shortlist.push_back(h);
            std::vector<std::pair<double, Set>> found;
            // Des cibles minuscules ne laissent aucun candidat : l'ensemble reste vide.
            for (int run = 0; !first.empty() && (!run || !late(seconds)); ++run) {
                Set H{first[run ? rng() % std::min<size_t>(first.size(), 60) : 0].second};
                double cur = m.cost(H);
                for (size_t stall = 0; !H.empty() && stall <= H.size() && !late(2 * seconds);) {
                    if (H.size() < most) {
                        const auto b = m.scan(H, shortlist, 1)[0];
                        if (b.first < cur - 0.5) { H.push_back(b.second); cur = b.first; stall = 0; continue; }
                    }
                    Set R = H;
                    R.erase(R.begin() + stall % H.size());
                    const double without = m.cost(R);
                    const auto b = m.scan(R, shortlist, 1)[0];
                    if (without < cur && without <= b.first) { H = R; cur = without; stall = 0; }
                    else if (b.first < cur - 0.01) { R.push_back(b.second); H = R; cur = b.first; stall = 0; }
                    else ++stall;
                }
                std::sort(H.begin(), H.end());
                found.push_back({cur, H});
            }
            std::sort(found.begin(), found.end());
            found.erase(std::unique(found.begin(), found.end()), found.end());
            if (found.size() > KEEP) found.resize(KEEP);
            std::lock_guard<std::mutex> g(lock);
            std::cout << id << ' ' << (int)m.cost({}) << ' ';
            for (size_t i = 0; i < found.size(); ++i) {
                std::cout << (i ? " | " : " ") << (int)found[i].first;
                for (u64 h : found[i].second) std::cout << ' ' << h;
            }
            std::cout << std::endl;
        }
    });
    for (auto& w : workers) w.join();
}

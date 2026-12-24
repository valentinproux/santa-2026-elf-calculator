#include "probe5.h"
#include <chrono>
#include <iostream>
#include <map>
#include <thread>
#include <mutex>
#include <atomic>
// Recherche exhaustive d'une recette en 5 instructions au plus. Usage : test5 threads < entrées de jobs.py
// stdin: jobs "tag L T n pool..." ; prints tag, best size, derivation
struct J {
    std::string tag;
    u64 L, T;
    vector<u64> p;
};
int main(int c, char** v) {
    int nt = c > 1 ? atoi(v[1]) : 4;
    vector<J> js;
    J j;
    size_t n;
    while (std::cin >> j.tag >> j.L >> j.T >> n) {
        j.p.resize(n);
        for (auto& x : j.p) std::cin >> x;
        js.push_back(j);
    }
    std::atomic<size_t> nx{0};
    std::mutex mu;
    vector<std::thread> th;
    for (int t = 0; t < nt; t++)
        th.emplace_back([&] {
            Probe P;
            for (size_t i; (i = nx++) < js.size();) {
                auto& q = js[i];
                auto t0 = std::chrono::steady_clock::now();
                P.fps = 0;
                P.build(q.p, q.L);
                auto t1 = std::chrono::steady_clock::now();
                P.run(q.T);
                auto t2 = std::chrono::steady_clock::now();
                size_t b = 99;
                int bad = 0;
                const Der* best = 0;
                std::map<size_t, int> h;
                for (auto& d : P.out) {
                    if (!checkDer(d, P.h0, q.L, q.T)) {
                        bad++;
                        continue;
                    }
                    h[d.size()]++;
                    if (d.size() < b) {
                        b = d.size();
                        best = &d;
                    }
                }
                std::lock_guard<std::mutex> g(mu);
                printf("%s n0 %zu n1 %zu a1 %zu T %.1f bits  build %.2f run %.2f fp %lld bad %d best %zu :",
                       q.tag.c_str(), P.S0.size(), P.S1.size(), P.A1.size(), log2((double)q.T),
                       std::chrono::duration<double>(t1 - t0).count(),
                       std::chrono::duration<double>(t2 - t1).count(), P.fps, bad, b);
                for (auto& x : h) printf(" %zux%d", x.first, x.second);
                if (best) {
                    printf(" |");
                    for (auto& o : *best)
                        printf(" %llu%c%llu", (unsigned long long)o.a, o.o, (unsigned long long)o.b);
                }
                puts("");
                if (c > 2)
                    for (auto& d : P.out)
                        if (checkDer(d, P.h0, q.L, q.T)) {
                            printf("D %s", q.tag.c_str());
                            for (auto& o : d)
                                printf(" %c %llu %llu", o.o, (unsigned long long)o.a, (unsigned long long)o.b);
                            puts("");
                        }
                fflush(stdout);
            }
        });
    for (auto& t : th) t.join();
}

// Marche par refroidissements courts (moteur slow cooling de fleongg, Apache-2.0) + sonde exhaustive à 5
// instructions. usage : sonde --puzzles puzzles.csv --in base.csv --ids fichier --out gains.csv [--cool 3] [--shi
// 0.5] [--slo 0.02] [--slack 2] [--secs 60] [--threads 4] [--seed 1]
#define BLOCS
#include "engine/gcg.cpp"
#include <sys/mman.h>
#include <functional>
#include <unordered_map>
#include <unordered_set>
#include <immintrin.h>
#include <cmath>
namespace pb {
#include "probe5.h"
}
struct Prm {
    double cool = 3, shi = 0.5, slo = 0.02, secs = 60;
    int slack = 2, rounds = 1 << 30, kmin = 6;
};
struct Sonde : GC {
    Prm q;
    pb::Probe* pr = nullptr;
    vector<u64> cur, top;
    int cc = 0, b0 = 0;
    ll nProbe = 0, nHit = 0;
    double tCool = 0, tProbe = 0, nov = 0;
    int nR = 0;
    vector<int> costs, sizes = vector<int>(12, 0), hits = vector<int>(12, 0);
    vector<u64> start;
    set<u64> dead;
    Sonde(const Puzzle& p, u64 s, const Prm& x) : GC(p, s), q(x) {}
    bool accept() {  // état courant du moteur ; vrai s'il est gardé
        int c = cost();
        if (c >= best) {
            cur = curSetOrdered();
            cc = c;
            return true;
        }
        vector<Ins> out;
        if (place(out, 4.0, 1 << 30) && validateProg(P, out) == (int)out.size() && (int)out.size() < best) {
            best = (int)out.size();
            bestProg = out;
            top = cur = curSetOrdered();
            cc = best;
            return true;
        }
        stUnsched++;
        noteRaw(c, curSetOrdered(), best);
        return false;
    }
    void probes(double tEnd) {
        vector<u64> ts;
        for (u64 t : P.targets)
            if (t >> 36 && find(P.start.begin(), P.start.end(), t) == P.start.end()) ts.push_back(t);
        for (size_t i = ts.size(); i > 1; i--) swap(ts[i - 1], ts[rng(i)]);
        for (u64 t : ts) {
            if (clk() > tEnd) return;
            int bk = 0;
            vector<u64> bs;
            bool dep = false;
            for (int k = 0; k < 3; k++) {
                loadSet(cur);
                int s = look(t);
                if (s < 0) break;
                isT[s] = false;
                setRemM(s);
                touchR();
                if (!tryRemove(s)) {
                    dep = true;
                    break;
                }
                commitRemove(s);
                touchR();
                pruneAll(-1);
                int r = cc - cost();
                if (r > bk) {
                    bk = r;
                    bs = curSetOrdered();
                }
                if (r < q.kmin - 1) break;
            }
            if (dep) continue;
            sizes[min(bk, 11)]++;
            if (bk < q.kmin) continue;
            u64 key = 0;
            for (u64 v : bs) key += v * 0x9E3779B97F4A7C15ull ^ (v >> 7);
            key ^= t;
            if (dead.count(key)) continue;
            vector<uint64_t> pool(bs.begin(), bs.end());
            for (u64 v : P.start) pool.push_back(v);
            double t0 = clk();
            pr->build(pool, L);
            pr->run(t);
            tProbe += clk() - t0;
            nProbe++;
            size_t m = 99;
            vector<const pb::Der*> o;
            for (auto& d : pr->out)
                if (pb::checkDer(d, pr->h0, L, t)) {
                    if (d.size() < m) {
                        m = d.size();
                        o.clear();
                    }
                    if (d.size() == m) o.push_back(&d);
                }
            if (o.empty() || (int)m >= bk) {
                dead.insert(key);
                continue;
            }
            nHit++;
            hits[min(bk, 11)]++;
            auto& d = *o[rng(o.size())];
            vector<u64> S = bs;
            for (auto& x : d) S.push_back(x.v);
            auto cs = cur;
            int c1 = cc;
            if (loadSet(S)) {
                pruneAll(-1);
                if (!accept()) {
                    cur = cs;
                    cc = c1;
                }
            }
        }
    }
    void go(const vector<u64>& S0, double tEnd) {
        if (start.empty()) {
            loadSet(S0);
            best = b0 = startLen = cost();
            cur = top = curSetOrdered();
            cc = best;
            start = cur;
            sort(start.begin(), start.end());
            probes(tEnd);
            nR++;
        }
        for (int r = 0; r < q.rounds && clk() < tEnd; r++) {
            if (cc > best + q.slack) {
                cur = top;
                cc = best;
            }
            auto cs = cur;
            int c1 = cc;
            loadSet(cur);
            double t0 = clk();
            coolLoop(t0, q.cool, q.shi, q.slo);
            gcMode = false;
            pruneAll(-1);
            tCool += clk() - t0;
            nR++;
            costs.push_back(cost() - best);
            if (cost() > best + q.slack || !accept()) {
                cur = cs;
                cc = c1;
                continue;
            }
            {
                auto a = cur;
                sort(a.begin(), a.end());
                vector<u64> d;
                set_difference(a.begin(), a.end(), start.begin(), start.end(), back_inserter(d));
                nov += (double)d.size() / a.size();
            }
            probes(tEnd);
        }
    }
};
int main(int argc, char** argv) {
    string puz = "data/puzzles.csv", in = "base_123806.csv", outp = "gains.csv", idf;
    int threads = 4;
    u64 seed = 1;
    Prm q;
    Cfg cfg;
    cfg.kv = {{"deep", 1}, {"h", 1}, {"M", 200}};
    for (int i = 1; i + 1 < argc; i += 2) {
        string a = argv[i], v = argv[i + 1];
        if (a == "--puzzles")
            puz = v;
        else if (a == "--in")
            in = v;
        else if (a == "--out")
            outp = v;
        else if (a == "--ids")
            idf = v;
        else if (a == "--threads")
            threads = stoi(v);
        else if (a == "--seed")
            seed = stoull(v);
        else if (a == "--cool")
            q.cool = stod(v);
        else if (a == "--shi")
            q.shi = stod(v);
        else if (a == "--slo")
            q.slo = stod(v);
        else if (a == "--slack")
            q.slack = stoi(v);
        else if (a == "--secs")
            q.secs = stod(v);
        else if (a == "--kmin")
            q.kmin = stoi(v);
        else {
            fprintf(stderr, "option inconnue %s\n", a.c_str());
            return 2;
        }
    }
    auto PZ = loadPuzzles(puz);
    map<string, vector<Ins>> progs;
    {
        ifstream f(in);
        string l;
        getline(f, l);
        while (getline(f, l)) {
            vector<Ins> p;
            string id = l.substr(0, l.find(','));
            for (size_t k = l.find(','); (k = l.find("[\"\"", k)) != string::npos; k += 3) {
                Ins I;
                I.op = l[k + 3];
                if (sscanf(l.c_str() + k + 7, "%d,%d,%d", &I.a, &I.b, &I.d) != 3) return 2;
                p.push_back(I);
            }
            progs[id] = p;
        }
    }
    vector<string> ids;
    {
        ifstream f(idf);
        string s;
        while (f >> s)
            if (progs.count(s)) ids.push_back(s);
    }
    tscHz();
    mutex m;
    atomic<size_t> nx(0);
    int tot = 0;
    ll tp = 0, th_ = 0;
    auto work = [&]() {
        pb::Probe pr;
        for (size_t k; (k = nx++) < ids.size();) {
            const string& id = ids[k];
            const Puzzle& p = PZ[id];
            auto& pg = progs[id];
            if (validateProg(p, pg) < 0) {
                fprintf(stderr, "invalide %s\n", id.c_str());
                exit(3);
            }
            vector<u64> R(48, 0), S;
            for (size_t i = 0; i < p.start.size(); i++) R[i] = p.start[i];
            for (auto& I : pg) {
                u64 x = R[I.a], y = R[I.b];
                R[I.d] = I.op == '+' ? x + y : I.op == '-' ? x - y : I.op == '*' ? x * y : x / y;
                S.push_back(R[I.d]);
            }
            Sonde* w = new Sonde(p, seed * 1000003 + stoull(id.substr(7)) * 7919, q);
            w->setCfg(cfg);
            w->shi = q.shi;
            w->slo = q.slo;
            w->rbShare = 0.5;
            w->pr = &pr;
            w->go(S, clk() + q.secs);
            lock_guard<mutex> g(m);
            int n = (int)pg.size(), b = w->bestProg.empty() ? n : min(n, (int)w->bestProg.size());
            tot += n - b;
            tp += w->nProbe;
            th_ += w->nHit;
            printf(
                "%s %d -> %d sondes %lld touches %lld tours %d froid %.0fs sonde %.0fs nouveau %.2f sans-reg %lld "
                "couts",
                id.c_str(), n, b, w->nProbe, w->nHit, w->nR, w->tCool, w->tProbe,
                w->costs.empty() ? 0 : w->nov / w->costs.size(), (ll)w->stUnsched);
            for (int c : w->costs) printf(" %d", c);
            printf(" cones");
            for (int i = 4; i < 12; i++) printf(" %d", w->sizes[i]);
            printf(" touches6+");
            for (int i = 6; i < 9; i++) printf(" %d", w->hits[i]);
            printf(" | total -%d\n", tot);
            fflush(stdout);
            for (auto& kv : w->raw)
                for (auto& S2 : kv.second)
                    if (kv.first < b) {
                        FILE* f = fopen((outp + ".sets").c_str(), "a");
                        fprintf(f, "%s %d", id.c_str(), kv.first);
                        for (u64 v : S2) fprintf(f, " %llu", v);
                        fprintf(f, "\n");
                        fclose(f);
                    }
            if (b < n) {
                FILE* f = fopen(outp.c_str(), "a");
                fprintf(f, "%s,\"[", id.c_str());
                auto& r = w->bestProg;
                for (size_t i = 0; i < r.size(); i++)
                    fprintf(f, "%s[\"\"%c\"\",%d,%d,%d]", i ? "," : "", r[i].op, r[i].a, r[i].b, r[i].d);
                fprintf(f, "]\"\n");
                fclose(f);
            }
            delete w;
        }
    };
    vector<thread> th;
    for (int i = 0; i < threads; i++) th.emplace_back(work);
    for (auto& t : th) t.join();
    printf("TOTAL -%d, %lld sondes, %lld touches\n", tot, tp, th_);
}

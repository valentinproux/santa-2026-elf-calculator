#define BLOCS
#include "engine/gcg.cpp"

struct Params {
    double secs = 20, shi = 2, slo = 0.01, rb = 0.5, dt = 0.004, dt0 = 0.004, repair = 20;
    int k = 0, lim = 3, pa = 0;
    double tp = 0.7;
};
struct Prets : GC {
    Params q;
    ll nL = 0, nFail = 0, nAcc = 0, nDown = 0, bad = 0;
    double tL = 0, tRep = 0, tRev = 0;
    int endC = 0;
    ll newv = 0, lost0 = 0;
    Prets(const Puzzle& p, u64 seed, const Params& x) : GC(p, seed), q(x) {}
    void lend(int x) {
        isS[x] = true;
        setRemM(x);
        seeds.push_back(x);
        sup[x] = -1;
    }
    bool repay(int x) {
        isS[x] = false;
        setRemM(x);
        seeds.erase(find(seeds.begin(), seeds.end(), x));
        fx = x;
        bool ok = false;
        for (fLim = min(1, q.lim); fLim <= q.lim && !ok; fLim++) ok = rebuildMove();
        fx = -1;
        if (!ok) return false;
        for (u64 w : fPlan)
            if (look(w) < 0) {
                if (!canAdd()) return false;
                enumerate(w);
                int s = addFull(w);
                posv[s] = posv[x] - 0.5 * rng.u();
            }
        touchR();
        return buildSupport();
    }
    void loanMove(double s) {
        double a = clk();
        nL++;
        auto S0 = curSetOrdered();
        const int N0 = nal;
        vector<u64> X;
        vector<int> T, O;
        for (int i = 0; i < nal; i++) {
            int x = al[i];
            if (isS[x] || x == one) continue;
            (isT[x] ? T : O).push_back(x);
        }
        const int k = 1 + (int)rng(q.k);
        int j = -1;
        for (int i = 0; i < k; i++) {
            auto& W = rng.u() < q.tp || O.empty() ? T : O;
            if (W.empty()) continue;
            if (&W == &T && j >= 0 && rng(2))
                j = min((int)T.size() - 1, max(0, j + (rng(2) ? 1 : -1)));
            else {
                int r = (int)rng(W.size());
                if (&W == &T)
                    j = r;
                else {
                    if (!isS[W[r]]) {
                        X.push_back(val[W[r]]);
                        lend(W[r]);
                    }
                    continue;
                }
            }
            if (!isS[T[j]]) {
                X.push_back(val[T[j]]);
                lend(T[j]);
            }
        }
        touchR();
        coolLoop(clk(), q.dt * k, s, s);
        double b = clk();
        tL += b - a;
        bool ok = true;
        for (size_t i = X.size(); i > 1; i--) swap(X[i - 1], X[rng(i)]);
        for (u64 v : X) {
            int x = look(v);
            if (x < 0) {
                bad++;
                ok = false;
                break;
            }
            if (!repay(x)) {
                ok = false;
                nFail++;
                break;
            }
        }
        double c = clk();
        tRep += c - b;
        const int d = nal - N0;
        if (ok && (d <= 0 || rng.u() < pow(s, d))) {
            nAcc++;
            nDown += d < 0;
            return;
        }
        if (!loadSet(S0)) bad++;
        tRev += clk() - c;
    }
    // recuit de population : pa copies refroidies ensemble, rééchantillonnées selon (s'/s)^N à chaque palier
    void runPA(double t0) {
        vector<Prets*> r;
        vector<u64> S0 = curSetOrdered();
        for (int i = 0; i < q.pa; i++) {
            auto* w = new Prets(P, rng.next(), q);
            w->setCfg(Cfg{"", {{"deep", 1}, {"h", 1}, {"M", 200}}});
            w->rbShare = q.rb;
            w->shi = q.shi;
            w->slo = q.slo;
            w->loadSet(S0);
            w->best = best;
            w->startLen = best;
            r.push_back(w);
        }
        double s = q.shi;
        vector<int> fam(q.pa);
        iota(fam.begin(), fam.end(), 0);
        for (double fr; (fr = (clk() - t0) / q.secs) < 1;) {
            double s2 = q.shi * pow(q.slo / q.shi, fr);
            double lr = log(s2 / s);
            s = s2;
            int mn = 1 << 30;
            for (auto* w : r) mn = min(mn, w->cost());
            vector<double> W;
            double tot = 0;
            for (auto* w : r) {
                W.push_back(exp(lr * (w->cost() - mn)));
                tot += W.back();
            }
            double u = rng.u(), ac = 0;
            vector<int> cnt(q.pa, 0);
            int got = 0;
            for (int i = 0; i < q.pa; i++) {
                ac += W[i] / tot * q.pa;
                while (got < q.pa && u + got < ac) {
                    cnt[i]++;
                    got++;
                }
            }
            int src = 0;
            auto f2 = fam;
            for (int i = 0; i < q.pa; i++)
                if (!cnt[i]) {
                    while (src < q.pa && cnt[src] < 2) src++;
                    if (src == q.pa) break;
                    cnt[src]--;
                    r[i]->loadSet(r[src]->curSetOrdered());
                    f2[i] = fam[src];
                    nL++;
                }
            fam = f2;
            for (auto* w : r) w->coolLoop(clk(), q.dt0, s, s);
        }
        int bi = 0;
        for (int i = 0; i < q.pa; i++) {
            r[i]->endCycle();
            nAdd += r[i]->nAdd;
            if (r[i]->cost() < r[bi]->cost()) bi = i;
        }
        set<int> f(fam.begin(), fam.end());
        nAcc = f.size();
        best = r[bi]->best;
        bestProg = r[bi]->bestProg;
        loadSet(r[bi]->curSetOrdered());
        for (auto* w : r) {
            if (!w->bestProg.empty() && w->best < best) {
                best = w->best;
                bestProg = w->bestProg;
            }
            nUnfit += w->nUnfit;
            delete w;
        }
    }
    void search(const vector<u64>& S0) {
        loadSet(S0);
        best = startLen = cost();
        bestSet = curSetOrdered();
        rbShare = q.rb;
        const double t0 = clk();
        if (q.pa) {
            runPA(t0);
            endC = 0;
            endC = cost();
            return;
        }
        if (!q.k)
            coolLoop(t0, q.secs, q.shi, q.slo);
        else
            for (double fr; (fr = (clk() - t0) / q.secs) < 1;) {
                double s = q.shi * pow(q.slo / q.shi, fr);
                coolLoop(clk(), q.dt0, s, s);
                loanMove(s);
            }
        endCycle();
        endC = cost();
        if (q.repair > 0 && !raw.empty()) finish(q.repair);
    }
};
int main(int argc, char** argv) {
    string puz, in, outp, ids;
    int threads = 4;
    u64 seed = 1;
    Params q;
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
            ids = "," + v + ",";
        else if (a == "--threads")
            threads = stoi(v);
        else if (a == "--seed")
            seed = stoull(v);
        else if (a == "--secs")
            q.secs = stod(v);
        else if (a == "--shi")
            q.shi = stod(v);
        else if (a == "--slo")
            q.slo = stod(v);
        else if (a == "--rb")
            q.rb = stod(v);
        else if (a == "--k")
            q.k = stoi(v);
        else if (a == "--pa")
            q.pa = stoi(v);
        else if (a == "--lim")
            q.lim = stoi(v);
        else if (a == "--dt")
            q.dt = stod(v);
        else if (a == "--dt0")
            q.dt0 = stod(v);
        else if (a == "--tp")
            q.tp = stod(v);
        else if (a == "--repair")
            q.repair = stod(v);
        else {
            fprintf(stderr, "option inconnue %s\n", a.c_str());
            return 2;
        }
    }
    auto P = loadPuzzles(puz);
    struct J {
        string id;
        vector<Ins> prog;
    };
    vector<J> jobs;
    {
        ifstream f(in);
        string l;
        getline(f, l);
        while (getline(f, l)) {
            J j;
            j.id = l.substr(0, l.find(','));
            if (!ids.empty() && ids.find("," + j.id + ",") == string::npos) continue;
            for (size_t p = l.find(','); (p = l.find("[\"\"", p)) != string::npos; p += 3) {
                Ins I;
                I.op = l[p + 3];
                if (sscanf(l.c_str() + p + 7, "%d,%d,%d", &I.a, &I.b, &I.d) != 3) {
                    fprintf(stderr, "ligne illisible %s\n", j.id.c_str());
                    return 2;
                }
                j.prog.push_back(I);
            }
            jobs.push_back(j);
        }
    }
    stable_sort(jobs.begin(), jobs.end(), [](const J& a, const J& b) { return a.prog.size() > b.prog.size(); });
    tscHz();
    FILE* fo = fopen(outp.c_str(), "w");
    fprintf(fo, "id,program\n");
    mutex m;
    atomic<size_t> next(0);
    int s0 = 0, s1 = 0, beat = 0;
    atomic<int> sumEnd(0);
    auto work = [&]() {
        for (size_t k; (k = next++) < jobs.size();) {
            J& j = jobs[k];
            const Puzzle& p = P[j.id];
            if (validateProg(p, j.prog) < 0) {
                fprintf(stderr, "programme invalide %s\n", j.id.c_str());
                exit(3);
            }
            vector<u64> R(48, 0), S;
            for (size_t i = 0; i < p.start.size(); i++) R[i] = p.start[i];
            for (auto& I : j.prog) {
                u64 x = R[I.a], y = R[I.b];
                R[I.d] = I.op == '+' ? x + y : I.op == '-' ? x - y : I.op == '*' ? x * y : x / y;
                S.push_back(R[I.d]);
            }
            const int n = (int)j.prog.size();
            vector<Ins> res = j.prog;
            string info;
            if (n > (int)p.targets.size()) {
                Prets* w = new Prets(p, seed * 1000003 + stoull(j.id.substr(7)) * 7919, q);
                w->setCfg(cfg);
                w->shi = q.shi;
                w->slo = q.slo;
                w->rbShare = q.rb;
                w->search(S);
                if (!w->bestProg.empty() && (int)w->bestProg.size() < n) res = w->bestProg;
                char b[300];
                snprintf(b, sizeof b,
                         "fin %+d prets %lld acc %lld baisse %lld rate %lld bug %lld t %.1f/%.1f/%.1f "
                         "sans-registre %lld ajouts/s %.0f",
                         w->endC - n, w->nL, w->nAcc, w->nDown, w->nFail, w->bad, w->tL, w->tRep, w->tRev,
                         w->nUnfit, w->nAdd / q.secs);
                info = b;
                sumEnd += w->endC - n;
                delete w;
            }
            lock_guard<mutex> g(m);
            s0 += n;
            s1 += (int)res.size();
            beat += (int)res.size() < n;
            printf("%s %d -> %zu | %s\n", j.id.c_str(), n, res.size(), info.c_str());
            fflush(stdout);
            fprintf(fo, "%s,\"[", j.id.c_str());
            for (size_t i = 0; i < res.size(); i++)
                fprintf(fo, "%s[\"\"%c\"\",%d,%d,%d]", i ? "," : "", res[i].op, res[i].a, res[i].b, res[i].d);
            fprintf(fo, "]\"\n");
            fflush(fo);
        }
    };
    vector<thread> th;
    for (int i = 0; i < threads; i++) th.emplace_back(work);
    for (auto& t : th) t.join();
    fclose(fo);
    printf("TOTAL %d -> %d, %d puzzles plus courts sur %zu, ecart final moyen %.2f\n", s0, s1, beat, jobs.size(),
           (double)sumEnd / jobs.size());
}

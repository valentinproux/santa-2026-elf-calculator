// Ruine et reconstruction de gros morceaux de programme, bâti sur le moteur « slow cooling » de fleongg
// (Apache-2.0, dossier engine/, une petite modification marquée « blocs »).
//
// Un tour : on choisit un bloc de kmin à kmax valeurs intermédiaires et on gèle le reste du programme. On « fond » ensuite
// le bloc : des valeurs nouvelles entrent, celles du bloc sortent dès qu'on sait s'en passer, puis on refroidit.
// On garde le résultat s'il n'est pas plus long (et parfois à +1) et s'il tient dans 48 registres.
// Par défaut le bloc est le programme entier : c'est le seul réglage qui a raccourci la base publique (voir README.md).
//
// usage : blocs --puzzles puzzles.csv --in base.csv --out sortie.csv [--ids a,b] [--secs 20] [--melt 20] [--fixe 1]
//               [--shi 2] [--slo 0.01] [--kmin 20 --kmax 30 --gate 1] [--pup 0.05] [--repair 60] [--threads 4] [--seed 1]
// Un ensemble plus court qui ne tient pas dans 48 registres est écrit dans <sortie>.sets.
#define BLOCS
#include "engine/gcg.cpp"

struct Params { double secs = 20, melt = 20, shi = 2, slo = 0.01, pup = 0.05, rb = 0.5; int kmin = 9999, kmax = 9999; double repair = 60; bool gate = false, fixe = true; };

struct Blocs : GC {
    Params q; vector<u64> cur, top; int curCost = 0; ll rounds = 0, same = 0, down = 0, up = 0, unfit = 0; double changed = 0; int nDown[3] = {}; vector<int> fins;
    Blocs(const Puzzle& p, u64 seed, const Params& x) : GC(p, seed), q(x) {}

    // Bloc = valeurs retirables ; mode 0 : voisinage dans le graphe, 1 : cônes de cibles proches, 2 : fin du programme.
    vector<int> chooseBlock(int mode, int K) {
        vector<int> B, inner; vector<char> in(MV + 1, 0);
        for (int i = 0; i < nal; i++) if (removable(al[i]) && al[i] != one) inner.push_back(al[i]);
        if ((int)inner.size() <= K) return inner;
        auto take = [&](int s) { if (!in[s] && removable(s) && s != one) { in[s] = 1; B.push_back(s); } };
        if (mode == 2) {
            sort(inner.begin(), inner.end(), [&](int a, int b) { return posv[a] > posv[b]; });
            const int off = rng(3) ? 0 : (int)rng(inner.size() - K);
            for (int i = 0; i < K; i++) take(inner[off + i]);
            return B;
        }
        vector<vector<int>> nb(MV + 1);     // arêtes du programme actuel (valeur - opérandes)
        for (int i = 0; i < nal; i++) { int x = al[i], t = sup[x]; if (t < 0) continue; for (int y : {(int)ta[t], (int)tb[t], (int)tc[t]}) if (y != x) { nb[x].push_back(y); nb[y].push_back(x); } }
        vector<int> fr; vector<char> seen(MV + 1, 0);
        auto open = [&](int s) { if (!seen[s] && !isS[s] && s != one) { seen[s] = 1; fr.push_back(s); } };
        if (mode == 1) {
            vector<int> T; for (int i = 0; i < nal; i++) if (isT[al[i]]) T.push_back(al[i]);     // al est trié par valeur
            int g = min((int)T.size(), 3 + (int)rng(6)), a = (int)rng(T.size() - g + 1); for (int i = 0; i < g; i++) open(T[a + i]);
        } else open(inner[rng(inner.size())]);
        while ((int)B.size() < K) {
            if (fr.empty()) { open(inner[rng(inner.size())]); if (fr.empty()) continue; }
            int j = (int)rng(fr.size()), x = fr[j]; fr[j] = fr.back(); fr.pop_back(); take(x);
            for (int y : nb[x]) if (nb[y].size() < 12 || !rng(4)) open(y);
        }
        return B;
    }
    void round(double T) {
        loadSet(cur); rounds++; const int mode = (int)rng(3); auto B = chooseBlock(mode, q.kmin + (int)rng(q.kmax - q.kmin + 1));
        vector<char> in(MV + 1, 0); for (int s : B) in[s] = 1;
        memset(zone, 0, sizeof zone); for (int s : B) zone[s] = true;
        for (int i = 0; i < nal; i++) { int t = sup[al[i]]; if (t >= 0 && (in[ta[t]] || in[tb[t]] || in[tc[t]])) zone[al[i]] = true; }
        vector<u64> frozen; for (int i = 0; i < nal; i++) { int s = al[i]; if (removable(s) && s != one && !in[s]) { frozen.push_back(val[s]); isT[s] = true; setRemM(s); } }
        touchR(); zoneOn = q.gate; coolLoop(clk(), T, q.shi, q.slo); zoneOn = false; gcMode = false;
        pruneAll(-1);
        for (u64 v : frozen) { int s = look(v); isT[s] = false; setRemM(s); } touchR();
        pruneAll(-1);
        const int c = cost(); fins.push_back(c - best); if (c > curCost + 1 || (c == curCost + 1 && (curCost > best || rng.u() >= q.pup))) return;
        auto S = curSetOrdered(); { auto a = S, b = cur; sort(a.begin(), a.end()); sort(b.begin(), b.end()); vector<u64> d; set_difference(a.begin(), a.end(), b.begin(), b.end(), back_inserter(d)); if (d.empty()) return; changed += d.size(); }
        vector<Ins> out; if (!place(out, c < best ? 3.0 : 0.3, 1 << 30)) { unfit++; if (c < best) noteRaw(c, S, best); return; }
        if (c < curCost) { down++; nDown[mode]++; } else if (c == curCost) same++; else up++;
        cur = S; curCost = c;
        if ((int)out.size() < best && validateProg(P, out) == (int)out.size()) { best = (int)out.size(); bestProg = out; top = S; }
    }
    void search(const vector<u64>& S0) {
        loadSet(S0); best = startLen = curCost = cost(); cur = top = curSetOrdered(); rbShare = q.rb; int stuck = 0;
        const double t0 = clk(); double left;
        while ((left = q.secs - (clk() - t0)) > 0.3 * q.melt) { round(min(left, q.melt * (q.fixe ? 1 : 0.5 + rng.u()))); if (curCost <= best) stuck = 0; else if (++stuck > 25) { cur = top; curCost = best; stuck = 0; } }
        if (q.repair > 0 && !raw.empty()) finish(q.repair);     // ordonnancement approfondi des ensembles plus courts qui débordent des 48 registres
    }
};

int main(int argc, char** argv) {
    string puz, in, outp, ids; int threads = 4; u64 seed = 1; Params q; Cfg cfg; cfg.kv = {{"deep", 1}, {"h", 1}, {"M", 200}};
    for (int i = 1; i + 1 < argc; i += 2) { string a = argv[i], v = argv[i + 1];
        if (a == "--puzzles") puz = v; else if (a == "--in") in = v; else if (a == "--out") outp = v; else if (a == "--ids") ids = "," + v + ","; else if (a == "--threads") threads = stoi(v); else if (a == "--seed") seed = stoull(v);
        else if (a == "--secs") q.secs = stod(v); else if (a == "--melt") q.melt = stod(v); else if (a == "--shi") q.shi = stod(v); else if (a == "--slo") q.slo = stod(v); else if (a == "--pup") q.pup = stod(v); else if (a == "--rb") q.rb = stod(v);
        else if (a == "--kmin") q.kmin = stoi(v); else if (a == "--kmax") q.kmax = stoi(v); else if (a == "--gate") q.gate = stoi(v); else if (a == "--repair") q.repair = stod(v); else if (a == "--fixe") q.fixe = stoi(v); else { fprintf(stderr, "option inconnue %s\n", a.c_str()); return 2; } }
    auto P = loadPuzzles(puz); struct J { string id; vector<Ins> prog; }; vector<J> jobs;
    { ifstream f(in); string l; getline(f, l); while (getline(f, l)) { J j; j.id = l.substr(0, l.find(',')); if (!ids.empty() && ids.find("," + j.id + ",") == string::npos) continue;
        for (size_t p = l.find(','); (p = l.find("[\"\"", p)) != string::npos; p += 3) { Ins I; I.op = l[p + 3]; if (sscanf(l.c_str() + p + 7, "%d,%d,%d", &I.a, &I.b, &I.d) != 3) { fprintf(stderr, "ligne illisible %s\n", j.id.c_str()); return 2; } j.prog.push_back(I); }
        jobs.push_back(j); } }
    stable_sort(jobs.begin(), jobs.end(), [](const J& a, const J& b) { return a.prog.size() > b.prog.size(); });
    tscHz(); FILE* fo = fopen(outp.c_str(), "w"); fprintf(fo, "id,program\n"); mutex m; atomic<size_t> next(0); int s0 = 0, s1 = 0, beat = 0;
    auto work = [&]() { for (size_t k; (k = next++) < jobs.size();) {
        J& j = jobs[k]; const Puzzle& p = P[j.id]; if (validateProg(p, j.prog) < 0) { fprintf(stderr, "programme invalide %s\n", j.id.c_str()); exit(3); }
        vector<u64> R(48, 0), S; for (size_t i = 0; i < p.start.size(); i++) R[i] = p.start[i];
        for (auto& I : j.prog) { u64 x = R[I.a], y = R[I.b]; R[I.d] = I.op == '+' ? x + y : I.op == '-' ? x - y : I.op == '*' ? x * y : x / y; S.push_back(R[I.d]); }
        const int n = (int)j.prog.size(); vector<Ins> res = j.prog; string info;
        if (n > (int)p.targets.size()) { Blocs* w = new Blocs(p, seed * 1000003 + stoull(j.id.substr(7)) * 7919, q); w->setCfg(cfg); w->shi = q.shi; w->slo = q.slo; w->rbShare = q.rb; w->search(S);
            if (!w->bestProg.empty() && (int)w->bestProg.size() < n) res = w->bestProg;
            char b[300]; snprintf(b, sizeof b, "tours %lld egal %lld moins %lld (%d/%d/%d) plus %lld sans-registre %lld (min %d) nouvelles/accepte %.1f ajouts/s %.0f", w->rounds, w->same, w->down, w->nDown[0], w->nDown[1], w->nDown[2], w->up, w->unfit, w->rawMin < (1 << 30) ? w->rawMin : 0, w->changed / max(1ll, w->same + w->down + w->up + w->unfit), w->nAdd / q.secs); info = b; info += " fins"; for (int d : w->fins) info += " " + to_string(d); if (!w->raw.empty()) { lock_guard<mutex> g(m); if (FILE* fr = fopen((outp + ".sets").c_str(), "a")) { for (auto& kv : w->raw) for (auto& S2 : kv.second) { fprintf(fr, "%s %d", j.id.c_str(), kv.first); for (u64 v : S2) fprintf(fr, " %llu", v); fprintf(fr, "\n"); } fclose(fr); } } delete w; }
        lock_guard<mutex> g(m); s0 += n; s1 += (int)res.size(); beat += (int)res.size() < n;
        printf("%s %d -> %zu | %s\n", j.id.c_str(), n, res.size(), info.c_str()); fflush(stdout);
        fprintf(fo, "%s,\"[", j.id.c_str()); for (size_t i = 0; i < res.size(); i++) fprintf(fo, "%s[\"\"%c\"\",%d,%d,%d]", i ? "," : "", res[i].op, res[i].a, res[i].b, res[i].d); fprintf(fo, "]\"\n"); fflush(fo);
    } };
    vector<thread> th; for (int i = 0; i < threads; i++) th.emplace_back(work); for (auto& t : th) t.join(); fclose(fo);
    printf("TOTAL %d -> %d, %d puzzles plus courts sur %zu\n", s0, s1, beat, jobs.size());
}

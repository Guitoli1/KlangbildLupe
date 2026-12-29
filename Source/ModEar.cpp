#include "ModEar.h"
#include "ModTrees.h"

namespace mod
{
namespace
{
constexpr int piece = 260000;                                        // 5,4 s: mit dieser Länge sind die Bäume angelernt
struct Verdict { std::array<float, numKinds> sure {}, strength {}, rate {}; bool ok = false; };

Verdict ask (const float* x, int len)
{
    Verdict v;
    const auto h = listen (x, len);
    if (! h.ok) return v;
    v.ok = true;
    const float* t = h.traits.data();
    v.sure = { 0, lupe::askForest (chorusTrees, t) + chorusTreesBase, lupe::askForest (phaserTrees, t) + phaserTreesBase, lupe::askForest (tremoloTrees, t) + tremoloTreesBase };
    v.strength = { 0, lupe::askForest (chorusDepthTrees, t) + chorusDepthTreesBase, lupe::askForest (phaserDepthTrees, t) + phaserDepthTreesBase, lupe::askForest (tremoloDepthTrees, t) + tremoloDepthTreesBase };
    // Gemessenes Tempo gilt, wenn es deutlich ist oder zur Schätzung passt
    const auto rate = [] (float found, float guess, float factor, bool clear) { return found > 0 && (clear || std::abs (std::log (found / guess)) < std::log (factor)) ? found : guess; };
    v.rate = { 1, rate (h.chorusHz, std::exp (lupe::askForest (chorusRateTrees, t) + chorusRateTreesBase), 1.7f, false),
                  rate (h.phaserHz, std::exp (lupe::askForest (phaserRateTrees, t) + phaserRateTreesBase), 2.2f, t[firstSweepTrait + 6] > clearContrast), h.tremoloHz };
    return v;
}
}

Effects hear (const float* x, int len)
{
    Effects r;
    // Längere Ausschnitte stückweise anhören, das Urteil ist der Durchschnitt. So fällt ein Zufall in einem Stück kaum ins Gewicht
    const int count = len <= piece ? 1 : juce::jlimit (2, 6, juce::roundToInt ((len - piece) / (0.6 * piece)) + 1);
    std::vector<Verdict> all;
    for (int k = 0; k < count; ++k)
    {
        const int at = count == 1 ? 0 : (int) ((juce::int64) (len - piece) * k / (count - 1));
        if (auto v = ask (x + at, juce::jmin (piece, len - at)); v.ok) all.push_back (v);
    }
    if (all.empty()) return r;
    const auto n = (float) all.size();
    std::array<float, numKinds> sure {};
    for (auto& v : all) for (size_t k = 1; k < numKinds; ++k) sure[k] += v.sure[k] / n;
    size_t best = chorusFx;
    for (size_t k = phaserFx; k < numKinds; ++k) if (sure[k] > sure[best]) best = k;
    r.sure = sure[best];
    if (r.sure <= sureLimit[best] + (len < 4 * 48000 ? 0.15f : 0.0f)) return r;
    r.kind = (int) best;
    const Verdict* clearest = &all.front();                          // das Tempo kommt aus dem Stück, in dem er am deutlichsten war
    float strength = 0;
    for (auto& v : all) { strength += v.strength[best] / n; if (v.sure[best] > clearest->sure[best]) clearest = &v; }
    r.strength = juce::jlimit (15.0f, 100.0f, strength);
    r.rate = juce::jlimit (0.1f, 12.5f, clearest->rate[best]);
    return r;
}
} // namespace mod

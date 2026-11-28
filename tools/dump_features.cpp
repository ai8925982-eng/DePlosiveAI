// usage: dump_features in.f32 out.f32 [sampleRate=48000]   (mono float32 in, features [N x 8] float32 out)
#include "../Source/PlosiveFeatures.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
int main (int argc, char** argv)
{
    if (argc < 3) return 1;
    FILE* f = std::fopen (argv[1], "rb"); if (! f) return 2;
    std::vector<float> x; float v;
    while (std::fread (&v, 4, 1, f) == 1) x.push_back (v);
    std::fclose (f);
    dpl::PlosiveFeatures pf; pf.prepare (argc > 3 ? std::atof (argv[3]) : 48000.0);
    FILE* o = std::fopen (argv[2], "wb");
    dpl::PlosiveFeatures::Vec out;
    for (float s : x) if (pf.push (s, out)) std::fwrite (out.data(), 4, 8, o);
    std::fclose (o);
    return 0;
}

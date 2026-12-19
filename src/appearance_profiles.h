#pragma once
#include <cstdint>

// No dependence on entity handles, frame count, outfits, or the order in which
// properties are requested. Size channels 0..5 are separate from all style choices.
namespace appearance {
constexpr uint64_t draw(uint64_t id, uint64_t channel) {
    uint64_t x=id+0x9e3779b97f4a7c15ull*(channel+1);
    x=(x^(x>>30))*0xbf58476d1ce4e5b9ull;
    x=(x^(x>>27))*0x94d049bb133111ebull;
    return x^(x>>31);
}
struct Proportions { float pct[4]; };
// One fixed overall factor per identity. The variation term only fine-tunes
// each part. Inputs are in [-100,100], scaled to hundredths of a point before
// rounding once to the same integer percentages used on disk and in the UI.
constexpr int coordinatedOffset(int factor,int part,int variation) {
    constexpr int weight[]={8,7,4,4};
    constexpr int jitter[]={2,2,1,1};
    const int scaled=weight[part]*factor+jitter[part]*variation;
    return (scaled+(scaled<0?-50:50))/100;
}
constexpr Proportions proportions(uint64_t id) {
    const int factor=int(draw(id,5)%201)-100;
    Proportions p{};
    bool neutral=true;
    for(int i=0;i<4;++i) {
        const int delta=coordinatedOffset(factor,i,int(draw(id,i)%201)-100);
        p.pct[i]=100.f+delta;
        neutral&=delta==0;
    }
    if(neutral) p.pct[0]+=(factor>0 || (factor==0 && (draw(id,4)&1)))?1.f:-1.f;
    return p;
}
constexpr int hairStyle(uint64_t id) {return 1+int(draw(id,11)%3);}
} // namespace appearance

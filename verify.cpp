#include "rolling_mad.hpp"
#include <iostream>
#include <random>

using namespace rolling_mad;
using Input = std::vector<Sample>;
using Output = std::vector<Radius>;
static long long checked = 0;

static int oracle(const Input &x, int start, int width) {
    std::vector<int> a(x.begin()+start,x.begin()+start+width);
    std::sort(a.begin(),a.end());
    const int median = a[width/2];
    for (int &v : a) v = std::abs(v-median);
    std::sort(a.begin(),a.end());
    return a[width/2];
}

static void check(const Input &data, int width, int stride=1) {
    Output expected = compute(data,width,Mode::sorted);
    for (Mode mode : {Mode::counted,Mode::automatic}) {
        if (compute(data,width,mode)!=expected) throw std::logic_error("mode mismatch");
    }
    for (int i=0;i<static_cast<int>(expected.size());i+=stride) {
        if (oracle(data,i,width)!=expected[i]) throw std::logic_error("oracle mismatch");
        ++checked;
    }
}

int main() {
    for (int w:{-3,0,2,4}) {
        bool rejected=false;
        try {Window win(w);} catch (const std::invalid_argument&) {rejected=true;}
        if(!rejected) throw std::logic_error("invalid width accepted");
    }
    check({},3);
    check({4},3);
    // Every length-seven sequence over the endpoints and zero, including all ties.
    for (int code=0;code<2187;++code) {
        int n=code;
        Input a;
        for (int i=0;i<7;++i) {
            a.push_back(std::array<Sample,3>{-32768,0,32767}[n%3]);
            n/=3;
        }
        for (int width:{1,3,5,7}) check(a,width);
    }
    std::mt19937 rng(2089);
    for (int trial=0;trial<250;++trial) {
        Input a(171);
        for (auto &v:a) v=static_cast<Sample>(int(rng()%(trial%2?65536u:25u))-(trial%2?32768:12));
        for (int w:{3,11,33,65,151,171,173}) check(a,w);
    }
    Input a(45000);
    for (size_t i=0;i<a.size();++i) {
        switch ((i/3000)%5) {
        case 0: a[i]=0;break;
        case 1: a[i]=static_cast<Sample>(int(rng()%65536)-32768);break;
        case 2: a[i]=i%2?-32768:32767;break;
        case 3: a[i]=i%13;break;
        default: a[i]=static_cast<Sample>(int(i%65536)-32768);break;
        }
    }
    for(int w:{1,31,33,63,255,1023,4093,4095,8191,16383,44999}) check(a,w,1031);
    std::cout<<"Passed. Independently sorted oracle windows: "<<checked<<"\n";
}

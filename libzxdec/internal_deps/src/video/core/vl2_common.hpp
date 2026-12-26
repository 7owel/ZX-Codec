// SPDX-License-Identifier: Apache-2.0
namespace vl2 {
namespace groups {
constexpr size_t header=9;
constexpr size_t lanes=16;
constexpr size_t coefficients=63*lanes;
constexpr size_t prefix_size(size_t count) { return 34*count; }
constexpr uint64_t maximum(size_t count) { return (34+3*coefficients)*uint64_t(count); }

} // namespace groups

// AVX2 lanes are independent 8x8 blocks. Each 128-bit half transposes separately.
namespace cosine {
using V = simde__m256i;
inline V add(V a,V b) { return simde_mm256_add_epi16(a,b); }
inline V sub(V a,V b) { return simde_mm256_sub_epi16(a,b); }
inline V mul(V a,int q15) { return simde_mm256_mulhrs_epi16(a,simde_mm256_set1_epi16(short(q15))); }
inline V join4(V a,V b,V c,V d) { return add(add(a,b),add(c,d)); }

inline void transpose(V* a) {
    V b[8],c[8];
    for(int i=0;i<8;i+=2) {
        b[i]=simde_mm256_unpacklo_epi16(a[i],a[i+1]);
        b[i+1]=simde_mm256_unpackhi_epi16(a[i],a[i+1]);
    }
    for(int i=0;i<8;i+=4) {
        c[i]=simde_mm256_unpacklo_epi32(b[i],b[i+2]); c[i+1]=simde_mm256_unpackhi_epi32(b[i],b[i+2]);
        c[i+2]=simde_mm256_unpacklo_epi32(b[i+1],b[i+3]); c[i+3]=simde_mm256_unpackhi_epi32(b[i+1],b[i+3]);
    }
    for(int i=0;i<4;++i) {
        a[2*i]=simde_mm256_unpacklo_epi64(c[i],c[i+4]);
        a[2*i+1]=simde_mm256_unpackhi_epi64(c[i],c[i+4]);
    }
}

// 1/2*cos(k*pi/16) in signed Q15, with the four odd rows forming a symmetric matrix.
inline void odd(V a,V b,V c,V d,V& p,V& q,V& r,V& s) {
    constexpr int c1=16069,c3=13623,c5=9102,c7=3196;
    p=join4(mul(a,c1),mul(b,c3),mul(c,c5),mul(d,c7));
    q=join4(mul(a,c3),mul(b,-c7),mul(c,-c1),mul(d,-c5));
    r=join4(mul(a,c5),mul(b,-c1),mul(c,c7),mul(d,c3));
    s=join4(mul(a,c7),mul(b,-c5),mul(c,c3),mul(d,-c1));
}

struct Quant {
    short step[64];
    Quant(bool master,bool chroma,bool grade444v2=false,unsigned q_idx=0) {
        const double base=grade444v2?(chroma?2.1:1.64):master?(chroma?1.0:1.94):(chroma?1.60:3.24);
        const double scale=grade444v2 && q_idx ? std::pow(1.04,double(q_idx))*std::pow(1.06,double(q_idx>36?q_idx-36:0)) : 1.0;
        for(int f=0;f<64;++f) {
            const int y=f/8,x=f%8;
            const double radial=1+2*std::sqrt(double(x*x+y*y))/7;
            const double tilt=grade444v2 ? std::min(q_idx,30u)/30.0*.50 : 0.;
            const double weight=tilt ? radial*std::pow(2.4/radial,tilt) : radial;
            step[f]=short(std::clamp(f==0?4L:std::lround(4*base*scale*weight),2L,1536L));
            if(step[f]<2) fail("unsafe ZVL2 quant step");
        }
    }
};

// Immutable after the first call. Encoding and decoding share the same tables.
inline const Quant& grade_table(bool chroma,unsigned index) {
    const auto& table = ::zx_state::once([] {
        std::vector<Quant> tables;
        tables.reserve(128);
        for(bool c:{false,true}) for(unsigned i=0;i<64;++i)
            tables.emplace_back(true,c,true,i);
        return tables;
    });
    return table[64*unsigned(chroma)+index];
}

inline size_t groups(const Layout& l) { return ((l.width+127)/128)*((l.height+7)/8); }
} // namespace cosine


enum class Profile : Byte { edit=1, grade=2, alpha=3 };
constexpr size_t plane_entry=9;
inline bool same_size(const Plane& a,const Plane& b) {
    return a.width==b.width && a.height==b.height;
}
inline bool color444(const std::vector<Plane>& planes) {
    return planes.size()>=3 && same_size(planes[0],planes[1]) && same_size(planes[0],planes[2]);
}
inline bool accepts(const std::vector<Plane>& planes,unsigned bits,Profile p) {
    if(p==Profile::edit || p==Profile::grade)
        return bits==10 && planes.size()==3 && same_size(planes[1],planes[2]) &&
               !planes[0].green_difference && !planes[1].green_difference && !planes[2].green_difference;
    return p==Profile::alpha && planes.size()==4 && !planes[0].green_difference &&
           ((bits==12 && planes[1].green_difference && planes[2].green_difference) ||
            (bits==10 && !planes[1].green_difference && !planes[2].green_difference)) &&
           std::all_of(planes.begin()+1,planes.end(),[&](const Plane& plane){
               return plane.width==planes[0].width && plane.height==planes[0].height;
           });
}

} // namespace vl2

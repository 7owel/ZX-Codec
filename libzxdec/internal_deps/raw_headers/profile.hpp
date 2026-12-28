// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "dng.hpp"
#include "zxdec_internal.hpp"
#include <cmath>
namespace rw {
using Vec3=std::array<double,3>; using Mat3=std::array<double,9>;
constexpr Mat3 identity={1,0,0,0,1,0,0,0,1};
inline Vec3 mul(const Mat3&a,const Vec3&b){Vec3 c{};for(int i=0;i<3;i++)for(int k=0;k<3;k++)c[i]+=a[3*i+k]*b[k];return c;}
inline Mat3 mul(const Mat3&a,const Mat3&b){Mat3 c{};for(int i=0;i<3;i++)for(int j=0;j<3;j++)for(int k=0;k<3;k++)c[3*i+j]+=a[3*i+k]*b[3*k+j];return c;}
inline Mat3 diag(Vec3 a){return {a[0],0,0,0,a[1],0,0,0,a[2]};}
inline bool try_inverse(Mat3 a, Mat3& b){
    b=identity;for(int i=0;i<3;i++){
        int k=i;for(int j=i+1;j<3;j++)if(std::abs(a[3*j+i])>std::abs(a[3*k+i]))k=j;
        if (!(std::abs(a[3*k+i])>1e-10)) return false;
        for(int j=0;j<3;j++){std::swap(a[3*i+j],a[3*k+j]);std::swap(b[3*i+j],b[3*k+j]);}
        double s=a[3*i+i];for(int j=0;j<3;j++){a[3*i+j]/=s;b[3*i+j]/=s;}
        for(int r=0;r<3;r++)if(r!=i){s=a[3*r+i];for(int j=0;j<3;j++){a[3*r+j]-=s*a[3*i+j];b[3*r+j]-=s*b[3*i+j];}}
    }return true;
}
inline Mat3 mix(const Mat3&a,const Mat3&b,double t){Mat3 v;for(int i=0;i<9;i++)v[i]=a[i]+t*(b[i]-a[i]);return v;}
inline double illuminant(int code){
    switch(code){case 17:case 3: return 2856;case 23:return 5003;case 20:return 5503;case 21:return 6504;case 22:return 7504;case 1:case 4:return 5500;default:return 0;}
}
struct Profile : LutStatus {
    Profile(LutSource s=LutSource::sensor_only) : LutStatus(s) {}
    uint32_t orientation=1,valid=0;
    std::array<float,4> black{},white{65535,65535,65535,65535};
    std::array<float,9> matrix{1,0,0,0,1,0,0,0,1};
    std::array<char,96> model{};
    // Derived from the DNG companion only. Never part of the legacy COL1 descriptor.
    Words linearization;
    struct Crop { unsigned x{},y{},w{},h{}; } crop;
    std::array<float,3> neutral{1,1,1};
    float baseline_exposure{0.f};
    void linearize(std::span<uint16_t> samples)const{
        if(linearization.empty())return;
        const size_t last=linearization.size()-1;
        for(auto& code:samples)code=linearization[std::min<size_t>(code,last)];
    }
    Bytes bytes()const{
        TiffBuffer w;w.i(0x314c4f43);w.i(orientation);w.i(valid);
        for(float f:black)w.i(std::bit_cast<uint32_t>(f));
        for(float f:white)w.i(std::bit_cast<uint32_t>(f));
        for(float f:matrix)w.i(std::bit_cast<uint32_t>(f));
        return std::move(w.data);
    }
    static Profile parse(View data){
        Cursor c{data};need(c.i()==0x314c4f43,"missing color descriptor");Profile p(LutSource::col1);p.orientation=c.i();p.valid=c.i();
        need(p.orientation>=1&&p.orientation<=8&&p.valid<=1,"invalid color descriptor");
        auto get=[&](){float f=std::bit_cast<float>(c.i());need(std::isfinite(f),"nonfinite color descriptor");return f;};
        for(auto &f:p.black)f=get();
        for(auto &f:p.white)f=get();
        for(auto &f:p.matrix)f=get();
        for(int i=0;i<4;i++)need(!p.valid||p.white[i]>p.black[i],"invalid white point");
        c.end();
        // A singular but structurally readable descriptor can still expose
        // raw samples. Do not try to substitute independent TIFF calibration.
        Mat3 matrix, inverse;
        std::copy(p.matrix.begin(),p.matrix.end(),matrix.begin());
        if(p.valid && !try_inverse(matrix,inverse))p.valid=0;
        return p;
    }
};
inline Profile profile_from_dng(const Dng&d){
    Profile p(LutSource::absent);auto find=[&](unsigned id)->const Tag*{
        if(auto i=d.tags.find(uint16_t(id));i!=d.tags.end())return &i->second;
        if(auto i=d.rootTags.find(uint16_t(id));i!=d.rootTags.end())return &i->second;
        return nullptr;
    };
    auto value=[&](unsigned id,unsigned k,double fallback){
        const Tag*t=find(id);if(!t||k>=t->count)return fallback;
        if(t->kind==5||t->kind==10){
            size_t i=size_t(t->at)+8ull*k;auto a=d.get(i,4),b=d.get(i+4,4);if(!b)return fallback;
            return t->kind==10?double(int32_t(a))/int32_t(b):double(a)/b;
        }
        if(t->kind==1||t->kind==3||t->kind==4)return double(d.val(*t,k));
        return fallback;
    };
    // Crop origins are relative to ActiveArea, in unrotated sensor coordinates.
    // Ignore malformed optional tags, including out-of-line values in sensor holes.
    auto tuple=[&](unsigned id,unsigned n,unsigned* dst){
        auto it=d.tags.find(uint16_t(id));
        if(it==d.tags.end() || it->second.count!=n)return false;
        try {
            for(unsigned k=0;k<n;++k){
                double v=value(id,k,-1);
                if(!(v>=0 && v<=UINT32_MAX))return false;
                dst[k]=unsigned(std::round(v));
            }
        }catch(const zxdec_internal::StatusError&){throw;}
        catch(const std::runtime_error&){return false;}
        return true;
    };
    unsigned area[4],origin[2]{},size[2];
    Profile::Crop active{0,0,d.w,d.h};
    if(tuple(50829,4,area) && area[2]<=d.h && area[3]<=d.w &&
       area[2]>area[0]+1ull && area[3]>area[1]+1ull)
        active={area[1],area[0],area[3]-area[1],area[2]-area[0]};
    p.crop=active;
    if(tuple(50720,2,size) && (!d.tags.count(50719)||tuple(50719,2,origin)) &&
       origin[0]<active.w && origin[1]<active.h){
        unsigned w=std::min(size[0],active.w-origin[0]),h=std::min(size[1],active.h-origin[1]);
        if(w>=2 && h>=2)p.crop={active.x+origin[0],active.y+origin[1],w,h};
    }
    if(const Tag* t=find(272);t && t->kind==2 && t->count>0 && t->count<=96){
        for(unsigned i=0;i+1<p.model.size() && i<t->count;++i){
            auto c=d.get(t->at+i,1);
            if(!c)break;
            p.model[i]=c>=32 && c<127?char(c):'?';
        }
    }
    p.orientation=std::clamp(unsigned(value(274,0,1)),1u,8u);
    if(const Tag* table=find(50712)){
        if(table->kind!=3||!table->count||table->count>65536)return Profile(LutSource::invalid_table);
        p.source=LutSource::present;
        p.linearization.resize(table->count);
        // Fetch once so callback-backed readers check the entire range against sensor holes.
        const auto lut_bytes=size_t(table->count)*2;
        bounds(table->at,lut_bytes,d.fileSize);
        auto* dst=reinterpret_cast<Byte*>(p.linearization.data());
        if(d.source)d.source(table->at,{dst,lut_bytes});
        else std::memcpy(dst,d.file.data()+table->at,lut_bytes);
        if(!d.little)for(auto& v:p.linearization)v=uint16_t((v>>8)|(v<<8));
    }
    if(d.photo!=32803||find(50715)||find(50716))return p;
    auto repeatH=unsigned(value(50713,0,1)),repeatW=unsigned(value(50713,1,1));
    if((repeatW!=1&&repeatW!=2)||(repeatH!=1&&repeatH!=2))return p;
    for(unsigned i=0;i<4;i++){
        unsigned k=(i/2%repeatH)*repeatW+(i%2%repeatW);
        p.black[i]=float(value(50714,k,0));p.white[i]=float(value(50717,0,(1u<<d.bits)-1));
        if(p.black[i]>=p.white[i])return p;
    }
    auto readmat=[&](unsigned id,const Mat3&fallback){Mat3 m;for(int i=0;i<9;i++)m[i]=value(id,i,fallback[i]);return m;};
    const Tag*cm=find(50721);const Tag*asShot=find(50728);
    if(!cm||cm->count!=9||!asShot||asShot->count!=3)return p;
    Mat3 cm1=readmat(50721,identity),cm2=readmat(50722,cm1),cc1=readmat(50723,identity),cc2=readmat(50724,cc1);
    Vec3 neutral{},analog{};for(int k=0;k<3;k++){neutral[k]=value(50728,k,0);analog[k]=value(50727,k,1);if(neutral[k]<=0||analog[k]<=0)return p;}
    double peak=*std::max_element(neutral.begin(),neutral.end());
    for(int k=0;k<3;++k)p.neutral[k]=float(neutral[k]/peak);
    double t1=illuminant(int(value(50778,0,0))),t2=illuminant(int(value(50779,0,0))),t=0;
    auto xyz_to_camera=[&](){return mul(mul(diag(analog),mix(cc1,cc2,t)),mix(cm1,cm2,t));};
    // Dual illuminant interpolation in reciprocal kelvin. Infer scene white from AsShotNeutral.
    for(int j=0;j<6&&t1>0&&t2>0&&t1!=t2&&find(50722);j++){
        Mat3 inv;if(!try_inverse(xyz_to_camera(),inv))return p;
        auto xyz=mul(inv,neutral);double sum=xyz[0]+xyz[1]+xyz[2];
        if(sum<=0)break;
        double x=xyz[0]/sum,y=xyz[1]/sum;if(std::abs(y-.1858)<1e-6)break;
        double n=(x-.3320)/(y-.1858),kelvin=std::clamp(((-449*n+3525)*n-6823.3)*n+5520.33,1667.,25000.);
        t=std::clamp((1/kelvin-1/t1)/(1/t2-1/t1),0.,1.);
    }
    Mat3 inv;if(!try_inverse(xyz_to_camera(),inv))return p;
    auto white=mul(inv,neutral);if(!(white[1]>0))return p;
    constexpr Mat3 bradford={.8951,.2664,-.1614,-.7502,1.7135,.0367,.0389,-.0685,1.0296};
    constexpr Mat3 toRGB={3.2404542,-1.5371385,-.4985314,-.969266,1.8760108,.041556,.0556434,-.2040259,1.0572252};
    const Vec3 d65={.95047,1,1.08883};auto target=mul(bradford,d65),src=mul(bradford,white);
    for(int i=0;i<3;i++){if(src[i]<=0)return p;target[i]/=src[i];}
    Mat3 fromBradford;if(!try_inverse(bradford,fromBradford))return p;
    Mat3 color=mul(toRGB,mul(fromBradford,mul(diag(target),mul(bradford,inv))));
    if(const Tag*fm=find(50964);fm&&fm->count==9){
        auto forward1=readmat(50964,identity),forward=mix(forward1,readmat(50965,forward1),t);
        Mat3 forwardInv;
        if(!try_inverse(forward1,forwardInv)||!try_inverse(forward,forwardInv))return p;
        Mat3 ref;if(!try_inverse(mul(diag(analog),mix(cc1,cc2,t)),ref))return p;
        auto neutralRef=mul(ref,neutral);
        if(*std::min_element(neutralRef.begin(),neutralRef.end())>0){
            for(auto &k:neutralRef)k=1./k;
            auto d50=mul(bradford,Vec3{.96422,1,.82521}),convert=mul(bradford,d65);
            for(int j=0;j<3;j++)convert[j]/=d50[j];
            color=mul(toRGB,mul(fromBradford,mul(diag(convert),mul(bradford,mul(forward,mul(diag(neutralRef),ref))))));
        }
    }
    for(int i=0;i<9;i++){
        p.matrix[i]=float(color[i]);if(!std::isfinite(p.matrix[i]))return p;
    }
    // DNG Tag 50730 (BaselineExposure) + Tag 51109 (BaselineExposureOffset) define
    // the camera/profile zero-point shift in EV units (ACR / DNG Spec 1.4+).
    try {
        double base_ev=0.0;
        if(find(50730)) base_ev+=value(50730,0,0.0);
        if(find(51109)) base_ev+=value(51109,0,0.0);
        if(std::isfinite(base_ev)) p.baseline_exposure=float(std::clamp(base_ev,-6.0,6.0));
    }catch(const zxdec_internal::StatusError&){throw;}
    catch(const std::runtime_error&){
        p.baseline_exposure=0.f;
    }
    p.valid=1;return p;
}
}

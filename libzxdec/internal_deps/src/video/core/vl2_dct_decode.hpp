// SPDX-License-Identifier: Apache-2.0
namespace cosine {
inline void inverse(V* a) {
    V p,q,r,s;
    odd(a[1],a[3],a[5],a[7],p,q,r,s);
    const V dc=mul(a[0],11585), mid=mul(a[4],11585);
    const V g=add(dc,mid),h=sub(dc,mid);
    const V u=add(mul(a[2],15137),mul(a[6],6270));
    const V v=sub(mul(a[2],6270),mul(a[6],15137));
    const V e0=add(g,u),e1=add(h,v),e2=sub(h,v),e3=sub(g,u);
    a[0]=add(e0,p);a[7]=sub(e0,p);a[1]=add(e1,q);a[6]=sub(e1,q);
    a[2]=add(e2,r);a[5]=sub(e2,r);a[3]=add(e3,s);a[4]=sub(e3,s);
}

inline void inverse_transform(V (&a)[8][8]) {
    for(auto& row:a) inverse(row);
    for(int x=0;x<8;++x) {
        V column[8];
        for(int y=0;y<8;++y) column[y]=a[y][x];
        inverse(column);
        for(int y=0;y<8;++y) a[y][x]=column[y];
    }
}

inline V unfolded(V v) { return simde_mm256_xor_si256(simde_mm256_srli_epi16(v,1),sub(simde_mm256_setzero_si256(),simde_mm256_and_si256(v,simde_mm256_set1_epi16(1)))); }
inline V from_bytes(const Byte* p) { return simde_mm256_cvtepu8_epi16(simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(p))); }

template<bool transform_blocks,bool exact_blocks,bool full,class BandReader>
inline void reconstruct(BandReader& reader,const Quant& q,V dc,V mask,Byte* origin,
                        size_t stride,size_t width,size_t height,bool stream) {
    const V zero=simde_mm256_setzero_si256(),midpoint=simde_mm256_set1_epi16(512);
    V dct[8][8],exact[8][8];
    for(int j=0;j<8;++j) for(int i=0;i<8;++i) {
        const int f=8*j+i;
        const V k=f?unfolded(reader.next()):dc;
        if constexpr(exact_blocks) exact[j][i]=j?add(k,exact[j-1][i]):i?add(k,exact[0][i-1]):add(simde_mm256_srai_epi16(k,3),midpoint);
        if constexpr(transform_blocks) dct[j][i]=simde_mm256_mullo_epi16(k,simde_mm256_set1_epi16(q.step[f]));
    }
    if constexpr(transform_blocks) inverse_transform(dct);
    for(int j=0;j<8;++j) {
        if constexpr(!full) if(size_t(j)>=height) break;
        V row[8];
        for(int i=0;i<8;++i) {
            V a;
            if constexpr(transform_blocks) a=add(simde_mm256_srai_epi16(add(dct[j][i],simde_mm256_set1_epi16(2)),2),midpoint);
            if constexpr(exact_blocks && transform_blocks) a=simde_mm256_blendv_epi8(a,exact[j][i],mask);
            else if constexpr(exact_blocks) a=exact[j][i];
            row[i]=simde_mm256_max_epi16(zero,simde_mm256_min_epi16(a,simde_mm256_set1_epi16(1023)));
        }
        transpose(row);
        Byte* line=origin+size_t(j)*stride;
        if constexpr(full) {
            if(stream) for(int i=0;i<8;++i) simde_mm256_stream_si256(reinterpret_cast<V*>(line+32*i),row[i]);
            else for(int i=0;i<8;++i) store(line+32*i,row[i]);
        } else for(size_t i=0;i<8 && 16*i<width;++i)
            std::memcpy(line+32*i,&row[i],2*std::min<size_t>(16,width-16*i));
    }
}

template<class BandReader>
void decode_rows(const Layout& l,BandReader& reader,const Quant& q,Byte* dst,bool stream_output,
                 size_t first,size_t last,short* previous) {
    const size_t count=groups(l),columns=(l.width+127)/128,pitch=count*16;
    const Byte* src=reader.base();
    const Byte* bands=src+2*count;
    const bool stream=stream_output && uintptr_t(dst)%32==0 && l.stride%32==0;
    size_t idx=first*columns;
    for(size_t y=8*first;y<8*last;y+=8) for(size_t x=0;x<l.width;x+=128,++idx) {
        const unsigned smooth=unsigned(src[2*idx])+(unsigned(src[2*idx+1])<<8);
        const auto lane_bits=simde_mm256_setr_epi16(1,2,4,8,16,32,64,128,256,512,1024,2048,4096,8192,16384,-32768);
        const V mask=simde_mm256_cmpeq_epi16(simde_mm256_and_si256(simde_mm256_set1_epi16(short(smooth)),lane_bits),lane_bits);
        const Byte* column=bands+16*idx;
        auto* above=previous+x/8;
        const V z=simde_mm256_or_si256(from_bytes(column),simde_mm256_slli_epi16(from_bytes(column+pitch),8));
        const V dc=add(unfolded(z),simde_mm256_loadu_si256(reinterpret_cast<const V*>(above)));
        simde_mm256_storeu_si256(reinterpret_cast<V*>(above),dc);
        auto* dest=dst+y*l.stride+2*x;
        if(l.width-x<128 || l.height-y<8)
            reconstruct<true,true,false>(reader,q,dc,mask,dest,l.stride,l.width-x,l.height-y,false);
        else if(!smooth)
            reconstruct<true,false,true>(reader,q,dc,mask,dest,l.stride,128,8,stream);
        else if(smooth==65535)
            reconstruct<false,true,true>(reader,q,dc,mask,dest,l.stride,128,8,stream);
        else reconstruct<true,true,true>(reader,q,dc,mask,dest,l.stride,128,8,stream);
    }
    if(stream) simde_mm_sfence();
}

template<class BandReader>
void decode(const Layout& l,BandReader& reader,const Quant& q,Byte* dst,bool stream_output,unsigned workers,std::vector<short>& previous) {
    const size_t rows=(l.height+7)/8, columns=(l.width+127)/128;
    const size_t lanes=std::min<size_t>(rows,workers);
    previous.assign(columns*16,0);
    if (lanes<=1) {
        decode_rows(l,reader,q,dst,stream_output,0,rows,previous.data());
        reader.finish();
        return;
    }

    // DC is differential down each 128-pixel column. Carry only the one
    // preceding DC vector per column across a strip boundary.
    using Cursor=typename BandReader::CursorType;
    struct Strip { size_t first,last; Cursor cursor; std::vector<short> dc; };
    std::vector<Strip> strips;
    strips.reserve(lanes);
    const size_t count=groups(l),pitch=count*16;
    const Byte* bands=reader.base()+2*count;
    Cursor scan=reader;
    for(size_t lane=0;lane<lanes;++lane) {
        const size_t first=lane*rows/lanes,last=(lane+1)*rows/lanes;
        strips.push_back({first,last,scan,previous});
        scan.skip_groups((last-first)*columns);
        if(lane+1<lanes) for(size_t y=first;y<last;++y) for(size_t x=0;x<columns;++x) {
            auto* ref=previous.data()+x*16;
            const auto* word=bands+16*(y*columns+x);
            const auto z=simde_mm256_or_si256(from_bytes(word),simde_mm256_slli_epi16(from_bytes(word+pitch),8));
            const auto dc=add(unfolded(z),simde_mm256_loadu_si256(reinterpret_cast<const V*>(ref)));
            simde_mm256_storeu_si256(reinterpret_cast<V*>(ref),dc);
        }
    }
    scan.finish();
    decode_ranges(lanes,workers,[&](size_t first,size_t last) {
        for(size_t i=first;i<last;++i) {
            auto& strip=strips[i];
            decode_rows(l,strip.cursor,q,dst,stream_output,strip.first,strip.last,strip.dc.data());
        }
    });
}
} // namespace cosine

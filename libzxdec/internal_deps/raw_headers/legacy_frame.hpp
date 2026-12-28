// SPDX-License-Identifier: Apache-2.0
// Read-only, dictionary-free frames written by the two historical ZX encoders.
// RFC 8878 sections 3.1, 4.1 and 4.2. No external decoder or encoder is linked.
namespace legacy {
inline unsigned high(unsigned n){need(n!=0,"empty legacy code");return std::bit_width(n)-1;}
inline uint32_t field(View v,size_t bit,unsigned count) {
    if(!count)return 0;
    need(count<=31,"legacy bit width");bounds(bit,count,8ull*v.size());
    uint64_t word=0;auto at=bit/8;auto bytes=(bit%8+count+7)/8;
    for(unsigned i=0;i<bytes;++i)word|=uint64_t(v[at+i])<<(8*i);
    return uint32_t(word>>(bit%8))&((1u<<count)-1);
}
struct Reverse {
    View v;size_t left;
    explicit Reverse(View b):v(b){need(!b.empty()&&b.back(),"invalid legacy end marker");left=8*(b.size()-1)+high(b.back());}
    uint32_t pop(unsigned n){need(n<=left,"legacy bitstream exhausted");left-=n;return field(v,left,n);}
    uint32_t peek(unsigned n)const{
        unsigned used=unsigned(std::min<size_t>(n,left));return field(v,left-used,used)<<(n-used);
    }
};
struct Entry {unsigned sym=0,bits=0,base=0;};
struct Table {unsigned log=0;std::vector<Entry> entries;};
inline Table distribution(std::span<const int> freq,unsigned log) {
    unsigned size=1u<<log,step=size/2+size/8+3,pos=0,limit=size,total=0;
    Table t{log,std::vector<Entry>(size)};std::array<unsigned,256> next{};
    for(unsigned s=0;s<freq.size();++s){
        int n=freq[s];need(n>=-1,"invalid legacy probability");
        total+=std::abs(n);need(total<=size,"legacy probability overflow");next[s]=std::abs(n);
        if(n==-1)t.entries[--limit].sym=s;
    }
    need(total==size,"incomplete legacy distribution");
    for(unsigned s=0;s<freq.size();++s)for(int i=0;i<freq[s];++i){
        t.entries[pos].sym=s;do{pos=(pos+step)&(size-1);}while(pos>=limit);
    }
    need(pos==0,"invalid legacy symbol spread");
    for(auto &e:t.entries){unsigned state=next[e.sym]++;e.bits=log-high(state);e.base=(state<<e.bits)-size;}
    return t;
}
inline Table read_table(Cursor& c,unsigned limit) {
    View v=c.v.subspan(c.pos);bounds(0,1,v.size());unsigned log=5+(v[0]&15);
    need(log<=limit,"excessive legacy table precision");
    size_t bit=4;int left=1<<log;std::vector<int> freq;
    while(left>0){
        unsigned k=high(left+1),threshold=(2u<<k)-2-left;
        unsigned value=field(v,bit,k);bit+=k;
        if(value>=threshold){
            value|=field(v,bit++,1)<<k;if(value>=(1u<<k))value-=threshold;
        }
        int n=int(value)-1;left-=std::abs(n);freq.push_back(n);
        if(n==0){unsigned skip;do{skip=field(v,bit,2);bit+=2;freq.insert(freq.end(),skip,0);need(freq.size()<=256,"legacy zero run");}while(skip==3);}
        need(freq.size()<=256&&left>=0,"invalid legacy table");
    }
    c.take((bit+7)/8);return distribution(freq,log);
}
inline Table huffman(Cursor& c) {
    unsigned lead=c.b();std::vector<unsigned> weights;
    if(lead>=128){
        unsigned count=lead-127;auto v=c.take((count+1)/2);
        for(unsigned i=0;i<count;++i)weights.push_back((v[i/2]>>(i%2?0:4))&15);
    }else{
        Cursor enc{c.take(lead)};auto t=read_table(enc,6);Reverse bits(enc.v.subspan(enc.pos));
        unsigned state[2]{bits.pop(t.log),bits.pop(t.log)};
        for(unsigned turn=0;;turn^=1){
            const auto &e=t.entries.at(state[turn]);weights.push_back(e.sym);
            need(weights.size()<255,"too many Huffman weights");
            if(e.bits>bits.left){weights.push_back(t.entries.at(state[turn^1]).sym);break;}
            state[turn]=e.base+bits.pop(e.bits);
        }
    }
    unsigned total=0;for(auto w:weights){need(w<=11,"invalid Huffman weight");if(w)total+=1u<<(w-1);}
    unsigned log=high(total)+1,size=1u<<log,rest=size-total;
    need(log<=11&&std::has_single_bit(rest),"invalid Huffman tree");weights.push_back(high(rest)+1);
    Table t{log,std::vector<Entry>(size)};unsigned at=0;
    for(unsigned w=1;w<=log;++w)for(unsigned s=0;s<weights.size();++s)if(weights[s]==w){
        unsigned n=1u<<(w-1);bounds(at,n,size);std::fill_n(t.entries.begin()+at,n,Entry{s,log+1-w,0});at+=n;
    }
    need(at==size,"incomplete Huffman tree");return t;
}
inline void huff_stream(View v,std::span<Byte> out,const Table& t) {
    Reverse bits(v);for(auto &dest:out){auto e=t.entries.at(bits.peek(t.log));bits.pop(e.bits);dest=Byte(e.sym);}
    need(bits.left==0,"trailing Huffman bits");
}
inline Bytes literals(Cursor& c,Table& tree){
    unsigned h=c.b(),kind=h&3,form=(h>>2)&3,n=0;
    if(kind<2){
        n=h>>3;
        if(form&1){n=(h>>4)|(unsigned(c.b())<<4);if(form==3)n|=unsigned(c.b())<<12;}
        need(n<=131072,"oversized literal block");
        if(kind)return Bytes(n,c.b());
        auto a=c.take(n);return Bytes(a.begin(),a.end());
    }
    unsigned width=form<2?10:form==2?14:18;
    uint64_t head=h;for(unsigned i=1;i<(4+2*width+7)/8;++i)head|=uint64_t(c.b())<<(i*8);
    n=unsigned((head>>4)&((1u<<width)-1));
    uint32_t len=uint32_t(head>>(width+4));
    need(n<=131072,"oversized literal block");Cursor data{c.take(len)};
    if(kind==2)tree=huffman(data);
    need(!tree.entries.empty(),"missing Huffman tree");
    Bytes out(n);
    if(!form)huff_stream(data.v.subspan(data.pos),out,tree);
    else{
        unsigned size[3]={data.h(),data.h(),data.h()},part=(n+3)/4;need(n>=3*part,"short Huffman split");
        for(unsigned i=0;i<3;++i)huff_stream(data.take(size[i]),std::span(out).subspan(i*part,part),tree);
        huff_stream(data.v.subspan(data.pos),std::span(out).subspan(3*part),tree);
    }
    return out;
}
constexpr int default_ll[]={4,3,2,2,2,2,2,2,2,2,2,2,2,1,1,1,2,2,2,2,2,2,2,2,2,3,2,1,1,1,1,1,-1,-1,-1,-1};
constexpr int default_off[]={1,1,1,1,1,1,2,2,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,-1,-1,-1,-1,-1};
constexpr int default_ml[]={1,4,3,2,2,2,2,2,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,-1,-1,-1,-1,-1,-1,-1};
constexpr std::array<unsigned,36> llbits={0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,2,2,3,3,4,6,7,8,9,10,11,12,13,14,15,16};
constexpr std::array<unsigned,53> mlbits={0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,2,2,3,3,4,4,5,7,8,9,10,11,12,13,14,15,16};
template<size_t N> constexpr auto bases(const std::array<unsigned,N>& widths,unsigned first){
    std::array<unsigned,N> out{};for(unsigned i=0;i<N;++i){out[i]=first;first+=1u<<widths[i];}return out;
}
constexpr auto llbase=bases(llbits,0);constexpr auto mlbase=bases(mlbits,3);
struct State {
    Table tree,seq[3];std::array<unsigned,3> rep{1,4,8};
    void block(View input,Bytes& out,size_t capacity) {
        Cursor c{input};auto lit=literals(c,tree);Cursor raw{lit};unsigned ns=c.b();const auto start=out.size();
        if(ns){
            if(ns==255)ns=0x7f00+c.h();else if(ns>=128)ns=((ns-128)<<8)+c.b();
            unsigned mode=c.b();need(!(mode&3),"invalid legacy sequence modes");
            const auto& defaults=::zx_host::constant([]{return std::array<Table,3>{distribution(default_ll,6),distribution(default_off,5),distribution(default_ml,6)};});
            for(unsigned i=0;i<3;++i){
                switch((mode>>(6-2*i))&3){
                    case 0:seq[i]=defaults[i];break;
                    case 1:seq[i]={0,{{c.b(),0,0}}};break;
                    case 2:seq[i]=read_table(c,i==1?8:9);break;
                    default:need(!seq[i].entries.empty(),"missing sequence table");
                }
            }
            Reverse bits(c.v.subspan(c.pos));unsigned st[3]={bits.pop(seq[0].log),bits.pop(seq[1].log),bits.pop(seq[2].log)};
            for(unsigned i=0;i<ns;++i){
                auto l=seq[0].entries.at(st[0]),o=seq[1].entries.at(st[1]),m=seq[2].entries.at(st[2]);
                need(l.sym<llbits.size()&&m.sym<mlbits.size()&&o.sym<=30,"invalid legacy sequence code");
                unsigned dist=(1u<<o.sym)+bits.pop(o.sym);
                unsigned match=mlbase[m.sym]+bits.pop(mlbits[m.sym]);
                unsigned count=llbase[l.sym]+bits.pop(llbits[l.sym]);
                if(i+1<ns){st[0]=l.base+bits.pop(l.bits);st[2]=m.base+bits.pop(m.bits);st[1]=o.base+bits.pop(o.bits);}
                if(dist>3){dist-=3;rep={dist,rep[0],rep[1]};}
                else{
                    unsigned j=dist-(count!=0);dist=j==3?rep[0]-1:rep[j];
                    if(j>1)rep[2]=rep[1];
                    if(j){rep[1]=rep[0];rep[0]=dist;}
                }
                bounds(out.size(),uint64_t(count)+match,capacity);
                auto run=raw.take(count);out.insert(out.end(),run.begin(),run.end());
                need(dist&&dist<=out.size(),"invalid legacy match distance");
                for(unsigned j=0;j<match;++j)out.push_back(out[out.size()-dist]);
            }
            need(!bits.left,"trailing legacy sequence bits");
        }else c.end();
        auto tail=raw.v.subspan(raw.pos);bounds(out.size(),tail.size(),capacity);out.insert(out.end(),tail.begin(),tail.end());
        need(out.size()-start<=131072,"oversized legacy block");
    }
};
}
inline Bytes read_legacy_frame(View input,size_t expected) {
    Cursor c{input};need(c.i()==0xfd2fb528,"invalid historical frame");
    unsigned descriptor=c.b();need(!(descriptor&0x1f),"unsupported historical dictionary, checksum or frame flags");
    bool single=(descriptor&32)!=0;if(!single)c.b();
    unsigned code=descriptor>>6,n=code?(1u<<code):unsigned(single);
    uint64_t declared=0;for(unsigned i=0;i<n;++i)declared|=uint64_t(c.b())<<(8*i);
    if(code==1)declared+=256;
    need(!n||declared==expected,"legacy section size mismatch");
    Bytes out;out.reserve(expected);legacy::State state;
    for(bool last=false;!last;){
        unsigned hdr=c.h();hdr|=unsigned(c.b())<<16;last=hdr&1;unsigned type=(hdr>>1)&3,len=hdr>>3;
        need(len<=131072,"invalid legacy block length");
        if(type==2){state.block(c.take(len),out,expected);continue;}
        bounds(out.size(),len,expected);
        if(type==0){auto v=c.take(len);out.insert(out.end(),v.begin(),v.end());}
        else{need(type==1,"reserved legacy block");out.insert(out.end(),len,c.b());}
    }
    c.end();need(out.size()==expected,"incomplete historical section");return out;
}


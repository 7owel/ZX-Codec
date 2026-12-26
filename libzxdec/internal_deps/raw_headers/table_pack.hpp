// SPDX-License-Identifier: Apache-2.0
// W284 auxiliary entropy-model tables. No external compressor is used by the writer.
// ZT, method 0: raw. Method 1: literal (1..128) or backwards match (3..130, 16-bit distance).

// The wire format assigns the same cost to any match length in [3, 130].
// Find its best offset, then price all prefixes and all literal lengths.

inline Bytes expand(View stream,size_t size) {
    if (stream.size()>=4 && stream[0]==0x28&&stream[1]==0xb5&&stream[2]==0x2f&&stream[3]==0xfd)
        return read_legacy_frame(stream,size);
    Cursor c{stream};need(c.b()=='Z'&&c.b()=='T',"unknown model-table format");auto method=c.b();
    if(method==0){auto v=c.take(size);c.end();return Bytes(v.begin(),v.end());}
    need(method==1,"unsupported model-table method");Bytes out(size);size_t written=0;
    while(c.pos<stream.size()){
        unsigned tag=c.b();unsigned n=tag<128?tag+1:tag-128+3;
        bounds(written,n,size);auto* dst=out.data()+written;
        if(tag<128){auto v=c.take(n);std::memcpy(dst,v.data(),n);}
        else{unsigned dist=c.h();need(dist&&dist<=written,"invalid model-table distance");
            if(dist==1)std::memset(dst,dst[-1],n);
            else if(dist>=n)std::memcpy(dst,dst-dist,n);
            else{
                std::memcpy(dst,dst-dist,dist);
                for(unsigned copied=dist;copied<n;){
                    unsigned chunk=std::min(copied,n-copied);
                    std::memcpy(dst+copied,dst,chunk);copied+=chunk;
                }
            }
        }
        written+=n;
    }
    need(written==size,"incomplete model table");return out;
}


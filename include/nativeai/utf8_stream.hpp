#pragma once
#include <string>
#include <string_view>
namespace nativeai {
class Utf8Stream {
    std::string pending_;
public:
    std::string feed(std::string_view input,bool finish=false) {
        pending_.append(input);std::string out;std::size_t i=0;
        while(i<pending_.size()){
            unsigned char b=pending_[i];unsigned n=b<0x80?1:b>=0xc2&&b<=0xdf?2:b>=0xe0&&b<=0xef?3:b>=0xf0&&b<=0xf4?4:0;
            if(!n){out+="\xef\xbf\xbd";++i;continue;}
            if(i+n>pending_.size()){
                bool possible=true;
                for(std::size_t k=i+1;k<pending_.size();++k){auto c=static_cast<unsigned char>(pending_[k]);if(c<0x80||c>0xbf)possible=false;}
                if(!possible){out+="\xef\xbf\xbd";++i;continue;}
                if(!finish)break;
                out+="\xef\xbf\xbd";i=pending_.size();break;
            }
            bool ok=true;
            for(unsigned k=1;k<n;++k){auto c=static_cast<unsigned char>(pending_[i+k]);if(c<0x80||c>0xbf)ok=false;}
            if(n>=3){auto c=static_cast<unsigned char>(pending_[i+1]);if((b==0xe0&&c<0xa0)||(b==0xed&&c>=0xa0)||(b==0xf0&&c<0x90)||(b==0xf4&&c>=0x90))ok=false;}
            if(!ok){out+="\xef\xbf\xbd";++i;continue;}
            // Avoid terminal escape sequences and ASCII control characters in displayed streams.
            if(n==1 && b<32 && b!='\n' && b!='\t' && b!='\r'){++i;continue;}
            out.append(pending_,i,n);i+=n;
        }
        pending_.erase(0,i);return out;
    }
};
}

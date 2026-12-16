#pragma once
#include <array>
#include <string>
#include <string_view>
namespace nativeai {
// Streaming removal of engine terminal markers, including markers split across chunks.
class AnswerFilter {
    std::string pending_;
public:
    std::string feed(std::string_view input,bool final=false) {
        static constexpr std::array<std::string_view,4> markers={"[end of text]","[end text]","[end text ]","[end of text ]"};
        std::string out;
        for(char c:input){
            pending_+=c;
            while(!pending_.empty()){
                bool prefix=false,complete=false;
                for(auto marker:markers){
                    if(marker==pending_)complete=true;
                    if(marker.substr(0,pending_.size())==pending_)prefix=true;
                }
                if(complete){pending_.clear();break;}
                if(prefix)break;
                out+=pending_.front();pending_.erase(0,1);
            }
        }
        if(final){out+=pending_;pending_.clear();}
        return out;
    }
};
}

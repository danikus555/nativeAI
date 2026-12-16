#include "nativeai/utf8_stream.hpp"
#include <cassert>
#include <iostream>
int main(){
    nativeai::Utf8Stream a;
    assert(a.feed("hello ")=="hello ");
    assert(a.feed("\xd0").empty());
    assert(a.feed("\x90")=="\xd0\x90");
    assert(a.feed("\xf0\x9f").empty());
    assert(a.feed("\x98\x80")=="\xf0\x9f\x98\x80");
    assert(a.feed("\xff")=="\xef\xbf\xbd");
    assert(a.feed("\xc2").empty());
    assert(a.feed("",true)=="\xef\xbf\xbd");
    assert(a.feed("\x1b")=="");
    assert(a.feed("\xe2" "A",true)=="\xef\xbf\xbd" "A");
    assert(a.feed("\xed\xa0\x80")=="\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd");
    std::cout<<"UTF-8 stream tests: PASS\n";
}

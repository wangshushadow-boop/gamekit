#include "gamekit/economy/template_loader.hpp"
#include <fstream>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
int main(int argc,char** argv){
    using namespace gamekit::economy;CHECK(argc==3);
    auto d=load_template(argv[1]);CHECK(d&&d.value.quotes.size()==2);
    std::ifstream in(argv[1]);std::string base((std::istreambuf_iterator<char>(in)),{});
    auto test=[&](const std::string& s){std::ofstream out(argv[2]);out<<s;out.close();CHECK(load_template(argv[2]).error==ECONOMY_PARSE_ERROR);};
    test(base+"unknown: 1\n");test(base+"id: duplicate\n");
    for(auto replacement:{"-1","1.5","0","\"100\"","18446744073709551616"}){
        auto bad=base;bad.replace(bad.find("buy_price_minor: 100"),20,std::string("buy_price_minor: ")+replacement);test(bad);
    }
    std::filesystem::remove(argv[2]);CHECK(load_template(argv[2]).error==ECONOMY_IO_ERROR);
}

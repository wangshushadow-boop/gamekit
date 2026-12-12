#include "gamekit/ai/template_loader.hpp"
#include <fstream>
#include <iostream>
#include <cstdlib>
using namespace gamekit::ai;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
int main(int argc,char** argv){
    CHECK(argc==3);
    auto d=load_template(argv[1]);CHECK(d&&d.value.id=="infantry_target"&&d.value.rule.radius_m==15);
    std::ifstream in(argv[1]);std::string base((std::istreambuf_iterator<char>(in)),{});
    auto test=[&](const std::string& text){std::ofstream out(argv[2]);out<<text;out.close();CHECK(load_template(argv[2]).error==AI_PARSE_ERROR);};
    test(base+"  unknown: 1\n");test(base+"  radius_m: 2\n");test(base+"---\nid: other\n");
    auto bad=base;bad.replace(bad.find("radius_m: 15"),12,"radius_m: -1");test(bad);
    bad=base;bad.replace(bad.find("required_flags: 15"),18,"required_flags: 1.5");test(bad);
    bad=base;bad.replace(bad.find("weighted"),8,"unsupported");test(bad);
    bad=base;bad.replace(bad.find("idle_score: 0"),13,"idle_score: .nan");test(bad);
    std::filesystem::remove(argv[2]);CHECK(load_template(argv[2]).error==AI_IO_ERROR);
}

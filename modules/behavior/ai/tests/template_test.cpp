#include "gamekit/ai/template_loader.hpp"
#include "gamekit/ai/schedule.hpp"
#include <fstream>
#include <iostream>
#include <cstdlib>
using namespace gamekit::ai;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
int main(int argc,char** argv){
    CHECK(argc==3);
    auto d=load_template(argv[1]);CHECK(d&&d.value.id=="infantry_target"&&d.value.rule.radius_m==15);
    std::ifstream in(argv[1]);std::string example((std::istreambuf_iterator<char>(in)),{});
    auto base = example.substr(0, example.find("schedule:"));
    std::ofstream(argv[2]) << base;
    const auto without_schedule = load_template(argv[2]);
    CHECK(without_schedule && without_schedule.value.schedule.windows.empty());
    auto test=[&](const std::string& text){std::ofstream out(argv[2]);out<<text;out.close();CHECK(load_template(argv[2]).error==AI_PARSE_ERROR);};
    test(base+"  unknown: 1\n");test(base+"  radius_m: 2\n");test(base+"---\nid: other\n");
    auto bad=base;bad.replace(bad.find("radius_m: 15"),12,"radius_m: -1");test(bad);
    bad=base;bad.replace(bad.find("required_flags: 15"),18,"required_flags: 1.5");test(bad);
    bad=base;bad.replace(bad.find("weighted"),8,"unsupported");test(bad);
    CHECK(d.value.behaviors.size()==3&&d.value.behaviors[1].action==205);
    Schedule schedule;
    CHECK(schedule.apply_config(d.value.schedule));
    std::uint32_t action = 0;
    CHECK(schedule.match(25, nullptr, action) == AI_OK && action == 205);
    CHECK(schedule.match(30, nullptr, action) == AI_OK && action == 0);
    bad=example;bad.replace(bad.find("period_ticks: 24"),16,"period_ticks: 0");test(bad);
    bad=example;bad.replace(bad.find("period_ticks: 24"),16,"period_ticks: -1");test(bad);
    bad=example;bad.replace(bad.find("start_tick: 22"),14,"start_tick: 6");test(bad);
    bad=example;bad.replace(bad.find("end_tick: 6"),11,"end_tick: 25");test(bad);
    bad=example;bad.replace(bad.find("end_tick: 6"),11,"end_tick: -1");test(bad);
    bad=example;bad.replace(bad.find("windows:"),8,"bad_key:");test(bad);
    test(example+"      score: 5\n");
    bad=base;bad.replace(bad.find("score: 5"),8,"score: .nan");test(bad);
    bad=base;bad.replace(bad.find("target: near"),12,"target: invalid");test(bad);
    bad=base;bad.replace(bad.find("action: 101"),11,"action: 0");test(bad);
    bad=base;bad.replace(bad.find("excluded_flags: 2"),17,"excluded_flags: 1");test(bad);
    test(base+"    score: 1\n");
    test(base+"    unknown: 1\n");
    test(base+"behaviors: []\n");
    bad=base;bad.replace(bad.find("schema_version: 2"),17,"schema_version: 1");test(bad);
    std::filesystem::remove(argv[2]);CHECK(load_template(argv[2]).error==AI_IO_ERROR);
}

#include "nautilus/game_host.hpp"
#include "nautilus/rules/interest_rules.hpp"
#include <iostream>

// 离线编辑也走完整的业务装配，避免用另一份字段表模拟模板展开与跨文件引用校验。
int main(int argc,char** argv){
    if(argc!=2){
        std::cerr<<"nautilus_config_check DATA\n";
        return 2;
    }
    try{
        const std::filesystem::path root=argv[1];
        nautilus::lan::load_interest_rules(root);
        auto world=nautilus::GameHost::create_local(root,42,1,1,0,true);
        return world?0:1;
    }catch(const std::exception& error){
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}

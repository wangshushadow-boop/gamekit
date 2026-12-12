#pragma once
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <string>
#include <string_view>

namespace gamekit::character {
// 查询快照与管理器共享只读版本，任一方写入时分离。
class Attributes {
public:
    using Table=std::map<std::string,float,std::less<>>;
    Attributes()=default;
    Attributes(std::initializer_list<Table::value_type> init):data_(std::make_shared<Table>(init)){}
    const Table& entries() const noexcept {return *data_;}
    bool contains(std::string_view key) const {return entries().contains(key);}
    float at(std::string_view key) const;
    void set(const std::string& key,float value);
private:
    std::shared_ptr<Table> data_=std::make_shared<Table>();
};
}

#include "world_store.hpp"
#include "nautilus/world_services.hpp"
#include "admin/diagnostics.hpp"
#include <fcntl.h>
#include <sys/file.h>
#include <yaml-cpp/yaml.h>
#include <stdexcept>
#include <string>
#include <algorithm>
#include <map>
#include <tuple>
#include <vector>

namespace nautilus::lan {
namespace {
using Node=YAML::Node;
using Statement=std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)>;
void require_sql(sqlite3* db,int code){
    if(code!=SQLITE_OK)throw std::runtime_error(std::string("世界数据库: ")+sqlite3_errmsg(db));
}
void exec(sqlite3* db,const char* sql){require_sql(db,sqlite3_exec(db,sql,nullptr,nullptr,nullptr));}
Statement statement(sqlite3* db,const char* sql){
    sqlite3_stmt* raw=nullptr;const auto rc=sqlite3_prepare_v2(db,sql,-1,&raw,nullptr);
    Statement result(raw,sqlite3_finalize);require_sql(db,rc);return result;
}
void bind_text(sqlite3* db,sqlite3_stmt* s,int pos,std::string_view value){
    require_sql(db,sqlite3_bind_text64(s,pos,value.data(),value.size(),SQLITE_TRANSIENT,SQLITE_UTF8));
}
void bind_id(sqlite3* db,sqlite3_stmt* s,int pos,uint64_t value){
    if(value>INT64_MAX)throw std::runtime_error("数据库实体编号溢出");
    require_sql(db,sqlite3_bind_int64(s,pos,static_cast<sqlite3_int64>(value)));
}
void done(sqlite3* db,sqlite3_stmt* s){
    const auto rc=sqlite3_step(s);if(rc!=SQLITE_DONE)require_sql(db,rc);
    require_sql(db,sqlite3_reset(s));require_sql(db,sqlite3_clear_bindings(s));
}
std::string read_text(sqlite3_stmt* s,int column){
    const auto* value=sqlite3_column_text(s,column);
    if(!value)throw std::runtime_error("数据库记录为空");
    return {reinterpret_cast<const char*>(value),static_cast<size_t>(sqlite3_column_bytes(s,column))};
}
struct Transaction {
    sqlite3* db;bool committed=false;
    explicit Transaction(sqlite3* d):db(d){exec(db,"BEGIN IMMEDIATE");}
    ~Transaction(){if(!committed)sqlite3_exec(db,"ROLLBACK",nullptr,nullptr,nullptr);}
    void commit(){exec(db,"COMMIT");committed=true;}
};
}
WorldStore::WorldStore(const std::filesystem::path& path)
    :lock_(open((path.string()+".lock").c_str(),O_CREAT|O_RDWR|O_CLOEXEC,0600)){
    if(lock_.get()<0||flock(lock_.get(),LOCK_EX|LOCK_NB)!=0)throw std::runtime_error("不能独占世界数据库");
    // 不覆盖旧开发文件。SQLite 遇到不兼容格式会拒绝打开，保留原文件。
    {FileDescriptor file(open(path.c_str(),O_CREAT|O_RDWR|O_CLOEXEC,0600));
     if(file.get()<0)throw std::runtime_error("无法打开世界数据库");}
    sqlite3* raw=nullptr;const auto rc=sqlite3_open_v2(path.c_str(),&raw,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE|SQLITE_OPEN_FULLMUTEX,nullptr);
    database_.reset(raw);
    if(!raw||rc!=SQLITE_OK)throw std::runtime_error("无法打开 SQLite 世界数据库");
    auto* db=database_.get();
    require_sql(db,sqlite3_busy_timeout(db,5000));
    exec(db,"PRAGMA journal_mode=WAL; PRAGMA synchronous=FULL; PRAGMA foreign_keys=ON;");
    auto version=statement(db,"PRAGMA user_version");
    if(sqlite3_step(version.get())!=SQLITE_ROW)throw std::runtime_error("无法读取数据库版本");
    const auto current=sqlite3_column_int(version.get(),0);version.reset();
    if(current!=0&&current!=3)throw std::runtime_error("不兼容的世界数据库版本");
    if(current==0){
        Transaction tx(db);
        exec(db,"CREATE TABLE metadata(key TEXT PRIMARY KEY,body TEXT NOT NULL) WITHOUT ROWID;"
                "CREATE TABLE records(kind TEXT NOT NULL,id INTEGER NOT NULL,serial INTEGER NOT NULL,body TEXT NOT NULL,"
                "PRIMARY KEY(kind,id,serial)) WITHOUT ROWID; PRAGMA user_version=3;");
        tx.commit();
    }
    exec(db,"CREATE TEMP TABLE checkpoint_seen(kind TEXT,id INTEGER,serial INTEGER,PRIMARY KEY(kind,id,serial)) WITHOUT ROWID;");
    writer_=std::thread([this]{write_loop();});
}
WorldStore::~WorldStore(){
    {std::lock_guard lock(mutex_);stopping_=true;}
    condition_.notify_all();
    if(writer_.joinable())writer_.join();
}
void WorldStore::enqueue(std::string encoded,bool full,std::vector<uint64_t> scopes)const{
    std::unique_lock lock(mutex_);
    // 有界队列；磁盘持续落后时才反压，正常情况下模拟不等待磁盘。
    condition_.wait(lock,[&]{return failure_||pending_.size()<32;});
    if(failure_)std::rethrow_exception(failure_);
    pending_.push_back({std::move(encoded),full,std::move(scopes)});
    for(auto id:pending_.back().scopes)++outstanding_[id];
    condition_.notify_all();
}
void WorldStore::write_loop(){
    const bool measure=development_mode();
    for(;;){
        WriteBatch batch;
        {
            std::unique_lock lock(mutex_);
            condition_.wait(lock,[&]{return stopping_||!pending_.empty();});
            if(pending_.empty())return;
            batch=std::move(pending_.front());pending_.pop_front();writing_=true;condition_.notify_all();
        }
        const auto start=measure?Clock::now():Clock::time_point{};
        try{persist(batch.encoded,batch.full);}
        catch(...){
            std::lock_guard lock(mutex_);failure_=std::current_exception();pending_.clear();writing_=false;condition_.notify_all();return;
        }
        {
            std::lock_guard lock(mutex_);
            if(measure)save_ms_=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
            for(auto id:batch.scopes)if(--outstanding_.at(id)==0)outstanding_.erase(id);
            writing_=false;condition_.notify_all();
        }
    }
}
bool WorldStore::ready(uint64_t scene)const{
    std::lock_guard lock(mutex_);
    if(failure_)std::rethrow_exception(failure_);
    // 0 表示组织权限和全局规则，普通写入只拦截受影响的实例。
    return !outstanding_.contains(0)&&!outstanding_.contains(scene);
}
void WorldStore::wait()const{
    std::unique_lock lock(mutex_);
    condition_.wait(lock,[&]{return failure_||(pending_.empty()&&!writing_);});
    if(failure_)std::rethrow_exception(failure_);
}

std::unique_ptr<GameHost> WorldStore::load(const std::filesystem::path& root){
    wait(); // 加载仅发生于启动阶段，先确保没有尚未完成的写入。
    auto* db=database_.get();Node document(YAML::NodeType::Map);
    auto meta=statement(db,"SELECT key,body FROM metadata ORDER BY key");
    int rc;bool found=false;
    while((rc=sqlite3_step(meta.get()))==SQLITE_ROW){found=true;document[read_text(meta.get(),0)]=YAML::Load(read_text(meta.get(),1));}
    if(rc!=SQLITE_DONE)require_sql(db,rc);
    if(!found)return {};
    for(const char* kind:{"instances","characters","asset_transactions"})document[kind]=Node(YAML::NodeType::Sequence);
    document["relationships"]["character_locations"]=Node(YAML::NodeType::Sequence);
    std::map<uint64_t,Node> scenes,characters;
    using OrderedRows=std::map<uint64_t,Node>;
    std::map<std::pair<std::string,uint64_t>,OrderedRows> children;
    auto records=statement(db,"SELECT kind,id,serial,body FROM records ORDER BY kind,id,serial");
    while((rc=sqlite3_step(records.get()))==SQLITE_ROW){
        const auto kind=read_text(records.get(),0);const auto id=static_cast<uint64_t>(sqlite3_column_int64(records.get(),1));
        auto row=YAML::Load(read_text(records.get(),3));
        if(kind=="instances")scenes.emplace(id,row);
        else if(kind=="characters")characters.emplace(id,row);
        else if(kind=="character_locations")document["relationships"][kind].push_back(row);
        else if(kind=="asset_transactions")document[kind].push_back(row);
        else if(kind=="scene_buildings"||kind=="scene_building_access"||kind=="scene_facilities"||kind=="scene_production_history"||
                kind=="character_equipped"||kind=="character_stacks"){
            if(!children[{kind,id}].emplace(row["order"].as<uint64_t>(),row["entity"]).second)
                throw std::runtime_error("数据库子记录顺序重复");
        }else throw std::runtime_error("未知世界数据库记录类型");
    }
    if(rc!=SQLITE_DONE)require_sql(db,rc);
    for(auto& [key,rows]:children){
        const auto& [kind,id]=key;
        Node target=kind.starts_with("scene_")?scenes.at(id)["data"]["progress"][kind.substr(6)]:characters.at(id)[kind.substr(10)];
        if(!target.IsSequence()||target.size())throw std::runtime_error("数据库子记录缺少父实体");
        uint64_t order=0;
        for(const auto& [position,entity]:rows){
            if(position!=order++)throw std::runtime_error("数据库子记录顺序异常");
            target.push_back(entity);
        }
    }
    for(const auto& [id,row]:scenes)document["instances"].push_back(row);
    for(const auto& [id,row]:characters)document["characters"].push_back(row);
    auto world=GameHost::restore(root,YAML::Dump(document),false);
    checkpoint_revision_=world->services().checkpoint_revision();
    return world;
}

void WorldStore::persist(std::string_view encoded,bool full)const{
    auto* db=database_.get();const auto n=YAML::Load(std::string(encoded));
    Transaction tx(db);
    auto metadata=statement(db,"INSERT INTO metadata(key,body) VALUES(?1,?2) ON CONFLICT(key) DO UPDATE SET body=excluded.body WHERE body<>excluded.body");
    auto put_meta=[&](std::string_view key,const Node& body){
        const auto value=YAML::Dump(body);bind_text(db,metadata.get(),1,key);bind_text(db,metadata.get(),2,value);done(db,metadata.get());
    };
    // 全量结构同步也只更新发生变化的记录；活跃区增量不扫描休眠场景。
    exec(db,"DELETE FROM checkpoint_seen;");
    if(full)exec(db,"DELETE FROM metadata WHERE key='local_selection';");
    auto records=statement(db,"INSERT INTO records(kind,id,serial,body) VALUES(?1,?2,?3,?4) "
        "ON CONFLICT(kind,id,serial) DO UPDATE SET body=excluded.body WHERE body<>excluded.body");
    auto seen=statement(db,"INSERT INTO checkpoint_seen(kind,id,serial) VALUES(?1,?2,?3)");
    auto put_row=[&](std::string_view kind,uint64_t id,uint64_t serial,const Node& row){
        const auto body=YAML::Dump(row);
        bind_text(db,records.get(),1,kind);bind_id(db,records.get(),2,id);bind_id(db,records.get(),3,serial);bind_text(db,records.get(),4,body);done(db,records.get());
        bind_text(db,seen.get(),1,kind);bind_id(db,seen.get(),2,id);bind_id(db,seen.get(),3,serial);done(db,seen.get());
    };
    auto put_rows=[&](std::string_view kind,const Node& rows,const char* id_key){
        if(!rows.IsSequence())throw std::runtime_error("增量记录不是序列");
        for(const auto& row:rows)put_row(kind,row[id_key].as<uint64_t>(),0,row);
    };
    auto remove_children=statement(db,"DELETE FROM records WHERE kind=?1 AND id=?2 AND NOT EXISTS("
        "SELECT 1 FROM checkpoint_seen s WHERE s.kind=records.kind AND s.id=records.id AND s.serial=records.serial)");
    // 父记录仅保留自身字段；物品、建筑、权限、设施、生产历史使用独立主键。
    auto split=[&](Node parent,uint64_t id,const char* field,const char* kind,const char* child_id){
        if(parent&&!parent.IsNull()){
            const auto children=YAML::Clone(parent[field]);
            if(!children.IsSequence())throw std::runtime_error("实体子记录不是序列");
            parent[field]=Node(YAML::NodeType::Sequence);
            uint64_t order=0;
            for(const Node& child:children){
                Node body;body["order"]=order++;body["entity"]=child;
                put_row(kind,id,child[child_id].as<uint64_t>(),body);
            }
        }
        if(!full){bind_text(db,remove_children.get(),1,kind);bind_id(db,remove_children.get(),2,id);done(db,remove_children.get());}
    };
    // 其他场景还在运行时，结构检查点保留其上次已提交的父记录、子记录和位置。
    // 同一写队列保证迁移或登录的基线先于后续保留操作落盘。
    if(full&&n["held_instances"]){
        auto keep=[&](const char* field,const char* sql){
            auto retain=statement(db,sql);
            for(const auto& row:n[field]){
                bind_id(db,retain.get(),1,row.as<uint64_t>());done(db,retain.get());
                if(!sqlite3_changes(db))throw std::runtime_error("运行中场景或角色缺少持久化基线");
            }
        };
        keep("held_instances","INSERT INTO checkpoint_seen SELECT kind,id,serial FROM records WHERE id=?1 AND (kind='instances' OR kind GLOB 'scene_*')");
        keep("held_characters","INSERT INTO checkpoint_seen SELECT kind,id,serial FROM records WHERE id=?1 AND (kind='characters' OR kind GLOB 'character_*')");
    }
    for(const auto& source:n["instances"]){
        auto row=YAML::Clone(source);const auto id=row["instance_id"].as<uint64_t>();
        Node progress=Node(YAML::NodeType::Null);
        if(!row["data"].IsNull())progress=row["data"]["progress"];
        split(progress,id,"buildings","scene_buildings","id");
        split(progress,id,"building_access","scene_building_access","building_id");
        split(progress,id,"facilities","scene_facilities","building_id");
        split(progress,id,"production_history","scene_production_history","job_id");
        put_row("instances",id,0,row);
    }
    for(const auto& source:n["characters"]){
        auto row=YAML::Clone(source);const auto id=row["character_id"].as<uint64_t>();
        split(row,id,"equipped","character_equipped","item_id");
        split(row,id,"stacks","character_stacks","item_id");
        put_row("characters",id,0,row);
    }
    put_rows("asset_transactions",n["asset_transactions"],"transaction_id");
    put_rows("character_locations",full?n["relationships"]["character_locations"]:n["character_locations"],"character_id");
    for(const auto& row:n){
        const auto key=row.first.as<std::string>();
        if(key=="held_instances"||key=="held_characters"||key=="instances"||key=="characters"||key=="asset_transactions"||key=="character_locations")continue;
        if(key=="relationships"){
            auto relations=YAML::Clone(row.second);relations.remove("character_locations");put_meta(key,relations);
        }else put_meta(key,row.second);
    }
    if(full)exec(db,"DELETE FROM records WHERE NOT EXISTS(SELECT 1 FROM checkpoint_seen s WHERE s.kind=records.kind AND s.id=records.id AND s.serial=records.serial);");
    exec(db,"DELETE FROM checkpoint_seen;");
    tx.commit();
}
void WorldStore::checkpoint(const GameHost& world,std::vector<uint64_t> affected)const{
    if(needs_checkpoint(world)){
        // 不能将新回执与工作线程持有的旧角色记录拼接。调用方须先收回写权限。
        enqueue(world.save(),true,{0});
        checkpoint_revision_=world.services().checkpoint_revision();
        return;
    }
    if(affected.empty())affected.push_back(0);
    enqueue(world.checkpoint(),true,std::move(affected));
}
bool WorldStore::needs_checkpoint(const GameHost& world)const{
    return checkpoint_revision_!=world.services().checkpoint_revision();
}
void WorldStore::checkpoint_active(const GameHost& world,std::span<const uint64_t> selected)const{
    if(needs_checkpoint(world))return checkpoint(world);
    enqueue(world.save_delta(0,false,selected),false,{});
}
void WorldStore::commit_asset(const GameHost& world,uint64_t player)const{
    const auto* receipt=world.asset_receipt(player);
    if(!receipt)throw std::logic_error("资产事务缺少回执");
    if(needs_checkpoint(world))return checkpoint(world);
    enqueue(world.save_delta(player),false,{receipt->scope==AssetWriteScope::organizations?0:receipt->address.instance_id});
}
void WorldStore::commit_simulation_assets(const GameHost& world)const{
    if(needs_checkpoint(world))return checkpoint(world);
    enqueue(world.save_delta(0,true),false,world.simulation_asset_instances());
}
}

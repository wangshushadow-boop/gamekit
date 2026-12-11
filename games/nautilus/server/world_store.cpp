#include "world_store.hpp"
#include <fcntl.h>
#include <sys/file.h>
#include <yaml-cpp/yaml.h>
#include <stdexcept>
#include <string>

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
    if(current!=0&&current!=1)throw std::runtime_error("不兼容的世界数据库版本");
    if(current==0){
        Transaction tx(db);
        exec(db,"CREATE TABLE metadata(key TEXT PRIMARY KEY,body TEXT NOT NULL) WITHOUT ROWID;"
                "CREATE TABLE records(kind TEXT NOT NULL,id INTEGER NOT NULL,serial INTEGER NOT NULL,body TEXT NOT NULL,"
                "PRIMARY KEY(kind,id,serial)) WITHOUT ROWID; PRAGMA user_version=1;");
        tx.commit();
    }
    exec(db,"CREATE TEMP TABLE checkpoint_seen(kind TEXT,id INTEGER,serial INTEGER,PRIMARY KEY(kind,id,serial)) WITHOUT ROWID;");
}

std::unique_ptr<GameHost> WorldStore::load(const std::filesystem::path& root){
    auto* db=database_.get();Node document(YAML::NodeType::Map);
    auto meta=statement(db,"SELECT key,body FROM metadata ORDER BY key");
    int rc;bool found=false;
    while((rc=sqlite3_step(meta.get()))==SQLITE_ROW){found=true;document[read_text(meta.get(),0)]=YAML::Load(read_text(meta.get(),1));}
    if(rc!=SQLITE_DONE)require_sql(db,rc);
    if(!found)return {};
    for(const char* kind:{"scenes","characters","asset_transactions"})document[kind]=Node(YAML::NodeType::Sequence);
    document["relationships"]["character_locations"]=Node(YAML::NodeType::Sequence);
    auto records=statement(db,"SELECT kind,body FROM records ORDER BY kind,id,serial");
    while((rc=sqlite3_step(records.get()))==SQLITE_ROW){
        const auto kind=read_text(records.get(),0);auto row=YAML::Load(read_text(records.get(),1));
        if(kind=="character_locations")document["relationships"][kind].push_back(row);
        else if(kind=="scenes"||kind=="characters"||kind=="asset_transactions")document[kind].push_back(row);
        else throw std::runtime_error("未知世界数据库记录类型");
    }
    if(rc!=SQLITE_DONE)require_sql(db,rc);
    return GameHost::restore(root,YAML::Dump(document),false);
}

void WorldStore::persist(std::string_view encoded,bool full)const{
    auto* db=database_.get();const auto n=YAML::Load(std::string(encoded));
    Transaction tx(db);
    auto metadata=statement(db,"INSERT INTO metadata(key,body) VALUES(?1,?2) ON CONFLICT(key) DO UPDATE SET body=excluded.body WHERE body<>excluded.body");
    auto put_meta=[&](std::string_view key,const Node& body){
        const auto value=YAML::Dump(body);bind_text(db,metadata.get(),1,key);bind_text(db,metadata.get(),2,value);done(db,metadata.get());
    };
    // 全量结构同步也只更新发生变化的记录；活跃区增量不扫描休眠场景。
    if(full)exec(db,"DELETE FROM checkpoint_seen; DELETE FROM metadata WHERE key='local_selection';");
    auto records=statement(db,"INSERT INTO records(kind,id,serial,body) VALUES(?1,?2,?3,?4) "
        "ON CONFLICT(kind,id,serial) DO UPDATE SET body=excluded.body WHERE body<>excluded.body");
    auto seen=statement(db,"INSERT INTO checkpoint_seen(kind,id,serial) VALUES(?1,?2,?3)");
    auto put_rows=[&](std::string_view kind,const Node& rows,const char* id_key,bool history=false){
        if(!rows.IsSequence())throw std::runtime_error("增量记录不是序列");
        for(const auto& row:rows){
            const auto id=row[id_key].as<uint64_t>(),serial=history?row["serial"].as<uint64_t>():0;
            const auto body=YAML::Dump(row);
            bind_text(db,records.get(),1,kind);bind_id(db,records.get(),2,id);bind_id(db,records.get(),3,serial);bind_text(db,records.get(),4,body);done(db,records.get());
            if(full){bind_text(db,seen.get(),1,kind);bind_id(db,seen.get(),2,id);bind_id(db,seen.get(),3,serial);done(db,seen.get());}
        }
    };
    put_rows("scenes",n["scenes"],"scene_id");
    put_rows("characters",n["characters"],"character_id");
    put_rows("asset_transactions",n["asset_transactions"],"transaction_id");
    put_rows("character_locations",full?n["relationships"]["character_locations"]:n["character_locations"],"character_id");
    for(const auto& row:n){
        const auto key=row.first.as<std::string>();
        if(key=="scenes"||key=="characters"||key=="asset_transactions"||key=="character_locations")continue;
        if(key=="relationships"){
            auto relations=YAML::Clone(row.second);relations.remove("character_locations");put_meta(key,relations);
        }else put_meta(key,row.second);
    }
    if(full)exec(db,"DELETE FROM records WHERE NOT EXISTS(SELECT 1 FROM checkpoint_seen s WHERE s.kind=records.kind AND s.id=records.id AND s.serial=records.serial); DELETE FROM checkpoint_seen;");
    tx.commit();
}
void WorldStore::checkpoint(const GameHost& world)const{persist(world.save(),true);}
void WorldStore::checkpoint_active(const GameHost& world)const{persist(world.save_delta(),false);}
void WorldStore::commit_asset(const GameHost& world,uint64_t player)const{persist(world.save_delta(player),false);}
void WorldStore::commit_simulation_assets(const GameHost& world)const{persist(world.save_delta(0,true),false);}
}

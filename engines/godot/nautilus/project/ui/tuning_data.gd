extends RefCounted

# 调参和移动预测共用原生规则范围，输入和表现交给客户端处理。
static func is_native_rule(key:String)->bool:
	if not key.ends_with(".yaml") or key.simplify_path()!=key or "\\" in key:return false
	if key.begins_with("config/definitions/"):return key.get_slice_count("/")==4
	return key.get_base_dir()=="config" and key not in ["config/input.yaml","config/presentation.yaml"]

# 独立的数据目录交给原生加载器，应用草稿不接触项目文件。DirAccess 负责清理暂存目录。
static func copy_yaml(source:String,target:String,overrides:Dictionary,prefix:String="")->bool:
	if DirAccess.make_dir_recursive_absolute(target)!=OK:return false
	for name in DirAccess.get_files_at(source):
		if name.get_extension()!="yaml":continue
		var relative:=prefix.path_join(name)
		var path:=target.path_join(name)
		if overrides.has(relative):
			var file:=FileAccess.open(path,FileAccess.WRITE)
			if not file or not file.store_string(overrides[relative]):return false
		elif DirAccess.copy_absolute(source.path_join(name),path)!=OK:return false
	for dir in DirAccess.get_directories_at(source):
		if not copy_yaml(source.path_join(dir),target.path_join(dir),overrides,prefix.path_join(dir)):return false
	return true

static func stage(source:String,overrides:Dictionary)->DirAccess:
	var temp:=DirAccess.create_temp("nautilus-tuning")
	if not temp or not copy_yaml(source,temp.get_current_dir(),overrides):return null
	return temp

# 联机世界使用 SQLite 数据库；本地编辑配置仍为 YAML。
const SAVE_PATH="user://nautilus-online.sqlite3"

# 本机各窗口对同一份存档只允许一个写者。进程退出时系统自动释放监听。
static func hold_save(lock:TCPServer)->bool:
	return lock.is_listening() or lock.listen(28779,"127.0.0.1")==OK


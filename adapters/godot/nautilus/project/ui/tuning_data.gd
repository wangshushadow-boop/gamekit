extends RefCounted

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

# 原生存档仍是 YAML；调参基线和新实例默认值随进度一起原子写入。
const SAVE_PATH="user://nautilus-online.yaml"

# 本机各窗口对同一份存档只允许一个写者。进程退出时系统自动释放监听。
static func hold_save(lock:TCPServer)->bool:
	return lock.is_listening() or lock.listen(28779,"127.0.0.1")==OK

const HEADER="# nautilus-config "
static func encode(progress:PackedByteArray,overrides:Dictionary)->PackedByteArray:
	if progress.is_empty() or overrides.is_empty():return progress
	var data:=(HEADER+Marshalls.raw_to_base64(JSON.stringify(overrides).to_utf8_buffer())+"\n").to_utf8_buffer()
	data.append_array(progress)
	return data

static func decode(data:PackedByteArray)->Variant:
	if data.size()<HEADER.length() or data.slice(0,HEADER.length()).get_string_from_ascii()!=HEADER:return {}
	var end:=data.find(10)
	if end<0:return null
	var text:=Marshalls.base64_to_raw(data.slice(HEADER.length(),end).get_string_from_ascii()).get_string_from_utf8()
	var values:Variant=JSON.parse_string(text)
	if not values is Dictionary:return null
	for group in ["base","creation"]:
		if not values.get(group) is Dictionary:return null
		for key in values[group]:
			if not values[group][key] is String:return null
	return values


static func progress(data:PackedByteArray)->PackedByteArray:
	if data.slice(0,HEADER.length()).get_string_from_ascii()==HEADER:return data.slice(data.find(10)+1)
	return data

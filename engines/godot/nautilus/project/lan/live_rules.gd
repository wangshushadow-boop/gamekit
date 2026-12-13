extends RefCounted

# 服务端只下发文档。允许写入临时目录的路径全部来自随包目录。
const CLIENT_FILES=["input_behavior.yaml","input_defaults.yaml","movement_visual.yaml",
	"combat_feedback.yaml","render_performance.yaml","config/presentation.yaml"]
var revision:=0
var directory:DirAccess
var native_files:Dictionary={}
var changed:Dictionary={}
var native_changed:=false

func read_defaults(root:String,relative:String)->void:
	var path:=root.path_join(relative)
	for name in DirAccess.get_files_at(path):
		if name.get_extension()!="yaml":continue
		var key:=relative.path_join(name)
		if key in ["config/input.yaml","config/presentation.yaml"]:continue
		native_files[key]=FileAccess.get_file_as_string(root.path_join(key))
	for name in DirAccess.get_directories_at(path):
		read_defaults(root,relative.path_join(name))

func stage(files:Dictionary)->DirAccess:
	var temp:=DirAccess.create_temp("nautilus-rules")
	if not temp:return null
	for key:String in files:
		var path:=temp.get_current_dir().path_join(key)
		if DirAccess.make_dir_recursive_absolute(path.get_base_dir())!=OK:return null
		var file:=FileAccess.open(path,FileAccess.WRITE)
		if not file or not file.store_string(files[key]):return null
		file.close()
	return temp

func sync(packet:Dictionary)->bool:
	changed.clear()
	native_changed=false
	var next_revision:=int(packet.get("rules_revision",0))
	if next_revision<=0 or next_revision<revision:return false
	if next_revision==revision:return true
	if not packet.get("live_rules") is Dictionary:return false
	if native_files.is_empty():
		read_defaults(preload("res://data_paths.gd").data_root(),"config")
		if native_files.is_empty():return false
	var next:=native_files.duplicate()
	var updates:Dictionary={}
	for key:String in packet.live_rules:
		if not native_files.has(key) and key not in CLIENT_FILES:continue
		var hex:Variant=packet.live_rules[key]
		if not hex is String or hex.is_empty() or hex.length()%2!=0 or not hex.is_valid_hex_number():return false
		var content:String=hex.hex_decode().get_string_from_utf8()
		if native_files.has(key):
			if next[key]!=content:
				next[key]=content
				native_changed=true
			elif revision>0:continue
		updates[key]=content
	# 同批变更先合并再加载，预测和客户端目录共享这一版文件及其生命周期。
	if not directory or native_changed:
		var staged:=stage(next)
		if not staged:return false
		directory=staged
		native_files=next
	changed=updates
	revision=next_revision
	return true

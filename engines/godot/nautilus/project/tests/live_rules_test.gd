extends SceneTree

func _initialize()->void:
	if not verify():
		push_error("联机规则暂存或版本校验失败")
		quit(1)
		return
	print("Godot live rules OK")
	quit(0)

func verify()->bool:
	var rules=preload("res://network/live_rules.gd").new()
	var root_path:String=preload("res://data_paths.gd").data_root()
	var key:="config/definitions/actors/monsters.yaml"
	var source:=FileAccess.get_file_as_string(root_path.path_join(key))
	if source.is_empty():return false
	var first:="# 已更新的模板\n"+source
	var files:={key:first.to_utf8_buffer().hex_encode(),"input_behavior.yaml":"7b7d",
		"config/input.yaml":"00","threejs/camera.yaml":"00","config/../other.yaml":"00"}
	# 迟加入可能从任意正版本开始，暂存仅覆盖已打包的原生规则。
	if not rules.sync({"rules_revision":9,"live_rules":files}):return false
	if rules.changed.size()!=2 or rules.changed["input_behavior.yaml"]!="{}":return false
	var path:String=rules.directory.get_current_dir()
	if FileAccess.get_file_as_string(path.path_join(key))!=first:return false
	if not FileAccess.file_exists(path.path_join("config/motion.yaml")):return false
	if FileAccess.file_exists(path.path_join("other.yaml")):return false
	if not rules.sync({"rules_revision":9}) or not rules.changed.is_empty():return false
	if rules.sync({"rules_revision":8}) or rules.sync({"rules_revision":10}):return false
	if rules.sync({"rules_revision":10,"live_rules":{key:"abc"}}):return false
	if not rules.sync({"rules_revision":10,"live_rules":{"render_performance.yaml":"7b7d"}}):return false
	if rules.directory.get_current_dir()!=path or rules.changed.size()!=1:return false
	var second:="# 下一版本\n"+first
	if not rules.sync({"rules_revision":11,"live_rules":{key:second.to_utf8_buffer().hex_encode()}}):return false
	return FileAccess.get_file_as_string(rules.directory.get_current_dir().path_join(key))==second and FileAccess.get_file_as_string(root_path.path_join(key))==source

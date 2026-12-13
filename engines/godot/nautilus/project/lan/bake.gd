extends SceneTree
# 仅构建时运行。C++ 校验回调枚举所有实际装备/挂点/动画组合。
var view
var clips:Dictionary={}

func _initialize()->void:
	call_deferred("bake")

func capture(q:Dictionary)->PackedVector3Array:
	clips["%d %d %s"%[q.gear,q.socket,q.animation]]=q.duplicate()
	return view.sample_combat_pose(q)

func bake()->void:
	var args:=OS.get_cmdline_user_args()
	var game:=NautilusBridge.new()
	if args.size()!=1 or game.start(ProjectSettings.globalize_path("res://data"),42,1,22,true)!=0:
		quit(1)
		return
	view=load("res://world_view.gd").new()
	root.add_child(view)
	view.sweep_actor=view.art.instantiate("player")
	view.add_child(view.sweep_actor)
	game.snapshot()
	if game.set_pose_sampler(capture)!=0 or clips.is_empty():
		push_error("无法采样装备动画")
		quit(1)
		return
	var file:=FileAccess.open(args[0]+".tmp",FileAccess.WRITE)
	if file==null:
		quit(1)
		return
	file.store_line("POSE1 %d"%clips.size())
	for key in clips:
		var q:Dictionary=clips[key]
		q.origin=Vector3.UP
		q.forward=Vector3.FORWARD
		file.store_line(key)
		for i in range(65):
			q.phase=i/64.0
			var frame:PackedVector3Array=view.sample_combat_pose(q)
			if frame.size()!=4:
				quit(1)
				return
			frame[0]-=Vector3.UP
			for v in frame:
				file.store_line("%.8f %.8f %.8f"%[v.x,v.y,v.z])
	file.flush()
	var ok:=file.get_error()==OK
	file.close()
	if not ok or DirAccess.rename_absolute(args[0]+".tmp",args[0])!=OK:
		quit(1)
		return
	print("已导出 ",clips.size()," 条挂点轨迹")
	quit()

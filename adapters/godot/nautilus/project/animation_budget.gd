extends RefCounted
# 仅管理可见 NPC 的表现 AnimationPlayer；不接触隐藏的武器/盾牌命中骨架。
# LOD0 保留引擎原始更新方式；LOD1/2 手动累计采样；LOD3 暂停骨骼，不隐藏实体。
var config:Dictionary={}
var rows:Dictionary={}
var counts:Array[int]=[0,0,0,0]
var samples:int=0
var deferred:int=0
var sample_ms:float=0
var start_usec:int=0

func configure(settings:Dictionary)->void:
	config=settings.duplicate()

func reset()->void:
	rows.clear()
	counts=[0,0,0,0]
	samples=0
	deferred=0
	sample_ms=0

func begin()->void:
	counts=[0,0,0,0]
	samples=0
	deferred=0
	sample_ms=0
	start_usec=Time.get_ticks_usec()

func classify(previous:int,distance_m:float,in_view:bool,important:bool)->int:
	if not bool(config.get("enabled",true)) or important:return 0
	if not in_view:return 3
	var margin:float=float(config.get("hysteresis_m",3.0))
	var near:float=float(config.get("near_m",15.0))
	var far:float=float(config.get("far_m",45.0))
	if distance_m<=near+(margin if previous==0 else 0.0):return 0
	if distance_m<=far+(margin if previous<=1 else 0.0):return 1
	return 2

func update(actor:Node3D,row:Dictionary,camera:Camera3D,art,dt:float,important:bool,frozen:bool)->void:
	var key:int=actor.get_instance_id()
	var animator:AnimationPlayer=actor.get_meta("clips",null) as AnimationPlayer
	var old:Dictionary=rows.get(key,{})
	var previous:int=int(old.get("lod",0))
	var old_id:int=int(old.get("id",0))
	var mode:int=int(row.mode)
	var changed:bool=old_id!=int(row.id) or int(old.get("mode",-1))!=mode or bool(old.get("frozen",false))!=frozen
	var lod:int=classify(previous,camera.global_position.distance_to(actor.global_position),camera.is_position_in_frustum(actor.global_position),important or changed)
	counts[lod]+=1
	if animator==null:return
	var original:int=int(old.get("original",animator.callback_mode_process))
	var pending:float=float(old.get("pending",0.0))
	var state:Dictionary={"lod":lod,"id":int(row.id),"mode":mode,"frozen":frozen,"original":original,"pending":pending}
	rows[key]=state
	if lod==0:
		if int(animator.callback_mode_process)!=original:animator.callback_mode_process=original as AnimationMixer.AnimationCallbackModeProcess
		state.pending=0.0
	else:
		if animator.callback_mode_process!=AnimationMixer.ANIMATION_CALLBACK_MODE_PROCESS_MANUAL:
			animator.callback_mode_process=AnimationMixer.ANIMATION_CALLBACK_MODE_PROCESS_MANUAL
	if frozen:
		animator.pause()
		state.pending=0.0
		return
	var names:Array=["run","walk"] if mode in [2,5,7,8] else ["idle","stand"]
	if lod==3:
		state.pending=0.0
		return
	if lod==0:
		# 关键动作保持原来自动采样；升级时立即恢复，无需补发离屏动画。
		var stamp:int=Time.get_ticks_usec()
		art.animate(actor,names,true)
		sample_ms+=float(Time.get_ticks_usec()-stamp)/1000.0
		samples+=1
		return
	var hz:float=float(config.get("near_hz",30) if lod==1 else config.get("far_hz",10))
	state.pending=minf(.3,pending+maxf(0.0,dt))
	var period:float=1.0/maxf(1.0,hz)
	if float(state.pending)+.000001<period and previous==lod:return
	# 超预算推迟非关键采样，最长 0.3 秒仍强制更新。
	if float(state.pending)<.3 and previous==lod and float(config.get("budget_ms",1.5))>0.0 and float(Time.get_ticks_usec()-start_usec)/1000.0>=float(config.get("budget_ms",1.5)):
		deferred+=1
		return
	var stamp:int=Time.get_ticks_usec()
	if art.animate(actor,names,true):
		animator.advance(float(state.pending))
	state.pending=0.0
	sample_ms+=float(Time.get_ticks_usec()-stamp)/1000.0
	samples+=1

func stats()->Dictionary:
	return {"counts":counts.duplicate(),"samples":samples,"deferred":deferred,"manual_ms":sample_ms}

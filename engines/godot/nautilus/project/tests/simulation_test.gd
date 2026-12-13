extends SceneTree
# 两个独立原生场景接收相同输入。先比较本步，再从延迟到达的权威快照重放。
const Timeline=preload("res://simulation/motion_timeline.gd")
const SPRINT:=1
const CROUCH:=2
const JUMP_HELD:=8
const JUMP_PRESS:=28
const JUMP:=4
const EVADE:=21
const ATTACK_PRESS:=22
const ATTACK_RELEASE:=23
const WOOD:=1
const ROCK:=2
const TREE:=3
const ACK_INTERVAL:=7
const LAG:=3

var game:=NautilusBridge.new()
var track:=Timeline.new()
var frame:=preload("res://network/frame.gd").new()
var tick:=0
var player:=0
var baseline:=""
var baseline_foot:=Vector3.ZERO

func check(field:String,expected,actual,tolerance:float=0.)->bool:
	if expected is Vector3:
		if actual is Vector3 and expected.distance_to(actual)<=tolerance:return true
	elif tolerance>0.:
		if actual!=null and absf(expected-actual)<=tolerance:return true
	elif expected==actual:return true
	printerr("Nautilus simulation parity tick=%d field=%s authority=%s prediction=%s"%[tick,field,expected,actual])
	return false

func position(p:Vector3)->Array:
	return [p.x,p.y,p.z]

func configure_map(state:Dictionary,root_path:String)->bool:
	var surface:=game.terrain()
	var terrain:Array=[]
	var scenery:Array=[]
	var resources:Array=[]
	var cooldowns:Array=[]
	var radii:Dictionary={}
	for i in surface.heights.size():
		terrain.append([surface.heights[i],surface.surfaces[i]])
	for row in game.scenery():
		scenery.append([position(row.p),row.kind,row.radius])
		radii[row.kind]=row.radius
	# 同一种树干和岩石在景物和采集点共用配置半径。
	if not check("scenery radii",true,radii.has(TREE) and radii.has(ROCK)):return false
	for row in state.resources:
		resources.append([position(row.p),row.kind,radii[TREE if row.kind==WOOD else ROCK],row.id])
		cooldowns.append(int(row.ready>0))
	if not check("resources",true,not resources.is_empty()):return false
	var map:={"radius":state.radius,"terrain":terrain,"scenery":scenery,"resources":resources}
	if not check("configure",true,track.configure(map,false,root_path,1)):return false
	# 出生区无建筑，路径避开其他角色，不改变采集点状态。
	if not check("buildings",0,state.buildings.size()):return false
	track.record_world(tick,[],[],cooldowns,{})
	return true

func compare_frame(state:Dictionary)->bool:
	if not check("authority tick",tick,state.tick):return false
	if not check("tick",state.tick,track.predicted_tick):return false
	var actor:Dictionary=state.actors[0]
	var local:Dictionary=state.combat_actors[player]
	var motion:=track.prediction_state
	var combat:Dictionary=motion.combat
	if not check("id",player,combat.id):return false
	if not check("foot",local.world_origin,motion.foot,.015):return false
	if not check("p",actor.p,motion.p,.015/state.radius):return false
	if not check("f",actor.f,motion.f,.004):return false
	if not check("height",local.height,motion.height,.015):return false
	if not check("moving",local.moving,bool(combat.moving)):return false
	if not check("stance",local.stance,combat.stance):return false
	if not check("dodge_phase",local.dodge_phase,combat.dodge_phase,.00001):return false
	if not check("action_direction",local.action_direction,combat.action_direction,.004):return false
	# 走实际播放入口。基线故意不提供动作，让漏接预测字段直接失败。
	frame.state={"actors":[actor],"combat_actors":{player:{"quickbar":local.quickbar,"world_origin":motion.foot}}}
	var rendered:Dictionary=frame.actions.draw(frame,tick*track.step_s,{})
	var attack:Dictionary=local.attack
	for field in ["serial","stage","combo_step","buffered","heavy","animation"]:
		if not check("rendered."+field,attack[field],rendered.attack[field]):return false
	for field in ["stage","gear","serial","combo_step","animation"]:
		if not check(field,attack[field],combat[field]):return false
	for field in ["heavy","buffered"]:
		if not check(field,attack[field],bool(combat[field])):return false
	for field in ["elapsed_s","duration_s","windup_s","active_s","pose_phase"]:
		if not check(field,attack[field],combat[field],.00001):return false
	return check("evade_direction",attack.evade_direction,combat.evade_direction,.004) \
		and check("jump",attack.jump_charge_phase,combat.jump,.00001) \
		and check("prepare",attack.attack_prepare_fraction,combat.prepare,.00001) \
		and check("charge",attack.attack_charge_phase,combat.charge,.00001)

func confirm(state:Dictionary,ack:int)->bool:
	if not check("confirm",true,track.confirm(player,baseline_foot,ack,ack,0,ack,tick*track.step_s,baseline,1)):return false
	return check("pending",tick-ack,track.pending.size()) and compare_frame(state)

func step(move:=Vector3.ZERO,flags:=0,command:=0)->bool:
	tick+=1
	var target:=0 # 与联机客户端未锁定目标时的命令一致
	if not check("submit_motion",0,game.submit_motion(move,move,flags,command,target)):return false
	var before:=game.capture_actor_simulation()
	track.input(tick,move,move,flags,(tick-1)*track.step_s,command,target)
	track.advance_to(tick*track.step_s)
	if not check("prediction writeback",before,game.capture_actor_simulation()):return false
	if not check("advance",1,game.advance(roundi(track.step_s*1000.))):return false
	var state:=game.frame_snapshot()
	if not compare_frame(state):return false
	if tick%ACK_INTERVAL==0:
		baseline=game.capture_actor_simulation()
		baseline_foot=state.combat_actors[player].world_origin
	elif tick>ACK_INTERVAL and tick%ACK_INTERVAL==LAG:
		var current:=game.capture_actor_simulation()
		if not confirm(state,tick-LAG):return false
		if not check("replay writeback",current,game.capture_actor_simulation()):return false
	return true

func repeat_steps(count:int,move:=Vector3.ZERO,flags:=0)->bool:
	for i in count:
		if not step(move,flags):return false
	return true

func run()->bool:
	var root_path:String=preload("res://data_paths.gd").data_root()
	if not check("start",0,game.start(root_path,42,0,22,true)):return false
	if not check("physics",0,game.enable_planet_physics()):return false
	var equipped:=false
	for item in game.inventory().items:
		if item.definition=="nautilus_sword":
			equipped=int(item.slot)==0 or game.equip_item(int(item.id),0)==0
			break
	if not check("equip sword",true,equipped):return false
	var state:=game.snapshot()
	frame.catalog=game
	frame.timeline=track
	player=state.actors[0].id
	tick=state.tick
	if not configure_map(state,root_path):return false
	baseline=game.capture_actor_simulation()
	baseline_foot=state.combat_actors[player].world_origin
	if not confirm(state,tick):return false
	var start:=baseline_foot
	if not repeat_steps(15,Vector3.RIGHT) or not check("movement",true,track.foot.distance_to(start)>.1):return false
	if not repeat_steps(5,Vector3.FORWARD,SPRINT) or not repeat_steps(5,Vector3.LEFT,CROUCH):return false
	if not repeat_steps(10):return false
	if not step(Vector3.ZERO,JUMP_HELD,JUMP_PRESS) or not repeat_steps(30,Vector3.ZERO,JUMP_HELD):return false
	if not step(Vector3.ZERO,0,JUMP) or not repeat_steps(7):return false
	if not check("airborne",true,track.prediction_state.height>.1):return false
	if not repeat_steps(90) or not check("landing",0.,track.prediction_state.height,.00001):return false
	if not step(Vector3.LEFT,0,EVADE) or not check("evade",EVADE,track.prediction_state.dodge_command):return false
	if not repeat_steps(35):return false
	for command in [ATTACK_PRESS,ATTACK_RELEASE,ATTACK_PRESS,ATTACK_RELEASE]:
		if not step(Vector3.ZERO,0,command):return false
	if not check("queued second strike",true,bool(track.prediction_state.combat.buffered)):return false
	for i in 60:
		if not step():return false
		if track.prediction_state.combat.combo_step==2:break
	if not check("second strike",2,track.prediction_state.combat.combo_step):return false
	if not check("buffer consumed",false,bool(track.prediction_state.combat.buffered)):return false
	return repeat_steps(60) and check("idle",0,track.prediction_state.combat.stage)

func _initialize()->void:
	var ok:=run()
	if ok:print("Nautilus simulation parity OK · %d ticks"%tick)
	quit(0 if ok else 1)

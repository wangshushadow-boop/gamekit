extends RefCounted
# 适配完整诊断快照与紧凑帧；正常更新不为每个 NPC 构造字典。
var legacy:Array=[]
var ids:PackedInt64Array=PackedInt64Array()
var positions:PackedVector3Array=PackedVector3Array()
var forwards:PackedVector3Array=PackedVector3Array()
var kinds:PackedInt32Array=PackedInt32Array()
var attackable:PackedByteArray
var modes:PackedInt32Array=PackedInt32Array()
var health:PackedFloat32Array=PackedFloat32Array()
var maximum:PackedFloat32Array
var packed:bool=false

func read(state:Dictionary)->void:
	packed=state.has("actor_ids")
	legacy=state.actors
	if packed:
		ids=state.actor_ids
		positions=state.actor_positions
		forwards=state.actor_forwards
		kinds=state.actor_kinds
		attackable=state.actor_attackable
		modes=state.actor_modes
		health=state.actor_hp
		maximum=state.actor_max_hp

func size()->int:return ids.size() if packed else legacy.size()
func id_at(i:int)->int:return int(ids[i]) if packed else int(legacy[i].id)
func position_at(i:int)->Vector3:return positions[i] if packed else legacy[i].p
func forward_at(i:int)->Vector3:return forwards[i] if packed else legacy[i].f
func kind_at(i:int)->int:return int(kinds[i]) if packed else int(legacy[i].kind)
func mode_at(i:int)->int:return int(modes[i]) if packed else int(legacy[i].mode)
func max_hp_at(i:int)->float:return float(maximum[i]) if packed else float(legacy[i].max_hp)
func attackable_at(i:int)->bool:return bool(attackable[i]) if packed else bool(legacy[i].attackable)
func hp_at(i:int)->float:return float(health[i]) if packed else float(legacy[i].hp)

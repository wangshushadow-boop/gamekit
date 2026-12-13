extends RefCounted
# 按服务器 tick 保存可见事实。未来位置不能污染较早的权威快照。
const LIMIT:=64
var frames:Array[Dictionary]=[]
var remote:Dictionary={}

func clear()->void:
	frames.clear()
	remote.clear()

func record(tick:int,buildings:Array,actors:Array,resources:Array,actor_ticks:Dictionary)->void:
	var value:Dictionary={"tick":tick,"buildings":buildings.duplicate(true),"actors":actors.duplicate(true),
		"resources":resources.duplicate(true),"actor_ticks":actor_ticks.duplicate()}
	if not frames.is_empty():
		if int(frames.back().tick)>tick:return
		if int(frames.back().tick)==tick:frames.pop_back()
	frames.append(value)
	while frames.size()>LIMIT:frames.pop_front()

func record_remote(row:Array,tick:int)->void:
	var id:=int(row[0])
	var samples:Array=remote.get(id,[])
	if not samples.is_empty() and int(samples.back().tick)>=tick:return
	samples.append({"tick":tick,"row":row.duplicate(true)})
	while samples.size()>LIMIT:samples.pop_front()
	remote[id]=samples

func sample(tick:int)->Dictionary:
	var base:Dictionary={}
	for i in range(frames.size()-1,-1,-1):
		if int(frames[i].tick)<=tick:
			base=frames[i]
			break
	if base.is_empty():return {}
	var actors:Array=[]
	for original in base.actors:
		var row:Array=original.duplicate(true)
		var id:=int(row[0])
		var known_tick:=int(base.actor_ticks.get(id,base.tick))
		var samples:Array=remote.get(id,[])
		for i in range(samples.size()-1,-1,-1):
			var remote_tick:=int(samples[i].tick)
			if remote_tick>tick:continue
			if remote_tick>known_tick:
				var pose:Array=samples[i].row
				row[1]=pose[1]
				row[2]=pose[2]
				row[7]=pose[3]
			break
		actors.append(row)
	return {"buildings":base.buildings,"actors":actors,"resources":base.resources}

func prune(tick:int)->void:
	while frames.size()>1 and int(frames[1].tick)<=tick:frames.pop_front()
	var live:Dictionary={}
	for frame in frames:
		for row in frame.actors:live[int(row[0])]=true
	for id in remote.keys():
		if not live.has(id):
			remote.erase(id)
			continue
		var samples:Array=remote[id]
		while samples.size()>1 and int(samples[1].tick)<=tick:samples.pop_front()

extends RefCounted

signal request_ready(serial:int,kind:String,args:String)

var commands:=PackedStringArray()
var pending:=0
var notice:=""
var path:=""

func reset()->void:
	commands.clear()
	pending=0
	notice=""
	path=""

func submit(kind:String,args:String,latest:Dictionary)->String:
	if kind not in commands:return "服务端不支持此资产操作"
	if pending:return "等待上次资产事务确认"
	var record:Dictionary={"world_id":str(latest.world_id),"universe_id":int(latest.universe_id),"instance_id":int(latest.instance_id),"serial":int(latest.asset_seq)+1,"kind":kind,"args":args}
	if not persist_pending(record):return "无法持久化待确认事务，未发送"
	publish(record)
	return ""

func publish(record:Dictionary)->void:
	pending=int(record.serial)
	request_ready.emit(pending,str(record.kind),str(record.args))

func persist_pending(record:Dictionary)->bool:
	var tmp:=path+".tmp"
	var file:=FileAccess.open(tmp,FileAccess.WRITE)
	if file==null:return false
	file.store_string(JSON.stringify(record))
	file.flush()
	if file.get_error()!=OK:
		file.close()
		return false
	file.close()
	return DirAccess.rename_absolute(ProjectSettings.globalize_path(tmp),ProjectSettings.globalize_path(path))==OK

func restore(profile_path:String,latest:Dictionary)->void:
	path=profile_path+"."+str(latest.world_id)+".pending.json"
	if not FileAccess.file_exists(path):return
	var record:Variant=JSON.parse_string(FileAccess.get_file_as_string(path))
	if not record is Dictionary or not record.has_all(["world_id","universe_id","instance_id","serial","kind","args"]):
		pending=-1
		notice="待确认档案损坏，禁止提交新事务"
		return
	var serial:=int(record.serial)
	if str(record.world_id)!=str(latest.world_id) or int(record.universe_id)!=int(latest.universe_id) or int(record.instance_id)!=int(latest.instance_id) or serial<1 or serial>int(latest.asset_seq)+1 or not str(record.kind) in commands or not record.args is String:
		pending=-1
		notice="待确认请求与当前场景不匹配，请核对原世界档案"
		return
	publish(record)

func acknowledge(packet:Dictionary)->void:
	if pending>0 and int(packet.get("asset_reply_seq",0))==pending:
		var result:=int(packet.get("asset_reply_result",-1))
		if DirAccess.remove_absolute(ProjectSettings.globalize_path(path))!=OK:
			notice="事务已确认，但待确认档案清理失败"
			pending=-1
		else:
			pending=0
			notice="资产事务结果 %d"%result

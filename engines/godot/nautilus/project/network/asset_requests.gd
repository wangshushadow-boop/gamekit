extends RefCounted

signal request_ready(scope:Dictionary,serial:int,kind:String,args:String)

const RESULTS:={
	0:"操作成功",1:"操作参数无效",2:"服务端缓冲区不足",3:"服务端配置错误",4:"存档无效",
	5:"服务端繁忙，请稍后再试",6:"服务端内部错误",7:"服务端拒绝操作，请核对权限和当前条件",
	8:"无法前往所选目的地",9:"距离目标太远",10:"材料不足",11:"没有足够的空间",12:"设施正忙",
	13:"尚未就绪",14:"生命值已满",15:"放置位置无效",16:"状态已变化，请重新选择",
	24:"已制作",25:"材料不足",26:"位置受阻",27:"已建造",28:"已拆除",31:"无建筑操作权限"
}

static func result_text(code:int)->String:
	return RESULTS.get(code,"操作未完成（结果码 %d）"%code)

var commands:=PackedStringArray()
var pending:=0
var pending_command:=0
var travel_command:=0
var notice:=""
var path:=""

func reset()->void:
	commands.clear()
	pending=0
	pending_command=0
	travel_command=0
	notice=""
	path=""

# 同一连接只能有一个在途旅行或资产请求。原地旅行和失败也由可靠帧确认。
func begin_travel(command:int)->String:
	if travel_command:return "正在切换场景"
	if pending>0:return "等待上次资产事务确认"
	travel_command=command
	return ""

func submit(kind:String,args:String,latest:Dictionary)->String:
	if travel_command:return "正在切换场景"
	if path.is_empty() or (kind!="D" and int(latest.scene_kind)!=0):return "当前空间不可操作资产"
	if kind not in commands:return "服务端不支持此资产操作"
	if pending<0:return notice
	if pending:return "等待上次资产事务确认"
	var record:Dictionary={"world_id":str(latest.world_id),"universe_id":int(latest.universe_id),"instance_id":int(latest.instance_id),"serial":int(latest.asset_seq)+1,"kind":kind,"args":args}
	if not persist_pending(record):return "无法持久化待确认事务，未发送"
	publish(record,int(latest.epoch))
	return ""

func publish(record:Dictionary,epoch:int)->void:
	pending=int(record.serial)
	notice="已提交，等待服务端确认"
	# 重连后保留原地址。若玩家已在别处，服务端仅查询旧事务的回执。
	var scope:={"universe_id":int(record.universe_id),"instance_id":int(record.instance_id),"epoch":epoch}
	request_ready.emit(scope,pending,str(record.kind),str(record.args))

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
	if str(record.world_id)!=str(latest.world_id) or int(record.universe_id)<=0 or int(record.instance_id)<=0 or serial<1 or serial>int(latest.asset_seq)+1 or not str(record.kind) in commands or not record.args is String:
		pending=-1
		notice="待确认请求无效，请核对原世界档案"
		return
	publish(record,int(latest.epoch))

func acknowledge(packet:Dictionary)->void:
	if travel_command and int(packet.reliable_ack)>=travel_command:
		travel_command=0
		if not pending:notice=""
	if pending>0 and int(packet.asset_reply_serial)==pending and int(packet.asset_reply_command)==pending_command:
		var result:=int(packet.asset_reply_result)
		pending_command=0
		if DirAccess.remove_absolute(ProjectSettings.globalize_path(path))!=OK:
			notice="事务已确认，但待确认档案清理失败"
			pending=-1
		else:
			pending=0
			notice=result_text(result)
